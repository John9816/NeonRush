#include "carasset.h"
#include <android/log.h>
#include <algorithm>
#include <cstring>
#include <limits>
#define CGLTF_IMPLEMENTATION
#include "third_party/cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"
#define ASSET_LOG(...) __android_log_print(ANDROID_LOG_INFO, "CarAsset", __VA_ARGS__)

static const char* CAR_VS = R"GLSL(
attribute vec3 aPos; attribute vec3 aNor; attribute vec2 aUV; attribute vec4 aTan;
uniform mat4 uVP; uniform mat4 uRoot; uniform vec3 uCam;
varying mediump vec3 vPos; varying mediump vec3 vNor; varying mediump vec2 vUV; varying mediump vec4 vTan;
void main(){
    vec4 p=uRoot*vec4(aPos,1.0); gl_Position=uVP*p;
    vPos=p.xyz-uCam; vNor=mat3(uRoot)*aNor; vUV=aUV;
    vTan=vec4(mat3(uRoot)*aTan.xyz,aTan.w);
})GLSL";
static const char* CAR_FS = R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying mediump vec3 vPos; varying mediump vec3 vNor; varying mediump vec2 vUV; varying mediump vec4 vTan;
uniform sampler2D uBaseTex; uniform sampler2D uORM; uniform sampler2D uNormal;
uniform sampler2D uEmissiveTex; uniform sampler2D uCoatTex;
uniform vec4 uBase; uniform vec3 uPaint; uniform vec3 uEmissive;
uniform vec4 uMaterial; uniform vec4 uUV; uniform float uNormalScale;
uniform float uTint; uniform float uGlass;
uniform vec3 uSun; uniform vec3 uSky; uniform vec3 uHorizon;
uniform vec3 uFogColor; uniform vec2 uFog;
const float PI=3.14159265;
vec3 env(vec3 r){return mix(uHorizon,uSky,smoothstep(-0.05,0.8,r.y));}
void main(){
    vec2 uv=vUV*uUV.xy+uUV.zw;
    vec3 tex=texture2D(uBaseTex,uv).rgb;
    vec3 emission=pow(texture2D(uEmissiveTex,vUV).rgb,vec3(2.2))*uEmissive;
    float paintMask=smoothstep(0.025,0.10,tex.g-max(tex.r,tex.b));
    paintMask*=1.0-step(0.05,length(emission));
    vec3 base=pow(tex,vec3(2.2))*uBase.rgb;
    base=mix(base,pow(uPaint,vec3(2.2))*max(base.g,0.30),paintMask*uTint);
    vec3 orm=texture2D(uORM,vUV).rgb;
    float metal=clamp(orm.b*uMaterial.x,0.0,1.0);
    float rough=clamp(orm.g*uMaterial.y,0.08,1.0);
    vec3 N=normalize(vNor), T=normalize(vTan.xyz);
    T=normalize(T-N*dot(N,T)); vec3 B=cross(N,T)*vTan.w;
    vec3 mapped=texture2D(uNormal,uv).xyz*2.0-1.0;
    mapped.xy*=uNormalScale;
    N=normalize(mat3(T,B,N)*mapped);
    vec3 V=normalize(-vPos), L=normalize(uSun), H=normalize(V+L);
    float nv=max(dot(N,V),0.001), nl=max(dot(N,L),0.0), nh=max(dot(N,H),0.0);
    vec3 F0=mix(vec3(0.04),base,metal);
    vec3 F=F0+(1.0-F0)*pow(1.0-max(dot(V,H),0.0),5.0);
    float a=rough*rough, a2=a*a, d=nh*nh*(a2-1.0)+1.0;
    float D=a2/(PI*d*d+0.0001), k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nv/(nv*(1.0-k)+k))*(nl/(nl*(1.0-k)+k));
    vec3 direct=((1.0-F)*(1.0-metal)*base/PI+F*D*G/max(4.0*nv*nl,0.001))*nl*vec3(3.0,2.8,2.5);
    vec3 R=reflect(-V,N), reflected=pow(env(R),vec3(2.2));
    vec3 fresnel=F0+(1.0-F0)*pow(1.0-nv,5.0);
    vec3 ambient=base*(1.0-metal)*mix(vec3(0.12),pow(uSky,vec3(2.2)),0.4+0.25*N.y);
    vec3 c=(direct+ambient+reflected*fresnel*(1.0-0.65*rough))*orm.r+emission;
    float coat=uMaterial.z*texture2D(uCoatTex,vUV).r;
    c+=reflected*(0.04+0.96*pow(1.0-nv,5.0))*coat*0.4;
    float alpha=1.0;
    if(uGlass>0.5){
        float f=0.04+0.96*pow(1.0-nv,5.0);
        c=mix(vec3(0.015,0.025,0.035),reflected,f*0.85+0.15);
        alpha=0.30+0.65*f;
    }
    c=c/(c+vec3(1.0)); c=pow(max(c,vec3(0.0)),vec3(1.0/2.2));
    float fog=clamp((length(vPos)-uFog.x)/(uFog.y-uFog.x),0.0,1.0);
    gl_FragColor=vec4(mix(c,uFogColor,fog*fog),alpha);
})GLSL";

