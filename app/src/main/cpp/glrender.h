// APEX CIRCUIT — 3D rendering helpers on OpenGL ES 3.0.
// Two drawing paths share one small shader set:
//   * MeshBatch : real 3D geometry (position, normal, per-vertex colour) lit by
//                 a sun + sky hemisphere light, projected by a perspective camera.
//   * Batch     : screen-space HUD / text quads (pixel coordinates).
#pragma once
#include "scene_targets.h"
#include <android/log.h>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <cstdint>

static const float PI_F = 3.14159265358979f;
static inline bool glHasExtension(const char* wanted) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const char* ext = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
        if (ext && std::strcmp(ext, wanted) == 0) return true;
    }
    return false;
}

struct Color { float r, g, b, a; };
static inline Color col(uint32_t hex, float a = 1.f) {
    return { float((hex >> 16) & 255) / 255.f, float((hex >> 8) & 255) / 255.f, float(hex & 255) / 255.f, a };
}
static inline Color colMix(Color x, Color y, float t) {
    return { x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t };
}
static inline Color colMul(Color c, float k) { return { c.r * k, c.g * k, c.b * k, c.a }; }
static inline Color colA(Color c, float a) { c.a = a; return c; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
// Emissive colour for 3D world MeshBatch: alpha stores (1 - emissive), so 1 = lit, 0 = full self-lit.
static inline Color colEmissive(uint32_t hex, float strength = 1.f) {
    return col(hex, 1.f - clampf(strength, 0.f, 1.f));
}
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float smoothstepf(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// ---------------------------------------------------------------------------
// 4x4 matrices (column-major, like OpenGL)
// ---------------------------------------------------------------------------
struct Mat4 {
    float m[16];
    static Mat4 identity() {
        Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f; return r;
    }
    static Mat4 perspective(float fovyDeg, float aspect, float zn, float zf) {
        Mat4 r{}; float f = 1.f / tanf(fovyDeg * 0.5f * PI_F / 180.f);
        r.m[0] = f / aspect; r.m[5] = f;
        r.m[10] = (zf + zn) / (zn - zf); r.m[11] = -1.f;
        r.m[14] = 2.f * zf * zn / (zn - zf);
        return r;
    }
    static Mat4 lookAt(float ex, float ey, float ez, float tx, float ty, float tz, float ux, float uy, float uz) {
        float fx = tx - ex, fy = ty - ey, fz = tz - ez;
        float fl = sqrtf(fx * fx + fy * fy + fz * fz); if (fl < 1e-6f) fl = 1.f;
        fx /= fl; fy /= fl; fz /= fl;
        float sx = fy * uz - fz * uy, sy = fz * ux - fx * uz, sz = fx * uy - fy * ux;
        float sl = sqrtf(sx * sx + sy * sy + sz * sz); if (sl < 1e-6f) sl = 1.f;
        sx /= sl; sy /= sl; sz /= sl;
        float ux2 = sy * fz - sz * fy, uy2 = sz * fx - sx * fz, uz2 = sx * fy - sy * fx;
        Mat4 r{};
        r.m[0] = sx; r.m[4] = sy; r.m[8] = sz; r.m[12] = -(sx * ex + sy * ey + sz * ez);
        r.m[1] = ux2; r.m[5] = uy2; r.m[9] = uz2; r.m[13] = -(ux2 * ex + uy2 * ey + uz2 * ez);
        r.m[2] = -fx; r.m[6] = -fy; r.m[10] = -fz; r.m[14] = (fx * ex + fy * ey + fz * ez);
        r.m[3] = 0; r.m[7] = 0; r.m[11] = 0; r.m[15] = 1.f;
        return r;
    }
    static Mat4 mul(const Mat4& a, const Mat4& b) {
        Mat4 r{};
        for (int c = 0; c < 4; c++)
            for (int row = 0; row < 4; row++) {
                float s = 0;
                for (int k = 0; k < 4; k++) s += a.m[k * 4 + row] * b.m[c * 4 + k];
                r.m[c * 4 + row] = s;
            }
        return r;
    }
    static Mat4 translate(float x, float y, float z) {
        Mat4 r = identity(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r;
    }
    static Mat4 scale(float x, float y, float z) {
        Mat4 r = identity(); r.m[0] = x; r.m[5] = y; r.m[10] = z; return r;
    }
    // rotation about +Y by angle a (radians); positive turns +Z toward +X
    static Mat4 rotY(float a) {
        Mat4 r = identity(); float c = cosf(a), s = sinf(a);
        r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r;
    }
    static Mat4 rotX(float a) {
        Mat4 r = identity(); float c = cosf(a), s = sinf(a);
        r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r;
    }
    static Mat4 rotZ(float a) {
        Mat4 r = identity(); float c = cosf(a), s = sinf(a);
        r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r;
    }
};

// ---------------------------------------------------------------------------
// 3D mesh batch: interleaved position(3) normal(3) colour(4) = 10 floats/vertex
// ---------------------------------------------------------------------------
struct MeshBatch {
    std::vector<float> v;
    void clear() { v.clear(); }
    void reserve(size_t verts) { v.reserve(verts * 10); }
    bool empty() const { return v.empty(); }

    inline void vert(float x, float y, float z, float nx, float ny, float nz, Color c) {
        v.push_back(x); v.push_back(y); v.push_back(z);
        v.push_back(nx); v.push_back(ny); v.push_back(nz);
        v.push_back(c.r); v.push_back(c.g); v.push_back(c.b); v.push_back(c.a);
    }
    inline void tri(float ax, float ay, float az, float bx, float by, float bz,
                    float cx, float cy, float cz, float nx, float ny, float nz, Color c) {
        vert(ax, ay, az, nx, ny, nz, c);
        vert(bx, by, bz, nx, ny, nz, c);
        vert(cx, cy, cz, nx, ny, nz, c);
    }
    // flat-shaded quad from 4 corners (a,b,c,d around the perimeter)
    inline void quad3(const float* a, const float* b, const float* c, const float* d, Color cc) {
        float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
        float vx = d[0] - a[0], vy = d[1] - a[1], vz = d[2] - a[2];
        float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        float l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-7f) l = 1.f;
        nx /= l; ny /= l; nz /= l;
        tri(a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2], nx, ny, nz, cc);
        tri(a[0], a[1], a[2], c[0], c[1], c[2], d[0], d[1], d[2], nx, ny, nz, cc);
    }
    // smooth-shaded quad: per-vertex normals (a,b,c,d around the perimeter)
    inline void quadN(const float* a, const float* na, const float* b, const float* nb,
                      const float* c, const float* nc, const float* d, const float* nd, Color cc) {
        vert(a[0], a[1], a[2], na[0], na[1], na[2], cc);
        vert(b[0], b[1], b[2], nb[0], nb[1], nb[2], cc);
        vert(c[0], c[1], c[2], nc[0], nc[1], nc[2], cc);
        vert(a[0], a[1], a[2], na[0], na[1], na[2], cc);
        vert(c[0], c[1], c[2], nc[0], nc[1], nc[2], cc);
        vert(d[0], d[1], d[2], nd[0], nd[1], nd[2], cc);
    }
    // axis-aligned box in local space, transformed by `xform`
    void box(const Mat4& xf, float x0, float y0, float z0, float x1, float y1, float z1, Color c) {
        float p[8][3];
        const float xs[2] = { x0, x1 }, ys[2] = { y0, y1 }, zs[2] = { z0, z1 };
        for (int i = 0; i < 8; i++) {
            float lx = xs[i & 1], ly = ys[(i >> 1) & 1], lz = zs[(i >> 2) & 1];
            p[i][0] = xf.m[0] * lx + xf.m[4] * ly + xf.m[8] * lz + xf.m[12];
            p[i][1] = xf.m[1] * lx + xf.m[5] * ly + xf.m[9] * lz + xf.m[13];
            p[i][2] = xf.m[2] * lx + xf.m[6] * ly + xf.m[10] * lz + xf.m[14];
        }
        // index bits: bit0=x, bit1=y, bit2=z
        quad3(p[0], p[1], p[3], p[2], c); // z0 face
        quad3(p[4], p[6], p[7], p[5], c); // z1 face
        quad3(p[0], p[4], p[5], p[1], c); // y0 face
        quad3(p[2], p[3], p[7], p[6], c); // y1 face
        quad3(p[0], p[2], p[6], p[4], c); // x0 face
        quad3(p[1], p[5], p[7], p[3], c); // x1 face
    }
    // 5-face grounded box (omits y0 bottom face) with optional distinct roof colour
    void boxNoBottom(const Mat4& xf, float x0, float y0, float z0, float x1, float y1, float z1,
                     Color wallCol, Color roofCol) {
        float p[8][3];
        const float xs[2] = { x0, x1 }, ys[2] = { y0, y1 }, zs[2] = { z0, z1 };
        for (int i = 0; i < 8; i++) {
            float lx = xs[i & 1], ly = ys[(i >> 1) & 1], lz = zs[(i >> 2) & 1];
            p[i][0] = xf.m[0] * lx + xf.m[4] * ly + xf.m[8] * lz + xf.m[12];
            p[i][1] = xf.m[1] * lx + xf.m[5] * ly + xf.m[9] * lz + xf.m[13];
            p[i][2] = xf.m[2] * lx + xf.m[6] * ly + xf.m[10] * lz + xf.m[14];
        }
        quad3(p[0], p[1], p[3], p[2], wallCol); // z0 face
        quad3(p[4], p[6], p[7], p[5], wallCol); // z1 face
        quad3(p[2], p[3], p[7], p[6], roofCol); // y1 roof
        quad3(p[0], p[2], p[6], p[4], wallCol); // x0 face
        quad3(p[1], p[5], p[7], p[3], wallCol); // x1 face
    }
};

// ---------------------------------------------------------------------------
// Screen-space 2D batch for HUD/text (pixel coordinates, y down)
// ---------------------------------------------------------------------------
struct Batch {
    std::vector<float> v; // x, y, r, g, b, a
    void clear() { v.clear(); }
    void reserve(size_t verts) { v.reserve(verts * 6); }
    bool empty() const { return v.empty(); }
    inline void vert(float x, float y, Color c) {
        v.push_back(x); v.push_back(y);
        v.push_back(c.r); v.push_back(c.g); v.push_back(c.b); v.push_back(c.a);
    }
    inline void tri(float x0, float y0, float x1, float y1, float x2, float y2, Color c) {
        vert(x0, y0, c); vert(x1, y1, c); vert(x2, y2, c);
    }
    inline void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Color c) {
        tri(x0, y0, x1, y1, x2, y2, c);
        tri(x0, y0, x2, y2, x3, y3, c);
    }
    inline void rect(float x, float y, float w, float h, Color c) {
        quad(x, y, x + w, y, x + w, y + h, x, y + h, c);
    }
    inline void rectGradV(float x, float y, float w, float h, Color top, Color bot) {
        vert(x, y, top); vert(x + w, y, top); vert(x + w, y + h, bot);
        vert(x, y, top); vert(x + w, y + h, bot); vert(x, y + h, bot);
    }
    inline void circle(float cx, float cy, float r, Color c, int seg = 18) {
        if (r <= 0.01f) return;
        float step = 2.f * PI_F / seg;
        for (int i = 0; i < seg; i++) {
            float a0 = step * i, a1 = step * (i + 1);
            tri(cx, cy, cx + cosf(a0) * r, cy + sinf(a0) * r, cx + cosf(a1) * r, cy + sinf(a1) * r, c);
        }
    }
    inline void line(float x0, float y0, float x1, float y1, float thick, Color c) {
        float dx = x1 - x0, dy = y1 - y0;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 0.001f) return;
        float nx = -dy / len * thick * 0.5f, ny = dx / len * thick * 0.5f;
        quad(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
    }
};

