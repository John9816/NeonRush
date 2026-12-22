#include "carasset.h"
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>
#define CGLTF_IMPLEMENTATION
#include "third_party/cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"
#define ASSET_LOG(...) __android_log_print(ANDROID_LOG_INFO, "CarAsset", __VA_ARGS__)

static const char* CAR_VS = R"GLSL(
attribute vec3 aPos; attribute vec3 aNor; attribute vec2 aUV; attribute vec4 aTan;
uniform mat4 uVP; uniform mat4 uRoot; uniform vec3 uCam;
varying mediump vec3 vPos; varying mediump vec3 vNor; varying mediump vec2 vUV; varying mediump vec4 vTan;
varying mediump vec3 vLocal;
void main(){
    vec4 p=uRoot*vec4(aPos,1.0); gl_Position=uVP*p;
    vPos=p.xyz-uCam; vNor=mat3(uRoot)*aNor; vUV=aUV;
    vTan=vec4(mat3(uRoot)*aTan.xyz,aTan.w);
    vLocal=aPos;
})GLSL";

static const char* CAR_FS = R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying mediump vec3 vPos; varying mediump vec3 vNor; varying mediump vec2 vUV; varying mediump vec4 vTan;
varying mediump vec3 vLocal;
uniform sampler2D uBaseTex; uniform sampler2D uORM; uniform sampler2D uNormal;
uniform sampler2D uEmissiveTex; uniform sampler2D uCoatTex;
uniform vec4 uBase; uniform vec3 uPaint; uniform vec3 uPaint2; uniform float uWrapStyle;
uniform vec3 uWheelTint; uniform vec3 uEmissive;
uniform vec4 uMaterial; uniform vec4 uUV; uniform float uNormalScale;
uniform float uTint; uniform vec2 uAlphaMode;
uniform vec3 uSun; uniform vec3 uSky; uniform vec3 uHorizon;
uniform vec3 uFogColor; uniform vec2 uFog;
const float PI=3.14159265;
vec3 env(vec3 r){return mix(uHorizon,uSky,smoothstep(-0.05,0.8,r.y));}
vec3 srgbToLin(vec3 c){return pow(max(c,vec3(0.0001)),vec3(2.2));}
float fresnel5(float x){float a=clamp(x,0.0,1.0);float a2=a*a;return a2*a2*a;}
void main(){
    vec2 uv=vUV*uUV.xy+uUV.zw;
    vec4 tex4=texture2D(uBaseTex,uv);
    float mode=uAlphaMode.x;
    if(mode>0.5 && mode<1.5 && tex4.a*uBase.a<uAlphaMode.y) discard;
    vec3 tex=tex4.rgb;
    vec3 emission=srgbToLin(texture2D(uEmissiveTex,vUV).rgb)*uEmissive;
    vec3 base=srgbToLin(tex)*uBase.rgb;
    vec3 orm=texture2D(uORM,vUV).rgb;
    float metal=clamp(orm.b*uMaterial.x,0.0,1.0);
    float rough=clamp(orm.g*uMaterial.y,0.08,1.0);
    float coatVal=uMaterial.z*texture2D(uCoatTex,vUV).r;
    bool isNeonWrap=false;
    vec3 p2Lin=srgbToLin(uPaint2);
    if(uTint>2.5){
        base=srgbToLin(tex)*srgbToLin(uWheelTint);
    }else if(uTint>1.5){
        vec3 pLin=srgbToLin(uPaint);
        float ws=uWrapStyle;
        if(ws>0.5 && ws<1.5){
            // 1: Two-tone front-to-rear + vertical gradient
            float gT=clamp((vLocal.z+2.15)/4.30,0.0,1.0);
            float vT=clamp((vLocal.y-0.25)/1.10,0.0,1.0);
            float blendT=smoothstep(0.10,0.90,gT*0.78+vT*0.22);
            base=srgbToLin(tex)*mix(p2Lin,pLin,blendT);
        }else if(ws>1.5 && ws<2.5){
            // 2: Twin longitudinal racing stripes + pinstripes
            float ax=abs(vLocal.x);
            float mainS=(1.0-smoothstep(0.055,0.072,abs(ax-0.145)))*step(0.048,ax);
            float pinS=1.0-smoothstep(0.010,0.022,abs(ax-0.268));
            float topMask=clamp(smoothstep(0.42,0.72,abs(normalize(vNor).y))+smoothstep(1.30,1.95,abs(vLocal.z))*0.70,0.0,1.0);
            float sMask=clamp((mainS+pinS*0.85)*topMask,0.0,1.0);
            base=srgbToLin(tex)*mix(pLin,p2Lin,sMask);
        }else if(ws>2.5 && ws<3.5){
            // 3: Procedural 3D diagonal carbon-fiber weave
            vec2 cCoord=vLocal.xz*26.0+vec2(vLocal.y*18.0,-vLocal.y*18.0);
            vec2 cell=fract(cCoord);
            float diag=fract((floor(cCoord.x)+floor(cCoord.y))*0.5);
            float weave=mix(step(0.5,cell.x),step(0.5,cell.y),step(0.25,diag));
            vec3 cDark=vec3(0.014,0.016,0.020);
            vec3 cLite=mix(vec3(0.055,0.062,0.075),pLin*0.18,0.35);
            base=mix(cDark,cLite,weave);
            rough=mix(0.30,0.18,weave);
            metal=0.28;
            coatVal=0.85;
        }else if(ws>3.5 && ws<4.5){
            // 4: Satin matte wrap
            base=srgbToLin(tex)*pLin*0.88;
            rough=0.64;
            metal=0.12;
            coatVal=0.0;
        }else if(ws>4.5){
            // 5: Cyber neon edge wrap (rim + beltline glow applied after N/V)
            base=srgbToLin(tex)*mix(vec3(0.016,0.020,0.030),pLin*0.26,0.55);
            rough=0.22;
            metal=0.45;
            coatVal=0.70;
            isNeonWrap=true;
        }else{
            // 0: Solid metallic clearcoat
            base=srgbToLin(tex)*pLin;
        }
    }else if(uTint>0.5){
        float paintMask=smoothstep(0.025,0.10,tex.g-max(tex.r,tex.b));
        paintMask*=1.0-step(0.05,length(emission));
        base=mix(base,srgbToLin(uPaint)*max(base.g,0.30),paintMask);
    }
    vec3 N=normalize(vNor);
    if(!gl_FrontFacing) N=-N;
    vec3 T=vTan.xyz-N*dot(N,vTan.xyz);
    float tLen=length(T);
    T=tLen>0.001?T/tLen:normalize(abs(N.y)<0.9?cross(N,vec3(0.0,1.0,0.0)):cross(N,vec3(1.0,0.0,0.0)));
    vec3 B=cross(N,T)*vTan.w;
    vec3 mapped=texture2D(uNormal,uv).xyz*2.0-1.0;
    mapped.xy*=uNormalScale;
    N=normalize(mat3(T,B,N)*mapped);
    vec3 V=normalize(-vPos), L=normalize(uSun), H=normalize(V+L);
    float nv=max(dot(N,V),0.001), nl=max(dot(N,L),0.0), nh=max(dot(N,H),0.0);
    if(isNeonWrap){
        float belt=1.0-smoothstep(0.014,0.048,abs(vLocal.y-0.66));
        float sill=1.0-smoothstep(0.014,0.045,abs(vLocal.y-0.28));
        float ridge=(1.0-smoothstep(0.016,0.052,abs(abs(vLocal.x)-0.52)))*step(0.45,vLocal.y);
        float rimGlow=pow(1.0-nv,3.0);
        float neonMask=clamp(rimGlow*0.90+(belt+sill)*0.65+ridge*0.40,0.0,1.35);
        emission+=p2Lin*neonMask*1.55;
    }
    vec3 F0=mix(vec3(0.04),base,metal);
    vec3 F=F0+(1.0-F0)*fresnel5(1.0-max(dot(V,H),0.0));
    float a=rough*rough, a2=a*a, d=nh*nh*(a2-1.0)+1.0;
    float D=a2/(PI*d*d+0.0001), k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nv/(nv*(1.0-k)+k))*(nl/(nl*(1.0-k)+k));
    vec3 direct=((1.0-F)*(1.0-metal)*base/PI+F*D*G/max(4.0*nv*nl,0.001))*nl*vec3(2.8,2.6,2.4);
    float fillNl=max(dot(N,normalize(vec3(-0.35,0.72,-0.58))),0.0);
    vec3 fill=(1.0-metal)*base/PI*fillNl*vec3(0.55,0.62,0.85);
    vec3 R=reflect(-V,N), reflected=srgbToLin(env(R));
    vec3 fresnel=F0+(1.0-F0)*fresnel5(1.0-nv);
    vec3 skyLin=max(srgbToLin(uSky),vec3(0.11,0.12,0.18));
    vec3 ambient=base*(1.0-metal)*mix(vec3(0.14,0.15,0.20),skyLin,0.4+0.25*N.y);
    float ao=mix(1.0,orm.r,uMaterial.w);
    vec3 c=(direct+fill+ambient+reflected*fresnel*(1.0-0.65*rough))*ao+emission;
    c+=reflected*(0.04+0.96*fresnel5(1.0-nv))*coatVal*0.45;
    float alpha=1.0;
    if(mode>1.5 && mode<2.5){
        float f=0.04+0.96*fresnel5(1.0-nv);
        c=mix(vec3(0.015,0.025,0.035),reflected,f*0.85+0.15);
        alpha=0.30+0.65*f;
    }else if(mode>2.5 && mode<3.5){
        float f=0.04+0.96*fresnel5(1.0-nv);
        if(uBase.a<0.05){
            c=reflected*1.15+emission;
            alpha=clamp(f*0.55+length(emission)*0.25,0.04,0.65);
        }else{
            vec3 glassTint=vec3(0.018,0.030,0.038)*max(uBase.rgb,vec3(0.25));
            c=mix(glassTint,reflected*1.1,f*0.78+0.18)+emission;
            alpha=clamp(uBase.a+(1.0-uBase.a)*f*0.72,0.38,0.92);
        }
    }else if(mode>3.5){
        alpha=clamp(tex4.a*uBase.a,0.0,1.0);
    }
    c=c/(c+vec3(1.0));
    c=pow(max(c,vec3(0.0001)),vec3(1.0/2.2));
    float fog=clamp((length(vPos)-uFog.x)/max(uFog.y-uFog.x,1.0),0.0,1.0);
    gl_FragColor=vec4(mix(c,uFogColor,fog*fog),alpha);
})GLSL";

