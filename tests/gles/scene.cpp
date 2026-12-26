#include <EGL/egl.h>
#include "game.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>

int main() {
    constexpr int w=256, h=144;
    const char* dir=std::getenv("CAR_CAPTURE"); const int width=dir?960:w, height=dir?540:h;
    auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(eglInitialize(display,nullptr,nullptr));
    EGLint config[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,
                     EGL_DEPTH_SIZE,16,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};
    EGLConfig c;
    EGLint n;
    assert(eglChooseConfig(display,config,&c,1,&n) && n);
    EGLint ctx[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    EGLint size[]={EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE};
    auto surface=eglCreatePbufferSurface(display,c,size);
    auto context=eglCreateContext(display,c,EGL_NO_CONTEXT,ctx);
    assert(eglMakeCurrent(display,surface,surface,context));
    puts((const char*)glGetString(GL_VERSION));
    static Game game;
    AAssetManager assets;
    game.assetMgr=&assets;
    game.onSurfaceCreated();
    Renderer& r=game.r;
    assert(r.ready && r.bloomProg && r.shadowProg && r.fxaaProg && game.carAsset.ready());
    assert(glGetError()==GL_NO_ERROR);
    for (int i=0; i<CarCustom::BODY_COUNT; ++i) assert(game.carAsset.hasModel(i));
    r.resize(w,h);
    game.state=ST_WORKSHOP;
    game.setQualityTier(2);
    r.resize(width,height);
    game.wsDist=5.35f; game.wsPitch=.105f; game.wsTgtY=.72f; game.wsFov=36;
    game.wsProjShiftX=0;
    for(int body=0;body<CarCustom::BODY_COUNT;++body){
        game.playerCustom.bodyModel=body;
        assert(game.carAsset.ensurePreview(&assets, body));
        const auto inter = CarCustom::vehicleInteract(body);
        unsigned long long viewChecksums[3]{};
        for(int angle=0;angle<3;++angle){
            game.wsInteract.doorAnim = angle == 1 && inter.hasDoors ? 1.f : 0.f;
            game.wsInteract.hoodAnim = angle == 1 && inter.hasHood ? 1.f : 0.f;
            game.wsInteract.trunkAnim = angle == 1 && inter.hasTrunk ? 1.f : 0.f;
            game.playerCustom.spoilerStyle=game.playerCustom.wheelStyle=angle==2?1:0;
            game.wsPitch=angle==1?.32f:.105f;
            game.wsYaw=.84f+angle*.73f;
            game.renderShowroomScene(true);
            std::vector<unsigned char> rgba(width*height*4);
            glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
            assert(glGetError()==GL_NO_ERROR);
            unsigned long long checksum=1469598103934665603ull;
            for(size_t i=0;i<rgba.size();i+=97){checksum^=rgba[i];checksum*=1099511628211ull;}
            viewChecksums[angle]=checksum;
            if(dir){
                std::string path=std::string(dir)+"/"+std::to_string(body)+std::to_string(angle)+".rgba";
                FILE* file=fopen(path.c_str(),"wb"); assert(file);
                size_t written=fwrite(rgba.data(),1,rgba.size(),file);
                fclose(file); assert(written==rgba.size());
            }
        }
        assert(viewChecksums[0]!=viewChecksums[1]);
        assert(viewChecksums[1]!=viewChecksums[2]);
        assert(viewChecksums[0]!=viewChecksums[2]);
    }
    game.playerCustom.bodyModel=0;
    r.resize(w,h);
    for (State state : {ST_WORKSHOP, ST_PLAYING}) {
        if (state==ST_PLAYING) game.start(0,0,0,2);
        else game.state=state;
        for (int tier : {2,1,0,2}) {
            game.setQualityTier(tier);
            game.frame(0.016f);
            auto& t=r.targets;
            printf("state=%d tier=%d hdr=%d samples=%d bloom=%u shadow=%u\n",state,tier,t.hdr,t.samples,t.bloom[0],t.shadow);
            fflush(stdout);
            assert(glGetError()==GL_NO_ERROR);
            assert(bool(t.scene)==(tier>0) && t.hdr==(tier==2));
            assert(bool(t.bloom[0])==t.hdr && bool(t.shadow)==t.hdr);
            assert(t.samples <= (1<<tier));
            std::vector<unsigned char> pixels(w*h*4);
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            int lo=255,hi=0;
            for (size_t i=0;i<pixels.size();i+=4) {
                lo=std::min(lo,int(pixels[i]));
                hi=std::max(hi,int(pixels[i]));
            }
            assert(hi-lo>64 && glGetError()==GL_NO_ERROR);
        }
    }
    // Check that the frame loop accounts for each sample exactly once.
    game.renderQuality.reset(2);
    game.frame(0.05f);
    assert(game.renderQuality.frames==1);
    game.state=ST_PAUSED;
    game.frame(0.05f);
    assert(game.renderQuality.frames==1);
    game.state=ST_PLAYING;

    // An isolated bright square must produce a halo outside its original footprint.
    r.beginScenePass();
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(120,64,16,16);
    glClearColor(5,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    r.resolveAaPass(2);
    unsigned char halo[4]{};
    glReadPixels(140,72,1,1,GL_RGBA,GL_UNSIGNED_BYTE,halo);
    assert(halo[0]>10 && halo[1]==0 && glGetError()==GL_NO_ERROR);

    // Render a suspended caster over a flat receiver, then remove only the caster.
    r.viewProj=Mat4::identity();
    r.sunDir[0]=0.1f; r.sunDir[1]=0.1f; r.sunDir[2]=1.f;
    r.begin();
    r.mesh.tri(-1,-1,0, 3,-1,0, -1,3,0, 0,0,1,col(0x909090));
    r.uploadMesh();
    r.staticVertCount=0;
    int red[2];
    for (int pass=0; pass<2; ++pass) {
        assert(r.beginShadows(0,0,0,2));
        if (!pass) r.castShadow(r.meshVbo,3,40,Mat4::translate(0,0,0.5f));
        r.beginScenePass();
        r.drawWorld(0,Mat4::identity());
        r.resolveAaPass(2);
        glReadPixels(128,72,1,1,GL_RGBA,GL_UNSIGNED_BYTE,halo);
        red[pass]=halo[0];
    }
    assert(red[1]>red[0]+10 && glGetError()==GL_NO_ERROR);

    // Missing optional capabilities, failed allocation, and recovery on resize.
    auto& t=r.targets;
    t.configure(w-1,h,2,false,true,true);
    assert(!t.hdr && !t.bloom[0] && t.scene && t.shadow);
    t.configure(w-2,h,2,true,false,false);
    assert(t.hdr && !t.bloom[0] && !t.shadow);
    GLint limit;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
    t.configure(limit+1,1,2,true,true,true);
    assert(!t.scene && !t.multi && !t.hdr && !t.shadow && !t.bloom[0]);
    assert(glGetError()==GL_NO_ERROR);
    r.prepareScene(2);
    assert(t.scene && t.shadow && t.bloom[0]);
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,context);
    context=eglCreateContext(display,c,EGL_NO_CONTEXT,ctx);
    assert(eglMakeCurrent(display,surface,surface,context));
    game.onSurfaceCreated();
    game.frame(0.016f);
    assert(r.ready && game.carAsset.ready() && t.scene && t.shadow && t.bloom[0]);
    assert(glGetError()==GL_NO_ERROR);
    puts("GLES scene, bloom, shadows, fallback and context recreation passed");
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,context);
    eglDestroySurface(display,surface);
    eglTerminate(display);
}