// ---------------------------------------------------------------------------
// Renderer: owns shaders for the 3D lit pass, the 2D pass and the sky pass.
// ---------------------------------------------------------------------------
class Renderer {
public:
    int W = 0, H = 0;
    bool ready = false;

    // 3D lit (static VBO uploaded once + dynamic VBO for fallback cars)
    GLuint meshProg = 0, meshVbo = 0, staticVbo = 0;
    size_t staticVertCount = 0;
    GLint mPos = -1, mNor = -1, mCol = -1, mMVP = -1, mModel = -1, mCam = -1, mFog = -1, mSun = -1;
    // 3D additive FX (nitro exhaust cones, brake light flares, sparks, boost pads)
    GLuint fxProg = 0, fxVbo = 0, alphaFxVbo = 0, mirrorFxVbo = 0;
    GLint fxPos = -1, fxCol = -1, fxMVP = -1;
    // 3D luxury workshop showroom pass (per-pixel lit walls/pillars/turntable/polished floor)
    GLuint showroomProg = 0;
    GLuint showroomOpaqueVbo = 0, showroomFloorVbo = 0, showroomMirrorVbo = 0;
    size_t showroomOpaqueCount = 0, showroomFloorCount = 0, showroomMirrorCount = 0;
    GLint srPos = -1, srNor = -1, srCol = -1;
    GLint srMVP = -1, srModel = -1, srCam = -1, srFloorParams = -1, srMirror = -1, srQuality = -1;
    // 2D
    GLuint flatProg = 0, flatVbo = 0;
    GLint fPos = -1, fCol = -1, fRes = -1;
    // sky
    GLuint skyProg = 0, skyVbo = 0;
    GLint sPos = -1, sInvVP = -1, sSunDir = -1, sTime = -1, sCam = -1;
    GLint sFwd = -1, sTanY = -1, sAspect = -1, sZenith = -1, sMid = -1, sHorizon = -1;
    // FXAA post-processing FBO (quality-controlled: 0=off, 1=standard FXAA, 2=high FXAA + micro-sharpen)
    GLuint fxaaProg = 0;
    GLint fxaaTex = -1, fxaaInvRes = -1, fxaaMode = -1, fxaaGlow = -1, fxaaHdr = -1, fxaaBloom = -1;
    GLuint bloomProg = 0, shadowProg = 0;
    GLint bloomStep = -1, lightModel = -1, fxHdr = -1, sHdr = -1;
    bool halfFloat = false;
    SceneTargets targets;
    Mat4 lightVP = Mat4::identity();
    struct Lighting {
        GLint hdr, light, map, enabled;
        void cache(GLuint p) {
            hdr = glGetUniformLocation(p, "uHdr");
            light = glGetUniformLocation(p, "uLight");
            map = glGetUniformLocation(p, "uShadow");
            enabled = glGetUniformLocation(p, "uShadows");
        }
        void bind(const Renderer& r) const {
            glUniform1i(hdr, r.targets.hdr);
            glUniformMatrix4fv(light, 1, GL_FALSE, r.lightVP.m);
            glUniform1i(map, 6);
            glUniform1i(enabled, r.targets.shadow != 0);
        }
    } worldLighting{}, studioLighting{};
    static constexpr const char* LIGHTING = R"(
        uniform bool uHdr, uShadows;
        uniform highp mat4 uLight;
        uniform highp sampler2DShadow uShadow;
        highp float visibility(highp vec3 world) {
            if (!uShadows) return 1.0;
            highp vec3 p = (uLight*vec4(world,1.0)).xyz*0.5+0.5;
            highp float edge = max(abs(p.x-0.5),abs(p.y-0.5));
            if (edge >= 0.5 || p.z <= 0.0 || p.z >= 1.0) return 1.0;
            p.z -= 0.00015;
            return 1.0-0.45*(1.0-texture(uShadow,p))*(1.0-smoothstep(0.44,0.5,edge));
        }
    )";

    MeshBatch mesh;
    MeshBatch fxMesh;
    MeshBatch alphaFxMesh;
    MeshBatch mirrorFxMesh;
    Batch ui;

    Mat4 viewProj;
    float camPos[3] = { 0, 1, 0 };
    float camRight[3] = { 1, 0, 0 }, camUp[3] = { 0, 1, 0 }, camFwd[3] = { 0, 0, 1 };
    float camTanY = 0.6f, camAspect = 1.7f;
    float sunDir[3] = { 0.42f, 0.36f, 0.50f };
    Color sunColor = col(0xFF9C78);
    Color fogColor = col(0x1D1B30);
    Color skyZenith = col(0x0B0E24), skyMid = col(0x1D1E42), skyHorizon = col(0xC25A62);
    float fogStart = 95.f, fogEnd = 360.f;
    float skyTime = 0.f;

    static GLuint compile(GLenum type, const char* src) {
        // Keep shader bodies readable while compiling them as GLSL ES 3.00.
        std::string code = "#version 300 es\n";
        code += src;
        auto replaceAll = [&code](const char* from, const char* to) {
            size_t at = 0, length = std::strlen(from);
            while ((at = code.find(from, at)) != std::string::npos) {
                code.replace(at, length, to);
                at += std::strlen(to);
            }
        };
        replaceAll("attribute ", "in ");
        replaceAll("varying ", type == GL_VERTEX_SHADER ? "out " : "in ");
        replaceAll("texture2D(", "texture(");
        if (type == GL_FRAGMENT_SHADER) {
            replaceAll("gl_FragColor", "nrFragColor");
            // Explicit output precision lets the declaration stay outside
            // driver-specific GL_FRAGMENT_PRECISION_HIGH conditionals.
            code.insert(code.find('\n') + 1, "out highp vec4 nrFragColor;\n");
        }
        GLuint s = glCreateShader(type);
        const char* source = code.c_str();
        glShaderSource(s, 1, &source, nullptr);
        glCompileShader(s);
        GLint compiled = GL_FALSE;
        glGetShaderiv(s, GL_COMPILE_STATUS, &compiled);
        if (compiled != GL_TRUE) {
            char log[2048]{};
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            __android_log_print(ANDROID_LOG_ERROR, "NeonRushGL", "GLSL ES 3.00 compile failed: %s", log);
        }
        return s;
    }
    static GLuint link(const char* vs, const char* fs, const char* const* attribs, int nAttribs) {
        GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
        GLuint p = glCreateProgram();
        glAttachShader(p, v); glAttachShader(p, f);
        for (int i = 0; i < nAttribs; i++) glBindAttribLocation(p, i, attribs[i]);
        glLinkProgram(p);
        glDeleteShader(v); glDeleteShader(f);
        GLint linked = GL_FALSE;
        glGetProgramiv(p, GL_LINK_STATUS, &linked);
        if (!linked) {
            char log[2048]{};
            glGetProgramInfoLog(p, sizeof(log), nullptr, log);
            __android_log_print(ANDROID_LOG_ERROR, "NeonRushGL", "Link failed: %s", log);
            glDeleteProgram(p);
            return 0;
        }
        return p;
    }

    void init() {
        ready = false;
        // ---- 3D lit pass (bright high-saturation neon-arcade lighting + alpha-encoded emissive) ----
        static const char* MVS =
            "attribute vec3 aPos; attribute vec3 aNor; attribute vec4 aCol;\n"
            "uniform mat4 uMVP; uniform mat4 uModel; uniform vec3 uCam; uniform vec2 uFog;\n"
            "varying vec3 vCol; varying float vFog; varying highp vec3 vPoint; varying float vEmit;\n"
            "void main(){\n"
            "  vec4 wp = uModel * vec4(aPos, 1.0);\n"
            "  gl_Position = uMVP * wp;\n"
            "  vec3 N = normalize((uModel * vec4(aNor, 0.0)).xyz);\n"
            "  float d = max(dot(N, normalize(vec3(0.42, 0.68, 0.48))), 0.0);\n"
            "  float backFill = max(dot(N, normalize(vec3(-0.48, 0.46, -0.52))), 0.0);\n"
            "  float sky = 0.5 + 0.5 * N.y;\n"
            "  vec3 ambient = mix(vec3(0.46, 0.48, 0.68), vec3(0.68, 0.66, 0.90), sky);\n"
            "  vec3 direct = vec3(0.84, 0.76, 0.84) * d + vec3(0.24, 0.40, 0.62) * backFill;\n"
            "  vec3 lit = aCol.rgb * (ambient + direct);\n"
            "  float emissive = 1.0 - clamp(aCol.a, 0.0, 1.0);\n"
            "  vPoint = wp.xyz; vEmit = emissive; vCol = mix(lit, aCol.rgb * 1.18, emissive);\n"
            "  float dist = length(wp.xyz - uCam);\n"
            "  float rawFog = clamp((dist - uFog.x) / max(1.0, uFog.y - uFog.x), 0.0, 1.0);\n"
            "  vFog = rawFog * (1.0 - 0.45 * emissive);\n"
            "}\n";
        static const char* MFS =
            "precision mediump float; varying vec3 vCol; varying float vFog; varying highp vec3 vPoint; varying float vEmit;\n"
            "uniform vec3 uFogColor;\n"
            "void main(){\n"
            "  vec3 c = vCol * mix(visibility(vPoint), 1.0, vEmit);\n"
            "  if(uHdr){ vec3 lin = pow(max(c,vec3(0.0)),vec3(2.2))*(0.55+1.4*vEmit);\n"
            "    gl_FragColor=vec4(mix(lin,pow(uFogColor,vec3(2.2)),vFog*vFog),1.0); return; }\n"
            "  c = (c * (2.20 * c + 0.05)) / (c * (2.10 * c + 0.52) + 0.14);\n"
            "  float luma = dot(c, vec3(0.299, 0.587, 0.114));\n"
            "  vec3 sat = mix(vec3(luma), c, 1.20);\n"
            "  c = mix(clamp(sat, 0.0, 1.0), uFogColor, vFog * vFog);\n"
            "  gl_FragColor = vec4(c, 1.0);\n"
            "}\n";
        const char* mAttribs[] = { "aPos", "aNor", "aCol" };
        meshProg = link(MVS, (std::string(LIGHTING)+MFS).c_str(), mAttribs, 3);
        if (!meshProg) return;
        worldLighting.cache(meshProg);
        mPos = glGetAttribLocation(meshProg, "aPos");
        mNor = glGetAttribLocation(meshProg, "aNor");
        mCol = glGetAttribLocation(meshProg, "aCol");
        mMVP = glGetUniformLocation(meshProg, "uMVP");
        mModel = glGetUniformLocation(meshProg, "uModel");
        mCam = glGetUniformLocation(meshProg, "uCam");
        mFog = glGetUniformLocation(meshProg, "uFog");
        mSun = glGetUniformLocation(meshProg, "uFogColor");
        glGenBuffers(1, &meshVbo);
        glGenBuffers(1, &staticVbo);
        staticVertCount = 0;
        mesh.reserve(16000);

        // ---- 3D FX pass (additive nitro/sparks/boost-pads + alpha shadows/smoke/skids) ----
        static const char* FXVS =
            "attribute vec3 aPos; attribute vec4 aCol;\n"
            "uniform mat4 uMVP;\n"
            "varying vec4 vCol;\n"
            "void main(){ gl_Position = uMVP * vec4(aPos, 1.0); vCol = aCol; }\n";
        static const char* FXFS =
            "precision mediump float; varying vec4 vCol;\n"
            "uniform bool uHdr; void main(){ gl_FragColor = uHdr ? vec4(pow(max(vCol.rgb,vec3(0.0)),vec3(2.2)),vCol.a) : vCol; }\n";
        const char* fxAttribs[] = { "aPos", "aCol" };
        fxProg = link(FXVS, FXFS, fxAttribs, 2);
        if (!fxProg) return;
        fxHdr = glGetUniformLocation(fxProg, "uHdr");
        fxPos = glGetAttribLocation(fxProg, "aPos");
        fxCol = glGetAttribLocation(fxProg, "aCol");
        fxMVP = glGetUniformLocation(fxProg, "uMVP");
        glGenBuffers(1, &fxVbo);
        glGenBuffers(1, &alphaFxVbo);
        glGenBuffers(1, &mirrorFxVbo);
        fxMesh.reserve(6000);
        alphaFxMesh.reserve(6000);
        mirrorFxMesh.reserve(1024);

        // ---- 3D luxury workshop showroom pass (per-pixel lit walls, brushed turntable, polished floor) ----
        static const char* SRVS =
            "attribute vec3 aPos; attribute vec3 aNor; attribute vec4 aCol;\n"
            "uniform mat4 uMVP; uniform mat4 uModel;\n"
            "varying mediump vec3 vWorld; varying mediump vec3 vNor; varying mediump vec4 vCol;\n"
            "void main(){\n"
            "  vec4 wp = uModel * vec4(aPos, 1.0);\n"
            "  gl_Position = uMVP * wp;\n"
            "  vWorld = wp.xyz;\n"
            "  vNor = (uModel * vec4(aNor, 0.0)).xyz;\n"
            "  vCol = aCol;\n"
            "}\n";
        static const char* SRFS =
            "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
            "precision highp float;\n"
            "#else\n"
            "precision mediump float;\n"
            "#endif\n"
            "varying mediump vec3 vWorld; varying mediump vec3 vNor; varying mediump vec4 vCol;\n"
            "uniform vec3 uCam; uniform vec3 uFloorParams; uniform vec2 uMirror; uniform float uQuality;\n"
            "float hash21(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
            "float vnoise(vec2 p){\n"
            "  vec2 i = floor(p), f = fract(p);\n"
            "  f = f * f * (3.0 - 2.0 * f);\n"
            "  float a = hash21(i), b = hash21(i + vec2(1.0, 0.0));\n"
            "  float c = hash21(i + vec2(0.0, 1.0)), d = hash21(i + vec2(1.0, 1.0));\n"
            "  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);\n"
            "}\n"
            "vec3 acesTone(vec3 x){ return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }\n"
            "vec3 toSrgb(vec3 x){ return pow(max(x, vec3(0.0001)), vec3(1.0 / 2.2)); }\n"
            "void main(){\n"
            "  if (uMirror.x < 0.0 && vWorld.y > uMirror.y + 0.005) discard;\n"
            "  float mirFade = uMirror.x < 0.0 ? exp(-max(0.0, uMirror.y - vWorld.y) * 0.22) : 1.0;\n"
            "  float matTag = vCol.a;\n"
            "  if (matTag <= 0.15) {\n"
            "    vec3 em = pow(max(vCol.rgb, vec3(0.001)), vec3(1.8)) * 2.15 * mirFade;\n"
            "    gl_FragColor = vec4(uHdr ? em : toSrgb(acesTone(em)), 1.0);\n"
            "    return;\n"
            "  }\n"
            "  vec3 baseLin = pow(max(vCol.rgb, vec3(0.001)), vec3(2.2));\n"
            "  vec3 V = normalize(uCam - vWorld);\n"
            "  float distR = length(vWorld.xz);\n"
            "  if (matTag <= 0.45) {\n"
            "    // Polished dark epoxy / concrete tuning-shop floor with bay safety markings & subtle oil sheen\n"
            "    vec3 N = vec3(0.0, 1.0, 0.0);\n"
            "    float nv = clamp(dot(N, V), 0.001, 0.999);\n"
            "    float fresnel = pow(max(1.0 - nv, 0.0001), 2.6);\n"
            "    float n1 = vnoise(vWorld.xz * 0.55);\n"
            "    float n2 = vnoise(vWorld.xz * 2.10 + vec2(4.7, 9.2));\n"
            "    float mottle = 0.78 + 0.44 * (n1 * 0.65 + n2 * 0.35);\n"
            "    // Subtle concrete expansion grid joints (3.2m tiles)\n"
            "    float gx = 1.0 - smoothstep(0.008, 0.025, abs(mod(vWorld.x + 1.6, 3.2) - 1.6));\n"
            "    float gz = 1.0 - smoothstep(0.008, 0.025, abs(mod(vWorld.z + 1.6, 3.2) - 1.6));\n"
            "    float slabJoint = 1.0 - 0.32 * clamp(gx + gz, 0.0, 1.0);\n"
            "    // Subtle realistic garage oil-sheen / tire-rubber scuff patches outside turntable\n"
            "    float oilNoise = smoothstep(0.68, 0.86, vnoise(vWorld.xz * 0.42 + vec2(11.3, 2.7))) * smoothstep(3.2, 4.4, distR);\n"
            "    float centerPool = exp(-distR * distR * 0.028);\n"
            "    vec3 lit = baseLin * mottle * slabJoint * (0.38 + 1.15 * centerPool);\n"
            "    lit *= mix(1.0, 0.62, oilNoise);\n"
            "    // Industrial tuning-bay amber/yellow painted safety border & hazard ticks around bay (|x|,|z| ~ 4.65m)\n"
            "    float bayBox = max(abs(vWorld.x), abs(vWorld.z));\n"
            "    float bayLine = (1.0 - smoothstep(0.032, 0.056, abs(bayBox - 4.65))) * step(3.15, distR);\n"
            "    float hazardDiag = step(0.45, fract((vWorld.x + vWorld.z) * 1.4));\n"
            "    float cornerHazard = (1.0 - smoothstep(0.06, 0.14, abs(bayBox - 4.92))) * smoothstep(2.8, 3.6, min(abs(vWorld.x), abs(vWorld.z))) * hazardDiag;\n"
            "    float paintMask = clamp(bayLine * 0.72 + cornerHazard * 0.68, 0.0, 0.85) * (0.72 + 0.28 * n2);\n"
            "    lit = mix(lit, vec3(0.42, 0.26, 0.03) * (0.45 + 0.75 * centerPool), paintMask);\n"
            "    // Cyan LED ring floor bounce immediately outside turntable edge\n"
            "    float ringDist = abs(distR - 3.04);\n"
            "    float ringGlow = exp(-ringDist * 2.35) * smoothstep(2.85, 3.02, distR);\n"
            "    lit += vec3(0.06, 0.48, 0.64) * ringGlow * 0.85;\n"
            "    // Cyan & magenta neon bounce from 「极夜改装」 sign & feature wall\n"
            "    float wallProx = smoothstep(5.5, 11.2, max(-vWorld.x, -vWorld.z));\n"
            "    lit += vec3(0.018, 0.14, 0.22) * wallProx * (0.6 + 0.4 * n1);\n"
            "    float signGlow = exp(-dot(vWorld.xz - vec2(-3.2, -9.2), vWorld.xz - vec2(-3.2, -9.2)) * 0.06);\n"
            "    lit += vec3(0.16, 0.05, 0.15) * signGlow * 0.65;\n"
            "    // Warm portable tripod shop work-lamp pools\n"
            "    float lampL = exp(-dot(vWorld.xz - vec2(-8.2, -5.5), vWorld.xz - vec2(-8.2, -5.5)) * 0.14);\n"
            "    float lampR = exp(-dot(vWorld.xz - vec2( 8.2, -5.9), vWorld.xz - vec2( 8.2, -5.9)) * 0.14);\n"
            "    lit += vec3(0.28, 0.21, 0.11) * (lampL + lampR) * 0.65;\n"
            "    // Specular sheen from overhead ceiling linear light tubes (enhanced over oil sheen)\n"
            "    vec3 R = reflect(-V, N);\n"
            "    vec2 ceilHit = vWorld.xz + R.xz * ((5.15 - vWorld.y) / max(R.y, 0.08));\n"
            "    float stripX = exp(-abs(mod(ceilHit.x + 1.2, 2.4) - 1.2) * 7.5) * step(abs(ceilHit.x), 3.6) * step(abs(ceilHit.y), 6.5);\n"
            "    float spotH = pow(max(dot(N, normalize(V + normalize(vec3(0.15, 1.0, 0.15)))), 0.0001), 36.0);\n"
            "    lit += vec3(0.32, 0.38, 0.46) * (stripX * 0.22 + spotH * 0.18) * (0.4 + 0.6 * fresnel) * mottle * (1.0 + oilNoise * 0.75);\n"
            "    // Reflection transparency: clearer reflection at grazing foreground angles, fading smoothly with distance\n"
            "    float farFade = smoothstep(3.2, 11.2, distR);\n"
            "    float reflFactor = clamp((0.30 + 0.70 * fresnel) * (1.0 - 0.62 * farFade), 0.0, 1.0);\n"
            "    float alpha = mix(uFloorParams.y, uFloorParams.x, reflFactor);\n"
            "    alpha = clamp(alpha + (mottle - 1.0) * 0.08 + paintMask * 0.25 - oilNoise * 0.08, uFloorParams.x, 1.0);\n"
            "    lit *= visibility(vWorld); gl_FragColor = vec4(uHdr ? lit : toSrgb(acesTone(lit)), alpha);\n"
            "    return;\n"
            "  }\n"
            "  if (matTag <= 0.70) {\n"
            "    // Circular dark brushed-slate turntable deck\n"
            "    vec3 N = vec3(0.0, 1.0, 0.0);\n"
            "    float nv = clamp(dot(N, V), 0.001, 0.999);\n"
            "    float radialGrain = 0.91 + 0.09 * sin(distR * 68.0 + vnoise(vWorld.xz * 3.5) * 2.2);\n"
            "    float seam = 1.0 - 0.50 * (1.0 - smoothstep(0.007, 0.026, abs(distR - 2.28)));\n"
            "    float seamHi = (1.0 - smoothstep(0.012, 0.042, abs(distR - 2.31))) * 0.06;\n"
            "    float spotPool = 0.42 + 1.38 * exp(-distR * distR * 0.14);\n"
            "    vec3 lit = baseLin * radialGrain * seam * spotPool;\n"
            "    // Overhead softbox specular sheen across brushed deck\n"
            "    vec3 Ltop = normalize(vec3(0.22, 0.95, 0.24));\n"
            "    float spec = pow(max(dot(N, normalize(V + Ltop)), 0.0001), 28.0);\n"
            "    lit += vec3(0.45, 0.52, 0.60) * (spec * 0.24 + seamHi) * radialGrain;\n"
            "    // Subtle cyan LED spill inward from turntable perimeter ring\n"
            "    float rimSpill = smoothstep(2.38, 2.95, distR);\n"
            "    lit += vec3(0.06, 0.48, 0.65) * rimSpill * rimSpill * 0.68;\n"
            "    float deckA = mix(uFloorParams.z, min(1.0, uFloorParams.z + 0.08), nv);\n"
            "    lit *= visibility(vWorld); gl_FragColor = vec4(uHdr ? lit : toSrgb(acesTone(lit)), deckA);\n"
            "    return;\n"
            "  }\n"
            "  // Architectural dark walls, concrete pillars, ceiling soffit & turntable skirt\n"
            "  vec3 N = normalize(vNor);\n"
            "  if (!gl_FrontFacing) N = -N;\n"
            "  float archNoise = 0.86 + 0.28 * vnoise(vec2(vWorld.x + vWorld.z, vWorld.y) * 0.85);\n"
            "  // Subtle vertical architectural cladding joints + horizontal dado seam\n"
            "  float vJoint = 1.0 - 0.22 * (1.0 - smoothstep(0.015, 0.045, abs(mod(vWorld.x + vWorld.z + 1.2, 2.4) - 1.2)));\n"
            "  float hJoint = 1.0 - 0.18 * (1.0 - smoothstep(0.015, 0.045, abs(vWorld.y - 2.25)));\n"
            "  float panelMul = mix(1.0, vJoint * hJoint, step(0.15, vWorld.y) * step(abs(N.y), 0.5));\n"
            "  vec3 Lrig = normalize(vec3(0.0, 4.9, 0.0) - vWorld);\n"
            "  float dRig = length(vec3(0.0, 4.9, 0.0) - vWorld);\n"
            "  float atten = 1.0 / (1.0 + 0.012 * dRig * dRig);\n"
            "  float nl = max(dot(N, Lrig), 0.0);\n"
            "  vec3 H = normalize(V + Lrig);\n"
            "  float spec = pow(max(dot(N, H), 0.0001), 22.0) * 0.22 * atten;\n"
            "  // Grounded vertical ambient occlusion (darker floor & ceiling corners)\n"
            "  float vertAO = (0.58 + 0.42 * smoothstep(-0.02, 1.45, vWorld.y)) * (1.0 - 0.26 * smoothstep(3.8, 5.2, vWorld.y));\n"
            "  vec3 lit = baseLin * archNoise * panelMul * (0.28 + 1.45 * nl * atten) * vertAO + vec3(0.55, 0.65, 0.78) * spec;\n"
            "  // Cyan neon bounce near the (-X, -Z) feature walls & pillars\n"
            "  float cyanProx = smoothstep(4.0, 11.0, max(-vWorld.x, -vWorld.z)) * (1.0 - smoothstep(1.2, 4.2, abs(vWorld.y - 2.6)));\n"
            "  lit += vec3(0.03, 0.28, 0.40) * cyanProx * 0.55;\n"
            "  // Subtle warm accent glow inside the right recessed display alcove\n"
            "  float warmProx = smoothstep(2.2, 5.5, vWorld.x) * smoothstep(-8.2, -11.2, vWorld.z);\n"
            "  lit += vec3(0.32, 0.19, 0.09) * warmProx * 0.48;\n"
            "  gl_FragColor = vec4(uHdr ? lit * mirFade : toSrgb(acesTone(lit * mirFade)), 1.0);\n"
            "}\n";
        const char* srAttribs[] = { "aPos", "aNor", "aCol" };
        showroomProg = link(SRVS, (std::string(LIGHTING)+SRFS).c_str(), srAttribs, 3);
        if (!showroomProg) return;
        studioLighting.cache(showroomProg);
        srPos = glGetAttribLocation(showroomProg, "aPos");
        srNor = glGetAttribLocation(showroomProg, "aNor");
        srCol = glGetAttribLocation(showroomProg, "aCol");
        srMVP = glGetUniformLocation(showroomProg, "uMVP");
        srModel = glGetUniformLocation(showroomProg, "uModel");
        srCam = glGetUniformLocation(showroomProg, "uCam");
        srFloorParams = glGetUniformLocation(showroomProg, "uFloorParams");
        srMirror = glGetUniformLocation(showroomProg, "uMirror");
        srQuality = glGetUniformLocation(showroomProg, "uQuality");
        glGenBuffers(1, &showroomOpaqueVbo);
        glGenBuffers(1, &showroomFloorVbo);
        glGenBuffers(1, &showroomMirrorVbo);
        showroomOpaqueCount = showroomFloorCount = showroomMirrorCount = 0;

        // ---- 2D flat pass ----
        static const char* FVS =
            "attribute vec2 aPos; attribute vec4 aCol; varying vec4 vCol; uniform vec2 uRes;\n"
            "void main(){ vCol = aCol; vec2 p = aPos / uRes; gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0); }\n";
        static const char* FFS =
            "precision mediump float; varying vec4 vCol;\n"
            "void main(){ gl_FragColor = vCol; }\n";
        const char* fAttribs[] = { "aPos", "aCol" };
        flatProg = link(FVS, FFS, fAttribs, 2);
        if (!flatProg) return;
        fPos = glGetAttribLocation(flatProg, "aPos");
        fCol = glGetAttribLocation(flatProg, "aCol");
        fRes = glGetUniformLocation(flatProg, "uRes");
        glGenBuffers(1, &flatVbo);
        ui.reserve(8000);

        // ---- procedural dusk-to-night sky dome (fullscreen triangle; ray built from camera basis) ----
        static const char* SVS =
            "attribute vec2 aPos; varying vec2 vNdc; void main(){ vNdc = aPos; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
        static const char* SFS =
            "uniform bool uHdr;\n"
            "precision mediump float; varying vec2 vNdc;\n"
            "uniform vec3 uRight; uniform vec3 uUp; uniform vec3 uFwd; uniform float uTanY; uniform float uAspect;\n"
            "uniform vec3 uSunDir; uniform float uTime; uniform vec3 uZenith; uniform vec3 uHorizon; uniform vec3 uMid;\n"
            "float hash(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
            "float noise(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);\n"
            "  float a = hash(i), b = hash(i+vec2(1.0,0.0)), c = hash(i+vec2(0.0,1.0)), d = hash(i+vec2(1.0,1.0));\n"
            "  return mix(mix(a,b,f.x), mix(c,d,f.x), f.y); }\n"
            "float fbm(vec2 p){ float v = 0.0, a = 0.5; for (int i = 0; i < 4; i++){ v += a * noise(p); p = p * 2.03 + 7.1; a *= 0.5; } return v; }\n"
            "void main(){\n"
            "  vec3 dir = normalize(uFwd + uRight * (vNdc.x * uAspect * uTanY) + uUp * (vNdc.y * uTanY));\n"
            "  float h = clamp(dir.y, -0.2, 1.0);\n"
            "  vec3 sky = mix(uHorizon, uMid, smoothstep(-0.02, 0.20, h));\n"
            "  sky = mix(sky, uZenith, smoothstep(0.16, 0.68, h));\n"
            "  float sd = max(dot(dir, normalize(uSunDir)), 0.0001);\n"
            "  float horBand = 1.0 - smoothstep(-0.04, 0.45, dir.y);\n"
            "  sky += vec3(0.95, 0.42, 0.36) * pow(sd, 4.0) * 0.30 * horBand;\n"
            "  sky += vec3(1.0, 0.68, 0.48) * pow(sd, 24.0) * 0.22 * horBand;\n"
            "  if (dir.y > 0.02) {\n"
            "    vec2 uv = dir.xz / (dir.y + 0.14) * 0.52 + vec2(uTime * 0.003, 0.0);\n"
            "    float c = fbm(uv * 1.4);\n"
            "    c = smoothstep(0.54, 0.80, c);\n"
            "    float fade = smoothstep(0.02, 0.20, dir.y) * (1.0 - smoothstep(0.25, 0.85, dir.y));\n"
            "    vec3 cloudCol = mix(vec3(0.14, 0.13, 0.26), vec3(0.82, 0.42, 0.46), pow(sd, 2.5) * 0.72);\n"
            "    sky = mix(sky, cloudCol, c * fade * 0.46);\n"
            "  }\n"
            "  if (dir.y > 0.20) {\n"
            "    vec2 sg = floor((dir.xz / (dir.y + 0.25)) * 120.0);\n"
            "    float st = step(0.9965, hash(sg));\n"
            "    float twinkle = 0.65 + 0.35 * sin(uTime * 2.2 + hash(sg + vec2(19.3, 7.1)) * 6.283);\n"
            "    sky += vec3(0.82, 0.88, 1.0) * st * twinkle * smoothstep(0.20, 0.60, dir.y) * 0.70;\n"
            "  }\n"
            "  if (dir.y < 0.0) sky = mix(sky, vec3(0.08, 0.08, 0.14), smoothstep(0.0, 0.08, -dir.y));\n"
            "  gl_FragColor = vec4(uHdr ? pow(max(sky,vec3(0.0)),vec3(2.2))*0.55 : sky, 1.0);\n"
            "}\n";
        const char* sAttribs[] = { "aPos" };
        skyProg = link(SVS, SFS, sAttribs, 1);
        if (!skyProg) return;
        sHdr = glGetUniformLocation(skyProg, "uHdr");
        sPos = glGetAttribLocation(skyProg, "aPos");
        sInvVP = glGetUniformLocation(skyProg, "uRight");
        sCam = glGetUniformLocation(skyProg, "uUp");
        sFwd = glGetUniformLocation(skyProg, "uFwd");
        sTanY = glGetUniformLocation(skyProg, "uTanY");
        sAspect = glGetUniformLocation(skyProg, "uAspect");
        sSunDir = glGetUniformLocation(skyProg, "uSunDir");
        sTime = glGetUniformLocation(skyProg, "uTime");
        sZenith = glGetUniformLocation(skyProg, "uZenith");
        sMid = glGetUniformLocation(skyProg, "uMid");
        sHorizon = glGetUniformLocation(skyProg, "uHorizon");
        glGenBuffers(1, &skyVbo);
        static const float TRI[] = { -1.f, -1.f, 3.f, -1.f, -1.f, 3.f };
        glBindBuffer(GL_ARRAY_BUFFER, skyVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(TRI), TRI, GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        // ---- FXAA 3.11-style post-processing shader (GLES 3.0, zero third-party deps) ----
        static const char* FXAA_VS =
            "attribute vec2 aPos; varying vec2 vUV;\n"
            "void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
        static const char* FXAA_FS =
            "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
            "precision highp float;\n"
            "#else\n"
            "precision mediump float;\n"
            "#endif\n"
            "uniform highp sampler2D uTex, uGlow; uniform bool uHdr, uBloom; uniform vec2 uInvRes; uniform float uMode;\n"
            "varying vec2 vUV;\n"
            "float luma(vec3 c){ return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
            "void main(){\n"
            "  vec3 rgbM = texture2D(uTex, vUV).rgb;\n"
            "  vec3 rgbNW = texture2D(uTex, vUV + vec2(-1.0, -1.0) * uInvRes).rgb;\n"
            "  vec3 rgbNE = texture2D(uTex, vUV + vec2( 1.0, -1.0) * uInvRes).rgb;\n"
            "  vec3 rgbSW = texture2D(uTex, vUV + vec2(-1.0,  1.0) * uInvRes).rgb;\n"
            "  vec3 rgbSE = texture2D(uTex, vUV + vec2( 1.0,  1.0) * uInvRes).rgb;\n"
            "  float lumaM = luma(rgbM), lumaNW = luma(rgbNW), lumaNE = luma(rgbNE), lumaSW = luma(rgbSW), lumaSE = luma(rgbSE);\n"
            "  float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));\n"
            "  float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));\n"
            "  float range = lumaMax - lumaMin;\n"
            "  float thresh = uMode > 1.5 ? 0.045 : 0.062;\n"
            "  if (range < max(thresh, lumaMax * 0.125) && uMode < 1.5 && !uHdr) {\n"
            "    gl_FragColor = vec4(rgbM, 1.0);\n"
            "    return;\n"
            "  }\n"
            "  vec2 dir;\n"
            "  dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));\n"
            "  dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));\n"
            "  float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125, 0.0078125);\n"
            "  float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);\n"
            "  float spanMax = uMode > 1.5 ? 8.0 : 5.0;\n"
            "  dir = clamp(dir * rcpDirMin, vec2(-spanMax), vec2(spanMax)) * uInvRes;\n"
            "  vec3 rgbA = 0.5 * (texture2D(uTex, vUV + dir * (1.0/3.0 - 0.5)).rgb + texture2D(uTex, vUV + dir * (2.0/3.0 - 0.5)).rgb);\n"
            "  vec3 rgbB = rgbA * 0.5 + 0.25 * (texture2D(uTex, vUV + dir * -0.5).rgb + texture2D(uTex, vUV + dir * 0.5).rgb);\n"
            "  float lumaB = luma(rgbB);\n"
            "  vec3 outRgb = (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;\n"
            "  // High mode: gentle contrast-adaptive unsharp restore so fine panel gaps & LEDs stay crisp\n"
            "  if (uMode > 1.5) {\n"
            "    vec3 blur = 0.25 * (rgbNW + rgbNE + rgbSW + rgbSE);\n"
            "    outRgb = max(outRgb + (outRgb - blur) * 0.10, vec3(0.0));\n"
            "  }\n"
            "  if(uHdr){\n"
            "    if(uBloom) outRgb += texture(uGlow,vUV).rgb*0.20;\n"
            "    vec3 x = clamp(outRgb,0.0,64.0);\n"
            "    outRgb = pow(clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0),vec3(1.0/2.2));\n"
            "  }\n"
            "  gl_FragColor = vec4(outRgb, 1.0);\n"
            "}\n";
        const char* fxaaAttribs[] = { "aPos" };
        fxaaProg = link(FXAA_VS, FXAA_FS, fxaaAttribs, 1);
        if (fxaaProg) {
            fxaaTex = glGetUniformLocation(fxaaProg, "uTex");
            fxaaInvRes = glGetUniformLocation(fxaaProg, "uInvRes");
            fxaaMode = glGetUniformLocation(fxaaProg, "uMode");
            fxaaHdr = glGetUniformLocation(fxaaProg, "uHdr");
            fxaaGlow = glGetUniformLocation(fxaaProg, "uGlow");
            fxaaBloom = glGetUniformLocation(fxaaProg, "uBloom");
        }
        static const char* BLOOM_FS = R"(
            precision highp float;
            uniform highp sampler2D uSource;
            uniform vec2 uStep;
            in vec2 vUV;
            vec3 bright(vec2 uv) {
                vec3 c = texture(uSource, uv).rgb;
                float peak = max(max(c.r,c.g),c.b);
                return c * (max(peak-1.0,0.0)/max(peak,0.001));
            }
            void main() {
                vec3 c;
                if (all(equal(uStep,vec2(0.0)))) {
                    vec2 d = 1.0 / vec2(textureSize(uSource,0));
                    c = 0.25*(bright(vUV+d)+bright(vUV-d)+bright(vUV+vec2(d.x,-d.y))+bright(vUV+vec2(-d.x,d.y)));
                } else {
                    // Bilinear pairs approximate a nine-tap Gaussian.
                    vec2 a = uStep*1.384615, b = uStep*3.230769;
                    c = texture(uSource,vUV).rgb*0.227027
                      + (texture(uSource,vUV+a).rgb+texture(uSource,vUV-a).rgb)*0.316216
                      + (texture(uSource,vUV+b).rgb+texture(uSource,vUV-b).rgb)*0.070270;
                }
                gl_FragColor = vec4(c,1.0);
            })";
        bloomProg = link(FXAA_VS, BLOOM_FS, fxaaAttribs, 1);
        if (bloomProg) bloomStep = glGetUniformLocation(bloomProg, "uStep");
        shadowProg = link("in vec3 aPos; uniform mat4 uLightModel; void main(){gl_Position=uLightModel*vec4(aPos,1.0);}",
                          "void main(){}", fxaaAttribs, 1);
        if (shadowProg) lightModel = glGetUniformLocation(shadowProg, "uLightModel");
        // init runs on a fresh EGL context. Old names may already have been reused.
        targets = {};
        halfFloat = glHasExtension("GL_EXT_color_buffer_half_float") || glHasExtension("GL_EXT_color_buffer_float");
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        ready = meshProg && skyProg && fxProg && flatProg && showroomProg;
    }

    void prepareScene(int tier) {
        targets.configure(W, H, ready && fxaaProg ? tier : 0, halfFloat, bloomProg, shadowProg);
    }

    bool beginShadows(float x, float y, float z, float radius) {
        if (!targets.shadow) return false;
        Mat4 light = Mat4::lookAt(x+sunDir[0], y+sunDir[1], z+sunDir[2], x,y,z, 0,1,0);
        lightVP = Mat4::mul(Mat4::scale(1.f/radius, 1.f/radius, -0.025f), light);
        glBindFramebuffer(GL_FRAMEBUFFER, targets.shadow);
        glViewport(0,0,targets.shadowSize,targets.shadowSize);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(shadowProg);
        glEnableVertexAttribArray(0);
        return true;
    }
    void castShadow(GLuint buffer, GLsizei count, int stride, const Mat4& model) const {
        Mat4 m = Mat4::mul(lightVP, model);
        glUniformMatrix4fv(lightModel, 1, GL_FALSE, m.m);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glDrawArrays(GL_TRIANGLES, 0, count);
    }
    void beginScenePass() {
        if (targets.shadow) glDisableVertexAttribArray(0);
        glBindFramebuffer(GL_FRAMEBUFFER, targets.multi ? targets.multi : targets.scene);
        glViewport(0, 0, W, H);
        glDepthMask(GL_TRUE);
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, targets.shadowDepth);
        glActiveTexture(GL_TEXTURE0);
        glUseProgram(skyProg);
        glUniform1i(sHdr, targets.hdr);
        glUseProgram(fxProg);
        glUniform1i(fxHdr, targets.hdr);
    }
    void resolveAaPass(int aaMode) {
        if (!targets.scene) return;
        if (targets.multi) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, targets.multi);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, targets.scene);
            glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glBindBuffer(GL_ARRAY_BUFFER, skyVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glActiveTexture(GL_TEXTURE0);
        if (targets.bloom[0]) {
            int w = targets.bloomWidth(), h = targets.bloomHeight();
            glViewport(0, 0, w, h);
            glUseProgram(bloomProg);
            for (int i = 0; i < 3; ++i) {
                glBindFramebuffer(GL_FRAMEBUFFER, targets.bloom[i % 2]);
                glBindTexture(GL_TEXTURE_2D, i ? targets.glow[i-1] : targets.color);
                glUniform2f(bloomStep, i == 2 ? 1.f/w : 0.f, i == 1 ? 1.f/h : 0.f);
                glDrawArrays(GL_TRIANGLES, 0, 3);
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, W, H);
        glUseProgram(fxaaProg);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, targets.glow[0]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, targets.color);
        glUniform1i(fxaaTex, 0);
        glUniform1i(fxaaGlow, 1);
        glUniform1i(fxaaHdr, targets.hdr);
        glUniform1i(fxaaBloom, targets.bloom[0] != 0);
        glUniform2f(fxaaInvRes, 1.f/W, 1.f/H);
        glUniform1f(fxaaMode, float(aaMode));
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisableVertexAttribArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    }

    void resize(int w, int h) { W = w; H = h; }

    void setCamera(const Mat4& vp, const float* cam, const float* right, const float* up, const float* fwd, float tanY, float aspect) {
        viewProj = vp;
        for (int i = 0; i < 3; i++) { camPos[i] = cam[i]; camRight[i] = right[i]; camUp[i] = up[i]; camFwd[i] = fwd[i]; }
        camTanY = tanY; camAspect = aspect;
    }

    void begin() { mesh.clear(); fxMesh.clear(); alphaFxMesh.clear(); mirrorFxMesh.clear(); ui.clear(); }

    // Upload the static world mesh once on track build or GL context recreation.
    void uploadStaticMesh(const std::vector<float>& data) {
        staticVertCount = data.size() / 10;
        if (!ready || data.empty()) return;
        glBindBuffer(GL_ARRAY_BUFFER, staticVbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.size() * sizeof(float)), data.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    // Upload static luxury workshop showroom geometry (opaque enclosure, floor+deck, mirror props).
    void uploadShowroomMeshes(const MeshBatch& opaque, const MeshBatch& floorDeck, const MeshBatch& mirrorProps) {
        showroomOpaqueCount = opaque.v.size() / 10;
        showroomFloorCount = floorDeck.v.size() / 10;
        showroomMirrorCount = mirrorProps.v.size() / 10;
        if (!ready) return;
        if (!opaque.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, showroomOpaqueVbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(opaque.v.size() * sizeof(float)), opaque.v.data(), GL_STATIC_DRAW);
        }
        if (!floorDeck.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, showroomFloorVbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(floorDeck.v.size() * sizeof(float)), floorDeck.v.data(), GL_STATIC_DRAW);
        }
        if (!mirrorProps.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, showroomMirrorVbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mirrorProps.v.size() * sizeof(float)), mirrorProps.v.data(), GL_STATIC_DRAW);
        }
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    // Upload dynamic per-frame geometry (fallback cars + 3D additive & alpha FX).
    void uploadMesh() {
        if (!ready) return;
        if (!mesh.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, meshVbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.v.size() * sizeof(float)), mesh.v.data(), GL_DYNAMIC_DRAW);
        }
        if (!fxMesh.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, fxVbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(fxMesh.v.size() * sizeof(float)), fxMesh.v.data(), GL_DYNAMIC_DRAW);
        }
        if (!alphaFxMesh.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, alphaFxVbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(alphaFxMesh.v.size() * sizeof(float)), alphaFxMesh.v.data(), GL_DYNAMIC_DRAW);
        }
        if (!mirrorFxMesh.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, mirrorFxVbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mirrorFxMesh.v.size() * sizeof(float)), mirrorFxMesh.v.data(), GL_DYNAMIC_DRAW);
        }
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    // Clear framebuffer for enclosed dark luxury workshop showroom (no outdoor sky dome).
    void beginShowroomFrame() {
        if (!ready || W <= 0 || H <= 0) return;
        glViewport(0, 0, W, H);
        glClearColor(0.016f, 0.022f, 0.034f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    // Draw one of the 3 static showroom VBOs (mirror props / blended floor+deck / opaque enclosure).
    void drawShowroomVbo(GLuint vbo, size_t vertCount, const Mat4& model,
                         bool alphaBlend, float floorAlphaMin, float floorAlphaMax, float deckAlpha,
                         float mirrorFlip, float mirrorPlaneY, float quality) {
        if (!ready || !showroomProg || vbo == 0 || vertCount == 0 || W <= 0 || H <= 0) return;
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        if (alphaBlend) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        } else {
            glDisable(GL_BLEND);
        }
        glUseProgram(showroomProg);
        studioLighting.bind(*this);
        glUniformMatrix4fv(srMVP, 1, GL_FALSE, viewProj.m);
        glUniformMatrix4fv(srModel, 1, GL_FALSE, model.m);
        glUniform3f(srCam, camPos[0], camPos[1], camPos[2]);
        glUniform3f(srFloorParams, floorAlphaMin, floorAlphaMax, deckAlpha);
        glUniform2f(srMirror, mirrorFlip, mirrorPlaneY);
        glUniform1f(srQuality, quality);
        const int stride = 10 * sizeof(float);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(vertCount));
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        if (alphaBlend) glDisable(GL_BLEND);
    }

    // Draw fallback dynamic procedural car mesh without clearing color/depth (if GLBs unavailable).
    void drawDynamicMeshOnly(const Mat4& model) {
        if (!ready || mesh.empty() || W <= 0 || H <= 0) return;
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glUseProgram(meshProg);
        worldLighting.bind(*this);
        glUniformMatrix4fv(mMVP, 1, GL_FALSE, viewProj.m);
        glUniformMatrix4fv(mModel, 1, GL_FALSE, model.m);
        glUniform3f(mCam, camPos[0], camPos[1], camPos[2]);
        glUniform2f(mFog, fogStart, fogEnd);
        glUniform3f(mSun, fogColor.r, fogColor.g, fogColor.b);
        const int stride = 10 * sizeof(float);
        glBindBuffer(GL_ARRAY_BUFFER, meshVbo);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(mesh.v.size() / 10));
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    // Additive depth-tested 3D FX for workshop Pass 1 mirror reflection (underglow, headlights, exhaust).
    void drawMirrorFx() {
        if (!ready || mirrorFxMesh.empty() || fxPos < 0 || fxCol < 0 || W <= 0 || H <= 0) return;
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glUseProgram(fxProg);
        glUniformMatrix4fv(fxMVP, 1, GL_FALSE, viewProj.m);
        glBindBuffer(GL_ARRAY_BUFFER, mirrorFxVbo);
        const int stride = 10 * sizeof(float);
        glEnableVertexAttribArray(fxPos);
        glEnableVertexAttribArray(fxCol);
        glVertexAttribPointer(fxPos, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(fxCol, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(mirrorFxMesh.v.size() / 10));
        glDisableVertexAttribArray(fxPos);
        glDisableVertexAttribArray(fxCol);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // Clear colour + depth, then draw the sky dome, the static world VBO, and any dynamic lit meshes.
    void drawWorld(size_t staticVerts, const Mat4& model) {
        if (!ready || W <= 0 || H <= 0) return;
        glViewport(0, 0, W, H);
        glClearColor(fogColor.r, fogColor.g, fogColor.b, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        drawSky();
        const size_t drawStatic = staticVerts > 0 ? staticVerts : staticVertCount;
        if (drawStatic == 0 && mesh.empty()) return;
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glUseProgram(meshProg);
        worldLighting.bind(*this);
        glUniformMatrix4fv(mMVP, 1, GL_FALSE, viewProj.m);
        glUniformMatrix4fv(mModel, 1, GL_FALSE, model.m);
        glUniform3f(mCam, camPos[0], camPos[1], camPos[2]);
        glUniform2f(mFog, fogStart, fogEnd);
        glUniform3f(mSun, fogColor.r, fogColor.g, fogColor.b);
        const int stride = 10 * sizeof(float);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glEnableVertexAttribArray(2);
        if (drawStatic > 0 && staticVertCount > 0) {
            glBindBuffer(GL_ARRAY_BUFFER, staticVbo);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
            glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(staticVertCount));
        }
        if (!mesh.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, meshVbo);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
            glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(mesh.v.size() / 10));
        }
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    // Clear colour + depth, draw sky dome + dynamic lit mesh only (used by 3D workshop showcase).
    void drawDynamicWorld(const Mat4& model) {
        if (!ready || W <= 0 || H <= 0) return;
        glViewport(0, 0, W, H);
        glClearColor(fogColor.r, fogColor.g, fogColor.b, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        drawSky();
        if (mesh.empty()) return;
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glUseProgram(meshProg);
        worldLighting.bind(*this);
        glUniformMatrix4fv(mMVP, 1, GL_FALSE, viewProj.m);
        glUniformMatrix4fv(mModel, 1, GL_FALSE, model.m);
        glUniform3f(mCam, camPos[0], camPos[1], camPos[2]);
        glUniform2f(mFog, fogStart, fogEnd);
        glUniform3f(mSun, fogColor.r, fogColor.g, fogColor.b);
        const int stride = 10 * sizeof(float);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glEnableVertexAttribArray(2);
        glBindBuffer(GL_ARRAY_BUFFER, meshVbo);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(mesh.v.size() / 10));
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    // Standard alpha-blended depth-tested 3D FX (car ground shadows, tire smoke, skid marks).
    void drawAlphaFx() {
        if (!ready || alphaFxMesh.empty() || fxPos < 0 || fxCol < 0 || W <= 0 || H <= 0) return;
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(fxProg);
        glUniformMatrix4fv(fxMVP, 1, GL_FALSE, viewProj.m);
        glBindBuffer(GL_ARRAY_BUFFER, alphaFxVbo);
        const int stride = 10 * sizeof(float);
        glEnableVertexAttribArray(fxPos);
        glEnableVertexAttribArray(fxCol);
        glVertexAttribPointer(fxPos, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(fxCol, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(alphaFxMesh.v.size() / 10));
        glDisableVertexAttribArray(fxPos);
        glDisableVertexAttribArray(fxCol);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // Additive depth-tested 3D speed/light effects (nitro flames, brake light glow, sparks, boost pads).
    void drawFx() {
        if (!ready || fxMesh.empty() || fxPos < 0 || fxCol < 0 || W <= 0 || H <= 0) return;
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glUseProgram(fxProg);
        glUniformMatrix4fv(fxMVP, 1, GL_FALSE, viewProj.m);
        glBindBuffer(GL_ARRAY_BUFFER, fxVbo);
        const int stride = 10 * sizeof(float);
        glEnableVertexAttribArray(fxPos);
        glEnableVertexAttribArray(fxCol);
        glVertexAttribPointer(fxPos, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(fxCol, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(fxMesh.v.size() / 10));
        glDisableVertexAttribArray(fxPos);
        glDisableVertexAttribArray(fxCol);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    void drawSky() {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glUseProgram(skyProg);
        glUniform3f(sInvVP, camRight[0], camRight[1], camRight[2]);
        glUniform3f(sCam, camUp[0], camUp[1], camUp[2]);
        glUniform3f(sFwd, camFwd[0], camFwd[1], camFwd[2]);
        glUniform1f(sTanY, camTanY);
        glUniform1f(sAspect, camAspect);
        glUniform3f(sSunDir, sunDir[0], sunDir[1], sunDir[2]);
        glUniform1f(sTime, skyTime);
        glUniform3f(sZenith, skyZenith.r, skyZenith.g, skyZenith.b);
        glUniform3f(sMid, skyMid.r, skyMid.g, skyMid.b);
        glUniform3f(sHorizon, skyHorizon.r, skyHorizon.g, skyHorizon.b);
        glBindBuffer(GL_ARRAY_BUFFER, skyVbo);
        glEnableVertexAttribArray(sPos);
        glVertexAttribPointer(sPos, 2, GL_FLOAT, GL_FALSE, 0, (const void*)0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisableVertexAttribArray(sPos);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    }

    void drawUi() {
        if (!ready || ui.empty()) return;
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(flatProg);
        glUniform2f(fRes, float(W), float(H));
        glBindBuffer(GL_ARRAY_BUFFER, flatVbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ui.v.size() * sizeof(float)), ui.v.data(), GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(fPos);
        glEnableVertexAttribArray(fCol);
        glVertexAttribPointer(fPos, 2, GL_FLOAT, GL_FALSE, 24, (const void*)0);
        glVertexAttribPointer(fCol, 4, GL_FLOAT, GL_FALSE, 24, (const void*)(2 * sizeof(float)));
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(ui.v.size() / 6));
        glDisableVertexAttribArray(fPos);
        glDisableVertexAttribArray(fCol);
        glDepthMask(GL_TRUE);
    }
};