static bool readAssetBytes(AAssetManager* assets, const char* path, std::vector<unsigned char>& out) {
    AAsset* file = AAssetManager_open(assets, path, AASSET_MODE_BUFFER);
    if (!file) return false;
    const auto size = AAsset_getLength(file);
    if (size <= 0 || size > 32 * 1024 * 1024) { AAsset_close(file); return false; }
    out.resize(static_cast<size_t>(size));
    size_t read = 0;
    while (read < out.size()) {
        int n = AAsset_read(file, out.data() + read, out.size() - read);
        if (n <= 0) break;
        read += size_t(n);
    }
    AAsset_close(file);
    return read == out.size();
}

static cgltf_accessor* findAttr(const cgltf_primitive& p, cgltf_attribute_type type) {
    for (size_t i = 0; i < p.attributes_count; i++)
        if (p.attributes[i].type == type && p.attributes[i].index == 0) return p.attributes[i].data;
    return nullptr;
}

static void transformVec3(const float* m, const float* p, float* out, bool position) {
    for (int c = 0; c < 3; c++)
        out[c] = m[c] * p[0] + m[c + 4] * p[1] + m[c + 8] * p[2] + (position ? m[c + 12] : 0.f);
    if (!position) {
        float len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        if (len > 1e-12f) for (int c = 0; c < 3; c++) out[c] /= len;
    }
}

static void generateTangents(float* verts, size_t count) {
    for (size_t i = 0; i + 2 < count; i += 3) {
        float* A = verts + i * 12;
        float* B = A + 12;
        float* C = B + 12;
        float du1 = B[6] - A[6], dv1 = B[7] - A[7];
        float du2 = C[6] - A[6], dv2 = C[7] - A[7];
        float det = du1 * dv2 - du2 * dv1;
        float t[3]{}, b[3]{};
        if (fabsf(det) > 1e-10f) {
            for (int c = 0; c < 3; c++) {
                t[c] = ((B[c] - A[c]) * dv2 - (C[c] - A[c]) * dv1) / det;
                b[c] = ((C[c] - A[c]) * du1 - (B[c] - A[c]) * du2) / det;
            }
        }
        for (int v = 0; v < 3; v++) {
            float* p = A + v * 12;
            float dot = p[3] * t[0] + p[4] * t[1] + p[5] * t[2];
            float Tvec[3] = { t[0] - p[3] * dot, t[1] - p[4] * dot, t[2] - p[5] * dot };
            float len = sqrtf(Tvec[0] * Tvec[0] + Tvec[1] * Tvec[1] + Tvec[2] * Tvec[2]);
            if (len < 1e-7f) {
                float axis[3] = { fabsf(p[3]) < 0.9f ? 1.f : 0.f, fabsf(p[3]) < 0.9f ? 0.f : 1.f, 0.f };
                dot = axis[0] * p[3] + axis[1] * p[4];
                for (int c = 0; c < 3; c++) Tvec[c] = axis[c] - p[c + 3] * dot;
                len = sqrtf(Tvec[0] * Tvec[0] + Tvec[1] * Tvec[1] + Tvec[2] * Tvec[2]);
            }
            for (int c = 0; c < 3; c++) p[8 + c] = Tvec[c] / std::max(len, 1e-7f);
            float cross[3] = {
                p[4] * p[10] - p[5] * p[9],
                p[5] * p[8] - p[3] * p[10],
                p[3] * p[9] - p[4] * p[8]
            };
            p[11] = (cross[0] * b[0] + cross[1] * b[1] + cross[2] * b[2]) < 0.f ? -1.f : 1.f;
        }
    }
}

void CarAsset::resetState() {
    // onSurfaceCreated creates a fresh EGL context; old GL names are invalid, not deletable.
    program = 0;
    whiteTex = 0;
    normalTex = 0;
    plateTex = 0;
    plateQuadVbo = 0;
    plateFrameVbo = 0;
    u = {};
    for (auto& v : vehicles) v = {};
    fallback = {};
    for (auto& s : spoilers) s = {};
    for (auto& w : wheels) w = {};
    ownedTextures.clear();
}

