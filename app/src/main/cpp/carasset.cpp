#include "carasset.h"
#include "proctex.h"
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

static constexpr GLenum GL_TEXTURE_MAX_ANISOTROPY_EXT_VAL = 0x84FE;
static constexpr GLenum GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT_VAL = 0x84FF;

static const char* CAR_VS = R"GLSL(
attribute vec3 aPos; attribute vec3 aNor; attribute vec2 aUV; attribute vec4 aTan;
uniform mat4 uVP; uniform mat4 uRoot; uniform vec3 uCam;
varying mediump vec3 vPos; varying mediump vec3 vNor; varying mediump vec2 vUV; varying mediump vec4 vTan;
varying mediump vec4 vLocal; varying mediump vec3 vLocalNor;
void main(){
    vec4 p=uRoot*vec4(aPos,1.0); gl_Position=uVP*p;
    vPos=p.xyz-uCam; vNor=mat3(uRoot)*aNor; vUV=aUV;
    vTan=vec4(mat3(uRoot)*aTan.xyz,aTan.w);
    vLocal=vec4(aPos,p.y);
    vLocalNor=aNor;
})GLSL";

// GLES 3.0 car PBR shader (1.2.2):
//   - Race mode & Tuning Shop mode with studio linear ceiling tubes + cyan/magenta neon reflections.
//   - Per-vehicle panel gaps (doors/hood/trunk in vLocal so seams follow moving panels!),
//     flush/recessed door handles, charge port / fuel flap outline, side-mirror glass reflection,
//     lower aero skirt/bumper separation, window-frame chrome accent, bespoke grilles (SU7 honeycomb,
//     Lynk 08 waterfall slats, Ferrari perforated intake) & carbon weave procedural normal bump.
//   - Procedural high-res lamp cavity textures (crisp LEDs/DRL when ON, dark smoked lens housing when OFF),
//     tire tread+sidewall, brushed metallic rims + hub cap, cross-drilled brake rotors & painted calipers.
static const char* CAR_FS = R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying mediump vec3 vPos; varying mediump vec3 vNor; varying mediump vec2 vUV; varying mediump vec4 vTan;
varying mediump vec4 vLocal; varying mediump vec3 vLocalNor;
uniform sampler2D uBaseTex; uniform sampler2D uORM; uniform sampler2D uNormal;
uniform sampler2D uEmissiveTex; uniform sampler2D uCoatTex;
uniform vec4 uBase; uniform vec3 uPaint; uniform vec3 uPaint2; uniform float uWrapStyle;
uniform vec3 uWheelTint; uniform vec3 uEmissive;
uniform vec4 uMaterial; uniform vec4 uUV; uniform float uNormalScale;
uniform float uTint; uniform vec2 uAlphaMode;
uniform vec3 uSun; uniform vec3 uSky; uniform vec3 uHorizon;
uniform vec3 uFogColor; uniform vec2 uFog;
uniform bool uHdr;
uniform float uReflectQuality;
uniform float uShowroomMode;
uniform vec2 uMirror;
uniform float uBodyStyle;
uniform vec3 uDriving; // brake, signed indicator pulse, rain
uniform vec4 uDetailFlags; // x: detailRole, y: lightsOn (0..1.65)
const float PI=3.14159265;
vec3 srgbToLin(vec3 c){return pow(max(c,vec3(0.0001)),vec3(2.2));}
float fresnel5(float x){float a=clamp(x,0.0,1.0);float a2=a*a;return a2*a2*a;}
float sdBox2(vec2 p, vec2 b){vec2 d=abs(p)-b;return length(max(d,0.0))+min(max(d.x,d.y),0.0);}

// Analytic procedural neon-city + sky environment probe (race mode).
vec3 evalNeonEnv(vec3 R, float rough, float quality){
    vec3 skyLin=srgbToLin(uSky);
    vec3 horLin=mix(srgbToLin(uHorizon),vec3(0.24,0.27,0.34),0.38);
    float ry=R.y;
    vec3 upper=mix(horLin*1.15, skyLin*1.25, smoothstep(0.0, 0.72, max(ry, 0.0)));
    float rSun=max(dot(R, normalize(uSun)), 0.0);
    float sunPow=mix(42.0, 6.0, rough);
    upper+=vec3(1.15, 0.92, 0.80)*pow(rSun, sunPow)*mix(1.35, 0.25, rough);
    if(quality>0.35){
        float sharp=1.0-smoothstep(0.08, 0.75, rough);
        float bandSky=exp(-abs(ry-0.22)*9.0);
        float bandHigh=exp(-abs(ry-0.68)*7.5);
        float az1=0.5+0.5*sin(R.x*5.2+R.z*3.6);
        float az2=0.5+0.5*cos(R.x*8.5-R.z*6.4);
        vec3 neonCyan=vec3(0.08, 0.88, 1.25)*pow(az1, 3.0)*bandSky;
        vec3 neonMag=vec3(1.18, 0.16, 0.78)*pow(az2, 3.0)*bandSky;
        vec3 studioBar=vec3(0.85, 0.94, 1.15)*smoothstep(0.55, 0.92, az1*0.6+az2*0.4)*bandHigh;
        upper+=(neonCyan*0.62+neonMag*0.48+studioBar*0.75)*sharp*quality;
    }
    vec3 groundHor=mix(vec3(0.055, 0.068, 0.115), horLin*0.22, 0.35);
    vec3 groundDeep=vec3(0.022, 0.028, 0.052);
    vec3 lower=mix(groundHor, groundDeep, smoothstep(0.0, 0.45, max(-ry, 0.0)));
    // Horizon light rails and their broader wet-road return.
    float strip=abs(ry-0.16-0.04*R.z);
    float rail=(1.0-smoothstep(0.008,0.023+rough*0.24,strip))*smoothstep(0.34,0.82,abs(R.x));
    upper+=vec3(1.7,1.8,2.0)*rail*quality*(1.0-rough);
    lower+=vec3(0.12,0.18,0.25)*quality*exp(-abs(ry+0.16)*9.0)*(0.35+uDriving.z);
    float soft=0.028+rough*0.48;
    float below=smoothstep(-soft, soft, -ry);
    return mix(upper, lower, below);
}

// Analytic enclosed dark tuning-shop environment probe (matches ceiling tubes, neon sign & LED ring).
vec3 evalShowroomEnv(vec3 R, float rough, float quality){
    float ry=R.y;
    vec3 upper=mix(vec3(0.016, 0.022, 0.034), vec3(0.010, 0.014, 0.022), smoothstep(0.0, 0.75, max(ry, 0.0)));
    float roughAtten=mix(1.0, 0.24, rough);
    if(ry>0.06){
        vec2 cp=R.xz/(ry+0.16);
        float blur=0.050+rough*0.46;
        float barCenter=1.0-smoothstep(0.026, 0.026+blur, abs(cp.x));
        float barSide=1.0-smoothstep(0.026, 0.026+blur, abs(abs(cp.x)-0.80));
        float barLen=1.0-smoothstep(1.35, 2.20, abs(cp.y));
        float ceilMask=smoothstep(0.10, 0.32, ry);
        vec3 tubeCol=vec3(1.55, 1.62, 1.74);
        upper+=tubeCol*(barCenter+barSide*0.85)*barLen*ceilMask*roughAtten;
        float periZ=1.0-smoothstep(0.032, 0.032+blur, abs(cp.y+1.35));
        float periX=1.0-smoothstep(0.032, 0.032+blur, abs(cp.x+1.35));
        upper+=vec3(1.12, 1.20, 1.32)*(periZ+periX*0.75)*smoothstep(0.08, 0.26, ry)*roughAtten*0.65;
    }
    float spotPow=mix(88.0, 10.0, rough);
    float sp1=pow(max(dot(R, normalize(vec3(0.46, 0.80, 0.44))), 0.0001), spotPow);
    float sp2=pow(max(dot(R, normalize(vec3(-0.36, 0.84, -0.46))), 0.0001), spotPow);
    upper+=vec3(1.42, 1.48, 1.58)*(sp1+sp2*0.82)*mix(1.15, 0.26, rough);
    if(quality>0.30){
        float wallSide=smoothstep(-0.45, 0.35, -R.x*0.72-R.z*0.68);
        float sBlur=0.016+rough*0.18;
        float strip1=1.0-smoothstep(0.008, 0.008+sBlur, abs(ry-0.155));
        float strip2=1.0-smoothstep(0.008, 0.008+sBlur, abs(ry-0.082));
        float vCols=pow(max(0.5+0.5*sin(R.z*10.5-R.x*4.2), 0.0001), 6.0)
                   *smoothstep(-0.02, 0.07, ry)*(1.0-smoothstep(0.22, 0.36, ry))
                   *smoothstep(0.10, 0.72, -R.x);
        upper+=vec3(0.14, 1.32, 1.72)*((strip1+strip2*0.85)*wallSide+vCols*0.60)*mix(0.95, 0.20, rough)*quality;
        // Magenta neon sign reflection accent on -Z back wall
        float signRefl=smoothstep(0.15, 0.78, -R.z)*exp(-abs(ry-0.24)*10.0)*smoothstep(-0.55, 0.10, -R.x);
        upper+=vec3(1.05, 0.22, 0.78)*signRefl*0.58*quality;
        float warmSide=smoothstep(0.12, 0.72, R.x*0.68-R.z*0.72)*exp(-abs(ry-0.08)*7.5);
        upper+=vec3(0.46, 0.30, 0.14)*warmSide*0.52*quality;
    }
    vec3 lower=mix(vec3(0.016, 0.022, 0.032), vec3(0.008, 0.010, 0.016), smoothstep(0.0, 0.45, max(-ry, 0.0)));
    float ringBand=exp(-abs(ry+0.11)*mix(15.0, 4.5, rough));
    lower+=vec3(0.06, 0.58, 0.78)*ringBand*mix(0.72, 0.20, rough)*quality;
    float soft=0.020+rough*0.42;
    return mix(upper, lower, smoothstep(-soft, soft, -ry));
}

// Bounded arithmetic for devices with only mediump fragment precision.
float grain(vec3 p){
    p=fract(p*vec3(0.103,0.113,0.137));
    p+=dot(p,p.yzx+3.1);
    return fract((p.x+p.y)*p.z);
}
vec3 acesFilmic(vec3 x){
    return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14), 0.0, 1.0);
}

