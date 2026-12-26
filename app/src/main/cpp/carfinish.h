#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace CarFinish {
constexpr int size = 512;
constexpr float tau = 6.283185307f;
inline float noise(unsigned x,unsigned y) {
    unsigned v=x*1597334677u+y*3812015801u;
    v=(v^(v>>16))*2246822519u;
    return float((v^(v>>13))&65535)/65535.f;
}
// RG encodes normal slope, B roughness variation and A colour modulation.
inline std::vector<uint8_t> surface(int layer) {
    std::vector<float> h(size*size);
    std::vector<uint8_t> pixels(size*size*4);
    auto index=[](int x,int y){return (y&(size-1))*size+(x&(size-1));};
    for(int y=0;y<size;y++) for(int x=0;x<size;x++) {
        float n=noise(x,y)-.5f, grain=noise(x/4,y/4)-.5f;
        int u=(x+y+512)%512,v=(x-y+512)%512;
        bool over=((u/16+v/16)%4)<2;
        float thread=float(over?u:v);
        float weave=std::abs(sinf(thread*tau/32));
        float a=n;
        switch(layer) {
            case 0: a=.6f*n+.4f*grain; break; // lacquer
            case 1: a=.6f*(weave-.5f)+(over?.16f:-.16f)+.07f*cosf(thread*tau/4); break;
            case 2: { // pebbled leather, periodic Voronoi creases
                float first=8,second=8;
                for(int j=y/8-1;j<=y/8+1;j++) for(int i=x/8-1;i<=x/8+1;i++) {
                    float dx=x/8.f-i-noise(i&63,j&63),dy=y/8.f-j-noise(j&63,i&63);
                    float d=dx*dx+dy*dy;
                    second=std::min(second,std::max(d,first)); first=std::min(first,d);
                }
                a=.35f-.72f*expf(-7*(second-first))+.16f*n; break;
            }
            case 3: a=.72f*n+.28f*noise(x/2,y/7)-.14f; break; // suede nap
            case 4: a=.24f*n+.76f*(noise(x/64,y)-.5f); break; // brushed alloy
            case 5: a=.52f*n+.48f*grain; break; // rubber
        }
        h[index(x,y)]=a;
    }
    auto encode=[](float a){return uint8_t(std::clamp(128.f+a*126.f,0.f,255.f));};
    for(int y=0;y<size;y++) for(int x=0;x<size;x++) {
        int k=index(x,y);
        pixels[k*4]=encode(h[index(x-1,y)]-h[index(x+1,y)]);
        pixels[k*4+1]=encode(h[index(x,y-1)]-h[index(x,y+1)]);
        pixels[k*4+2]=encode(-h[k]); pixels[k*4+3]=encode(h[k]);
    }
    return pixels;
}
struct Light {float r,g,b,a=1;};
inline std::vector<Light> panorama(bool studio) {
    std::vector<Light> map(size*size/2);
    for(int x=0;x<size;x++) {
        float az=tau*((x+.5f)/size-.5f),sx=sinf(az),sz=cosf(az);
        int block=x/16;
        float tower=.08f+.48f*noise(block,8);
        for(int y=0;y<size/2;y++) {
            float el=tau*((y+.5f)/size-.25f),h=sinf(el),dx=sx*cosf(el),dz=sz*cosf(el);
            Light& l=map[y*size+x];
            if(studio) {
                float ceiling=std::max(.01f,h),u=fabsf(dx)/ceiling,v=fabsf(dz)/ceiling;
                auto band=[](float d,float width){return std::clamp(1.5f-fabsf(d)/width,0.f,1.f);};
                float top=(band(u-.64f,.115f)*5+band(u,.21f)*1.6f)*band(v,1.28f);
                float side=band(h-.28f,.095f)*band(dz,.72f)*2.4f;
                float panels=band(h-.14f,.22f)*band(fabsf(dz)-.86f,.05f)*1.8f;
                float wall=.024f+.13f*band(h-.36f,.32f)+.05f*band(h+.17f,.12f);
                float rail=band(h-.085f,.017f)*(.25f+.75f*std::max(-dx,0.f));
                l={wall+top+side+panels,wall+top+side+panels*.94f+rail*.72f,wall*1.2f+top*1.04f+side*1.12f+panels*.84f+rail};
            } else if(h>tower) {
                float cloud=.16f*cosf(az*4+el*11)*cosf(el*17-az*2);
                l={.75f-.55f*h+cloud,.86f-.48f*h+cloud,1.12f-.39f*h+cloud};
            } else if(h>0) {
                float w=(x%4<2 && y%4<2 && noise(x/4,y/4)>.49f)?2.4f:0.f;
                float neon=x%16==0?2.f:0.f;
                l={.034f+w,.055f+w*.78f+neon,.092f+w*.52f+neon*1.6f};
            } else {
                float glow=expf(10*h)*noise(x/5,12);
                l={.03f+.24f*glow,.04f+.35f*glow,.055f+.48f*glow};
            }
        }
    }
    return map;
}
// Separable binomial low pass before decimation. Wrap longitude at the seam.
inline std::vector<Light> filter(const std::vector<Light>& src,int w,int h) {
    std::vector<Light> dst(w/2*std::max(1,h/2));
    constexpr float kernel[]={.125f,.375f,.375f,.125f};
    for(int y=0;y<std::max(1,h/2);y++) for(int x=0;x<w/2;x++) {
        Light sum{};
        for(int j=0;j<4;j++) for(int i=0;i<4;i++) {
            auto p=src[std::clamp(2*y+j-1,0,h-1)*w+(2*x+i+w-1)%w];
            float k=kernel[i]*kernel[j]; sum.r+=k*p.r; sum.g+=k*p.g; sum.b+=k*p.b;
        }
        dst[y*(w/2)+x]=sum;
    }
    return dst;
}
}

namespace CarFinish {
inline void upload(GLuint& materials, GLuint (&probes)[2]) {
    glGenTextures(1,&materials);
    glBindTexture(GL_TEXTURE_2D_ARRAY,materials);
    glTexStorage3D(GL_TEXTURE_2D_ARRAY,10,GL_RGBA8,size,size,6);
    for(int i=0;i<6;i++) {
        auto pixels=surface(i);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,i,size,size,1,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    }
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glGenTextures(2,probes);
    for(int i=0;i<2;i++) {
        glBindTexture(GL_TEXTURE_2D,probes[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        auto pixels=panorama(i==1);
        for(int level=0,w=size;w;level++,w/=2) {
            int h=std::max(1,w/2);
            glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA16F,w,h,0,GL_RGBA,GL_FLOAT,pixels.data());
            if(w>1) pixels=filter(pixels,w,h);
        }
    }
}
}