GLuint CarAsset::createSolidTexture(unsigned char r, unsigned char g, unsigned char b) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    unsigned char pixel[] = { r, g, b, 255 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ownedTextures.push_back(t);
    return t;
}

void CarAsset::cacheUniforms() {
    auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
    u.vp = loc("uVP");
    u.root = loc("uRoot");
    u.cam = loc("uCam");
    u.sun = loc("uSun");
    u.sky = loc("uSky");
    u.horizon = loc("uHorizon");
    u.fogColor = loc("uFogColor");
    u.fog = loc("uFog");
    u.paint = loc("uPaint");
    u.paint2 = loc("uPaint2");
    u.wrapStyle = loc("uWrapStyle");
    u.wheelTint = loc("uWheelTint");
    u.base = loc("uBase");
    u.emissive = loc("uEmissive");
    u.material = loc("uMaterial");
    u.uv = loc("uUV");
    u.normalScale = loc("uNormalScale");
    u.tint = loc("uTint");
    u.alphaMode = loc("uAlphaMode");
    const char* samplerNames[] = { "uBaseTex", "uORM", "uNormal", "uEmissiveTex", "uCoatTex" };
    for (int i = 0; i < 5; i++) u.samplers[i] = loc(samplerNames[i]);
}

bool CarAsset::load(AAssetManager* assets) {
    resetState();
    if (!assets) return false;

    const char* attrs[] = { "aPos", "aNor", "aUV", "aTan" };
    while (glGetError() != GL_NO_ERROR) {}
    program = Renderer::link(CAR_VS, CAR_FS, attrs, 4);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char msg[2048]{};
        glGetProgramInfoLog(program, sizeof(msg), nullptr, msg);
        ASSET_LOG("shader failed: %s", msg);
        resetState();
        return false;
    }
    cacheUniforms();
    whiteTex = createSolidTexture(255, 255, 255);
    normalTex = createSolidTexture(128, 128, 255);
    buildPlateGeometry();

    static const LoadProfile SU7_PROFILE = {
        "models/XiaomiSU7.glb", "XiaomiSU7", "Paint1Mtl", "Mesh3Mtl", nullptr,
        ModelKind::XiaomiSU7, PaintMode::ReplaceBase, 4.5f, true
    };
    static const LoadProfile LYNK_PROFILE = {
        "models/LynkCo08.glb", "LynkCo08", "Paint1Mtl", "RimMtl", nullptr,
        ModelKind::LynkCo08, PaintMode::ReplaceBase, 4.5f, false
    };
    static const LoadProfile TOY_PROFILE = {
        "models/ToyCar.glb", "ToyCar", "ToyCar", nullptr, "Fabric",
        ModelKind::ToyCar, PaintMode::GreenMask, 4.5f, false
    };

    const bool su7Ok = loadVehicleProfile(assets, SU7_PROFILE, vehicles[CarCustom::BODY_SU7]);
    const bool lynkOk = loadVehicleProfile(assets, LYNK_PROFILE, vehicles[CarCustom::BODY_LYNK08]);
    if (!su7Ok && !lynkOk) {
        ASSET_LOG("SU7 and LynkCo08 unavailable; falling back to ToyCar");
        loadVehicleProfile(assets, TOY_PROFILE, fallback);
    }

    if (su7Ok || lynkOk) {
        loadSpoilers(assets);
        // wheel-rim.glb: axle is +Z outward -> swap Z to +X; tint all 3 rim parts.
        loadWheelAsset(assets, "models/parts/wheel-rim.glb", "WheelRim", true, nullptr, nullptr, wheels[0]);
        // wheel-work-emotion.glb: axle is +X outward; skip Tire node so car factory tire stays intact; tint Main_color.
        loadWheelAsset(assets, "models/parts/wheel-work-emotion.glb", "WheelWork", false,
                       "Tire_Tire.002_0", "Main_color", wheels[1]);
    }

    ASSET_LOG("garage ready: su7=%d lynk08=%d fallback=%d spoilers=%d/%d/%d/%d wheels=%d/%d",
              vehicles[0].ready, vehicles[1].ready, fallback.ready,
              spoilers[0].ready, spoilers[1].ready, spoilers[2].ready, spoilers[3].ready,
              wheels[0].ready, wheels[1].ready);
    return ready();
}