void CarAsset::release(){
    for(auto& p:parts) glDeleteBuffers(1,&p.vbo);
    for(auto t:textures) glDeleteTextures(1,&t);
    if(program) glDeleteProgram(program);
    program=0; parts.clear(); textures.clear();
}

bool CarAsset::load(AAssetManager* assets){
    // onSurfaceCreated means a new context: old names are invalid, not deletable.
    program=0; parts.clear(); textures.clear();
    if(!assets) return false;
    AAsset* file=AAssetManager_open(assets,"models/ToyCar.glb",AASSET_MODE_BUFFER);
    if(!file){ASSET_LOG("model missing; using procedural fallback");return false;}
    const auto size=AAsset_getLength(file);
    if(size<=0 || size>32*1024*1024){AAsset_close(file);return false;}
    std::vector<unsigned char> bytes(size);
    size_t read=0;
    while(read<bytes.size()){
        int n=AAsset_read(file,bytes.data()+read,bytes.size()-read);
        if(n<=0) break;
        read+=n;
    }
    AAsset_close(file);
    if(read!=bytes.size()) return false;
    cgltf_options options{}; cgltf_data* data=nullptr;
    if(cgltf_parse(&options,bytes.data(),bytes.size(),&data)!=cgltf_result_success) return false;
    if(cgltf_load_buffers(&options,data,nullptr)!=cgltf_result_success || cgltf_validate(data)!=cgltf_result_success){cgltf_free(data);return false;}
    const char* attrs[]={"aPos","aNor","aUV","aTan"};
    program=Renderer::link(CAR_VS,CAR_FS,attrs,4);
    GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);
    if(!linked){char msg[2048]{};glGetProgramInfoLog(program,sizeof(msg),nullptr,msg);ASSET_LOG("shader failed: %s",msg);cgltf_free(data);release();return false;}
    auto solid=[&](unsigned char r,unsigned char g,unsigned char b){
        GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);
        unsigned char pixel[]={r,g,b,255};glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        textures.push_back(t);return t;
    };
    GLuint white=solid(255,255,255), normal=solid(128,128,255), black=solid(0,0,0);
    std::vector<GLuint> imageTextures(data->images_count,0);
    bool textureFailed=false;
    auto texture=[&](const cgltf_texture_view& view,GLuint fallback){
        if(!view.texture) return fallback;
        auto image=view.texture->image;
        if(!image || !image->buffer_view){textureFailed=true;return fallback;}
        size_t idx=size_t(image-data->images);
        if(imageTextures[idx]) return imageTextures[idx];
        auto buffer=cgltf_buffer_view_data(image->buffer_view);
        int w=0,h=0,channels=0;
        if(!buffer || image->buffer_view->size>16*1024*1024 || !stbi_info_from_memory(buffer,int(image->buffer_view->size),&w,&h,&channels) || w>4096 || h>4096){textureFailed=true;return fallback;}
        unsigned char* pixels=stbi_load_from_memory(buffer,int(image->buffer_view->size),&w,&h,&channels,4);
        if(!pixels){textureFailed=true;return fallback;}
        // Keep textures <=1024 on mobile. Integer box filtering preserves normal/ORM detail.
        int step=1;while((w/step>1024 || h/step>1024) && w%(step*2)==0 && h%(step*2)==0) step*=2;
        std::vector<unsigned char> small;
        if(step>1){
            int sw=w/step,sh=h/step;small.resize(sw*sh*4);
            for(int y=0;y<sh;y++)for(int x=0;x<sw;x++)for(int c=0;c<4;c++){
                unsigned sum=0;for(int dy=0;dy<step;dy++)for(int dx=0;dx<step;dx++)sum+=pixels[((y*step+dy)*w+x*step+dx)*4+c];
                small[(y*sw+x)*4+c]=sum/(step*step);
            }
            w=sw;h=sh;
        }
        GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,small.empty()?pixels:small.data());
        stbi_image_free(pixels);
        bool pot=(w&(w-1))==0 && (h&(h-1))==0;
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,pot?GL_REPEAT:GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,pot?GL_REPEAT:GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,pot?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        if(pot)glGenerateMipmap(GL_TEXTURE_2D);
        textures.push_back(t);imageTextures[idx]=t;return t;
    };
    float lo[3]={1e20f,1e20f,1e20f}, hi[3]={-1e20f,-1e20f,-1e20f};
    auto attribute=[](const cgltf_primitive& p,cgltf_attribute_type type)->cgltf_accessor*{
        for(size_t i=0;i<p.attributes_count;i++)if(p.attributes[i].type==type && p.attributes[i].index==0)return p.attributes[i].data;
        return nullptr;
    };
    auto transform=[](const float* m,const float* p,float* out,bool position){
        for(int c=0;c<3;c++)out[c]=m[c]*p[0]+m[c+4]*p[1]+m[c+8]*p[2]+(position?m[c+12]:0.f);
        if(!position){float len=sqrtf(out[0]*out[0]+out[1]*out[1]+out[2]*out[2]);if(len>1e-12f)for(int c=0;c<3;c++)out[c]/=len;}
    };
    auto vehicleNode=[](const cgltf_node& node){
        // Fabric is the sample's presentation cloth, not the car interior.
        return node.mesh && node.name && (!std::strcmp(node.name,"ToyCar") || !std::strcmp(node.name,"Glass"));
    };
    // Bake the supplied node transforms, then fit the miniature model to game metres.
    for(size_t n=0;n<data->nodes_count;n++)if(vehicleNode(data->nodes[n])){
        float m[16];cgltf_node_transform_world(&data->nodes[n],m);
        auto mesh=data->nodes[n].mesh;
        for(size_t k=0;k<mesh->primitives_count;k++){
            auto pos=attribute(mesh->primitives[k],cgltf_attribute_type_position);if(!pos)continue;
            for(size_t i=0;i<pos->count;i++){float p[3],v[3];cgltf_accessor_read_float(pos,i,p,3);transform(m,p,v,true);for(int c=0;c<3;c++){lo[c]=std::min(lo[c],v[c]);hi[c]=std::max(hi[c],v[c]);}}
        }
    }
    float span=hi[2]-lo[2];
    if(!std::isfinite(span)||span<1e-6f){cgltf_free(data);release();return false;}
    float scale=4.5f/span, centerX=(hi[0]+lo[0])*0.5f,centerZ=(hi[2]+lo[2])*0.5f;
    size_t total=0;
    for(size_t n=0;n<data->nodes_count;n++)if(vehicleNode(data->nodes[n])){
        float m[16];cgltf_node_transform_world(&data->nodes[n],m);
        auto mesh=data->nodes[n].mesh;
        for(size_t k=0;k<mesh->primitives_count;k++){
            auto& primitive=mesh->primitives[k];
            auto pos=attribute(primitive,cgltf_attribute_type_position), nor=attribute(primitive,cgltf_attribute_type_normal);
            auto uv=attribute(primitive,cgltf_attribute_type_texcoord),tan=attribute(primitive,cgltf_attribute_type_tangent);
            if(primitive.type!=cgltf_primitive_type_triangles || !pos || !nor)continue;
            size_t count=primitive.indices?primitive.indices->count:pos->count;
            if(count>1000000 || count%3){cgltf_free(data);release();return false;}
            Part part;part.count=GLsizei(count);
            auto material=primitive.material;
            for(int i=0;i<5;i++)part.textures[i]=i==2?normal:(i==3?black:white);
            if(material){
                auto& pbr=material->pbr_metallic_roughness;
                std::memcpy(part.base,pbr.base_color_factor,sizeof(part.base));
                part.metallic=pbr.metallic_factor;part.roughness=pbr.roughness_factor;
                std::memcpy(part.emissive,material->emissive_factor,sizeof(part.emissive));
                part.glass=material->has_transmission && material->transmission.transmission_factor>0;
                part.tint=material->name && !std::strcmp(material->name,"ToyCar");
                part.textures[0]=texture(pbr.base_color_texture,white);
                part.textures[1]=texture(pbr.metallic_roughness_texture,white);
                part.textures[2]=texture(material->normal_texture,normal);
                part.textures[3]=texture(material->emissive_texture,black);
                part.normalScale=material->normal_texture.texture?material->normal_texture.scale:1;
                if(material->has_clearcoat){part.clearcoat=material->clearcoat.clearcoat_factor;part.textures[4]=texture(material->clearcoat.clearcoat_texture,white);}
                if(pbr.base_color_texture.has_transform){
                    std::memcpy(part.uvScale,pbr.base_color_texture.transform.scale,sizeof(part.uvScale));
                    std::memcpy(part.uvOffset,pbr.base_color_texture.transform.offset,sizeof(part.uvOffset));
                }
            }
            std::vector<float> vertices;vertices.reserve(count*12);
            for(size_t i=0;i<count;i++){
                size_t index=primitive.indices?cgltf_accessor_read_index(primitive.indices,i):i;
                float p[3],N[3],T[4]={1,0,0,1},UV[2]={0,0},wp[3],wn[3],wt[3];
                cgltf_accessor_read_float(pos,index,p,3);cgltf_accessor_read_float(nor,index,N,3);
                if(uv)cgltf_accessor_read_float(uv,index,UV,2);if(tan)cgltf_accessor_read_float(tan,index,T,4);
                transform(m,p,wp,true);transform(m,N,wn,false);transform(m,T,wt,false);
                float row[12]={(wp[0]-centerX)*scale,(wp[1]-lo[1])*scale,(wp[2]-centerZ)*scale,wn[0],wn[1],wn[2],UV[0],UV[1],wt[0],wt[1],wt[2],T[3]};
                vertices.insert(vertices.end(),row,row+12);
            }
            if(!tan){
                // glTF omits tangents: derive a stable UV tangent frame per triangle.
                for(size_t i=0;i<count;i+=3){
                    float* A=vertices.data()+i*12;float* B=A+12;float* C=B+12;
                    float du1=B[6]-A[6],dv1=B[7]-A[7],du2=C[6]-A[6],dv2=C[7]-A[7];
                    float det=du1*dv2-du2*dv1,t[3]{},b[3]{};
                    if(fabsf(det)>1e-10f)for(int c=0;c<3;c++){
                        t[c]=((B[c]-A[c])*dv2-(C[c]-A[c])*dv1)/det;
                        b[c]=((C[c]-A[c])*du1-(B[c]-A[c])*du2)/det;
                    }
                    for(int v=0;v<3;v++){
                        float* p=A+v*12;float dot=p[3]*t[0]+p[4]*t[1]+p[5]*t[2];
                        float T[3]={t[0]-p[3]*dot,t[1]-p[4]*dot,t[2]-p[5]*dot};
                        float len=sqrtf(T[0]*T[0]+T[1]*T[1]+T[2]*T[2]);
                        if(len<1e-7f){
                            float axis[3]={fabsf(p[3])<0.9f?1.f:0.f,fabsf(p[3])<0.9f?0.f:1.f,0};
                            dot=axis[0]*p[3]+axis[1]*p[4];
                            for(int c=0;c<3;c++)T[c]=axis[c]-p[c+3]*dot;
                            len=sqrtf(T[0]*T[0]+T[1]*T[1]+T[2]*T[2]);
                        }
                        for(int c=0;c<3;c++)p[8+c]=T[c]/std::max(len,1e-7f);
                        float cross[3]={p[4]*p[10]-p[5]*p[9],p[5]*p[8]-p[3]*p[10],p[3]*p[9]-p[4]*p[8]};
                        p[11]=cross[0]*b[0]+cross[1]*b[1]+cross[2]*b[2]<0?-1.f:1.f;
                    }
                }
            }
            glGenBuffers(1,&part.vbo);glBindBuffer(GL_ARRAY_BUFFER,part.vbo);
            glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(float),vertices.data(),GL_STATIC_DRAW);
            parts.push_back(part);total+=count;
        }
    }
    cgltf_free(data);
    if(textureFailed || parts.empty() || glGetError()!=GL_NO_ERROR){ASSET_LOG("upload failed; using fallback");release();return false;}
    ASSET_LOG("loaded ToyCar: %zu triangles, %zu textures, %.2f x %.2f x 4.50 m",total/3,textures.size()-3,(hi[0]-lo[0])*scale,(hi[1]-lo[1])*scale);
    return true;
}