void main(){
    if(uMirror.x<0.0 && vLocal.w>uMirror.y+0.004) discard;
    vec2 uv=vUV*uUV.xy+uUV.zw;
    vec4 tex4=texture2D(uBaseTex,uv);
    float mode=uAlphaMode.x;
    if(mode>0.5 && mode<1.5 && tex4.a*uBase.a<uAlphaMode.y) discard;
    vec3 tex=tex4.rgb;
    vec3 emission=srgbToLin(texture2D(uEmissiveTex,uv).rgb)*uEmissive;
    vec3 base=srgbToLin(tex)*uBase.rgb;
    vec3 orm=texture2D(uORM,uv).rgb;
    float metal=clamp(orm.b*uMaterial.x,0.0,1.0);
    float rough=clamp(orm.g*uMaterial.y,0.05,1.0);
    float coatVal=uMaterial.z*texture2D(uCoatTex,uv).r;
    float role=uDetailFlags.x;
    bool isNeonWrap=false;
    vec3 p2Lin=srgbToLin(uPaint2);
    vec2 procBump=vec2(0.0);
    float panelAO=1.0;

    if(uTint>2.5){
        base=srgbToLin(tex)*srgbToLin(uWheelTint);
    }else if(uTint>1.5){
        vec3 pLin=srgbToLin(uPaint);
        float ws=uWrapStyle;
        if(ws>0.5 && ws<1.5){
            float gT=clamp((vLocal.z+2.15)/4.30,0.0,1.0);
            float vT=clamp((vLocal.y-0.25)/1.10,0.0,1.0);
            float blendT=smoothstep(0.10,0.90,gT*0.78+vT*0.22);
            base=srgbToLin(tex)*mix(p2Lin,pLin,blendT);
        }else if(ws>1.5 && ws<2.5){
            float ax=abs(vLocal.x);
            float mainS=(1.0-smoothstep(0.055,0.072,abs(ax-0.145)))*step(0.048,ax);
            float pinS=1.0-smoothstep(0.010,0.022,abs(ax-0.268));
            float topMask=clamp(smoothstep(0.42,0.72,abs(normalize(vNor).y))+smoothstep(1.30,1.95,abs(vLocal.z))*0.70,0.0,1.0);
            float sMask=clamp((mainS+pinS*0.85)*topMask,0.0,1.0);
            base=srgbToLin(tex)*mix(pLin,p2Lin,sMask);
        }else if(ws>2.5 && ws<3.5){
            vec2 cCoord=vLocal.xz*34.0+vec2(vLocal.y*24.0,-vLocal.y*24.0);
            vec2 cell=fract(cCoord);
            float diag=fract((floor(cCoord.x)+floor(cCoord.y))*0.5);
            float weave=mix(step(0.5,cell.x),step(0.5,cell.y),step(0.25,diag));
            vec3 cDark=vec3(0.014,0.016,0.020);
            vec3 cLite=mix(vec3(0.055,0.062,0.075),pLin*0.18,0.35);
            base=mix(cDark,cLite,weave);
            rough=mix(0.28,0.16,weave);
            metal=0.30;
            coatVal=0.92;
            // Procedural carbon twill micro-normal perturbation
            procBump+=vec2(sin(cCoord.x*6.283), sin(cCoord.y*6.283))*0.18;
        }else if(ws>3.5 && ws<4.5){
            base=srgbToLin(tex)*pLin*0.88;
            rough=0.62;
            metal=0.14;
            coatVal=0.0;
        }else if(ws>4.5){
            base=srgbToLin(tex)*mix(vec3(0.016,0.020,0.030),pLin*0.26,0.55);
            rough=0.20;
            metal=0.48;
            coatVal=0.80;
            isNeonWrap=true;
        }else{
            base=srgbToLin(tex)*pLin;
        }
    }else if(uTint>0.5){
        float paintMask=smoothstep(0.025,0.10,tex.g-max(tex.r,tex.b));
        paintMask*=1.0-step(0.05,length(emission));
        base=mix(base,srgbToLin(uPaint)*max(base.g,0.30),paintMask);
    }

    vec3 LN=normalize(vLocalNor);

    // ---- Body Paint Details (vLocal space -> moves cleanly with doors/hood/trunk!) ----
    if(role>0.5 && role<1.5){
        float ax=abs(vLocal.x);
        float y=vLocal.y;
        float z=vLocal.z;
        bool isSu7=(uBodyStyle<0.5);
        bool isLynk=(uBodyStyle>=0.5 && uBodyStyle<1.5);
        bool isFerrari=(uBodyStyle>=1.5 && uBodyStyle<2.5);
        bool isM3=(uBodyStyle>=2.5 && uBodyStyle<3.5);
        bool isMY=(uBodyStyle>=3.5);

        // 1) Calibrated Panel Gap Shutlines (doors, hood, trunk)
        float zDF=isSu7?0.810:(isLynk?0.905:(isFerrari?0.705:(isM3?0.960:0.880)));
        float zDM=isSu7?-0.195:(isLynk?-0.095:(isFerrari?-9.0:(isM3?-0.175:-0.230)));
        float zDR=isSu7?-1.10:(isLynk?-1.06:(isFerrari?-0.68:(isM3?-1.24:-1.24)));
        float ySill=isSu7?0.235:(isLynk?0.360:(isFerrari?0.255:(isM3?0.285:0.310)));
        float yBelt=isSu7?0.835:(isLynk?1.080:(isFerrari?0.840:(isM3?0.935:1.085)));
        float sideMask=smoothstep(0.45,0.72,abs(LN.x))*step(0.68,ax);
        float doorY=smoothstep(ySill-0.02,ySill+0.02,y)*(1.0-smoothstep(yBelt-0.02,yBelt+0.02,y));
        float doorZ=smoothstep(zDR-0.02,zDR+0.02,z)*(1.0-smoothstep(zDF-0.02,zDF+0.02,z));

        float gap=0.0;
        float gapGrad=0.0;
        float dDF=abs(z-zDF);
        float sDF=(1.0-smoothstep(0.0015,0.005,dDF))*sideMask*doorY;
        gap=max(gap,sDF);
        gapGrad+=sign(z-zDF)*sDF;

        if(isFerrari){
            // Ferrari 2-door rear shutline
            float dDR=abs(z-zDR);
            float sDR=(1.0-smoothstep(0.0015,0.005,dDR))*sideMask*doorY;
            gap=max(gap,sDR);
        }else{
            // 4-door center B-pillar seam + rear door shutline
            float dDM=abs(z-zDM);
            float sDM=(1.0-smoothstep(0.0015,0.005,dDM))*sideMask*doorY;
            float dDR=abs(z-zDR);
            float sDR=(1.0-smoothstep(0.0015,0.005,dDR))*sideMask*smoothstep(ySill+0.08,ySill+0.16,y)*(1.0-smoothstep(yBelt-0.02,yBelt+0.02,y));
            gap=max(gap,max(sDM,sDR));
            gapGrad+=sign(z-zDM)*sDM;
        }
        // Lower door sill shutline
        float sSill=(1.0-smoothstep(0.0015,0.005,abs(y-ySill)))*sideMask*doorZ;
        gap=max(gap,sSill);

        // Hood / frunk shutlines (top surface forward of A-pillar)
        float hoodW=isSu7?0.74:(isLynk?0.76:(isFerrari?0.72:(isM3?0.69:0.63)));
        float zHoodMin=isSu7?0.93:(isLynk?1.10:(isFerrari?0.88:(isM3?1.08:1.11)));
        float zHoodMax=isSu7?2.04:(isLynk?2.06:(isFerrari?1.98:(isM3?2.16:2.14)));
        float topMask=smoothstep(0.32,0.65,LN.y);
        float hoodZ=smoothstep(zHoodMin,zHoodMin+0.06,z)*(1.0-smoothstep(zHoodMax-0.04,zHoodMax+0.02,z));
        float sHoodSide=(1.0-smoothstep(0.0015,0.005,abs(ax-hoodW)))*topMask*hoodZ;
        float sHoodFront=(1.0-smoothstep(0.0015,0.005,abs(z-zHoodMax)))*topMask*step(ax,hoodW+0.02);
        gap=max(gap,max(sHoodSide,sHoodFront));

        // Trunk / hatchback / engine deck shutlines
        float trunkW=isSu7?0.66:(isLynk?0.70:(isFerrari?0.62:(isM3?0.61:0.61)));
        float zTrkMax=isSu7?-1.68:(isLynk?-1.42:(isFerrari?-0.52:(isM3?-1.72:-1.28)));
        float zTrkMin=isSu7?-2.18:(isLynk?-2.12:(isFerrari?-1.92:(isM3?-2.20:-2.22)));
        float trkZ=smoothstep(zTrkMin,zTrkMin+0.04,z)*(1.0-smoothstep(zTrkMax-0.04,zTrkMax+0.02,z));
        float sTrkSide=(1.0-smoothstep(0.0015,0.005,abs(ax-trunkW)))*topMask*trkZ;
        gap=max(gap,sTrkSide);

        panelAO*=mix(1.0,0.34,gap);
        procBump+=vec2(gapGrad*0.44, sSill*0.36);

        // 2) Flush / Recessed Door Handles (follows doors when opening!)
        float hY=isSu7?0.755:(isLynk?0.975:(isFerrari?0.755:(isM3?0.835:0.955)));
        float hZF=isSu7?-0.04:(isLynk?0.05:(isFerrari?-0.42:(isM3?0.00:-0.05)));
        float hZR=isSu7?-0.92:(isLynk?-0.88:(isFerrari?-9.0:(isM3?-1.03:-1.02)));
        float dHF=sdBox2(vec2(z-hZF,y-hY),vec2(0.088,0.020));
        float dHR=sdBox2(vec2(z-hZR,y-hY),vec2(0.082,0.020));
        float dH=min(dHF,dHR);
        if(isSu7 || isM3 || isMY) dH=1.0; // handles already modeled
        float handlePocket=(1.0-smoothstep(0.000,0.010,dH))*sideMask;
        float handleBar=(1.0-smoothstep(-0.010,-0.002,dH))*sideMask;
        panelAO*=mix(1.0,0.16,handlePocket*(1.0-handleBar));
        if(handleBar>0.05){
            // Model Y sports satin-black chrome-delete handles; others brushed chrome/body accent
            vec3 hCol=isMY?vec3(0.035,0.038,0.044):mix(base*1.12,vec3(0.76,0.80,0.86),0.40);
            base=mix(base,hCol,handleBar);
            metal=mix(metal,isMY?0.24:0.84,handleBar);
            rough=mix(rough,isMY?0.36:0.15,handleBar);
            procBump.y+=handleBar*0.24;
        }

        // 3) Charge Port / Fuel Filler Door Contour on rear quarter panel
        float cZ=isSu7?-1.56:(isLynk?-1.58:(isFerrari?-1.50:(isM3?-1.76:-1.74)));
        float cY=isSu7?0.76:(isLynk?0.98:(isFerrari?0.80:(isM3?0.86:0.98)));
        float chargeSide=(isM3 || isMY)?0.0:sideMask*step(0.60,vLocal.x);
        float dCharge=abs(sdBox2(vec2(z-cZ,y-cY),vec2(0.085,0.065)));
        float chargeSeam=(1.0-smoothstep(0.003,0.009,dCharge))*chargeSide;
        panelAO*=mix(1.0,0.16,chargeSeam);

        // 4) Side-Mirror Reflective Mirror Glass (rear-facing surface on mirror pod)
        float mirY0=isSu7?0.78:(isLynk?1.02:(isFerrari?0.72:(isM3?0.88:1.03)));
        float mirY1=isSu7?0.97:(isLynk?1.24:(isFerrari?0.94:(isM3?1.04:1.20)));
        float mirZ0=isSu7?0.34:(isLynk?0.46:(isFerrari?0.32:(isM3?0.52:0.50)));
        float mirZ1=isSu7?0.74:(isLynk?0.90:(isFerrari?0.78:(isM3?0.80:0.76)));
        if(ax>0.86 && LN.z<-0.52 && y>mirY0 && y<mirY1 && z>mirZ0 && z<mirZ1){
            base=vec3(0.88,0.92,0.96);
            metal=0.98;
            rough=0.04;
            coatVal=1.0;
            panelAO=1.0;
        }

        // 5) Lower Side-Skirt / Bumper Dark Satin Aero Trim Separation
        float sillCut=isSu7?0.215:(isLynk?0.335:(isFerrari?0.185:(isM3?0.235:0.275)));
        float skirtMask=(1.0-smoothstep(sillCut-0.014,sillCut+0.014,y))*(step(0.55,ax)+step(1.95,abs(z)));
        if(skirtMask>0.05 && uWrapStyle<2.5){
            float sm=clamp(skirtMask,0.0,1.0);
            base=mix(base,vec3(0.020,0.023,0.028),sm*0.94);
            metal=mix(metal,0.10,sm);
            rough=mix(rough,0.56,sm);
            coatVal=mix(coatVal,0.10,sm);
        }

        // 6) Window-Frame Daylight-Opening Trim Strip (chrome on SU7/Lynk/Ferrari/M3, satin-black chrome-delete on Model Y)
        float beltChromeY=isSu7?0.848:(isLynk?1.095:(isFerrari?0.865:(isM3?0.935:1.095)));
        float winZ0=isSu7?-1.22:(isLynk?-1.48:(isFerrari?-0.72:(isM3?-1.24:-1.25)));
        float winZ1=isSu7?0.76:(isLynk?0.82:(isFerrari?0.56:(isM3?0.86:0.84)));
        float chromeMask=(1.0-smoothstep(0.008,0.016,abs(y-beltChromeY)))*sideMask
                        *smoothstep(winZ0,winZ0+0.08,z)*(1.0-smoothstep(winZ1-0.08,winZ1,z));
        if(chromeMask>0.05 && !isM3 && !isMY){
            if(isMY){
                base=mix(base,vec3(0.024,0.027,0.032),chromeMask);
                metal=mix(metal,0.22,chromeMask);
                rough=mix(rough,0.34,chromeMask);
                coatVal=mix(coatVal,0.25,chromeMask);
            }else{
                base=mix(base,vec3(0.88,0.91,0.96),chromeMask);
                metal=mix(metal,0.97,chromeMask);
                rough=mix(rough,0.09,chromeMask);
                coatVal=mix(coatVal,0.90,chromeMask);
            }
        }
    }

    // ---- Bespoke Grille / Intake Mesh + Satin Black Trim Separation (role == 2) ----
    if(role>1.5 && role<2.5){
        float ax=abs(vLocal.x);
        float y=vLocal.y;
        float z=vLocal.z;
        // Deepen satin-black aero trim so it pops cleanly against glossy paint & bright chrome
        float stipple=grain(floor(vLocal.xyz*128.0))-0.5;
        base*=0.84+stipple*0.07;
        rough+=stipple*0.09;
        metal=min(metal,0.12);
        rough=clamp(rough,0.44,0.68);
        if(uBodyStyle<0.5){
            // SU7: lower front bumper honeycomb mesh & rear diffuser vertical ribs
            if(z>1.68 && y<0.58 && LN.z>0.25){
                vec2 g=vec2(vLocal.x*42.0, y*52.0);
                float hx=abs(fract(g.x+0.5*floor(g.y))-0.5);
                float hy=abs(fract(g.y)-0.5);
                float rib=smoothstep(0.24,0.40,max(hx,hy));
                base=mix(vec3(0.007,0.009,0.012),vec3(0.068,0.076,0.090),rib);
                metal=mix(0.10,0.60,rib); rough=mix(0.75,0.26,rib);
                procBump+=vec2(sin(g.x*6.283),sin(g.y*6.283))*0.38;
            }else if(z<-1.85 && y<0.38){
                float fin=smoothstep(0.32,0.46,abs(fract(vLocal.x*14.0)-0.5));
                base=mix(vec3(0.010,0.012,0.016),vec3(0.058,0.066,0.078),fin);
                procBump.x+=sin(vLocal.x*88.0)*0.30;
            }
        }else if(uBodyStyle<1.5){
            // Lynk & Co 08: iconic front vertical waterfall slats + lower honeycomb intake
            if(z>1.62 && ax<0.74 && LN.z>0.25){
                if(y>0.46 && y<0.96){
                    float slatP=fract(vLocal.x*22.0);
                    float slat=1.0-smoothstep(0.18,0.34,abs(slatP-0.5));
                    float slatEdge=sin(slatP*6.283);
                    base=mix(vec3(0.007,0.009,0.013),vec3(0.18,0.20,0.25),slat);
                    metal=mix(0.12,0.84,slat); rough=mix(0.72,0.18,slat);
                    procBump.x+=slatEdge*0.48;
                }else if(y<=0.46){
                    vec2 g=vec2(vLocal.x*36.0,y*44.0);
                    float rib=smoothstep(0.24,0.40,max(abs(fract(g.x+0.5*floor(g.y))-0.5),abs(fract(g.y)-0.5)));
                    base=mix(vec3(0.007,0.009,0.013),vec3(0.058,0.066,0.080),rib);
                    procBump+=vec2(sin(g.x*6.283),sin(g.y*6.283))*0.34;
                }
            }
        }else if(uBodyStyle<2.5){
            // Ferrari 458: fine perforated sports diamond mesh (front intake & rear vents)
            vec2 g=vec2((vLocal.x+vLocal.z)*48.0, y*56.0);
            float d1=abs(fract(g.x+g.y)-0.5);
            float d2=abs(fract(g.x-g.y)-0.5);
            float meshRib=smoothstep(0.26,0.42,min(d1,d2));
            base=mix(vec3(0.007,0.009,0.012),vec3(0.12,0.13,0.16),meshRib);
            metal=mix(0.15,0.80,meshRib); rough=mix(0.70,0.22,meshRib);
            procBump+=vec2(sin((g.x+g.y)*6.283),sin((g.x-g.y)*6.283))*0.40;
        }else{
            // Tesla Model 3 & Model Y: minimalist horizontal lower aero slats + crisp rear diffuser strakes
            if(z>1.85 && y<0.46 && ax<0.62 && LN.z>0.25){
                float slat=smoothstep(0.26,0.42,abs(fract(y*38.0)-0.5));
                base=mix(vec3(0.007,0.009,0.012),vec3(0.060,0.068,0.080),slat);
                metal=mix(0.10,0.42,slat); rough=mix(0.72,0.34,slat);
                procBump.y+=sin(y*240.0)*0.34;
            }else if(z<-1.95 && y<0.44){
                float fin=smoothstep(0.32,0.46,abs(fract(vLocal.x*16.0)-0.5));
                base=mix(vec3(0.010,0.012,0.016),vec3(0.056,0.064,0.076),fin);
                procBump.x+=sin(vLocal.x*100.0)*0.30;
            }
        }
    }

    // ---- Brushed Alloy Wheel Rim Metallic Depth (role == 3) ----
    if(role>2.5 && role<3.5){
        metal=max(metal,0.88);
        rough=clamp(rough,0.16,0.27)+0.05*(1.0-tex.g);
        coatVal=max(coatVal,0.52);
        // Subtle radial machined depth darkening toward recessed lug barrel
        float rimRad=length((uv-vec2(0.5))*2.0);
        float hubAO=mix(0.78,1.06,smoothstep(0.16,0.82,rimRad));
        panelAO*=hubAO;
    }

    // ---- Cross-Drilled Steel Brake Rotor & Painted Caliper (role == 7, 8) ----
    if(role>6.5 && role<7.5){
        metal=0.90;
        rough=mix(0.43,0.21,tex.g);
        coatVal=0.08;
    }else if(role>7.5 && role<8.5){
        metal=0.34;
        rough=0.20;
        coatVal=0.88;
    }

    // ---- High-Contrast Mirror Chrome Trim (role == 9) ----
    if(role>8.5 && role<9.5){
        metal=max(metal,0.96);
        rough=min(rough,0.10);
        coatVal=max(coatVal,0.85);
    }

    // ---- Carbon Fiber Material (role == 6) ----
    if(role>5.5 && role<6.5){
        vec2 cCoord=vLocal.xz*36.0+vec2(vLocal.y*26.0,-vLocal.y*26.0);
        vec2 cell=fract(cCoord);
        float diag=fract((floor(cCoord.x)+floor(cCoord.y))*0.5);
        float weave=mix(step(0.5,cell.x),step(0.5,cell.y),step(0.25,diag));
        base=mix(vec3(0.014,0.016,0.020),vec3(0.058,0.065,0.078),weave);
        rough=mix(0.30,0.16,weave);
        metal=0.32;
        coatVal=0.88;
        procBump+=vec2(sin(cCoord.x*6.283),sin(cCoord.y*6.283))*0.20;
    }

    // ---- Lamp Cavity ON/OFF Calibration (role == 5) ----
    if(role>4.5 && role<5.5){
        // Clear smoked polycarbonate lens over structured cavity; never white out when OFF!
        if(uDetailFlags.y<0.10){
            emission=vec3(0.0);
            rough=0.14;
            metal=0.35;
            coatVal=0.95;
        }else{
            rough=0.12;
            metal=0.25;
            coatVal=0.95;
        }
    }

    if(role>3.5 && role<4.5){
        metal=0.0; coatVal=0.0; rough=0.85-0.18*tex.g;
    }
    float blink=step(0.05,uDriving.y*vLocal.x);
    if(role>9.5){
        base=vec3(0.26,0.065,0.006);
        emission=vec3(3.0,0.72,0.015)*blink;
    }else if(role>4.5 && role<5.5){
        bool tail=uDetailFlags.z>0.5;
        float mainLamp=step(tail?0.65:0.50,vLocal.y);
        if(tail) mainLamp*=step(vLocal.z,-1.5);
        if(tail && uBodyStyle<0.5 && vLocal.z>-1.5) base=vec3(0.018);
        if(tail && uBodyStyle>1.5 && uBodyStyle<2.5)
            mainLamp*=step(length(vec2(abs(vLocal.x)-0.764,vLocal.y-0.817)),0.089);
        if(tail){
            emission*=mainLamp*(1.0+2.6*uDriving.x);
            emission.r+=mainLamp*uDriving.x*(0.14+0.72*tex.r);
        }else{
            float drl=1.0-smoothstep(0.018,0.052,abs(uv.y-0.78+0.15*uv.x));
            emission+=vec3(0.62,0.8,1.0)*drl*mainLamp*uDetailFlags.y;
        }
        float indicator=blink*mainLamp*smoothstep(0.56,0.67,abs(vLocal.x))
                        *(1.0-smoothstep(0.06,0.12,abs(uv.y-0.56)));
        emission=mix(emission,vec3(3.2,0.72,0.012),indicator);
    }
    vec3 N=normalize(vNor);
    if(dot(N,-vPos)<0.0) N=-N; // reflected transforms reverse winding
    vec3 T=vTan.xyz-N*dot(N,vTan.xyz);
    float tLen=length(T);
    T=tLen>0.001?T/tLen:normalize(abs(N.y)<0.9?cross(N,vec3(0.0,1.0,0.0)):cross(N,vec3(1.0,0.0,0.0)));
    vec3 B=cross(N,T)*(sign(vTan.w)*uMirror.x);
    vec3 mapped=texture2D(uNormal,uv).xyz*2.0-1.0;
    float closeUp=1.0-smoothstep(2.0,8.0,length(vPos));
    float drop=0.0;
    if(mode>1.5 && mode<3.5 && uDriving.z>0.5 && uReflectQuality>0.35 && closeUp>0.0){
        vec2 st=vec2(vLocal.x+vLocal.z, vLocal.y+0.45*vLocal.z)*38.0;
        float seed=grain(vec3(floor(st),1.0));
        vec2 offset=fract(st)-0.5+vec2(seed-0.5,fract(seed*7.0)-0.5)*0.46;
        offset.y*=0.82;
        drop=(1.0-smoothstep(0.06,0.21,length(offset)))*smoothstep(0.46,0.76,seed)*closeUp;
        procBump+=offset*drop*3.2;
    }
    mapped.xy=mapped.xy*uNormalScale+procBump;
    N=normalize(mat3(T,B,N)*mapped);
    vec3 V=normalize(-vPos);
    if(uMirror.x<0.0){
        N.y=-N.y;
        V.y=-V.y;
    }
    float nv=max(dot(N,V),0.001);
    if(isNeonWrap){
        float belt=1.0-smoothstep(0.014,0.048,abs(vLocal.y-0.66));
        float sill=1.0-smoothstep(0.014,0.045,abs(vLocal.y-0.28));
        float ridge=(1.0-smoothstep(0.016,0.052,abs(abs(vLocal.x)-0.52)))*step(0.45,vLocal.y);
        float rimGlow=pow(1.0-nv,3.0);
        float neonMask=clamp(rimGlow*0.90+(belt+sill)*0.65+ridge*0.40,0.0,1.35);
        emission+=p2Lin*neonMask*1.55;
    }
    float bend=clamp(abs(vTan.w)-1.0,0.0,1.0);
    float lacquer=0.045+0.105*bend;
    float paintFlake=0.0;
    if(role>0.5 && role<1.5 && uWrapStyle<2.5 && metal<0.92 && coatVal>0.5){
        metal=clamp(metal,0.32,0.57);
        rough=0.235+0.09*bend;
        coatVal*=1.0-0.19*bend;
        base*=mix(0.74,1.0,nv);
        if(closeUp>0.0 && uReflectQuality>0.35){
            float fleck=grain(floor(vLocal.xyz*185.0));
            vec3 key=uShowroomMode>0.5?vec3(0.46,0.80,0.44):normalize(uSun);
            float glint=pow(max(0.0,dot(N,normalize(key+V))),12.0);
            paintFlake=smoothstep(0.90,0.99,fleck)*glint*closeUp*0.13;
        }
    }
    // Suppress subpixel normal-map sparkle on glossy paint and chrome.
    if(uReflectQuality>0.8){
        vec3 dx=dFdx(N), dy=dFdy(N);
        float variance=min(0.12,0.10*(dot(dx,dx)+dot(dy,dy)));
        rough=sqrt(clamp(rough*rough+variance,0.0025,1.0));
        lacquer=sqrt(lacquer*lacquer+variance);
    }
    vec3 F0=mix(vec3(0.04),base,metal);
    float fGraze=fresnel5(1.0-nv);
    vec3 fresnel=F0+(1.0-F0)*fGraze;
    vec3 R=reflect(-V,N);
    float chassis=mix(0.38,1.0,smoothstep(0.02,0.46,vLocal.y));
    float cavity=1.0-0.46*max(-LN.y,0.0)*(1.0-smoothstep(0.15,0.86,vLocal.y));
    if(role>0.5 && role<9.5 && uTint<2.5) panelAO*=chassis*cavity;
    float ao=mix(1.0,orm.r,uMaterial.w)*panelAO;
    vec3 c=vec3(0.0);

    if(uShowroomMode>0.5){
        float a=rough*rough, a2=a*a, k=(rough+1.0)*(rough+1.0)/8.0;
        vec3 L1=normalize(vec3(0.46, 0.80, 0.44));
        vec3 H1=normalize(V+L1);
        float nl1=max(dot(N,L1),0.0), nh1=max(dot(N,H1),0.0);
        vec3 F1=F0+(1.0-F0)*fresnel5(1.0-max(dot(V,H1),0.0));
        float d1=nh1*nh1*(a2-1.0)+1.0;
        float D1=a2/(PI*d1*d1+0.0001);
        float G1=(nv/(nv*(1.0-k)+k))*(nl1/(nl1*(1.0-k)+k));
        vec3 spot1=((1.0-F1)*(1.0-metal)*base/PI+F1*D1*G1/max(4.0*nv*nl1,0.001))*nl1*vec3(2.35, 2.42, 2.58);

        vec3 L2=normalize(vec3(-0.36, 0.84, -0.46));
        vec3 H2=normalize(V+L2);
        float nl2=max(dot(N,L2),0.0), nh2=max(dot(N,H2),0.0);
        vec3 F2=F0+(1.0-F0)*fresnel5(1.0-max(dot(V,H2),0.0));
        float d2=nh2*nh2*(a2-1.0)+1.0;
        float D2=a2/(PI*d2*d2+0.0001);
        float G2=(nv/(nv*(1.0-k)+k))*(nl2/(nl2*(1.0-k)+k));
        vec3 spot2=((1.0-F2)*(1.0-metal)*base/PI+F2*D2*G2/max(4.0*nv*nl2,0.001))*nl2*vec3(1.55, 1.66, 1.88);

        vec3 Lcyan=normalize(vec3(-0.78, 0.22, -0.48));
        vec3 Lwarm=normalize(vec3(0.76, 0.28, -0.42));
        float nlC=max(dot(N,Lcyan),0.0), nlW=max(dot(N,Lwarm),0.0);
        vec3 wallFill=(1.0-metal)*base/PI*(nlC*vec3(0.14, 0.72, 0.98)+nlW*vec3(0.42, 0.34, 0.26));

        vec3 ambient=base*(1.0-metal)*mix(vec3(0.08, 0.10, 0.14), vec3(0.26, 0.30, 0.38), 0.5+0.5*N.y);
        vec3 reflected=evalShowroomEnv(R, rough, uReflectQuality);
        float envScale=mix(0.74, 1.24, uReflectQuality);
        c=(spot1+spot2+wallFill+ambient+reflected*fresnel*(1.0-0.62*rough)*envScale)*ao+emission;

        if(rough>0.65 && metal<0.08 && coatVal<0.05){
            float tireSheen=pow(max(1.0-nv, 0.0001), 2.4)*(0.38+0.62*max(N.y, 0.0));
            c+=vec3(0.068, 0.086, 0.110)*tireSheen*ao;
        }

        if(coatVal>0.01){
            float srCoat=clamp(coatVal*1.16, 0.0, 1.0);
            // Layer 1: deep satin metallic under-reflection; Layer 2: razor-sharp mirror lacquer clearcoat
            vec3 coatEnvSharp=evalShowroomEnv(R, lacquer, uReflectQuality);
            vec3 coatEnvBroad=evalShowroomEnv(R, 0.18, uReflectQuality);
            vec3 coatEnv=mix(coatEnvBroad, coatEnvSharp, mix(0.68, 0.94, fGraze));
            float envLuma=dot(coatEnv, vec3(0.2126, 0.7152, 0.0722));
            vec3 coatRefl=mix(vec3(envLuma), coatEnv, mix(0.56, 0.94, fGraze));
            float fCoat=0.048+0.952*fGraze;
            c*=1.0-0.65*fCoat*coatVal;
            c+=coatRefl*fCoat*srCoat*mix(0.68, 1.16, uReflectQuality)*panelAO;
            float cRough=0.052;
            float ca2=cRough*cRough*cRough*cRough;
            float cd1=nh1*nh1*(ca2-1.0)+1.0;
            float cD1=ca2/(PI*cd1*cd1+0.0001);
            float cd2=nh2*nh2*(ca2-1.0)+1.0;
            float cD2=ca2/(PI*cd2*cd2+0.0001);
            c+=vec3(1.26, 1.30, 1.38)*cD1*fCoat*nl1*srCoat*0.30*panelAO;
            c+=vec3(0.98, 1.14, 1.34)*cD2*fCoat*nl2*srCoat*0.24*panelAO;
        }
        // Polycarbonate lens Fresnel sheen over lit/unlit lamp clusters
        if(role>4.5 && role<5.5){
            vec3 lensRefl=evalShowroomEnv(R, 0.04, uReflectQuality);
            c+=lensRefl*(0.06+0.68*fGraze)*0.55;
        }
    }else{
        vec3 L=normalize(uSun), H=normalize(V+L);
        float nl=max(dot(N,L),0.0), nh=max(dot(N,H),0.0);
        vec3 F=F0+(1.0-F0)*fresnel5(1.0-max(dot(V,H),0.0));
        float a=rough*rough, a2=a*a, d=nh*nh*(a2-1.0)+1.0;
        float D=a2/(PI*d*d+0.0001), k=(rough+1.0)*(rough+1.0)/8.0;
        float G=(nv/(nv*(1.0-k)+k))*(nl/(nl*(1.0-k)+k));
        vec3 direct=((1.0-F)*(1.0-metal)*base/PI+F*D*G/max(4.0*nv*nl,0.001))*nl*vec3(3.35,3.15,2.95);
        vec3 Lfill=normalize(vec3(-0.42,0.62,-0.66));
        float fillNl=max(dot(N,Lfill),0.0);
        vec3 fill=(1.0-metal)*base/PI*fillNl*vec3(0.95,1.08,1.42);
        vec3 reflected=evalNeonEnv(R, rough, uReflectQuality);
        vec3 skyLin=max(srgbToLin(uSky),vec3(0.20,0.23,0.36));
        vec3 ambient=base*(1.0-metal)*mix(vec3(0.24,0.26,0.38),skyLin,0.48+0.28*N.y);
        float envScale=mix(0.52, 1.12, uReflectQuality);
        c=(direct+fill+ambient+reflected*fresnel*(1.0-0.60*rough)*envScale)*ao+emission;

        if(coatVal>0.01){
            vec3 coatEnv=evalNeonEnv(R, lacquer, uReflectQuality);
            float envLuma=dot(coatEnv, vec3(0.2126, 0.7152, 0.0722));
            vec3 coatRefl=mix(vec3(envLuma), coatEnv, mix(0.50, 0.90, fGraze));
            float fCoat=0.044+0.956*fGraze;
            c*=1.0-0.65*fCoat*coatVal;
            c+=coatRefl*fCoat*coatVal*mix(0.52, 0.96, uReflectQuality)*panelAO;
            float cRough=0.078;
            float ca2=cRough*cRough*cRough*cRough;
            float cd=nh*nh*(ca2-1.0)+1.0;
            float cD=ca2/(PI*cd*cd+0.0001);
            c+=vec3(1.18,1.10,1.04)*cD*fCoat*nl*coatVal*0.36*panelAO;
            if(uReflectQuality>0.4){
                vec3 Hfill=normalize(V+Lfill);
                float nh2=max(dot(N,Hfill),0.0);
                float cd2=nh2*nh2*(ca2-1.0)+1.0;
                float cD2=ca2/(PI*cd2*cd2+0.0001);
                c+=vec3(0.58,0.92,1.30)*cD2*fCoat*fillNl*coatVal*0.20*uReflectQuality*panelAO;
            }
        }
    }

    c+=mix(base,vec3(1.0),0.55)*paintFlake*ao;
    float alpha=1.0;
    if(mode>1.5 && mode<2.5){
        float f=0.045+0.955*fGraze;
        vec3 gEnv=uShowroomMode>0.5 ? evalShowroomEnv(R, 0.025, uReflectQuality) : evalNeonEnv(R, 0.045, uReflectQuality);
        vec3 gDark=uShowroomMode>0.5 ? vec3(0.010,0.020,0.030) : vec3(0.018,0.032,0.048);
        vec3 Lspec=uShowroomMode>0.5 ? normalize(vec3(0.46, 0.80, 0.44)) : normalize(uSun);
        float gGlint=pow(max(dot(N, normalize(V+Lspec)), 0.0), 160.0);
        c=mix(gDark, gEnv*(uShowroomMode>0.5 ? 1.24 : 1.32), f*0.88+0.12)+vec3(1.25,1.32,1.42)*gGlint*0.85;
        alpha=clamp(0.32+0.62*f+gGlint*0.28, 0.30, 0.94);
    }else if(mode>2.5 && mode<3.5){
        float f=0.045+0.955*fGraze;
        vec3 gEnv=uShowroomMode>0.5 ? evalShowroomEnv(R, 0.025, uReflectQuality) : evalNeonEnv(R, 0.045, uReflectQuality);
        vec3 Lspec=uShowroomMode>0.5 ? normalize(vec3(0.46, 0.80, 0.44)) : normalize(uSun);
        float gGlint=pow(max(dot(N, normalize(V+Lspec)), 0.0), 160.0);
        if(uBase.a<0.05){
            c=gEnv*(uShowroomMode>0.5 ? 1.22 : 1.34)+vec3(1.2,1.28,1.4)*gGlint*0.7+emission;
            alpha=clamp(f*0.58+gGlint*0.22+length(emission)*0.25,0.04,0.72);
        }else{
            vec3 glassTint=uShowroomMode>0.5
                ? vec3(0.010,0.020,0.030)*mix(vec3(0.42), max(uBase.rgb, vec3(0.20)), 0.35)
                : vec3(0.018,0.034,0.050)*max(uBase.rgb,vec3(0.24));
            c=mix(glassTint, gEnv*(uShowroomMode>0.5 ? 1.26 : 1.32), f*0.79+0.055)+vec3(1.25,1.32,1.42)*gGlint*0.26+emission;
            float baseA=uBase.a*(uBase.a<0.6?0.78:0.96);
            alpha=clamp(baseA+(1.0-baseA)*f*0.78+gGlint*0.22,0.18,0.95);
        }
    }else if(mode>3.5){
        alpha=clamp(tex4.a*uBase.a,0.0,1.0);
    }

    if(uMirror.x<0.0){
        float reflH=max(0.0, uMirror.y-vLocal.w);
        c*=exp(-reflH*0.38);
    }

    if(mode>1.5 && mode<3.5){
        c+=vec3(0.13,0.17,0.21)*(drop+fGraze*0.55);
        if(abs(vLocal.x)>0.84 && vLocal.z>0.28 && vLocal.z<0.95 && LN.z< -0.4){
            c=mix(c,uShowroomMode>0.5 ? evalShowroomEnv(R,0.06,uReflectQuality) : evalNeonEnv(R,0.06,uReflectQuality),0.72);
            alpha=0.96;
        }
    }
    c*=mix(vec3(0.98,1.0,1.035),vec3(1.045,1.01,0.975),uShowroomMode);
    float exposure=uShowroomMode>0.5 ? 0.94 : mix(0.98,0.84,uDriving.z);
    float satBoost=uShowroomMode>0.5 ? 1.02 : 1.04;
    if(uHdr){
        c=clamp(c*exposure,0.0,64.0);
        if(uShowroomMode<0.5){
            float fog=clamp((length(vPos)-uFog.x)/max(uFog.y-uFog.x,1.0),0.0,1.0);
            c=mix(c,srgbToLin(uFogColor),fog*fog);
        }
        gl_FragColor=vec4(c,alpha);
        return;
    }
    c=acesFilmic(c*exposure);
    c=pow(max(c,vec3(0.0001)),vec3(1.0/2.2));
    float luma=dot(c,vec3(0.299,0.587,0.114));
    c=clamp(mix(vec3(luma),c,satBoost),0.0,1.0);
    if(uShowroomMode<0.5){
        float fog=clamp((length(vPos)-uFog.x)/max(uFog.y-uFog.x,1.0),0.0,1.0);
        c=mix(c,uFogColor,fog*fog);
    }
    gl_FragColor=vec4(c,alpha);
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

static bool matchesAny(const char* name, const char* const* list, int count) {
    if (!name) return false;
    for (int i = 0; i < count; i++) {
        if (list[i] && !std::strcmp(name, list[i])) return true;
    }
    return false;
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

CarAsset::PartGroup CarAsset::parsePartGroup(const char* nodeName) {
    if (!nodeName) return PartGroup::Body;
    auto startsWith = [&](const char* prefix) {
        return std::strncmp(nodeName, prefix, std::strlen(prefix)) == 0;
    };
    if (startsWith("wheel_fl")) return PartGroup::WheelFL;
    if (startsWith("wheel_fr")) return PartGroup::WheelFR;
    if (startsWith("wheel_rl")) return PartGroup::WheelRL;
    if (startsWith("wheel_rr")) return PartGroup::WheelRR;
    if (startsWith("door_fl")) return PartGroup::DoorFL;
    if (startsWith("door_fr")) return PartGroup::DoorFR;
    if (startsWith("door_rl")) return PartGroup::DoorRL;
    if (startsWith("door_rr")) return PartGroup::DoorRR;
    if (startsWith("hood")) return PartGroup::Hood;
    if (startsWith("trunk")) return PartGroup::Trunk;
    return PartGroup::Body;
}

static Mat4 pivotRotateX(const float p[3], float rad) {
    return Mat4::mul(Mat4::translate(p[0], p[1], p[2]),
                     Mat4::mul(Mat4::rotX(rad), Mat4::translate(-p[0], -p[1], -p[2])));
}

static Mat4 pivotRotateY(const float p[3], float rad) {
    return Mat4::mul(Mat4::translate(p[0], p[1], p[2]),
                     Mat4::mul(Mat4::rotY(rad), Mat4::translate(-p[0], -p[1], -p[2])));
}

static Mat4 pivotSteerAndRoll(const float p[3], float steerRad, float rollRad) {
    Mat4 rot = Mat4::identity();
    if (fabsf(steerRad) > 1e-4f) rot = Mat4::mul(rot, Mat4::rotY(steerRad));
    if (fabsf(rollRad) > 1e-4f) rot = Mat4::mul(rot, Mat4::rotX(rollRad));
    return Mat4::mul(Mat4::translate(p[0], p[1], p[2]),
                     Mat4::mul(rot, Mat4::translate(-p[0], -p[1], -p[2])));
}

Mat4 CarAsset::groupMatrix(PartGroup grp, const Mat4& root,
                           const CarCustom::VehicleMounts& mounts,
                           const CarCustom::VehicleInteract& inter,
                           float wheelSpin,
                           const CarCustom::InteractState* interact,
                           float wheelSteer) {
    switch (grp) {
        case PartGroup::WheelFL:
            return (fabsf(wheelSpin) > 1e-4f || fabsf(wheelSteer) > 1e-4f)
                ? Mat4::mul(root, pivotSteerAndRoll(mounts.wheelPos[0], wheelSteer, wheelSpin)) : root;
        case PartGroup::WheelFR:
            return (fabsf(wheelSpin) > 1e-4f || fabsf(wheelSteer) > 1e-4f)
                ? Mat4::mul(root, pivotSteerAndRoll(mounts.wheelPos[1], wheelSteer, wheelSpin)) : root;
        case PartGroup::WheelRL:
            return fabsf(wheelSpin) > 1e-4f ? Mat4::mul(root, pivotRotateX(mounts.wheelPos[2], wheelSpin)) : root;
        case PartGroup::WheelRR:
            return fabsf(wheelSpin) > 1e-4f ? Mat4::mul(root, pivotRotateX(mounts.wheelPos[3], wheelSpin)) : root;
        case PartGroup::DoorFL:
            return (interact && interact->doorAnim > 1e-4f)
                ? Mat4::mul(root, pivotRotateY(inter.doorFLPivot, -inter.doorMaxRad * interact->doorAnim))
                : root;
        case PartGroup::DoorFR:
            return (interact && interact->doorAnim > 1e-4f)
                ? Mat4::mul(root, pivotRotateY(inter.doorFRPivot, inter.doorMaxRad * interact->doorAnim))
                : root;
        case PartGroup::DoorRL:
            return (interact && interact->doorAnim > 1e-4f && inter.hasRearDoors)
                ? Mat4::mul(root, pivotRotateY(inter.doorRLPivot, -inter.doorMaxRad * interact->doorAnim))
                : root;
        case PartGroup::DoorRR:
            return (interact && interact->doorAnim > 1e-4f && inter.hasRearDoors)
                ? Mat4::mul(root, pivotRotateY(inter.doorRRPivot, inter.doorMaxRad * interact->doorAnim))
                : root;
        case PartGroup::Hood:
            return (interact && interact->hoodAnim > 1e-4f)
                ? Mat4::mul(root, pivotRotateX(inter.hoodPivot, -inter.hoodMaxRad * interact->hoodAnim))
                : root;
        case PartGroup::Trunk:
            return (interact && interact->trunkAnim > 1e-4f)
                ? Mat4::mul(root, pivotRotateX(inter.trunkPivot, inter.trunkMaxRad * interact->trunkAnim))
                : root;
        default:
            return root;
    }
}

int CarAsset::bodyIndexFromKind(ModelKind kind) {
    if (kind == ModelKind::LynkCo08) return CarCustom::BODY_LYNK08;
    if (kind == ModelKind::Ferrari458) return CarCustom::BODY_FERRARI458;
    if (kind == ModelKind::TeslaModel3) return CarCustom::BODY_MODEL3;
    if (kind == ModelKind::TeslaModelY) return CarCustom::BODY_MODELY;
    return CarCustom::BODY_SU7;
}

void CarAsset::resetState() {
    program = 0;
    whiteTex = 0;
    normalTex = 0;
    plateTex = 0;
    plateQuadVbo = 0;
    plateFrameVbo = 0;
    u = {};
    for (int i = 0; i < CarCustom::BODY_COUNT; i++) {
        headBaseTex[i] = headEmisTex[i] = headNormTex[i] = 0;
        tailBaseTex[i] = tailEmisTex[i] = tailNormTex[i] = 0;
    }
    tireBaseTex = tireNormTex = 0;
    rimBaseTex = rimNormTex = 0;
    brakeBaseTex = brakeNormTex = 0;
    anisoSupported = false;
    hwMaxAniso = 1.f;
    currentAniso = 4.f;
    mipmappedTextures.clear();
    for (auto& v : vehicles) v = {};
    ferrariPreview = {};
    ferrariPreviewAttempted = false;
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

GLuint CarAsset::uploadRgbaTexture(const uint8_t* rgba, int w, int h, bool repeatS, bool repeatT) {
    if (!rgba || w <= 0 || h <= 0) return whiteTex;
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    const bool pot = ((w & (w - 1)) == 0) && ((h & (h - 1)) == 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (pot && repeatS) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (pot && repeatT) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, pot ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (pot) {
        glGenerateMipmap(GL_TEXTURE_2D);
        if (anisoSupported) {
            float an = std::min(currentAniso, hwMaxAniso);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT_VAL, std::max(1.f, an));
        }
        mipmappedTextures.push_back(t);
    }
    ownedTextures.push_back(t);
    return t;
}

void CarAsset::setAnisotropy(float maxAniso) {
    currentAniso = std::max(1.f, maxAniso);
    if (!anisoSupported || !program) return;
    const float clamped = std::max(1.f, std::min(currentAniso, hwMaxAniso));
    for (GLuint tex : mipmappedTextures) {
        if (!tex) continue;
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT_VAL, clamped);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void CarAsset::initProceduralTextures() {
    for (int b = 0; b < CarCustom::BODY_COUNT; b++) {
        ProcTex::TextureTriplet hl = ProcTex::generateHeadlightTextures(b, 256);
        headBaseTex[b] = uploadRgbaTexture(hl.base.data.data(), hl.base.w, hl.base.h, false, false);
        headEmisTex[b] = uploadRgbaTexture(hl.emissive.data.data(), hl.emissive.w, hl.emissive.h, false, false);
        headNormTex[b] = uploadRgbaTexture(hl.normal.data.data(), hl.normal.w, hl.normal.h, false, false);

        ProcTex::TextureTriplet tl = ProcTex::generateTaillightTextures(b, 256);
        tailBaseTex[b] = uploadRgbaTexture(tl.base.data.data(), tl.base.w, tl.base.h, false, false);
        tailEmisTex[b] = uploadRgbaTexture(tl.emissive.data.data(), tl.emissive.w, tl.emissive.h, false, false);
        tailNormTex[b] = uploadRgbaTexture(tl.normal.data.data(), tl.normal.w, tl.normal.h, false, false);
    }
    ProcTex::TexturePair tire = ProcTex::generateTireTextures(512);
    tireBaseTex = uploadRgbaTexture(tire.base.data.data(), tire.base.w, tire.base.h, true, false);
    tireNormTex = uploadRgbaTexture(tire.normal.data.data(), tire.normal.w, tire.normal.h, true, false);

    ProcTex::TexturePair rim = ProcTex::generateRimBrushedTextures(256);
    rimBaseTex = uploadRgbaTexture(rim.base.data.data(), rim.base.w, rim.base.h, false, false);
    rimNormTex = uploadRgbaTexture(rim.normal.data.data(), rim.normal.w, rim.normal.h, false, false);

    ProcTex::TexturePair brake = ProcTex::generateBrakeDiscTextures(256);
    brakeBaseTex = uploadRgbaTexture(brake.base.data.data(), brake.base.w, brake.base.h, false, false);
    brakeNormTex = uploadRgbaTexture(brake.normal.data.data(), brake.normal.w, brake.normal.h, false, false);
    glBindTexture(GL_TEXTURE_2D, 0);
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
    u.hdr = loc("uHdr");
    u.reflectQuality = loc("uReflectQuality");
    u.showroomMode = loc("uShowroomMode");
    u.mirror = loc("uMirror");
    u.bodyStyle = loc("uBodyStyle");
    u.driving = loc("uDriving");
    u.detailFlags = loc("uDetailFlags");
    const char* samplerNames[] = { "uBaseTex", "uORM", "uNormal", "uEmissiveTex", "uCoatTex" };
    for (int i = 0; i < 5; i++) u.samplers[i] = loc(samplerNames[i]);
}

bool CarAsset::load(AAssetManager* assets) {
    resetState();
    if (!assets) return false;

    const char* attrs[] = { "aPos", "aNor", "aUV", "aTan" };
    while (glGetError() != GL_NO_ERROR) {}
    program = Renderer::link(CAR_VS, CAR_FS, attrs, 4);
    if (!program) return false;
    cacheUniforms();

    // Detect optional anisotropic filtering extension
    if (glHasExtension("GL_EXT_texture_filter_anisotropic")) {
        anisoSupported = true;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT_VAL, &hwMaxAniso);
        if (hwMaxAniso < 1.f) hwMaxAniso = 1.f;
    }

    whiteTex = createSolidTexture(255, 255, 255);
    normalTex = createSolidTexture(128, 128, 255);
    initProceduralTextures();
    buildPlateGeometry();

    static const LoadProfile SU7_PROFILE = {
        "models/XiaomiSU7.glb", "XiaomiSU7",
        { "Paint1Mtl", nullptr },
        { "Mesh3Mtl", nullptr, nullptr, nullptr },
        { "Mesh1Mtl", nullptr, nullptr, nullptr },
        { "Mesh62Mtl", "Mesh61Mtl", "Mesh68Mtl", nullptr },
        { "Mesh19Mtl", "Mesh17Mtl", nullptr, nullptr },
        { nullptr, nullptr },
        { "Mesh2Mtl", nullptr },
        { "Mesh16Mtl", "Mesh25Mtl", nullptr, nullptr },
        { "Mesh24Mtl", nullptr, nullptr },
        nullptr,
        ModelKind::XiaomiSU7, PaintMode::ReplaceBase, 4.5f, false
    };
    static const LoadProfile LYNK_PROFILE = {
        "models/LynkCo08.glb", "LynkCo08",
        { "Paint1Mtl", nullptr },
        { "RimMtl", nullptr, nullptr, nullptr },
        { "TireMtl", nullptr, nullptr, nullptr },
        { "HeadlightMtl", nullptr, nullptr, nullptr },
        { "TaillightMtl", nullptr, nullptr, nullptr },
        { "BrakeMtl", nullptr },
        { "CaliperMtl", nullptr },
        { "TrimBlackMtl", nullptr, nullptr, nullptr },
        { "ChromeMtl", nullptr, nullptr },
        nullptr,
        ModelKind::LynkCo08, PaintMode::ReplaceBase, 4.5f, false
    };
    static const LoadProfile FERRARI_RACE_PROFILE = {
        "models/Ferrari458-race.glb", "Ferrari458-race",
        { "Rosso__natural_clearcoat", "Intake__shaded_return" },
        { "Paris__anthracite", "Paris__diamond_cut", "Giallo__wheel_enamel", "Decal__rim_black" },
        { nullptr, "P_Zero__vulcanised_rubber", "Rubber__Pirelli", "Rubber__P_Zero" },
        { "LED_bianco", "Bi-Xenon__glass", "Projector_Glass", nullptr },
        { "Rosso_LED", "LED_core", "Taillight_Glass", nullptr },
        { "CCM__disc", nullptr },
        { "Paris__red_calipers", nullptr },
        { "Anodised_mesh", "Intake__black_oxide", "Vent__dark_nickel", nullptr },
        { "metal_chrome", "Decal__polished_nickel", "Lens__machined_trim" },
        nullptr,
        ModelKind::Ferrari458, PaintMode::ReplaceBase, 4.5f, false
    };
    static const LoadProfile MODEL3_PROFILE = {
        "models/TeslaModel3.glb", "TeslaModel3",
        { "Paint1Mtl", nullptr },
        { "RimMtl", nullptr, nullptr, nullptr },
        { "TireMtl", nullptr, nullptr, nullptr },
        { "HeadlightMtl", nullptr, nullptr, nullptr },
        { "TaillightMtl", nullptr, nullptr, nullptr },
        { "BrakeMtl", nullptr },
        { "CaliperMtl", nullptr },
        { "TrimBlackMtl", nullptr, nullptr, nullptr },
        { "ChromeMtl", nullptr, nullptr },
        nullptr,
        ModelKind::TeslaModel3, PaintMode::ReplaceBase, 4.5f, false
    };
    static const LoadProfile MODELY_PROFILE = {
        "models/TeslaModelY.glb", "TeslaModelY",
        { "Paint1Mtl", nullptr },
        { "RimMtl", nullptr, nullptr, nullptr },
        { "TireMtl", nullptr, nullptr, nullptr },
        { "HeadlightMtl", nullptr, nullptr, nullptr },
        { "TaillightMtl", nullptr, nullptr, nullptr },
        { "BrakeMtl", nullptr },
        { "CaliperMtl", nullptr },
        { "TrimBlackMtl", nullptr, nullptr, nullptr },
        { "ChromeMtl", nullptr, nullptr },
        nullptr,
        ModelKind::TeslaModelY, PaintMode::ReplaceBase, 4.5f, false
    };
    static const LoadProfile TOY_PROFILE = {
        "models/ToyCar.glb", "ToyCar",
        { "ToyCar", nullptr },
        { nullptr, nullptr, nullptr, nullptr },
        { nullptr, nullptr, nullptr, nullptr },
        { nullptr, nullptr, nullptr, nullptr },
        { nullptr, nullptr, nullptr, nullptr },
        { nullptr, nullptr },
        { nullptr, nullptr },
        { nullptr, nullptr, nullptr, nullptr },
        { nullptr, nullptr, nullptr },
        "Fabric",
        ModelKind::ToyCar, PaintMode::GreenMask, 4.5f, false
    };

    const bool su7Ok = loadVehicleProfile(assets, SU7_PROFILE, vehicles[CarCustom::BODY_SU7]);
    const bool lynkOk = loadVehicleProfile(assets, LYNK_PROFILE, vehicles[CarCustom::BODY_LYNK08]);
    const bool ferrariOk = loadVehicleProfile(assets, FERRARI_RACE_PROFILE, vehicles[CarCustom::BODY_FERRARI458]);
    const bool m3Ok = loadVehicleProfile(assets, MODEL3_PROFILE, vehicles[CarCustom::BODY_MODEL3]);
    const bool myOk = loadVehicleProfile(assets, MODELY_PROFILE, vehicles[CarCustom::BODY_MODELY]);
    const bool anyHero = su7Ok || lynkOk || ferrariOk || m3Ok || myOk;
    if (!anyHero) {
        ASSET_LOG("No hero vehicles available; falling back to ToyCar");
        loadVehicleProfile(assets, TOY_PROFILE, fallback);
    }

    if (anyHero) {
        loadSpoilers(assets);
        loadWheelAsset(assets, "models/parts/wheel-rim.glb", "WheelRim", true, nullptr, nullptr, wheels[0]);
        loadWheelAsset(assets, "models/parts/wheel-work-emotion.glb", "WheelWork", false,
                       "Tire_Tire.002_0", "Main_color", wheels[1]);
    }

    ASSET_LOG("garage ready: su7=%d lynk08=%d ferrari=%d model3=%d modely=%d aniso=%d(max=%.1f)",
              vehicles[0].ready, vehicles[1].ready, vehicles[2].ready,
              vehicles[3].ready, vehicles[4].ready,
              anisoSupported ? 1 : 0, hwMaxAniso);
    return ready();
}

bool CarAsset::ensureFerrariPreview(AAssetManager* assets) {
    if (ferrariPreview.ready) return true;
    if (ferrariPreviewAttempted || !assets || !program) return false;
    ferrariPreviewAttempted = true;
    static const LoadProfile FERRARI_PREVIEW_PROFILE = {
        "models/Ferrari458-preview.glb", "Ferrari458-preview",
        { "Rosso__natural_clearcoat", "Intake__shaded_return" },
        { "Paris__anthracite", "Paris__diamond_cut", "Giallo__wheel_enamel", "Decal__rim_black" },
        { nullptr, "P_Zero__vulcanised_rubber", "Rubber__Pirelli", "Rubber__P_Zero" },
        { "LED_bianco", "Bi-Xenon__glass", "Projector_Glass", nullptr },
        { "Rosso_LED", "LED_core", "Taillight_Glass", nullptr },
        { "CCM__disc", nullptr },
        { "Paris__red_calipers", nullptr },
        { "Anodised_mesh", "Intake__black_oxide", "Vent__dark_nickel", nullptr },
        { "metal_chrome", "Decal__polished_nickel", "Lens__machined_trim" },
        nullptr,
        ModelKind::Ferrari458, PaintMode::ReplaceBase, 4.5f, false
    };
    return loadVehicleProfile(assets, FERRARI_PREVIEW_PROFILE, ferrariPreview);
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

        std::vector<unsigned char> processed;
        if (w > 2048 || h > 2048) {
            int maxDim = std::max(w, h);
            int sw = std::max(1, (w * 2048) / maxDim);
            int sh = std::max(1, (h * 2048) / maxDim);
            processed.resize(size_t(sw) * size_t(sh) * 4);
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
                        processed[(size_t(y) * size_t(sw) + size_t(x)) * 4 + size_t(c)] = static_cast<unsigned char>(sum / count);
                    }
                }
            }
            w = sw;
            h = sh;
        } else if (std::max(w, h) <= 256 && std::min(w, h) >= 32) {
            // 2x Catmull-Rom bicubic + mild unsharp upscale so low-res embedded maps stay crisp up close
            int upW = 0, upH = 0;
            ProcTex::upscale2xSharpen(pixels, w, h, processed, upW, upH);
            w = upW;
            h = upH;
        }

        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     processed.empty() ? pixels : processed.data());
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
        if (pot) {
            glGenerateMipmap(GL_TEXTURE_2D);
            if (anisoSupported) {
                float an = std::max(1.f, std::min(currentAniso, hwMaxAniso));
                glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT_VAL, an);
            }
            mipmappedTextures.push_back(t);
        }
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
    // Key by (PartGroup, material pointer) so interactive/wheel parts stay separate from body!
    std::unordered_map<uint64_t, size_t> slotMap;

    auto initPartFromMaterial = [&](const cgltf_material* material, PartGroup group) {
        Part part;
        part.group = group;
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
            part.clearcoat = std::max(0.75f, material->clearcoat.clearcoat_factor);
            part.textures[4] = texture(material->clearcoat.clearcoat_texture, whiteTex);
        }
        if (pbr.base_color_texture.has_transform) {
            std::memcpy(part.uvScale, pbr.base_color_texture.transform.scale, sizeof(part.uvScale));
            std::memcpy(part.uvOffset, pbr.base_color_texture.transform.offset, sizeof(part.uvOffset));
        }

        const int bodyIdx = bodyIndexFromKind(profile.kind);
        const bool isHeroCar = (profile.kind != ModelKind::ToyCar);

        if (matchesAny(material->name, profile.paintMaterials, 2)) {
            part.paintMode = profile.paintMode;
            if (profile.paintMode == PaintMode::ReplaceBase) {
                part.metallic = std::max(part.metallic, 0.26f);
                part.roughness = std::clamp(part.roughness, 0.14f, 0.24f);
                part.clearcoat = std::max(part.clearcoat, 0.90f);
                part.detailRole = DetailRole::BodyPaint;
            }
        }
        if (matchesAny(material->name, profile.rimMaterials, 4)) {
            part.isRim = true;
            part.detailRole = DetailRole::Rim;
            if (part.metallic < 0.30f) part.metallic = 0.86f;
            if (part.roughness < 0.08f) part.roughness = 0.20f;
            else part.roughness = std::clamp(part.roughness, 0.14f, 0.32f);
            part.clearcoat = std::max(part.clearcoat, 0.35f);
            const bool isAccentDecal = material->name &&
                (!std::strcmp(material->name, "Giallo__wheel_enamel") ||
                 !std::strcmp(material->name, "Decal__rim_black"));
            if (isAccentDecal) part.detailRole = DetailRole::General;
            if (isHeroCar && !isAccentDecal && rimBaseTex && rimNormTex) {
                part.textures[0] = rimBaseTex;
                part.textures[2] = rimNormTex;
                part.normalScale = 0.85f;
                part.uvScale[0] = part.uvScale[1] = 1.f;
                part.uvOffset[0] = part.uvOffset[1] = 0.f;
                if (part.base[0] + part.base[1] + part.base[2] < 0.45f) {
                    // Keep dark anthracite rim tinted slightly darker while retaining brushed grain
                    part.base[0] = std::max(part.base[0], 0.24f);
                    part.base[1] = std::max(part.base[1], 0.26f);
                    part.base[2] = std::max(part.base[2], 0.30f);
                } else {
                    part.base[0] = part.base[1] = part.base[2] = 0.92f;
                }
            }
        }
        if (matchesAny(material->name, profile.tireMaterials, 4)) {
            part.isTire = true;
            part.detailRole = DetailRole::Tire;
            part.metallic = 0.f;
            part.roughness = std::clamp(part.roughness < 0.65f ? 0.78f : part.roughness, 0.72f, 0.88f);
            part.clearcoat = 0.f;
            // Apply procedural high-res tire tread + sidewall atlas on primary tire meshes (keep masked decals intact)
            if (isHeroCar && material->alpha_mode != cgltf_alpha_mode_mask && tireBaseTex && tireNormTex) {
                part.textures[0] = tireBaseTex;
                part.textures[2] = tireNormTex;
                part.normalScale = 1.15f;
                part.base[0] = part.base[1] = part.base[2] = 1.f;
                part.uvScale[0] = part.uvScale[1] = 1.f;
                part.uvOffset[0] = part.uvOffset[1] = 0.f;
            }
        }
        if (matchesAny(material->name, profile.brakeDiscMaterials, 2)) {
            part.isBrakeDisc = true;
            part.detailRole = DetailRole::BrakeDisc;
            part.metallic = 0.84f;
            part.roughness = 0.28f;
            part.clearcoat = 0.15f;
            if (isHeroCar && brakeBaseTex && brakeNormTex) {
                part.textures[0] = brakeBaseTex;
                part.textures[2] = brakeNormTex;
                part.normalScale = 1.15f;
                part.base[0] = part.base[1] = part.base[2] = 1.f;
                part.uvScale[0] = part.uvScale[1] = 1.f;
                part.uvOffset[0] = part.uvOffset[1] = 0.f;
            }
        }
        if (matchesAny(material->name, profile.caliperMaterials, 2)) {
            part.isCaliper = true;
            part.detailRole = DetailRole::Caliper;
            part.metallic = 0.28f;
            part.roughness = 0.24f;
            part.clearcoat = 0.80f;
            if (profile.kind == ModelKind::LynkCo08) {
                part.base[0] = 0.78f; part.base[1] = 0.08f; part.base[2] = 0.10f; part.base[3] = 1.f;
            }
        }
        if (matchesAny(material->name, profile.grilleMaterials, 4)) {
            part.isGrille = true;
            part.detailRole = DetailRole::GrilleTrim;
            if (part.roughness < 0.12f) part.roughness = 0.42f;
        }
        if (matchesAny(material->name, profile.chromeMaterials, 3)) {
            part.detailRole = DetailRole::ChromeTrim;
            part.metallic = std::max(part.metallic, 0.92f);
            part.roughness = std::min(part.roughness, 0.15f);
            part.clearcoat = std::max(part.clearcoat, 0.65f);
        }
        if (material->name && !std::strcmp(material->name, "Carbon_Fiber")) {
            part.detailRole = DetailRole::Carbon;
        }
        if (matchesAny(material->name, profile.headlightMaterials, 4)) {
            part.isHeadlight = true;
            part.detailRole = DetailRole::Lamp;
            if (isHeroCar && headBaseTex[bodyIdx] && headEmisTex[bodyIdx] && headNormTex[bodyIdx]) {
                part.textures[0] = headBaseTex[bodyIdx];
                part.textures[2] = headNormTex[bodyIdx];
                part.textures[3] = headEmisTex[bodyIdx];
                part.normalScale = 1.25f;
                part.base[0] = part.base[1] = part.base[2] = 1.f;
                part.base[3] = 1.f;
                part.emissive[0] = 1.15f; part.emissive[1] = 1.18f; part.emissive[2] = 1.25f;
                part.uvScale[0] = part.uvScale[1] = 1.f;
                part.uvOffset[0] = part.uvOffset[1] = 0.f;
                part.useProcLampUV = true;
            } else if (part.emissive[0] + part.emissive[1] + part.emissive[2] < 0.2f) {
                part.emissive[0] = 0.90f; part.emissive[1] = 0.95f; part.emissive[2] = 1.0f;
            }
        }
        if (matchesAny(material->name, profile.taillightMaterials, 4)) {
            part.isTaillight = true;
            part.detailRole = DetailRole::Lamp;
            if (isHeroCar && tailBaseTex[bodyIdx] && tailEmisTex[bodyIdx] && tailNormTex[bodyIdx]) {
                part.textures[0] = tailBaseTex[bodyIdx];
                part.textures[2] = tailNormTex[bodyIdx];
                part.textures[3] = tailEmisTex[bodyIdx];
                part.normalScale = 1.25f;
                part.base[0] = part.base[1] = part.base[2] = 1.f;
                part.base[3] = 1.f;
                part.emissive[0] = 1.30f; part.emissive[1] = 1.05f; part.emissive[2] = 1.00f;
                part.uvScale[0] = part.uvScale[1] = 1.f;
                part.uvOffset[0] = part.uvOffset[1] = 0.f;
                part.useProcLampUV = true;
            } else if (part.emissive[0] + part.emissive[1] + part.emissive[2] < 0.2f) {
                part.emissive[0] = 1.15f; part.emissive[1] = 0.08f; part.emissive[2] = 0.08f;
            }
        }

        // SU7's Mesh4 carries the original embossed sidewall texture.
        const char* name = material->name ? material->name : "";
        if (profile.kind == ModelKind::XiaomiSU7 && !std::strcmp(name, "Mesh4Mtl")) {
            part.detailRole = DetailRole::Tire;
            part.metallic = 0.f;
            part.roughness = 0.81f;
        }
        if (!std::strcmp(name, "Turn_Signal_LED") || !std::strcmp(name, "Amber_repeater"))
            part.detailRole = DetailRole::Indicator;
        if (!std::strcmp(name, "01__Wheel_cap")) part.isRim = true;
        if (profile.kind == ModelKind::TeslaModelY && !std::strcmp(name, "RimMtl")) {
            part.base[0] = 0.115f; part.base[1] = 0.128f; part.base[2] = 0.15f;
        }
        // Reprojected UVs cannot sample the source mesh's packed ORM atlas.
        if (part.useProcLampUV || part.textures[0] == rimBaseTex ||
            part.textures[0] == tireBaseTex || part.textures[0] == brakeBaseTex) {
            part.textures[1] = whiteTex;
            part.hasAO = false;
        }
        part.alphaCutoff = material->alpha_cutoff;
        if (part.useProcLampUV) {
            // Procedural lamp cavity parts render opaque with smoked lens clearcoat over internal LEDs
            part.transparent = false;
            part.alphaStyle = AlphaStyle::Opaque;
        } else if (material->has_transmission && material->transmission.transmission_factor > 0.f) {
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
        const PartGroup grp = parsePartGroup(data->nodes[n].name);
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
            if (count == 0 || count > 1500000 || count % 3) {
                cgltf_free(data);
                return false;
            }

            const uintptr_t matKey = reinterpret_cast<uintptr_t>(primitive.material);
            const uint64_t slotKey = (uint64_t(matKey) << 8) ^ uint64_t(grp);
            size_t slot = 0;
            auto it = slotMap.find(slotKey);
            if (it == slotMap.end()) {
                slot = builders.size();
                slotMap[slotKey] = slot;
                PartBuilder pb;
                pb.part = initPartFromMaterial(primitive.material, grp);
                builders.push_back(std::move(pb));
            } else {
                slot = it->second;
            }

            // The original simplified SUV cabin boxes protrude through the
            // sloping windows. Match only their known top corners, leaving the
            // hood and cargo liners in the same primitive untouched.
            const bool lynk = profile.kind == ModelKind::LynkCo08;
            const bool modelY = profile.kind == ModelKind::TeslaModelY;
            const char* mat = primitive.material ? primitive.material->name : nullptr;
            const bool cabin = grp == PartGroup::Body && mat &&
                ((lynk && !std::strcmp(mat, "TrimBlackMtl")) ||
                 (modelY && !std::strcmp(mat, "InteriorDarkMtl")));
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
                if (cabin && fabsf(fabsf(px)-(lynk?0.68f:0.66f)) < 0.001f &&
                    fabsf(py-(lynk?1.32f:1.24f)) < 0.001f &&
                    fabsf(pz-(pz<0.f ? (lynk?-1.12f:-1.25f) : (lynk?0.85f:0.92f))) < 0.001f) {
                    py = lynk ? 0.94f : 0.91f;
                    px *= 0.94f;
                }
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

    if (profile.kind == ModelKind::LynkCo08 || profile.kind == ModelKind::TeslaModelY) {
        // Tapered, reclined seat backs and headrests in a single static batch.
        PartBuilder seats;
        seats.part = initPartFromMaterial(nullptr, PartGroup::Body);
        seats.part.base[0] = 0.035f; seats.part.base[1] = 0.041f; seats.part.base[2] = 0.05f;
        seats.part.metallic = 0.f;
        seats.part.roughness = 0.78f;
        auto cushion = [&](float x, float y, float z, float w, float h, float depth) {
            for (int j = 0; j < 8; ++j) {
                for (int i = 0; i < 12; ++i) {
                    for (int corner : {0, 2, 1, 1, 2, 3}) {
                        float a = PI_F * (i + (corner & 1)) / 6.f;
                        float b = PI_F * ((j + (corner >> 1)) / 8.f - 0.5f);
                        float t = sinf(b), radius = sqrtf(std::max(0.f,cosf(b)));
                        float nx = cosf(a)*radius/w, ny = t*t*t/h, nz = sinf(a)*radius/depth;
                        ny += 0.18f*nz;
                        float inv = 1.f/sqrtf(nx*nx+ny*ny+nz*nz);
                        seats.vertices.insert(seats.vertices.end(), {
                            x+w*cosf(a)*radius*(1.f-0.09f*t), y+h*t, z+depth*sinf(a)*radius-0.18f*h*t,
                            nx*inv,ny*inv,nz*inv,0.f,0.f,1.f,0.f,0.f,1.f});
                    }
                }
            }
        };
        for (float x : {-0.36f,0.36f}) {
            for (float z : {-0.91f,-0.05f}) {
                const float y = (profile.kind == ModelKind::LynkCo08 ? 1.03f : 1.00f) - (z< -0.5f ? 0.05f : 0.f);
                cushion(x,y,z,0.226f,0.20f,0.093f);
                cushion(x,y+0.245f,z-0.033f,0.131f,0.104f,0.076f);
            }
        }
        builders.push_back(std::move(seats));
    }
    const CarCustom::VehicleMounts mounts = CarCustom::vehicleMounts(bodyIndexFromKind(profile.kind));
    auto wheelCenterForVert = [&](PartGroup grp, float px, float py, float pz, float wc[3]) {
        int idx = -1;
        if (grp == PartGroup::WheelFL) idx = 0;
        else if (grp == PartGroup::WheelFR) idx = 1;
        else if (grp == PartGroup::WheelRL) idx = 2;
        else if (grp == PartGroup::WheelRR) idx = 3;
        if (idx >= 0) {
            wc[0] = mounts.wheelPos[idx][0]; wc[1] = mounts.wheelPos[idx][1]; wc[2] = mounts.wheelPos[idx][2];
            return;
        }
        float bestD2 = 1e20f;
        int bestI = 0;
        for (int w = 0; w < 4; w++) {
            float dx = px - mounts.wheelPos[w][0];
            float dy = py - mounts.wheelPos[w][1];
            float dz = pz - mounts.wheelPos[w][2];
            float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < bestD2) { bestD2 = d2; bestI = w; }
        }
        wc[0] = mounts.wheelPos[bestI][0]; wc[1] = mounts.wheelPos[bestI][1]; wc[2] = mounts.wheelPos[bestI][2];
    };

    for (auto& pb : builders) {
        if (pb.vertices.empty()) continue;
        const size_t vCount = pb.vertices.size() / 12;
        bool regenTangents = false;

        if (pb.part.useProcLampUV && pb.part.isHeadlight) {
            // Symmetric per-side headlamp cavity projection: u runs inner->outer, v runs bottom->top
            const bool isTesla = (profile.kind == ModelKind::TeslaModel3 || profile.kind == ModelKind::TeslaModelY);
            const float mainMinCutY = (profile.kind == ModelKind::TeslaModelY) ? 0.60f : 0.56f;
            float minAX = 1e9f, maxAX = -1e9f, minY = 1e9f, maxY = -1e9f, minZ = 1e9f, maxZ = -1e9f;
            float fogMinAX = 1e9f, fogMaxAX = -1e9f, fogMinY = 1e9f, fogMaxY = -1e9f;
            for (size_t i = 0; i < vCount; i++) {
                float* v = pb.vertices.data() + i * 12;
                float ax = fabsf(v[0]);
                if (isTesla && v[1] <= mainMinCutY) {
                    fogMinAX = std::min(fogMinAX, ax); fogMaxAX = std::max(fogMaxAX, ax);
                    fogMinY = std::min(fogMinY, v[1]); fogMaxY = std::max(fogMaxY, v[1]);
                    continue;
                }
                minAX = std::min(minAX, ax); maxAX = std::max(maxAX, ax);
                minY = std::min(minY, v[1]); maxY = std::max(maxY, v[1]);
                minZ = std::min(minZ, v[2]); maxZ = std::max(maxZ, v[2]);
            }
            if (minAX > maxAX) {
                minAX = 0.45f; maxAX = 0.80f; minY = 0.60f; maxY = 0.85f; minZ = 1.65f; maxZ = 2.12f;
            }
            const float spanAX = std::max(0.05f, maxAX - minAX);
            const float spanY = std::max(0.04f, maxY - minY);
            const float spanZ = std::max(0.04f, maxZ - minZ);
            const float fogSpanAX = std::max(0.05f, fogMaxAX - fogMinAX);
            const float fogSpanY = std::max(0.03f, fogMaxY - fogMinY);
            for (size_t i = 0; i < vCount; i++) {
                float* v = pb.vertices.data() + i * 12;
                if (isTesla && v[1] <= mainMinCutY) {
                    // Map lower bumper fog lamps cleanly onto the bright LED optical band without distorting main headlamps
                    v[6] = clampf(0.22f + 0.56f * ((fabsf(v[0]) - fogMinAX) / fogSpanAX), 0.15f, 0.85f);
                    v[7] = clampf(0.40f + 0.20f * ((v[1] - fogMinY) / fogSpanY), 0.35f, 0.62f);
                    continue;
                }
                float uProj = clampf((fabsf(v[0]) - minAX) / spanAX, 0.f, 1.f);
                float vProj = clampf((v[1] - minY) / spanY, 0.f, 1.f);
                if (profile.kind == ModelKind::Ferrari458 && spanZ > spanY * 1.4f) {
                    // Swept Ferrari headlamp runs backward along -Z as it rises
                    float zProj = clampf((maxZ - v[2]) / spanZ, 0.f, 1.f);
                    vProj = clampf(vProj * 0.65f + zProj * 0.35f, 0.f, 1.f);
                }
                v[6] = uProj;
                v[7] = vProj;
            }
            regenTangents = true;
        } else if (pb.part.useProcLampUV && pb.part.isTaillight) {
            if (profile.kind == ModelKind::Ferrari458) {
                // The shared lens material also covers side reflectors. Fit the
                // two LED circles to the actual emitters across both LODs.
                const float cAX = 0.764f, cY = 0.817f, rad = 0.076f;
                for (size_t i = 0; i < vCount; i++) {
                    float* v = pb.vertices.data() + i * 12;
                    v[6] = clampf(0.5f + (fabsf(v[0]) - cAX) / (2.f * rad), 0.f, 1.f);
                    v[7] = clampf(0.5f + (v[1] - cY) / (2.f * rad), 0.f, 1.f);
                }
            } else if (profile.kind == ModelKind::TeslaModel3 || profile.kind == ModelKind::TeslaModelY) {
                // Separate left & right C-shaped wrap-around taillights: u runs inner->outer [0..1], v bottom->top
                float minAX = 1e9f, maxAX = -1e9f, minY = 1e9f, maxY = -1e9f;
                for (size_t i = 0; i < vCount; i++) {
                    float* v = pb.vertices.data() + i * 12;
                    float ax = fabsf(v[0]);
                    if (v[1] > 0.72f) {
                        minAX = std::min(minAX, ax); maxAX = std::max(maxAX, ax);
                        minY = std::min(minY, v[1]); maxY = std::max(maxY, v[1]);
                    }
                }
                if (minAX > maxAX) {
                    minAX = 0.34f; maxAX = 0.76f; minY = 0.80f; maxY = 1.06f;
                }
                const float spanAX = std::max(0.12f, maxAX - minAX);
                const float spanY = std::max(0.06f, maxY - minY);
                for (size_t i = 0; i < vCount; i++) {
                    float* v = pb.vertices.data() + i * 12;
                    v[6] = clampf((fabsf(v[0]) - minAX) / spanAX, 0.f, 1.f);
                    v[7] = clampf((v[1] - minY) / spanY, 0.f, 1.f);
                }
            } else {
                // SU7 Star-Ring & Lynk 08 Energy-Crystal full-width rear bar
                const float spanX = std::max(0.20f, pb.phi[0] - pb.plo[0]);
                const bool su7 = profile.kind == ModelKind::XiaomiSU7;
                const float lampBottom = su7 ? 0.69f : 0.967f;
                const float spanY = su7 ? 0.11f : 0.107f;
                for (size_t i = 0; i < vCount; i++) {
                    float* v = pb.vertices.data() + i * 12;
                    v[6] = clampf((v[0] - pb.plo[0]) / spanX, 0.f, 1.f);
                    v[7] = clampf((v[1] - lampBottom) / spanY, 0.f, 1.f);
                }
            }
            regenTangents = true;
        } else if (pb.part.isTire && pb.part.textures[0] == tireBaseTex) {
            // Cylindrical tread (v in [0,0.49]) + radial sidewall (v in [0.51,1.0]) UV atlas
            const float rimR = mounts.rimDiam * 0.48f;
            const float tireR = mounts.wheelRadius;
            const float halfW = std::max(0.10f, mounts.rimWidth * 0.56f);
            for (size_t i = 0; i < vCount; i++) {
                float* v = pb.vertices.data() + i * 12;
                float wc[3];
                wheelCenterForVert(pb.part.group, v[0], v[1], v[2], wc);
                float dx = v[0] - wc[0], dy = v[1] - wc[1], dz = v[2] - wc[2];
                float ang = (atan2f(dy, dz) + PI_F) / (2.f * PI_F);
                float r = sqrtf(dy * dy + dz * dz);
                // Keep all three corners on the same atlas island. Unwrap
                // around the first corner before interpolating across the seam.
                const float* tri = v - (i % 3) * 12;
                float start = (atan2f(tri[1]-wc[1], tri[2]-wc[2]) + PI_F) / (2.f*PI_F);
                ang -= roundf(ang - start);
                if (fabsf(tri[3])+fabsf(tri[15])+fabsf(tri[27]) < 1.86f) {
                    v[6] = ang;
                    v[7] = clampf(0.25f + dx / (4.f * halfW), 0.01f, 0.49f);
                } else {
                    float rn = clampf((r - rimR) / std::max(0.03f, tireR - rimR), 0.f, 1.f);
                    v[6] = wc[0] > 0.f ? 1.f - ang : ang;
                    v[7] = clampf(0.51f + rn * 0.48f, 0.51f, 0.99f);
                }
            }
            regenTangents = true;
        } else if (pb.part.isRim && pb.part.textures[0] == rimBaseTex) {
            const float rimR = std::max(0.20f, mounts.rimDiam * 0.52f);
            for (size_t i = 0; i < vCount; i++) {
                float* v = pb.vertices.data() + i * 12;
                float wc[3];
                wheelCenterForVert(pb.part.group, v[0], v[1], v[2], wc);
                float dy = v[1] - wc[1], dz = v[2] - wc[2];
                v[6] = clampf(0.5f + dz / (2.f * rimR), 0.f, 1.f);
                v[7] = clampf(0.5f + dy / (2.f * rimR), 0.f, 1.f);
            }
            regenTangents = true;
        } else if (pb.part.isBrakeDisc && pb.part.textures[0] == brakeBaseTex) {
            const float discR = std::max(0.14f, mounts.rimDiam * 0.36f);
            for (size_t i = 0; i < vCount; i++) {
                float* v = pb.vertices.data() + i * 12;
                float wc[3];
                wheelCenterForVert(pb.part.group, v[0], v[1], v[2], wc);
                float dy = v[1] - wc[1], dz = v[2] - wc[2];
                v[6] = clampf(0.5f + dz / (2.f * discR), 0.f, 1.f);
                v[7] = clampf(0.5f + dy / (2.f * discR), 0.f, 1.f);
            }
            regenTangents = true;
        }

        if (regenTangents) {
            generateTangents(pb.vertices.data(), vCount);
        }

        // Some simplified panels have duplicate vertices at UV islands. Weld
        // only compatible shading normals within a part, never across shutlines.
        if (pb.part.detailRole == DetailRole::BodyPaint) {
            struct Cluster { float reference[3], sum[3]; };
            std::unordered_multimap<uint64_t, Cluster> clusters;
            std::vector<Cluster*> smoothing(vCount);
            for (size_t i = 0; i < vCount; ++i) {
                const float* v = pb.vertices.data() + i*12;
                uint64_t key = 0;
                for (int k = 0; k < 3; ++k)
                    key = (key << 16) | uint16_t(lroundf(v[k]*10000.f));
                const float* n = v + 3;
                auto range = clusters.equal_range(key);
                for (auto it = range.first; it != range.second; ++it) {
                    const float* axis = it->second.reference;
                    if (axis[0]*n[0]+axis[1]*n[1]+axis[2]*n[2] > 0.966f) {
                        smoothing[i] = &it->second;
                        break;
                    }
                }
                if (!smoothing[i])
                    smoothing[i] = &clusters.emplace(key, Cluster{{n[0],n[1],n[2]}, {}})->second;
                for (int k = 0; k < 3; ++k) smoothing[i]->sum[k] += n[k];
            }
            for (size_t i = 0; i < vCount; ++i) {
                const float* n = smoothing[i]->sum;
                float len = sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
                if (len > 1e-6f)
                    for (int k = 0; k < 3; ++k) pb.vertices[i*12+3+k] = n[k]/len;
            }
        }
        // Preserve split normals at hard edges. Estimate continuous curvature
        // only along triangle edges, packing magnitude alongside tangent sign.
        if (pb.part.detailRole == DetailRole::BodyPaint) {
            for (size_t i = 0; i < vCount; i += 3) {
                float* tri = pb.vertices.data() + i * 12;
                float turn = 0.f, span = 0.f;
                for (int j = 0; j < 3; ++j) {
                    const float* a = tri + j * 12;
                    const float* b = tri + ((j + 1) % 3) * 12;
                    for (int k = 0; k < 3; ++k) {
                        turn += (a[k+3]-b[k+3]) * (a[k+3]-b[k+3]);
                        span += (a[k]-b[k]) * (a[k]-b[k]);
                    }
                }
                float bend = sqrtf(turn / (span + 0.0001f));
                for (int j = 0; j < 3; ++j)
                    tri[j*12+11] = copysignf(1.f + bend / (bend + 4.f), tri[j*12+11]);
            }
        }
        pb.part.count = GLsizei(vCount);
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

size_t CarAsset::bakeGlbIntoMeshBatch(AAssetManager* assets, const char* assetPath,
                                      const Mat4& xform, MeshBatch& out,
                                      float scaleX, float scaleY, float scaleZ) {
    if (!assets || !assetPath) return 0;
    std::vector<unsigned char> bytes;
    if (!readAssetBytes(assets, assetPath, bytes)) return 0;
    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &data) != cgltf_result_success) return 0;
    if (cgltf_load_buffers(&options, data, nullptr) != cgltf_result_success) {
        cgltf_free(data);
        return 0;
    }

    // Center X/Z and ground Y=0 of the Kenney prop before applying user scale + world xform
    float lo[3] = { 1e20f, 1e20f, 1e20f }, hi[3] = { -1e20f, -1e20f, -1e20f };
    for (size_t n = 0; n < data->nodes_count; n++) {
        if (!data->nodes[n].mesh) continue;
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
    const float cx = (lo[0] + hi[0]) * 0.5f;
    const float cy = lo[1];
    const float cz = (lo[2] + hi[2]) * 0.5f;

    size_t trisAdded = 0;
    for (size_t n = 0; n < data->nodes_count; n++) {
        if (!data->nodes[n].mesh) continue;
        float m[16];
        cgltf_node_transform_world(&data->nodes[n], m);
        auto mesh = data->nodes[n].mesh;
        for (size_t k = 0; k < mesh->primitives_count; k++) {
            auto& prim = mesh->primitives[k];
            auto pos = findAttr(prim, cgltf_attribute_type_position);
            auto nor = findAttr(prim, cgltf_attribute_type_normal);
            if (prim.type != cgltf_primitive_type_triangles || !pos) continue;
            size_t count = prim.indices ? prim.indices->count : pos->count;
            if (count == 0 || count % 3) continue;

            // Convert PBR linear baseColorFactor to vibrant sRGB vertex color for MeshBatch
            Color c = { 0.85f, 0.88f, 0.94f, 1.f };
            if (prim.material) {
                const float* bf = prim.material->pbr_metallic_roughness.base_color_factor;
                c.r = clampf(powf(std::max(bf[0], 0.0001f), 1.f / 2.2f), 0.08f, 1.f);
                c.g = clampf(powf(std::max(bf[1], 0.0001f), 1.f / 2.2f), 0.08f, 1.f);
                c.b = clampf(powf(std::max(bf[2], 0.0001f), 1.f / 2.2f), 0.08f, 1.f);
                // Bright yellow/red/white light materials get emissive boost in MeshBatch (alpha < 1)
                const char* mn = prim.material->name ? prim.material->name : "";
                if (std::strstr(mn, "light") || std::strstr(mn, "Light") || std::strstr(mn, "glow") || std::strstr(mn, "redLight")) {
                    c.a = 0.08f; // strong self-illumination in MeshBatch shader
                }
            }

            for (size_t i = 0; i < count; i += 3) {
                float vp[3][3], vn[3][3];
                for (int v = 0; v < 3; v++) {
                    size_t idx = prim.indices ? cgltf_accessor_read_index(prim.indices, i + v) : (i + v);
                    float p[3], N[3] = { 0.f, 1.f, 0.f }, wp[3], wn[3];
                    cgltf_accessor_read_float(pos, idx, p, 3);
                    if (nor) cgltf_accessor_read_float(nor, idx, N, 3);
                    transformVec3(m, p, wp, true);
                    transformVec3(m, N, wn, false);
                    float lx = (wp[0] - cx) * scaleX;
                    float ly = (wp[1] - cy) * scaleY;
                    float lz = (wp[2] - cz) * scaleZ;
                    vp[v][0] = xform.m[0] * lx + xform.m[4] * ly + xform.m[8] * lz + xform.m[12];
                    vp[v][1] = xform.m[1] * lx + xform.m[5] * ly + xform.m[9] * lz + xform.m[13];
                    vp[v][2] = xform.m[2] * lx + xform.m[6] * ly + xform.m[10] * lz + xform.m[14];
                    float nx = xform.m[0] * wn[0] + xform.m[4] * wn[1] + xform.m[8] * wn[2];
                    float ny = xform.m[1] * wn[0] + xform.m[5] * wn[1] + xform.m[9] * wn[2];
                    float nz = xform.m[2] * wn[0] + xform.m[6] * wn[1] + xform.m[10] * wn[2];
                    float nl = sqrtf(nx * nx + ny * ny + nz * nz);
                    if (nl < 1e-6f) { nx = 0.f; ny = 1.f; nz = 0.f; } else { nx /= nl; ny /= nl; nz /= nl; }
                    vn[v][0] = nx; vn[v][1] = ny; vn[v][2] = nz;
                }
                for (int v = 0; v < 3; v++) {
                    out.vert(vp[v][0], vp[v][1], vp[v][2], vn[v][0], vn[v][1], vn[v][2], c);
                }
                trisAdded++;
            }
        }
    }
    cgltf_free(data);
    return trisAdded;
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

    static const char* SPOILER_NODES[4][2] = {
        { "Cube.001_Material1_0", nullptr },
        { "Cube.002_Material1_0", "Cube.011_Material2_0" },
        { "Cube.007_Material1_0", "Cube.016_Material2_0" },
        { "Cube.009_Material1_0", "Cube.018_Material2_0" },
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
                    part.paintMode = PaintMode::ReplaceBase;
                    part.metallic = 0.22f;
                    part.roughness = 0.20f;
                    part.clearcoat = 0.85f;
                } else {
                    part.detailRole = DetailRole::Carbon;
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

    auto mapAxis = [&](const float in[3], float o[3]) {
        if (swapZToX) {
            o[0] = in[2]; o[1] = in[1]; o[2] = -in[0];
        } else {
            o[0] = in[0]; o[1] = in[1]; o[2] = in[2];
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
                // Radial face UVs centered on hub for brushed alloy + center hub cap + lug bolts
                float uRim = clampf(0.5f + pz, 0.f, 1.f);
                float vRim = clampf(0.5f + py, 0.f, 1.f);
                float row[12] = { px, py, pz, mn[0], mn[1], mn[2], uRim, vRim, 1.f, 0.f, 0.f, 1.f };
                verts.insert(verts.end(), row, row + 12);
            }
            generateTangents(verts.data(), count);

            Part part;
            for (int i = 0; i < 5; i++) part.textures[i] = (i == 2) ? normalTex : whiteTex;
            part.detailRole = DetailRole::Rim;
            const char* mname = (prim.material && prim.material->name) ? prim.material->name : "";
            const bool shouldTint = (tintMatName == nullptr) || (!std::strcmp(mname, tintMatName));
            if (shouldTint) {
                part.paintMode = PaintMode::WheelTint;
                part.metallic = 0.88f;
                part.roughness = 0.21f;
                part.clearcoat = 0.48f;
                if (rimBaseTex && rimNormTex) {
                    part.textures[0] = rimBaseTex;
                    part.textures[2] = rimNormTex;
                    part.normalScale = 0.85f;
                }
            } else if (prim.material) {
                std::memcpy(part.base, prim.material->pbr_metallic_roughness.base_color_factor, sizeof(part.base));
                part.metallic = std::max(0.45f, prim.material->pbr_metallic_roughness.metallic_factor);
                part.roughness = std::max(0.14f, prim.material->pbr_metallic_roughness.roughness_factor);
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
    const float quadVerts[6 * 12] = {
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
    if (pot) {
        glGenerateMipmap(GL_TEXTURE_2D);
        if (anisoSupported) {
            float an = std::max(1.f, std::min(currentAniso, hwMaxAniso));
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT_VAL, an);
        }
        if (std::find(mipmappedTextures.begin(), mipmappedTextures.end(), plateTex) == mipmappedTextures.end()) {
            mipmappedTextures.push_back(plateTex);
        }
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool CarAsset::hasModel(int bodyModel) const {
    if (bodyModel >= 0 && bodyModel < CarCustom::BODY_COUNT) return vehicles[bodyModel].ready;
    return false;
}

const CarAsset::MeshBundle* CarAsset::resolveBundle(int bodyModel, bool usePreviewModel) const {
    const int idx = CarCustom::clampInt(bodyModel, 0, CarCustom::BODY_COUNT - 1);
    if (idx == CarCustom::BODY_FERRARI458 && usePreviewModel && ferrariPreview.ready) {
        return &ferrariPreview;
    }
    if (vehicles[idx].ready) return &vehicles[idx];
    for (int i = 0; i < CarCustom::BODY_COUNT; i++) {
        if (vehicles[i].ready) return &vehicles[i];
    }
    if (fallback.ready) return &fallback;
    return nullptr;
}

CarAsset::ModelKind CarAsset::resolvedKind(int bodyModel) const {
    const MeshBundle* b = resolveBundle(bodyModel, false);
    return b ? b->kind : ModelKind::None;
}

// Use the race LOD even in the showroom. Preserve wheel and opening-panel transforms.
void CarAsset::castShadow(const Renderer& r, const Mat4& root, int model, float spin, float steer,
                          const CarCustom::InteractState* interact) const {
    const MeshBundle* bundle = resolveBundle(model, false);
    if (!bundle) return;
    int body = bodyIndexFromKind(bundle->kind);
    const auto mounts = CarCustom::vehicleMounts(body);
    const auto hinges = CarCustom::vehicleInteract(body);
    for (const auto& part : bundle->parts) {
        if (part.transparent) continue;
        Mat4 transform = part.group == PartGroup::Body ? root :
            groupMatrix(part.group, root, mounts, hinges, spin, interact, steer);
        r.castShadow(part.vbo, part.count, 48, transform);
    }
}

void CarAsset::drawPartList(const std::vector<Part>& list, const Mat4& root, int wrapMode,
                            bool hideOriginalRim, bool tintOriginalRim, bool isSpoiler,
                            const CarCustom::VehicleMounts* mounts,
                            const CarCustom::VehicleInteract* inter,
                            float wheelSpin,
                            const CarCustom::InteractState* interact,
                            float wheelSteer) const {
    PartGroup lastGrp = PartGroup::Body;
    bool rootSet = false;
    const bool lightsOff = (interact != nullptr && !interact->lightsOn);

    for (const auto& p : list) {
        if (p.transparent) continue;
        if (p.isRim && hideOriginalRim) continue;

        if (!rootSet || p.group != lastGrp) {
            if (mounts && inter && p.group != PartGroup::Body) {
                Mat4 m = groupMatrix(p.group, root, *mounts, *inter, wheelSpin, interact, wheelSteer);
                glUniformMatrix4fv(u.root, 1, GL_FALSE, m.m);
            } else {
                glUniformMatrix4fv(u.root, 1, GL_FALSE, root.m);
            }
            lastGrp = p.group;
            rootSet = true;
        }

        float tintMode = float(int(p.paintMode));
        float metallic = p.metallic;
        float roughness = p.roughness;
        if (p.detailRole == DetailRole::Rim && tintOriginalRim) {
            tintMode = float(int(PaintMode::WheelTint));
            metallic = std::max(metallic, 0.80f);
            roughness = std::min(roughness, 0.28f);
        }

        float ws = float(wrapMode);
        if (isSpoiler && wrapMode == CarCustom::WRAP_GRADIENT) ws = 0.f;

        float em[3] = { p.emissive[0], p.emissive[1], p.emissive[2] };
        float lightsState = lightsOff ? 0.0f : (interact ? 1.55f : 1.15f);
        if (p.isHeadlight || p.isTaillight) {
            const float lightScale = lightsOff ? 0.0f : (interact ? 1.60f : 1.15f);
            em[0] *= lightScale; em[1] *= lightScale; em[2] *= lightScale;
        }

        glUniform1f(u.wrapStyle, ws);
        glUniform4fv(u.base, 1, p.base);
        glUniform3fv(u.emissive, 1, em);
        glUniform4f(u.material, metallic, roughness, p.clearcoat, p.hasAO ? 1.f : 0.f);
        glUniform4f(u.uv, p.uvScale[0], p.uvScale[1], p.uvOffset[0], p.uvOffset[1]);
        glUniform1f(u.normalScale, p.normalScale);
        glUniform1f(u.tint, tintMode);
        glUniform2f(u.alphaMode, float(int(p.alphaStyle)), p.alphaCutoff);
        if (u.detailFlags >= 0) {
            glUniform4f(u.detailFlags, float(int(p.detailRole)), lightsState, p.isTaillight ? 1.f : 0.f, 0.f);
        }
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
    if (u.detailFlags >= 0) glUniform4f(u.detailFlags, 0.f, 1.f, 0.f, 0.f);

    glUniform4f(u.base, 0.04f, 0.06f, 0.10f, 1.f);
    glUniform3f(u.emissive, 0.005f, 0.008f, 0.012f);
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

    glUniform4f(u.base, 0.85f, 0.85f, 0.85f, 1.f);
    glUniform3f(u.emissive, 0.24f, 0.24f, 0.24f);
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

void CarAsset::draw(const Renderer& r, const Mat4& root, int bodyModel, Color paint,
                    bool glassPass, float wheelSpin, float reflectQuality) const {
    CarCustom::Config cfg{};
    cfg.bodyModel = bodyModel;
    uint32_t R = uint32_t(clampf(paint.r, 0.f, 1.f) * 255.f + 0.5f);
    uint32_t G = uint32_t(clampf(paint.g, 0.f, 1.f) * 255.f + 0.5f);
    uint32_t B = uint32_t(clampf(paint.b, 0.f, 1.f) * 255.f + 0.5f);
    cfg.paintRgb = (R << 16) | (G << 8) | B;
    draw(r, root, cfg, wheelSpin, false, glassPass, nullptr, false, reflectQuality);
}

void CarAsset::draw(const Renderer& r, const Mat4& root, const CarCustom::Config& rawCfg,
                    float wheelSpin, bool showPlate, bool glassPass,
                    const CarCustom::InteractState* interact,
                    bool usePreviewModel,
                    float reflectQuality,
                    bool showroomMode,
                    float mirrorFlip,
                    float mirrorPlaneY,
                    float spoilerPopScale,
                    float wheelPopScale,
                    float wheelSteer, float brake, float signal, bool rain) const {
    if (!ready()) return;
    const CarCustom::Config cfg = CarCustom::sanitize(rawCfg);
    const MeshBundle* bundle = resolveBundle(cfg.bodyModel, usePreviewModel);
    if (!bundle) return;

    int activeBody = bodyIndexFromKind(bundle->kind);
    const bool supportsParts = (bundle->kind != ModelKind::None && bundle->kind != ModelKind::ToyCar);
    const CarCustom::VehicleMounts mounts = CarCustom::vehicleMounts(activeBody);
    const CarCustom::VehicleInteract inter = CarCustom::vehicleInteract(activeBody);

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

    glUniform1i(u.hdr, r.targets.hdr);
    glUniformMatrix4fv(u.vp, 1, GL_FALSE, r.viewProj.m);
    glUniform3fv(u.cam, 1, r.camPos);
    glUniform3f(u.driving, clampf(brake, 0.f, 1.f), signal, rain ? 1.f : 0.f);
    glUniform3fv(u.sun, 1, r.sunDir);
    glUniform3f(u.sky, r.skyMid.r, r.skyMid.g, r.skyMid.b);
    glUniform3f(u.horizon, r.skyHorizon.r, r.skyHorizon.g, r.skyHorizon.b);
    glUniform3f(u.fogColor, r.fogColor.r, r.fogColor.g, r.fogColor.b);
    glUniform2f(u.fog, r.fogStart, r.fogEnd);
    glUniform3f(u.paint, paint.r, paint.g, paint.b);
    glUniform3f(u.paint2, paint2.r, paint2.g, paint2.b);
    glUniform3f(u.wheelTint, wheelCol.r, wheelCol.g, wheelCol.b);
    if (u.reflectQuality >= 0) glUniform1f(u.reflectQuality, clampf(reflectQuality, 0.f, 1.f));
    if (u.showroomMode >= 0) glUniform1f(u.showroomMode, showroomMode ? 1.f : 0.f);
    if (u.mirror >= 0) glUniform2f(u.mirror, mirrorFlip < 0.f ? -1.f : 1.f, mirrorPlaneY);
    if (u.bodyStyle >= 0) glUniform1f(u.bodyStyle, float(activeBody));
    for (int i = 0; i < 5; i++) glUniform1i(u.samplers[i], i);

    if (!glassPass) {
        const bool customWheel = supportsParts && cfg.wheelStyle > 0 && wheels[cfg.wheelStyle - 1].ready;
        const bool tintStockRim = !customWheel && cfg.wheelColor != CarCustom::WHEEL_COL_SILVER;
        drawPartList(bundle->parts, root, cfg.wrapStyle, customWheel, tintStockRim, false,
                     &mounts, &inter, wheelSpin, interact, wheelSteer);

        if (supportsParts) {
            // 1. Aftermarket Spoiler (follows trunk/liftgate lid on SU7 & Lynk & Co 08 when trunk opens!)
            if (cfg.spoilerStyle > 0 && spoilers[cfg.spoilerStyle - 1].ready) {
                const float styleScale = (cfg.spoilerStyle == CarCustom::SPOILER_GT) ? 0.88f : 1.0f;
                const float sw = mounts.spoilerWidth * styleScale * clampf(spoilerPopScale, 0.5f, 1.25f);
                Mat4 spoilerBase = root;
                if (activeBody != CarCustom::BODY_FERRARI458
                        && interact && interact->trunkAnim > 1e-4f) {
                    spoilerBase = groupMatrix(PartGroup::Trunk, root, mounts, inter, 0.f, interact);
                }
                Mat4 sRoot = Mat4::mul(
                    spoilerBase,
                    Mat4::mul(
                        Mat4::translate(mounts.spoilerPos[0], mounts.spoilerPos[1], mounts.spoilerPos[2]),
                        Mat4::mul(Mat4::rotX(mounts.spoilerPitchRad), Mat4::scale(sw, sw, sw))));
                if (cfg.wrapStyle == CarCustom::WRAP_GRADIENT) {
                    glUniform3f(u.paint, paint2.r, paint2.g, paint2.b);
                }
                drawPartList(spoilers[cfg.spoilerStyle - 1].parts, sRoot, cfg.wrapStyle, false, false, true,
                             nullptr, nullptr, 0.f, nullptr);
                if (cfg.wrapStyle == CarCustom::WRAP_GRADIENT) {
                    glUniform3f(u.paint, paint.r, paint.g, paint.b);
                }
            }

            // 2. Aftermarket Rims (4 wheels, keeping factory tires & brake discs/calipers intact)
            if (customWheel) {
                const MeshBundle& wMesh = wheels[cfg.wheelStyle - 1];
                const float wp = clampf(wheelPopScale, 0.5f, 1.25f);
                for (int w = 0; w < 4; w++) {
                    const float wx = mounts.wheelPos[w][0];
                    const float wy = mounts.wheelPos[w][1];
                    const float wz = mounts.wheelPos[w][2];
                    const bool isLeft = (wx > 0.f);
                    const bool isFront = (w < 2);
                    Mat4 local = Mat4::translate(wx, wy, wz);
                    if (isFront && fabsf(wheelSteer) > 1e-4f) local = Mat4::mul(local, Mat4::rotY(wheelSteer));
                    if (!isLeft) local = Mat4::mul(local, Mat4::rotY(PI_F));
                    local = Mat4::mul(local, Mat4::rotX(isLeft ? wheelSpin : -wheelSpin));
                    local = Mat4::mul(local, Mat4::scale(mounts.rimWidth * wp, mounts.rimDiam * wp, mounts.rimDiam * wp));
                    Mat4 wRoot = Mat4::mul(root, local);
                    drawPartList(wMesh.parts, wRoot, 0, false, false, false,
                                 nullptr, nullptr, 0.f, nullptr);
                }
            }

            // 3. Rear 3D License Plate (follows trunk/hatchback on Model 3 & Model Y where plate sits on lid)
            if (showPlate && plateTex != 0) {
                Mat4 plateBase = root;
                if ((activeBody == CarCustom::BODY_MODEL3 || activeBody == CarCustom::BODY_MODELY)
                        && interact && interact->trunkAnim > 1e-4f) {
                    plateBase = groupMatrix(PartGroup::Trunk, root, mounts, inter, 0.f, interact);
                }
                drawPlate(plateBase, mounts);
            }
        }
    } else {
        glUniform1f(u.wrapStyle, 0.f);
        struct TransparentOrder { size_t index; float dist2; };
        TransparentOrder order[64];
        size_t count = 0;
        const bool lightsOff = (interact != nullptr && !interact->lightsOn);

        auto drawTransparent = [&](const Part& p) {
            if (p.group != PartGroup::Body) {
                Mat4 m = groupMatrix(p.group, root, mounts, inter, wheelSpin, interact, wheelSteer);
                glUniformMatrix4fv(u.root, 1, GL_FALSE, m.m);
            } else {
                glUniformMatrix4fv(u.root, 1, GL_FALSE, root.m);
            }
            float em[3] = { p.emissive[0], p.emissive[1], p.emissive[2] };
            float lightsState = lightsOff ? 0.0f : (interact ? 1.55f : 1.15f);
            if (p.isHeadlight || p.isTaillight) {
                const float lightScale = lightsOff ? 0.0f : (interact ? 1.60f : 1.15f);
                em[0] *= lightScale; em[1] *= lightScale; em[2] *= lightScale;
            }
            glUniform4fv(u.base, 1, p.base);
            glUniform3fv(u.emissive, 1, em);
            glUniform4f(u.material, p.metallic, p.roughness, p.clearcoat, p.hasAO ? 1.f : 0.f);
            glUniform4f(u.uv, p.uvScale[0], p.uvScale[1], p.uvOffset[0], p.uvOffset[1]);
            glUniform1f(u.normalScale, p.normalScale);
            glUniform1f(u.tint, float(int(p.paintMode)));
            glUniform2f(u.alphaMode, float(int(p.alphaStyle)), p.alphaCutoff);
            if (u.detailFlags >= 0) {
                glUniform4f(u.detailFlags, float(int(p.detailRole)), lightsState, p.isTaillight ? 1.f : 0.f, 0.f);
            }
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
            const Mat4 pose = groupMatrix(bundle->parts[i].group, root, mounts, inter, wheelSpin, interact, wheelSteer);
            const float wx = pose.m[0] * lx + pose.m[4] * ly + pose.m[8] * lz + pose.m[12];
            const float wy = pose.m[1] * lx + pose.m[5] * ly + pose.m[9] * lz + pose.m[13];
            const float wz = pose.m[2] * lx + pose.m[6] * ly + pose.m[10] * lz + pose.m[14];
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