bool CarAsset::loadVehicleProfile(AAssetManager* assets, const LoadProfile& profile, MeshBundle& out) {
    out = {};
    std::vector<unsigned char> bytes;
    if (!readAssetBytes(assets, profile.assetPath, bytes)) return false;

    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &data) != cgltf_result_success) return false;
    if (cgltf_load_buffers(&options, data, nullptr) != cgltf_result_success ||
        cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        return false;
    }

    std::vector<GLuint> imageTextures(data->images_count, 0);
    bool textureFailed = false;
    auto texture = [&](const cgltf_texture_view& view, GLuint fbTex) {
        if (!view.texture) return fbTex;
        auto image = view.texture->image;
        if (!image || !image->buffer_view) { textureFailed = true; return fbTex; }
        size_t idx = size_t(image - data->images);
        if (idx >= imageTextures.size()) { textureFailed = true; return fbTex; }
        if (imageTextures[idx]) return imageTextures[idx];
        auto buffer = cgltf_buffer_view_data(image->buffer_view);
        int w = 0, h = 0, channels = 0;
        if (!buffer || image->buffer_view->size > 16 * 1024 * 1024 ||
            !stbi_info_from_memory(buffer, int(image->buffer_view->size), &w, &h, &channels) ||
            w <= 0 || h <= 0 || w > 4096 || h > 4096) {
            textureFailed = true;
            return fbTex;
        }
        unsigned char* pixels = stbi_load_from_memory(buffer, int(image->buffer_view->size), &w, &h, &channels, 4);
        if (!pixels) { textureFailed = true; return fbTex; }

        std::vector<unsigned char> small;
        if (w > 1024 || h > 1024) {
            int maxDim = std::max(w, h);
            int sw = std::max(1, (w * 1024) / maxDim);
            int sh = std::max(1, (h * 1024) / maxDim);
            small.resize(size_t(sw) * size_t(sh) * 4);
            for (int y = 0; y < sh; y++) {
                int y0 = (y * h) / sh, y1 = std::max(y0 + 1, ((y + 1) * h) / sh);
                for (int x = 0; x < sw; x++) {
                    int x0 = (x * w) / sw, x1 = std::max(x0 + 1, ((x + 1) * w) / sw);
                    unsigned count = unsigned((y1 - y0) * (x1 - x0));
                    for (int c = 0; c < 4; c++) {
                        unsigned sum = 0;
                        for (int sy = y0; sy < y1; sy++)
                            for (int sx = x0; sx < x1; sx++)
                                sum += pixels[(size_t(sy) * size_t(w) + size_t(sx)) * 4 + size_t(c)];
                        small[(size_t(y) * size_t(sw) + size_t(x)) * 4 + size_t(c)] = static_cast<unsigned char>(sum / count);
                    }
                }
            }
            w = sw;
            h = sh;
        }

        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     small.empty() ? pixels : small.data());
        stbi_image_free(pixels);

        bool pot = (w > 0 && h > 0 && (w & (w - 1)) == 0 && (h & (h - 1)) == 0);
        GLint wrapS = GL_CLAMP_TO_EDGE;
        GLint wrapT = GL_CLAMP_TO_EDGE;
        if (pot) {
            wrapS = (view.texture->sampler && view.texture->sampler->wrap_s == cgltf_wrap_mode_clamp_to_edge)
                ? GL_CLAMP_TO_EDGE : GL_REPEAT;
            wrapT = (view.texture->sampler && view.texture->sampler->wrap_t == cgltf_wrap_mode_clamp_to_edge)
                ? GL_CLAMP_TO_EDGE : GL_REPEAT;
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapS);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, pot ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (pot) glGenerateMipmap(GL_TEXTURE_2D);
        ownedTextures.push_back(t);
        imageTextures[idx] = t;
        return t;
    };

    auto includeNode = [&](const cgltf_node& node) {
        if (!node.mesh) return false;
        if (profile.excludeNode && node.name && !std::strcmp(node.name, profile.excludeNode)) return false;
        return true;
    };

    float lo[3] = { 1e20f, 1e20f, 1e20f };
    float hi[3] = { -1e20f, -1e20f, -1e20f };
    for (size_t n = 0; n < data->nodes_count; n++) {
        if (!includeNode(data->nodes[n])) continue;
        float m[16];
        cgltf_node_transform_world(&data->nodes[n], m);
        auto mesh = data->nodes[n].mesh;
        for (size_t k = 0; k < mesh->primitives_count; k++) {
            auto pos = findAttr(mesh->primitives[k], cgltf_attribute_type_position);
            if (!pos) continue;
            for (size_t i = 0; i < pos->count; i++) {
                float p[3], v[3];
                cgltf_accessor_read_float(pos, i, p, 3);
                transformVec3(m, p, v, true);
                for (int c = 0; c < 3; c++) {
                    lo[c] = std::min(lo[c], v[c]);
                    hi[c] = std::max(hi[c], v[c]);
                }
            }
        }
    }

    float span = hi[2] - lo[2];
    if (!std::isfinite(span) || span < 1e-6f) {
        cgltf_free(data);
        return false;
    }
    const float scale = profile.targetLength / span;
    const float centerX = (hi[0] + lo[0]) * 0.5f;
    const float centerZ = (hi[2] + lo[2]) * 0.5f;
    const float zSign = profile.flipZ ? -1.f : 1.f;

    struct PartBuilder {
        Part part;
        std::vector<float> vertices;
        float plo[3] = { 1e20f, 1e20f, 1e20f };
        float phi[3] = { -1e20f, -1e20f, -1e20f };
    };
    std::vector<PartBuilder> builders;
    std::unordered_map<const cgltf_material*, size_t> materialSlot;

    auto initPartFromMaterial = [&](const cgltf_material* material) {
        Part part;
        for (int i = 0; i < 5; i++) part.textures[i] = (i == 2) ? normalTex : whiteTex;
        if (!material) return part;

        auto& pbr = material->pbr_metallic_roughness;
        std::memcpy(part.base, pbr.base_color_factor, sizeof(part.base));
        part.metallic = pbr.metallic_factor;
        part.roughness = pbr.roughness_factor;
        float emissiveStrength = material->has_emissive_strength
            ? std::max(0.f, material->emissive_strength.emissive_strength)
            : 1.f;
        for (int i = 0; i < 3; i++) part.emissive[i] = material->emissive_factor[i] * emissiveStrength;

        part.textures[0] = texture(pbr.base_color_texture, whiteTex);
        part.textures[1] = texture(pbr.metallic_roughness_texture, whiteTex);
        part.textures[2] = texture(material->normal_texture, normalTex);
        part.textures[3] = texture(material->emissive_texture, whiteTex);
        part.normalScale = material->normal_texture.texture ? material->normal_texture.scale : 1.f;
        part.hasAO = (material->occlusion_texture.texture != nullptr &&
                      pbr.metallic_roughness_texture.texture != nullptr &&
                      material->occlusion_texture.texture->image == pbr.metallic_roughness_texture.texture->image);
        if (material->has_clearcoat) {
            part.clearcoat = material->clearcoat.clearcoat_factor;
            part.textures[4] = texture(material->clearcoat.clearcoat_texture, whiteTex);
        }
        if (pbr.base_color_texture.has_transform) {
            std::memcpy(part.uvScale, pbr.base_color_texture.transform.scale, sizeof(part.uvScale));
            std::memcpy(part.uvOffset, pbr.base_color_texture.transform.offset, sizeof(part.uvOffset));
        }

        const bool isPaint = profile.paintMaterial && material->name &&
                             !std::strcmp(material->name, profile.paintMaterial);
        if (isPaint) {
            part.paintMode = profile.paintMode;
            if (profile.paintMode == PaintMode::ReplaceBase && !material->has_clearcoat) {
                part.metallic = std::max(part.metallic, 0.15f);
                part.roughness = std::max(part.roughness, 0.20f);
                part.clearcoat = 0.65f;
            }
        }
        if (profile.rimMaterial && material->name && !std::strcmp(material->name, profile.rimMaterial)) {
            part.isRim = true;
        }

        part.alphaCutoff = material->alpha_cutoff;
        if (material->has_transmission && material->transmission.transmission_factor > 0.f) {
            part.transparent = true;
            part.alphaStyle = AlphaStyle::TransmissionGlass;
        } else if (material->alpha_mode == cgltf_alpha_mode_blend) {
            part.transparent = true;
            part.alphaStyle = pbr.base_color_texture.texture
                ? AlphaStyle::BlendTexture
                : AlphaStyle::BlendGlass;
        } else if (material->alpha_mode == cgltf_alpha_mode_mask) {
            part.transparent = false;
            part.alphaStyle = AlphaStyle::Mask;
        }
        return part;
    };

    size_t total = 0;
    for (size_t n = 0; n < data->nodes_count; n++) {
        if (!includeNode(data->nodes[n])) continue;
        float m[16];
        cgltf_node_transform_world(&data->nodes[n], m);
        auto mesh = data->nodes[n].mesh;
        for (size_t k = 0; k < mesh->primitives_count; k++) {
            auto& primitive = mesh->primitives[k];
            auto pos = findAttr(primitive, cgltf_attribute_type_position);
            auto nor = findAttr(primitive, cgltf_attribute_type_normal);
            auto uv = findAttr(primitive, cgltf_attribute_type_texcoord);
            auto tan = findAttr(primitive, cgltf_attribute_type_tangent);
            if (primitive.type != cgltf_primitive_type_triangles || !pos || !nor) continue;
            size_t count = primitive.indices ? primitive.indices->count : pos->count;
            if (count == 0 || count > 1000000 || count % 3) {
                cgltf_free(data);
                return false;
            }

            size_t slot = 0;
            auto it = materialSlot.find(primitive.material);
            if (it == materialSlot.end()) {
                slot = builders.size();
                materialSlot[primitive.material] = slot;
                PartBuilder pb;
                pb.part = initPartFromMaterial(primitive.material);
                builders.push_back(std::move(pb));
            } else {
                slot = it->second;
            }

            PartBuilder& pb = builders[slot];
            size_t baseVert = pb.vertices.size() / 12;
            pb.vertices.reserve((baseVert + count) * 12);

            for (size_t i = 0; i < count; i++) {
                size_t index = primitive.indices ? cgltf_accessor_read_index(primitive.indices, i) : i;
                float p[3], N[3], T[4] = { 1, 0, 0, 1 }, UV[2] = { 0, 0 }, wp[3], wn[3], wt[3];
                cgltf_accessor_read_float(pos, index, p, 3);
                cgltf_accessor_read_float(nor, index, N, 3);
                if (uv) cgltf_accessor_read_float(uv, index, UV, 2);
                if (tan) cgltf_accessor_read_float(tan, index, T, 4);
                transformVec3(m, p, wp, true);
                transformVec3(m, N, wn, false);
                transformVec3(m, T, wt, false);
                float px = (wp[0] - centerX) * scale * zSign;
                float py = (wp[1] - lo[1]) * scale;
                float pz = (wp[2] - centerZ) * scale * zSign;
                float nx = wn[0] * zSign, ny = wn[1], nz = wn[2] * zSign;
                float tx = wt[0] * zSign, ty = wt[1], tz = wt[2] * zSign;
                pb.plo[0] = std::min(pb.plo[0], px); pb.phi[0] = std::max(pb.phi[0], px);
                pb.plo[1] = std::min(pb.plo[1], py); pb.phi[1] = std::max(pb.phi[1], py);
                pb.plo[2] = std::min(pb.plo[2], pz); pb.phi[2] = std::max(pb.phi[2], pz);
                float row[12] = { px, py, pz, nx, ny, nz, UV[0], UV[1], tx, ty, tz, T[3] };
                pb.vertices.insert(pb.vertices.end(), row, row + 12);
            }

            if (!tan) generateTangents(pb.vertices.data() + baseVert * 12, count);
            total += count;
        }
    }

    for (auto& pb : builders) {
        if (pb.vertices.empty()) continue;
        pb.part.count = GLsizei(pb.vertices.size() / 12);
        for (int c = 0; c < 3; c++) pb.part.center[c] = (pb.plo[c] + pb.phi[c]) * 0.5f;
        glGenBuffers(1, &pb.part.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, pb.part.vbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(pb.vertices.size() * sizeof(float)), pb.vertices.data(), GL_STATIC_DRAW);
        out.parts.push_back(pb.part);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    cgltf_free(data);

    if (textureFailed || out.parts.empty() || glGetError() != GL_NO_ERROR) {
        ASSET_LOG("%s upload failed", profile.label);
        out.parts.clear();
        return false;
    }

    out.kind = profile.kind;
    out.ready = true;
    ASSET_LOG("loaded %s: %zu tris, %zu parts, %.2fx%.2fx%.2f m",
              profile.label, total / 3, out.parts.size(),
              (hi[0] - lo[0]) * scale, (hi[1] - lo[1]) * scale, profile.targetLength);
    return true;
}