void CarAsset::draw(const Renderer& r,const Mat4& root,Color paint,bool glassPass)const{
    if(!ready())return;
    glUseProgram(program);glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
    if(glassPass){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);}
    else{glDisable(GL_BLEND);glDepthMask(GL_TRUE);}
    auto loc=[&](const char* name){return glGetUniformLocation(program,name);};
    glUniformMatrix4fv(loc("uVP"),1,GL_FALSE,r.viewProj.m);glUniformMatrix4fv(loc("uRoot"),1,GL_FALSE,root.m);
    glUniform3fv(loc("uCam"),1,r.camPos);glUniform3fv(loc("uSun"),1,r.sunDir);
    glUniform3f(loc("uSky"),r.skyMid.r,r.skyMid.g,r.skyMid.b);
    glUniform3f(loc("uHorizon"),r.skyHorizon.r,r.skyHorizon.g,r.skyHorizon.b);
    glUniform3f(loc("uFogColor"),r.fogColor.r,r.fogColor.g,r.fogColor.b);glUniform2f(loc("uFog"),r.fogStart,r.fogEnd);
    glUniform3f(loc("uPaint"),paint.r,paint.g,paint.b);glUniform1f(loc("uGlass"),glassPass?1:0);
    const char* samplers[]={"uBaseTex","uORM","uNormal","uEmissiveTex","uCoatTex"};
    for(int i=0;i<5;i++)glUniform1i(loc(samplers[i]),i);
    for(auto& p:parts)if(p.glass==glassPass){
        glUniform4fv(loc("uBase"),1,p.base);glUniform3fv(loc("uEmissive"),1,p.emissive);
        glUniform4f(loc("uMaterial"),p.metallic,p.roughness,p.clearcoat,0);
        glUniform4f(loc("uUV"),p.uvScale[0],p.uvScale[1],p.uvOffset[0],p.uvOffset[1]);
        glUniform1f(loc("uNormalScale"),p.normalScale);glUniform1f(loc("uTint"),p.tint?1:0);
        for(int i=0;i<5;i++){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,p.textures[i]);}
        glBindBuffer(GL_ARRAY_BUFFER,p.vbo);
        for(int i=0;i<4;i++)glEnableVertexAttribArray(i);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,48,(void*)0);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,48,(void*)12);
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,48,(void*)24);
        glVertexAttribPointer(3,4,GL_FLOAT,GL_FALSE,48,(void*)32);
        glDrawArrays(GL_TRIANGLES,0,p.count);
        for(int i=0;i<4;i++)glDisableVertexAttribArray(i);
    }
    glActiveTexture(GL_TEXTURE0);glDepthMask(GL_TRUE);glDisable(GL_BLEND);
}