void CarAsset::loadSpoilers(AAssetManager* assets) {
    std::vector<unsigned char> bytes;
    if (!readAssetBytes(assets, "models/parts/spoiler-pack.glb", bytes)) return;
    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &data) != cgltf_result_success) return;
    if (cgltf_load_buffers(&options, data, nullptr) != cgltf_result_success ||
        cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        return;
    }

    // 4 curated spoilers from spoiler-pack.glb: {bladeNode, mountNode}
    static const char* SPOILER_NODES[4][2] = {
        { "Cube.001_Material1_0", nullptr },                // 1: Low racing lip
        { "Cube.002_Material1_0", "Cube.011_Material2_0" }, // 2: Street wing
        { "Cube.007_Material1_0", "Cube.016_Material2_0" }, // 3: Dual-plane track wing
        { "Cube.009_Material1_0", "Cube.018_Material2_0" }, // 4: GT swan-neck wing
    };

    auto findNode = [&](const char* name) -> const cgltf_node* {
        if (!name) return nullptr;
        for (size_t i = 0; i < data->nodes_count; i++) {
            if (data->nodes[i].name && !std::strcmp(data->nodes[i].name, name) && data->nodes[i].mesh)
                return &data->nodes[i];
        }
        return nullptr;
    };

    for (int s = 0; s < 4; s++) {
        const cgltf_node* pair[2] = { findNode(SPOILER_NODES[s][0]), findNode(SPOILER_NODES[s][1]) };
        float lo[3] = { 1e20f, 1e20f, 1e20f }, hi[3] = { -1e20f, -1e20f, -1e20f };
        for (const cgltf_node* node : pair) {
            if (!node) continue;
            float m[16];
            cgltf_node_transform_world(node, m);
            for (size_t k = 0; k < node->mesh->primitives_count; k++) {
                auto pos = findAttr(node->mesh->primitives[k], cgltf_attribute_type_position);
                if (!pos) continue;
                for (size_t i = 0; i < pos->count; i++) {
                    float p[3], v[3];
                    cgltf_accessor_read_float(pos, i, p, 3);
                    transformVec3(m, p, v, true);
                    for (int c = 0; c < 3; c++) {
                        lo[c] = std::min(lo[c], v[c]);
                        hi[c] = std::max(hi[c], v[c]);
                    }
                }
            }
        }
        float spanX = hi[0] - lo[0];
        if (!std::isfinite(spanX) || spanX < 1e-4f) continue;
        const float invW = 1.f / spanX;
        const float cx = (lo[0] + hi[0]) * 0.5f;
        const float cz = (lo[2] + hi[2]) * 0.5f;

        MeshBundle& out = spoilers[s];
        for (int role = 0; role < 2; role++) {
            const cgltf_node* node = pair[role];
            if (!node) continue;
            float m[16];
            cgltf_node_transform_world(node, m);
            for (size_t k = 0; k < node->mesh->primitives_count; k++) {
                auto& prim = node->mesh->primitives[k];
                auto pos = findAttr(prim, cgltf_attribute_type_position);
                auto nor = findAttr(prim, cgltf_attribute_type_normal);
                if (prim.type != cgltf_primitive_type_triangles || !pos || !nor) continue;
                size_t count = prim.indices ? prim.indices->count : pos->count;
                if (count == 0 || count % 3) continue;

                std::vector<float> verts;
                verts.reserve(count * 12);
                for (size_t i = 0; i < count; i++) {
                    size_t idx = prim.indices ? cgltf_accessor_read_index(prim.indices, i) : i;
                    float p[3], N[3], wp[3], wn[3];
                    cgltf_accessor_read_float(pos, idx, p, 3);
                    cgltf_accessor_read_float(nor, idx, N, 3);
                    transformVec3(m, p, wp, true);
                    transformVec3(m, N, wn, false);
                    float px = (wp[0] - cx) * invW;
                    float py = (wp[1] - lo[1]) * invW;
                    float pz = (wp[2] - cz) * invW;
                    float row[12] = { px, py, pz, wn[0], wn[1], wn[2], 0.f, 0.f, 1.f, 0.f, 0.f, 1.f };
                    verts.insert(verts.end(), row, row + 12);
                }
                generateTangents(verts.data(), count);

                Part part;
                for (int i = 0; i < 5; i++) part.textures[i] = (i == 2) ? normalTex : whiteTex;
                if (role == 0) {
                    // Main blade follows car body paint + wrap shader
                    part.paintMode = PaintMode::ReplaceBase;
                    part.metallic = 0.22f;
                    part.roughness = 0.20f;
                    part.clearcoat = 0.70f;
                } else {
                    // Mounts & endplates in satin carbon-black metallic
                    part.base[0] = 0.06f; part.base[1] = 0.065f; part.base[2] = 0.075f; part.base[3] = 1.f;
                    part.metallic = 0.35f;
                    part.roughness = 0.30f;
                    part.clearcoat = 0.45f;
                }
                part.count = GLsizei(count);
                glGenBuffers(1, &part.vbo);
                glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
                glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts.size() * sizeof(float)), verts.data(), GL_STATIC_DRAW);
                out.parts.push_back(part);
            }
        }
        out.ready = !out.parts.empty();
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    cgltf_free(data);
}

void CarAsset::loadWheelAsset(AAssetManager* assets, const char* assetPath, const char* label,
                              bool swapZToX, const char* skipNode, const char* tintMatName, MeshBundle& out) {
    out = {};
    std::vector<unsigned char> bytes;
    if (!readAssetBytes(assets, assetPath, bytes)) return;
    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &data) != cgltf_result_success) return;
    if (cgltf_load_buffers(&options, data, nullptr) != cgltf_result_success ||
        cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        return;
    }

    auto includeNode = [&](const cgltf_node& node) {
        if (!node.mesh) return false;
        if (skipNode && node.name && !std::strcmp(node.name, skipNode)) return false;
        return true;
    };

    // Map raw world point to axle-along-X, outward-face-+X space before normalizing.
    auto mapAxis = [&](const float in[3], float o[3]) {
        if (swapZToX) {
            o[0] = in[2];
            o[1] = in[1];
            o[2] = -in[0];
        } else {
            o[0] = in[0];
            o[1] = in[1];
            o[2] = in[2];
        }
    };

    float lo[3] = { 1e20f, 1e20f, 1e20f }, hi[3] = { -1e20f, -1e20f, -1e20f };
    for (size_t n = 0; n < data->nodes_count; n++) {
        if (!includeNode(data->nodes[n])) continue;
        float m[16];
        cgltf_node_transform_world(&data->nodes[n], m);
        auto mesh = data->nodes[n].mesh;
        for (size_t k = 0; k < mesh->primitives_count; k++) {
            auto pos = findAttr(mesh->primitives[k], cgltf_attribute_type_position);
            if (!pos) continue;
            for (size_t i = 0; i < pos->count; i++) {
                float p[3], wp[3], mp[3];
                cgltf_accessor_read_float(pos, i, p, 3);
                transformVec3(m, p, wp, true);
                mapAxis(wp, mp);
                for (int c = 0; c < 3; c++) {
                    lo[c] = std::min(lo[c], mp[c]);
                    hi[c] = std::max(hi[c], mp[c]);
                }
            }
        }
    }

    const float spanX = hi[0] - lo[0];
    const float diam = std::max(hi[1] - lo[1], hi[2] - lo[2]);
    if (!std::isfinite(spanX) || !std::isfinite(diam) || spanX < 1e-4f || diam < 1e-4f) {
        cgltf_free(data);
        return;
    }
    const float cx = (lo[0] + hi[0]) * 0.5f;
    const float cy = (lo[1] + hi[1]) * 0.5f;
    const float cz = (lo[2] + hi[2]) * 0.5f;

    size_t totalTris = 0;
    for (size_t n = 0; n < data->nodes_count; n++) {
        if (!includeNode(data->nodes[n])) continue;
        float m[16];
        cgltf_node_transform_world(&data->nodes[n], m);
        auto mesh = data->nodes[n].mesh;
        for (size_t k = 0; k < mesh->primitives_count; k++) {
            auto& prim = mesh->primitives[k];
            auto pos = findAttr(prim, cgltf_attribute_type_position);
            auto nor = findAttr(prim, cgltf_attribute_type_normal);
            if (prim.type != cgltf_primitive_type_triangles || !pos || !nor) continue;
            size_t count = prim.indices ? prim.indices->count : pos->count;
            if (count == 0 || count % 3) continue;

            std::vector<float> verts;
            verts.reserve(count * 12);
            for (size_t i = 0; i < count; i++) {
                size_t idx = prim.indices ? cgltf_accessor_read_index(prim.indices, i) : i;
                float p[3], N[3], wp[3], wn[3], mp[3], mn[3];
                cgltf_accessor_read_float(pos, idx, p, 3);
                cgltf_accessor_read_float(nor, idx, N, 3);
                transformVec3(m, p, wp, true);
                transformVec3(m, N, wn, false);
                mapAxis(wp, mp);
                mapAxis(wn, mn);
                float px = (mp[0] - cx) / spanX;
                float py = (mp[1] - cy) / diam;
                float pz = (mp[2] - cz) / diam;
                float row[12] = { px, py, pz, mn[0], mn[1], mn[2], 0.f, 0.f, 1.f, 0.f, 0.f, 1.f };
                verts.insert(verts.end(), row, row + 12);
            }
            generateTangents(verts.data(), count);

            Part part;
            for (int i = 0; i < 5; i++) part.textures[i] = (i == 2) ? normalTex : whiteTex;
            const char* mname = (prim.material && prim.material->name) ? prim.material->name : "";
            const bool shouldTint = (tintMatName == nullptr) || (!std::strcmp(mname, tintMatName));
            if (shouldTint) {
                part.paintMode = PaintMode::WheelTint;
                part.metallic = 0.86f;
                part.roughness = 0.24f;
                part.clearcoat = 0.35f;
            } else if (prim.material) {
                std::memcpy(part.base, prim.material->pbr_metallic_roughness.base_color_factor, sizeof(part.base));
                part.metallic = std::max(0.4f, prim.material->pbr_metallic_roughness.metallic_factor);
                part.roughness = std::max(0.16f, prim.material->pbr_metallic_roughness.roughness_factor);
            }
            part.count = GLsizei(count);
            glGenBuffers(1, &part.vbo);
            glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts.size() * sizeof(float)), verts.data(), GL_STATIC_DRAW);
            out.parts.push_back(part);
            totalTris += count / 3;
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    cgltf_free(data);
    out.ready = !out.parts.empty();
    ASSET_LOG("loaded wheel %s: %zu tris, %zu parts", label, totalTris, out.parts.size());
}

void CarAsset::buildPlateGeometry() {
    // Unit plate quad centered at (0,0,0), spanning X[-1,+1], Y[-1,+1], facing -Z.
    // Viewed from behind the car (looking along +Z): screen-left is +X (u=0), screen-right is -X (u=1),
    // screen-top is +Y (v=0), screen-bottom is -Y (v=1).
    const float quadVerts[6 * 12] = {
        // x,    y,    z,   nx,  ny,   nz,   u,   v,   tx,  ty, tz, tw
         1.f,  1.f,  0.f,  0.f, 0.f, -1.f,  0.f, 0.f, -1.f, 0.f, 0.f, 1.f,
        -1.f,  1.f,  0.f,  0.f, 0.f, -1.f,  1.f, 0.f, -1.f, 0.f, 0.f, 1.f,
        -1.f, -1.f,  0.f,  0.f, 0.f, -1.f,  1.f, 1.f, -1.f, 0.f, 0.f, 1.f,
         1.f,  1.f,  0.f,  0.f, 0.f, -1.f,  0.f, 0.f, -1.f, 0.f, 0.f, 1.f,
        -1.f, -1.f,  0.f,  0.f, 0.f, -1.f,  1.f, 1.f, -1.f, 0.f, 0.f, 1.f,
         1.f, -1.f,  0.f,  0.f, 0.f, -1.f,  0.f, 1.f, -1.f, 0.f, 0.f, 1.f,
    };
    glGenBuffers(1, &plateQuadVbo);
    glBindBuffer(GL_ARRAY_BUFFER, plateQuadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);

    // Slightly larger backing bezel frame (X[-1.06,+1.06], Y[-1.12,+1.12], Z=+0.006m behind plate face)
    const float fx = 1.06f, fy = 1.12f, fz = 0.006f;
    const float frameVerts[6 * 12] = {
         fx,  fy, fz,  0.f, 0.f, -1.f,  0.f, 0.f, -1.f, 0.f, 0.f, 1.f,
        -fx,  fy, fz,  0.f, 0.f, -1.f,  1.f, 0.f, -1.f, 0.f, 0.f, 1.f,
        -fx, -fy, fz,  0.f, 0.f, -1.f,  1.f, 1.f, -1.f, 0.f, 0.f, 1.f,
         fx,  fy, fz,  0.f, 0.f, -1.f,  0.f, 0.f, -1.f, 0.f, 0.f, 1.f,
        -fx, -fy, fz,  0.f, 0.f, -1.f,  1.f, 1.f, -1.f, 0.f, 0.f, 1.f,
         fx, -fy, fz,  0.f, 0.f, -1.f,  0.f, 1.f, -1.f, 0.f, 0.f, 1.f,
    };
    glGenBuffers(1, &plateFrameVbo);
    glBindBuffer(GL_ARRAY_BUFFER, plateFrameVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(frameVerts), frameVerts, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void CarAsset::updatePlateTexture(const uint8_t* rgba, int w, int h) {
    if (!program || !rgba || w <= 0 || h <= 0 || w > 1024 || h > 512) return;
    if (!plateTex) {
        glGenTextures(1, &plateTex);
        ownedTextures.push_back(plateTex);
    }
    glBindTexture(GL_TEXTURE_2D, plateTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    const bool pot = ((w & (w - 1)) == 0) && ((h & (h - 1)) == 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, pot ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (pot) glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool CarAsset::hasModel(int bodyModel) const {
    if (bodyModel >= 0 && bodyModel < CarCustom::BODY_COUNT) return vehicles[bodyModel].ready;
    return false;
}

const CarAsset::MeshBundle* CarAsset::resolveBundle(int bodyModel) const {
    const int idx = CarCustom::clampInt(bodyModel, 0, CarCustom::BODY_COUNT - 1);
    if (vehicles[idx].ready) return &vehicles[idx];
    const int other = 1 - idx;
    if (vehicles[other].ready) return &vehicles[other];
    if (fallback.ready) return &fallback;
    return nullptr;
}

CarAsset::ModelKind CarAsset::resolvedKind(int bodyModel) const {
    const MeshBundle* b = resolveBundle(bodyModel);
    return b ? b->kind : ModelKind::None;
}

void CarAsset::drawPartList(const std::vector<Part>& list, const Mat4& root, int wrapMode,
                            bool hideOriginalRim, bool tintOriginalRim, bool isSpoiler) const {
    glUniformMatrix4fv(u.root, 1, GL_FALSE, root.m);
    for (const auto& p : list) {
        if (p.transparent) continue;
        if (p.isRim && hideOriginalRim) continue;

        float tintMode = float(int(p.paintMode));
        float metallic = p.metallic;
        float roughness = p.roughness;
        if (p.isRim && tintOriginalRim) {
            tintMode = float(int(PaintMode::WheelTint));
            metallic = std::max(metallic, 0.78f);
            roughness = std::min(roughness, 0.30f);
        }

        // For spoilers during gradient wrap, match rear gradient tone cleanly
        float ws = float(wrapMode);
        if (isSpoiler && wrapMode == CarCustom::WRAP_GRADIENT) ws = 0.f;

        glUniform1f(u.wrapStyle, ws);
        glUniform4fv(u.base, 1, p.base);
        glUniform3fv(u.emissive, 1, p.emissive);
        glUniform4f(u.material, metallic, roughness, p.clearcoat, p.hasAO ? 1.f : 0.f);
        glUniform4f(u.uv, p.uvScale[0], p.uvScale[1], p.uvOffset[0], p.uvOffset[1]);
        glUniform1f(u.normalScale, p.normalScale);
        glUniform1f(u.tint, tintMode);
        glUniform2f(u.alphaMode, float(int(p.alphaStyle)), p.alphaCutoff);
        for (int i = 0; i < 5; i++) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, p.textures[i]);
        }
        glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
        for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 48, (const void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 48, (const void*)12);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 48, (const void*)24);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 48, (const void*)32);
        glDrawArrays(GL_TRIANGLES, 0, p.count);
        for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);
    }
}

void CarAsset::drawPlate(const Mat4& root, const CarCustom::VehicleMounts& mounts) const {
    if (!plateTex || !plateQuadVbo || !plateFrameVbo) return;
    Mat4 plateMat = Mat4::mul(
        root,
        Mat4::mul(
            Mat4::translate(mounts.platePos[0], mounts.platePos[1], mounts.platePos[2]),
            Mat4::mul(Mat4::rotX(mounts.plateTiltRad),
                      Mat4::scale(mounts.plateHalfW, mounts.plateHalfH, 1.f))));
    glUniformMatrix4fv(u.root, 1, GL_FALSE, plateMat.m);
    glUniform1f(u.wrapStyle, 0.f);
    glUniform1f(u.tint, 0.f);
    glUniform4f(u.uv, 1.f, 1.f, 0.f, 0.f);
    glUniform1f(u.normalScale, 1.f);
    glUniform2f(u.alphaMode, 0.f, 0.5f);

    // 1. Subtle neon-trimmed dark frame bezel behind the plate
    glUniform4f(u.base, 0.04f, 0.06f, 0.10f, 1.f);
    glUniform3f(u.emissive, 0.08f, 0.42f, 0.65f);
    glUniform4f(u.material, 0.4f, 0.3f, 0.2f, 0.f);
    for (int i = 0; i < 5; i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, i == 2 ? normalTex : whiteTex);
    }
    glBindBuffer(GL_ARRAY_BUFFER, plateFrameVbo);
    for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 48, (const void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 48, (const void*)12);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 48, (const void*)24);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 48, (const void*)32);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // 2. Crisp self-illuminated textured license plate face
    glUniform4f(u.base, 0.35f, 0.35f, 0.35f, 1.f);
    glUniform3f(u.emissive, 0.90f, 0.90f, 0.90f);
    glUniform4f(u.material, 0.10f, 0.35f, 0.25f, 0.f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, plateTex);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, plateTex);
    glBindBuffer(GL_ARRAY_BUFFER, plateQuadVbo);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 48, (const void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 48, (const void*)12);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 48, (const void*)24);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 48, (const void*)32);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);
}

void CarAsset::draw(const Renderer& r, const Mat4& root, int bodyModel, Color paint, bool glassPass) const {
    CarCustom::Config cfg{};
    cfg.bodyModel = bodyModel;
    uint32_t R = uint32_t(clampf(paint.r, 0.f, 1.f) * 255.f + 0.5f);
    uint32_t G = uint32_t(clampf(paint.g, 0.f, 1.f) * 255.f + 0.5f);
    uint32_t B = uint32_t(clampf(paint.b, 0.f, 1.f) * 255.f + 0.5f);
    cfg.paintRgb = (R << 16) | (G << 8) | B;
    draw(r, root, cfg, 0.f, false, glassPass);
}

void CarAsset::draw(const Renderer& r, const Mat4& root, const CarCustom::Config& rawCfg,
                    float wheelSpin, bool showPlate, bool glassPass) const {
    if (!ready()) return;
    const CarCustom::Config cfg = CarCustom::sanitize(rawCfg);
    const MeshBundle* bundle = resolveBundle(cfg.bodyModel);
    if (!bundle) return;

    const int activeBody = (bundle->kind == ModelKind::LynkCo08) ? CarCustom::BODY_LYNK08 : CarCustom::BODY_SU7;
    const bool supportsParts = (bundle->kind == ModelKind::XiaomiSU7 || bundle->kind == ModelKind::LynkCo08);
    const Color paint = col(cfg.paintRgb);
    const Color paint2 = col(CarCustom::wrapSecondaryRgb(cfg.paintRgb, cfg.wrapStyle));
    const Color wheelCol = col(CarCustom::wheelColorRgb(cfg.wheelColor));

    glUseProgram(program);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    if (glassPass) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    } else {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }

    glUniformMatrix4fv(u.vp, 1, GL_FALSE, r.viewProj.m);
    glUniform3fv(u.cam, 1, r.camPos);
    glUniform3fv(u.sun, 1, r.sunDir);
    glUniform3f(u.sky, r.skyMid.r, r.skyMid.g, r.skyMid.b);
    glUniform3f(u.horizon, r.skyHorizon.r, r.skyHorizon.g, r.skyHorizon.b);
    glUniform3f(u.fogColor, r.fogColor.r, r.fogColor.g, r.fogColor.b);
    glUniform2f(u.fog, r.fogStart, r.fogEnd);
    glUniform3f(u.paint, paint.r, paint.g, paint.b);
    glUniform3f(u.paint2, paint2.r, paint2.g, paint2.b);
    glUniform3f(u.wheelTint, wheelCol.r, wheelCol.g, wheelCol.b);
    for (int i = 0; i < 5; i++) glUniform1i(u.samplers[i], i);

    if (!glassPass) {
        const bool customWheel = supportsParts && cfg.wheelStyle > 0 && wheels[cfg.wheelStyle - 1].ready;
        const bool tintStockRim = !customWheel && cfg.wheelColor != CarCustom::WHEEL_COL_SILVER;
        drawPartList(bundle->parts, root, cfg.wrapStyle, customWheel, tintStockRim, false);

        if (supportsParts) {
            const CarCustom::VehicleMounts mounts = CarCustom::vehicleMounts(activeBody);

            // 1. Aftermarket Spoiler
            if (cfg.spoilerStyle > 0 && spoilers[cfg.spoilerStyle - 1].ready) {
                // GT truss wing has taller vertical aspect; scale slightly tighter so it hugs the roofline cleanly.
                const float styleScale = (cfg.spoilerStyle == CarCustom::SPOILER_GT) ? 0.88f : 1.0f;
                const float sw = mounts.spoilerWidth * styleScale;
                Mat4 sRoot = Mat4::mul(
                    root,
                    Mat4::mul(
                        Mat4::translate(mounts.spoilerPos[0], mounts.spoilerPos[1], mounts.spoilerPos[2]),
                        Mat4::mul(Mat4::rotX(mounts.spoilerPitchRad), Mat4::scale(sw, sw, sw))));
                if (cfg.wrapStyle == CarCustom::WRAP_GRADIENT) {
                    glUniform3f(u.paint, paint2.r, paint2.g, paint2.b);
                }
                drawPartList(spoilers[cfg.spoilerStyle - 1].parts, sRoot, cfg.wrapStyle, false, false, true);
                if (cfg.wrapStyle == CarCustom::WRAP_GRADIENT) {
                    glUniform3f(u.paint, paint.r, paint.g, paint.b);
                }
            }

            // 2. Aftermarket Rims (4 wheels, keeping factory tires & brake discs intact)
            if (customWheel) {
                const MeshBundle& wMesh = wheels[cfg.wheelStyle - 1];
                for (int w = 0; w < 4; w++) {
                    const float wx = mounts.wheelPos[w][0];
                    const float wy = mounts.wheelPos[w][1];
                    const float wz = mounts.wheelPos[w][2];
                    const bool isLeft = (wx > 0.f);
                    Mat4 local = Mat4::translate(wx, wy, wz);
                    if (!isLeft) local = Mat4::mul(local, Mat4::rotY(PI_F));
                    local = Mat4::mul(local, Mat4::rotX(isLeft ? wheelSpin : -wheelSpin));
                    local = Mat4::mul(local, Mat4::scale(mounts.rimWidth, mounts.rimDiam, mounts.rimDiam));
                    Mat4 wRoot = Mat4::mul(root, local);
                    drawPartList(wMesh.parts, wRoot, 0, false, false, false);
                }
            }

            // 3. Rear 3D License Plate
            if (showPlate && plateTex != 0) {
                drawPlate(root, mounts);
            }
        }
    } else {
        glUniformMatrix4fv(u.root, 1, GL_FALSE, root.m);
        glUniform1f(u.wrapStyle, 0.f);
        struct TransparentOrder { size_t index; float dist2; };
        TransparentOrder order[64];
        size_t count = 0;
        auto drawTransparent = [&](const Part& p) {
            glUniform4fv(u.base, 1, p.base);
            glUniform3fv(u.emissive, 1, p.emissive);
            glUniform4f(u.material, p.metallic, p.roughness, p.clearcoat, p.hasAO ? 1.f : 0.f);
            glUniform4f(u.uv, p.uvScale[0], p.uvScale[1], p.uvOffset[0], p.uvOffset[1]);
            glUniform1f(u.normalScale, p.normalScale);
            glUniform1f(u.tint, float(int(p.paintMode)));
            glUniform2f(u.alphaMode, float(int(p.alphaStyle)), p.alphaCutoff);
            for (int i = 0; i < 5; i++) {
                glActiveTexture(GL_TEXTURE0 + i);
                glBindTexture(GL_TEXTURE_2D, p.textures[i]);
            }
            glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
            for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 48, (const void*)0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 48, (const void*)12);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 48, (const void*)24);
            glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 48, (const void*)32);
            glDrawArrays(GL_TRIANGLES, 0, p.count);
            for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);
        };
        for (size_t i = 0; i < bundle->parts.size(); i++) {
            if (!bundle->parts[i].transparent) continue;
            const float lx = bundle->parts[i].center[0];
            const float ly = bundle->parts[i].center[1];
            const float lz = bundle->parts[i].center[2];
            const float wx = root.m[0] * lx + root.m[4] * ly + root.m[8] * lz + root.m[12];
            const float wy = root.m[1] * lx + root.m[5] * ly + root.m[9] * lz + root.m[13];
            const float wz = root.m[2] * lx + root.m[6] * ly + root.m[10] * lz + root.m[14];
            const float dx = wx - r.camPos[0], dy = wy - r.camPos[1], dz = wz - r.camPos[2];
            if (count < 64) {
                order[count++] = { i, dx * dx + dy * dy + dz * dz };
            } else {
                drawTransparent(bundle->parts[i]);
            }
        }
        std::sort(order, order + count, [](const TransparentOrder& a, const TransparentOrder& b) {
            return a.dist2 > b.dist2;
        });
        for (size_t i = 0; i < count; i++) drawTransparent(bundle->parts[order[i].index]);
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}
