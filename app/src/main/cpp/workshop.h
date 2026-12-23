// Procedural 360-degree "极夜改装" (Neon Night Tuning Shop) geometry, planar mirror matrix,
// turntable with glowing cyan perimeter ring, per-tire grounded contact shadows,
// camera focus presets per customization tab, and part-swap holographic flash FX.
// Designed for OpenGL ES 2.0 with zero external dependencies and single-VBO static batching.
#pragma once
#include "carcustom.h"
#include <cmath>
#include <cstdint>

namespace Workshop {

// Showroom spatial dimensions (metres, Y=0 is tire contact plane on turntable).
static constexpr float FLOOR_Y = -0.038f;
static constexpr float TURNTABLE_TOP_Y = -0.002f;
static constexpr float TURNTABLE_RADIUS = 2.95f;
static constexpr float TURNTABLE_RIM_IN = 2.96f;
static constexpr float TURNTABLE_RIM_OUT = 3.015f;
static constexpr float TURNTABLE_SKIRT_OUT = 3.12f;

static constexpr float ROOM_HALF = 11.8f;
static constexpr float CEIL_MAIN_Y = 5.25f;
static constexpr float CEIL_SOFFIT_Y = 4.38f;
static constexpr float SOFFIT_INNER = 8.85f; // Strictly outside max camera orbit radius

// Hero front 3/4 camera defaults matching the dark tuning-bay framing.
static constexpr float DEFAULT_YAW = 0.72f;     // Front-left 3/4 view (+X, +Z quadrant)
static constexpr float DEFAULT_PITCH = 0.145f;  // Slightly low heroic stance (~8.3 deg)
static constexpr float DEFAULT_DIST = 5.85f;    // Shows full car + cyan turntable ring + floor reflection
static constexpr float TARGET_Y = 0.14f;        // Keeps car & reflection centered above bottom UI dock
static constexpr float CAM_Y_BIAS = 0.10f;
static constexpr float MIN_PITCH = 0.06f;
static constexpr float MAX_PITCH = 0.56f;
static constexpr float MIN_DIST = 3.15f;
static constexpr float MAX_DIST = 8.20f;
static constexpr float AUTO_ORBIT_SPEED = 0.18f;

// Immersive main-menu left-panel showcase camera defaults (close-up hero framing in left ~60% viewport).
static constexpr float MENU_YAW = 0.62f;
static constexpr float MENU_PITCH = 0.140f;
static constexpr float MENU_DIST = 5.45f;
static constexpr float MENU_TARGET_Y = 0.28f;
static constexpr float MENU_ORBIT_SPEED = 0.11f;
// Off-axis projection shift (proj.m[8]) centering the car at ~33% screen X (left 60% showcase zone).
static constexpr float MENU_PROJ_SHIFT_X = 0.34f;

// Per-tab camera focus target (yaw, pitch, distance, lookAt target).
struct FocusPreset {
    float yaw;
    float pitch;
    float dist;
    float tgtX;
    float tgtY;
    float tgtZ;
};

static inline FocusPreset focusPreset(int tabIndex) {
    switch (tabIndex) {
        case 1: // 车色 -> sweeping panoramic 3/4
            return { 0.54f, 0.19f, 6.00f, 0.00f, 0.16f, 0.00f };
        case 2: // 车衣 -> elevated 3/4 showing hood/roof/side livery
            return { 0.94f, 0.28f, 5.40f, 0.00f, 0.24f, 0.05f };
        case 3: // 尾翼 -> rear 3/4 focused on rear deck / spoiler
            return { 2.52f, 0.22f, 4.35f, 0.00f, 0.54f, -1.18f };
        case 4: // 轮毂 -> low side close-up framed on front wheel, tire & brake caliper
            return { 1.42f, 0.095f, 3.65f, 0.32f, 0.34f, 0.92f };
        case 5: // 灯光 -> dramatic low rear-3/4 showing underglow, taillights & exhaust
            return { 2.32f, 0.11f, 4.95f, 0.00f, 0.22f, -0.42f };
        case 6: // 车牌 -> rear bumper centered close-up
            return { 3.08f, 0.115f, 3.70f, 0.00f, 0.44f, -1.28f };
        default: // 0: 车型 -> hero front 3/4 full bay showcase
            return { DEFAULT_YAW, DEFAULT_PITCH, DEFAULT_DIST, 0.00f, TARGET_Y, 0.00f };
    }
}

// Material class encoded in vertex Color.a for the dedicated showroom fragment shader:
//   <= 0.15 : Emissive LED strips / neon sign 「极夜改装」 / ceiling tubes / work lamps / turntable ring
//   0.15..0.45 : Polished dark epoxy tuning-bay floor (with safety stripes, oil sheen & planar reflection)
//   0.45..0.70 : Circular dark brushed-slate turntable deck (subtle reflection + radial grain)
//   > 0.70 : Architectural walls, pillars, lift columns, tool cabinets, racks, ducts, posters, shutter door
static constexpr float MAT_EMISSIVE = 0.05f;
static constexpr float MAT_FLOOR = 0.30f;
static constexpr float MAT_DECK = 0.58f;
static constexpr float MAT_WALL = 0.90f;

static inline Color wsCol(uint32_t hex, float matTag) {
    return {
        float((hex >> 16) & 255u) / 255.f,
        float((hex >> 8) & 255u) / 255.f,
        float(hex & 255u) / 255.f,
        matTag
    };
}

// Planar reflection matrix across horizontal plane Y = planeY (det = -1).
static inline Mat4 mirrorMatrix(float planeY) {
    return Mat4::mul(Mat4::translate(0.f, 2.f * planeY, 0.f), Mat4::scale(1.f, -1.f, 1.f));
}

static inline void xformPt(const Mat4& xf, float lx, float ly, float lz, float out[3]) {
    out[0] = xf.m[0] * lx + xf.m[4] * ly + xf.m[8] * lz + xf.m[12];
    out[1] = xf.m[1] * lx + xf.m[5] * ly + xf.m[9] * lz + xf.m[13];
    out[2] = xf.m[2] * lx + xf.m[6] * ly + xf.m[10] * lz + xf.m[14];
}

// Axis-aligned box with verified outward-pointing face normals.
static inline void addBoxOut(MeshBatch& mb, const Mat4& xf,
                             float x0, float y0, float z0,
                             float x1, float y1, float z1, Color c) {
    float p[8][3];
    const float xs[2] = { x0, x1 }, ys[2] = { y0, y1 }, zs[2] = { z0, z1 };
    for (int i = 0; i < 8; i++) {
        xformPt(xf, xs[i & 1], ys[(i >> 1) & 1], zs[(i >> 2) & 1], p[i]);
    }
    mb.quad3(p[0], p[2], p[3], p[1], c); // z0 face (-Z outward)
    mb.quad3(p[4], p[5], p[7], p[6], c); // z1 face (+Z outward)
    mb.quad3(p[0], p[1], p[5], p[4], c); // y0 face (-Y outward)
    mb.quad3(p[2], p[6], p[7], p[3], c); // y1 face (+Y outward)
    mb.quad3(p[0], p[4], p[6], p[2], c); // x0 face (-X outward)
    mb.quad3(p[1], p[3], p[7], p[5], c); // x1 face (+X outward)
}

// Mirror a box across Y = FLOOR_Y (only emits geometry strictly at or below FLOOR_Y).
static inline void addMirroredBox(MeshBatch& mb,
                                  float x0, float y0, float z0,
                                  float x1, float y1, float z1, Color c) {
    const float my0 = 2.f * FLOOR_Y - y1;
    const float my1 = 2.f * FLOOR_Y - y0;
    addBoxOut(mb, Mat4::identity(), x0, my0, z0, x1, my1, z1, c);
}

// Low-poly vertical ring/tire cylinder around Y axis (hollow donut profile for tire stacks).
static inline void addTireRingY(MeshBatch& mb, float cx, float yBot, float cz,
                                float rOut, float rIn, float height, int segs, Color c) {
    const float yTop = yBot + height;
    for (int s = 0; s < segs; s++) {
        float a0 = 2.f * PI_F * float(s) / float(segs);
        float a1 = 2.f * PI_F * float(s + 1) / float(segs);
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        float OB0[3] = { cx + c0 * rOut, yBot, cz + s0 * rOut };
        float OB1[3] = { cx + c1 * rOut, yBot, cz + s1 * rOut };
        float OT0[3] = { cx + c0 * rOut, yTop, cz + s0 * rOut };
        float OT1[3] = { cx + c1 * rOut, yTop, cz + s1 * rOut };
        float IT0[3] = { cx + c0 * rIn,  yTop, cz + s0 * rIn };
        float IT1[3] = { cx + c1 * rIn,  yTop, cz + s1 * rIn };
        float IB0[3] = { cx + c0 * rIn,  yBot, cz + s0 * rIn };
        float IB1[3] = { cx + c1 * rIn,  yBot, cz + s1 * rIn };
        mb.quad3(OB0, OT0, OT1, OB1, c); // outer tread wall
        mb.quad3(OT0, IT0, IT1, OT1, c); // top sidewall
        mb.quad3(IB0, IB1, IT1, IT0, c); // inner bead wall
    }
}

// Low-poly upright display wheel facing +X (for left-wall wheel rack, axis along X).
static inline void addDisplayWheelX(MeshBatch& mb, float cx, float cy, float cz,
                                    float rTire, float rRim, float width,
                                    Color tireCol, Color rimCol, Color hubCol) {
    const int segs = 12;
    const float x0 = cx - width * 0.5f;
    const float x1 = cx + width * 0.5f;
    const float faceX = x1 - 0.02f;
    for (int s = 0; s < segs; s++) {
        float a0 = 2.f * PI_F * float(s) / float(segs);
        float a1 = 2.f * PI_F * float(s + 1) / float(segs);
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        float T0[3] = { x0, cy + s0 * rTire, cz + c0 * rTire };
        float T1[3] = { x0, cy + s1 * rTire, cz + c1 * rTire };
        float T2[3] = { x1, cy + s1 * rTire, cz + c1 * rTire };
        float T3[3] = { x1, cy + s0 * rTire, cz + c0 * rTire };
        mb.quad3(T0, T1, T2, T3, tireCol);

        float R0[3] = { x1, cy + s0 * rRim, cz + c0 * rRim };
        float R1[3] = { x1, cy + s1 * rRim, cz + c1 * rRim };
        mb.quad3(T3, T2, R1, R0, tireCol);

        // Alloy lip ring
        float L0[3] = { faceX, cy + s0 * (rRim * 0.86f), cz + c0 * (rRim * 0.86f) };
        float L1[3] = { faceX, cy + s1 * (rRim * 0.86f), cz + c1 * (rRim * 0.86f) };
        mb.quad3(R0, R1, L1, L0, rimCol);
    }
    // 5 alloy spokes radiating from hub
    for (int k = 0; k < 5; k++) {
        float a = float(k) * (2.f * PI_F / 5.f);
        float ca = cosf(a), sa = sinf(a);
        float px = -sa * 0.026f, pz = ca * 0.026f;
        float S0[3] = { faceX + 0.008f, cy + px, cz + pz };
        float S1[3] = { faceX + 0.008f, cy - px, cz - pz };
        float S2[3] = { faceX + 0.004f, cy + sa * (rRim * 0.88f) - px * 0.7f, cz + ca * (rRim * 0.88f) - pz * 0.7f };
        float S3[3] = { faceX + 0.004f, cy + sa * (rRim * 0.88f) + px * 0.7f, cz + ca * (rRim * 0.88f) + pz * 0.7f };
        mb.quad3(S0, S1, S2, S3, rimCol);
    }
    // Center hub cap box
    addBoxOut(mb, Mat4::identity(), faceX - 0.02f, cy - 0.055f, cz - 0.055f,
              faceX + 0.022f, cy + 0.055f, cz + 0.055f, hubCol);
}

// Procedural 3D neon tube sign 「极夜改装」 on the back feature wall (Z = zFace).
// Emits crisp stroke-bar Chinese characters in bright cyan/magenta neon, mirrored cleanly when mirror=true.
static inline void emitNeonSignJiYeGaiZhuang(MeshBatch& mb, float cx, float cy, float zFace,
                                             float charW, float charH, float gap, bool mirror) {
    const Color neonCyan = wsCol(0x52F6FF, MAT_EMISSIVE);
    const Color neonPink = wsCol(0xFF42C8, MAT_EMISSIVE);
    const float th = 0.042f; // stroke thickness
    const float dep = 0.055f;

    auto emitBar = [&](float x0, float y0, float x1, float y1, Color c) {
        if (x0 > x1) { float t = x0; x0 = x1; x1 = t; }
        if (y0 > y1) { float t = y0; y0 = y1; y1 = t; }
        if (mirror) {
            Color mc = { c.r * 0.78f, c.g * 0.80f, c.b * 0.85f, c.a };
            addMirroredBox(mb, x0, y0, zFace, x1, y1, zFace + dep, mc);
        } else {
            addBoxOut(mb, Mat4::identity(), x0, y0, zFace, x1, y1, zFace + dep, c);
        }
    };

    // Helper: draw stroke in normalized character box [0..1] x [0..1] (y=0 bottom, y=1 top)
    auto stroke = [&](float ox, float oy, float ax, float ay, float bx, float by, Color c) {
        float x0 = ox + ax * charW, y0 = oy + ay * charH;
        float x1 = ox + bx * charW, y1 = oy + by * charH;
        if (fabsf(y1 - y0) < 0.02f) {
            emitBar(std::min(x0, x1), y0 - th * 0.5f, std::max(x0, x1), y0 + th * 0.5f, c);
        } else if (fabsf(x1 - x0) < 0.02f) {
            emitBar(x0 - th * 0.5f, std::min(y0, y1), x0 + th * 0.5f, std::max(y0, y1), c);
        } else {
            // Diagonal stroke approximated cleanly by 3 stepped micro-segments (stays ultra low-poly)
            for (int k = 0; k < 3; k++) {
                float t0 = float(k) / 3.f, t1 = float(k + 1) / 3.f;
                float mx = x0 + (x1 - x0) * (t0 + t1) * 0.5f;
                float my = y0 + (y1 - y0) * (t0 + t1) * 0.5f;
                float hw = std::max(th * 0.55f, fabsf(x1 - x0) / 5.2f);
                float hh = std::max(th * 0.55f, fabsf(y1 - y0) / 5.2f);
                emitBar(mx - hw, my - hh, mx + hw, my + hh, c);
            }
        }
    };

    const float totalW = 4.f * charW + 3.f * gap;
    const float startX = cx - totalW * 0.5f;
    const float baseY = cy - charH * 0.5f;

    // Outer double neon border frame around 「极夜改装」
    const float padX = 0.28f, padY = 0.20f;
    const float fx0 = startX - padX, fx1 = startX + totalW + padX;
    const float fy0 = baseY - padY, fy1 = baseY + charH + padY;
    emitBar(fx0, fy1 - 0.036f, fx1, fy1, neonPink);
    emitBar(fx0, fy0, fx1, fy0 + 0.036f, neonCyan);
    emitBar(fx0, fy0, fx0 + 0.036f, fy1, neonCyan);
    emitBar(fx1 - 0.036f, fy0, fx1, fy1, neonPink);

    // 1. 「极」 (木 + 及)
    {
        float ox = startX;
        stroke(ox, baseY, 0.05f, 0.68f, 0.40f, 0.68f, neonCyan);
        stroke(ox, baseY, 0.22f, 0.06f, 0.22f, 0.94f, neonCyan);
        stroke(ox, baseY, 0.22f, 0.65f, 0.06f, 0.24f, neonCyan);
        stroke(ox, baseY, 0.24f, 0.58f, 0.38f, 0.36f, neonCyan);
        // 右部 及
        stroke(ox, baseY, 0.48f, 0.86f, 0.88f, 0.86f, neonCyan);
        stroke(ox, baseY, 0.56f, 0.86f, 0.44f, 0.12f, neonCyan);
        stroke(ox, baseY, 0.54f, 0.56f, 0.88f, 0.56f, neonCyan);
        stroke(ox, baseY, 0.86f, 0.56f, 0.50f, 0.08f, neonCyan);
        stroke(ox, baseY, 0.54f, 0.46f, 0.94f, 0.08f, neonCyan);
    }

    // 2. 「夜」 (亠 + 亻 + 夕)
    {
        float ox = startX + (charW + gap) * 1.f;
        stroke(ox, baseY, 0.48f, 0.84f, 0.48f, 0.96f, neonCyan);
        stroke(ox, baseY, 0.08f, 0.80f, 0.92f, 0.80f, neonCyan);
        // 左侧 亻
        stroke(ox, baseY, 0.32f, 0.72f, 0.10f, 0.36f, neonCyan);
        stroke(ox, baseY, 0.24f, 0.52f, 0.24f, 0.06f, neonCyan);
        // 右侧 夕/夊
        stroke(ox, baseY, 0.44f, 0.64f, 0.84f, 0.64f, neonCyan);
        stroke(ox, baseY, 0.56f, 0.74f, 0.38f, 0.40f, neonCyan);
        stroke(ox, baseY, 0.82f, 0.64f, 0.42f, 0.08f, neonCyan);
        stroke(ox, baseY, 0.46f, 0.44f, 0.92f, 0.08f, neonCyan);
    }

    // 3. 「改」 (己 + 攵)
    {
        float ox = startX + (charW + gap) * 2.f;
        stroke(ox, baseY, 0.08f, 0.86f, 0.42f, 0.86f, neonPink);
        stroke(ox, baseY, 0.42f, 0.54f, 0.42f, 0.86f, neonPink);
        stroke(ox, baseY, 0.08f, 0.54f, 0.42f, 0.54f, neonPink);
        stroke(ox, baseY, 0.08f, 0.16f, 0.08f, 0.54f, neonPink);
        stroke(ox, baseY, 0.08f, 0.16f, 0.44f, 0.16f, neonPink);
        // 右侧 攵
        stroke(ox, baseY, 0.62f, 0.92f, 0.48f, 0.52f, neonPink);
        stroke(ox, baseY, 0.56f, 0.68f, 0.94f, 0.68f, neonPink);
        stroke(ox, baseY, 0.84f, 0.68f, 0.48f, 0.08f, neonPink);
        stroke(ox, baseY, 0.54f, 0.54f, 0.94f, 0.08f, neonPink);
    }

    // 4. 「装」 (壮 + 衣)
    {
        float ox = startX + (charW + gap) * 3.f;
        // 上部 壮
        stroke(ox, baseY, 0.30f, 0.56f, 0.30f, 0.95f, neonPink);
        stroke(ox, baseY, 0.10f, 0.72f, 0.30f, 0.72f, neonPink);
        stroke(ox, baseY, 0.44f, 0.78f, 0.92f, 0.78f, neonPink);
        stroke(ox, baseY, 0.68f, 0.58f, 0.68f, 0.95f, neonPink);
        stroke(ox, baseY, 0.48f, 0.58f, 0.88f, 0.58f, neonPink);
        // 下部 衣
        stroke(ox, baseY, 0.10f, 0.44f, 0.90f, 0.44f, neonPink);
        stroke(ox, baseY, 0.48f, 0.44f, 0.10f, 0.18f, neonPink);
        stroke(ox, baseY, 0.34f, 0.08f, 0.34f, 0.36f, neonPink);
        stroke(ox, baseY, 0.34f, 0.08f, 0.58f, 0.18f, neonPink);
        stroke(ox, baseY, 0.52f, 0.40f, 0.92f, 0.08f, neonPink);
    }
}

// Build emissive cyan/magenta neon strips, 「极夜改装」 neon sign, ceiling LED tubes,
// work-lamp tubes, spotlight emitters & turntable ring.
// Shared between the real tuning shop pass (mirror=false) and Pass 1 reflection pass (mirror=true).
static inline void emitShowroomLightsAndRing(MeshBatch& mb, bool detailed, bool mirror) {
    const Color cyanCore = wsCol(0x6AF4FF, MAT_EMISSIVE);
    const Color cyanSoft = wsCol(0x1EC8F0, MAT_EMISSIVE);
    const Color magentaSoft = wsCol(0xFF3CC2, MAT_EMISSIVE);
    const Color whiteTube = wsCol(0xEEF6FF, MAT_EMISSIVE);
    const Color warmWork = wsCol(0xFFE7BA, MAT_EMISSIVE);
    const Color spotLamp = wsCol(0xFFFBF2, MAT_EMISSIVE);
    const Color pillarLight = wsCol(0xC6ECFF, MAT_EMISSIVE);

    auto emitBox = [&](float x0, float y0, float z0, float x1, float y1, float z1, Color c) {
        if (mirror) {
            Color mc = { c.r * 0.82f, c.g * 0.84f, c.b * 0.88f, c.a };
            addMirroredBox(mb, x0, y0, z0, x1, y1, z1, mc);
        } else {
            addBoxOut(mb, Mat4::identity(), x0, y0, z0, x1, y1, z1, c);
        }
    };

    // 1. Iconic 「极夜改装」 glowing neon sign on back feature wall (-Z)
    emitNeonSignJiYeGaiZhuang(mb, -3.20f, 3.05f, -10.50f, 0.82f, 0.92f, 0.24f, mirror);

    // 2. Double horizontal cyan neon wall strips wrapping around the (-X, -Z) corner
    const float wX = -10.55f;
    const float wZ = -10.55f;
    emitBox(wX, 3.55f, -10.55f, wX + 0.08f, 3.63f, 2.20f, cyanCore);
    emitBox(wX, 3.12f, -10.55f, wX + 0.08f, 3.19f, 2.20f, cyanSoft);
    // Back-wall horizontal accent flanking the neon sign
    emitBox(-10.55f, 3.55f, wZ, -5.85f, 3.63f, wZ + 0.08f, cyanCore);
    emitBox(-0.45f, 3.55f, wZ, 8.80f, 3.63f, wZ + 0.08f, cyanCore);

    // 3. Tall vertical cyan light columns on far-left wall
    emitBox(-10.95f, 0.05f, 3.20f, -10.82f, 3.85f, 3.52f, cyanCore);
    emitBox(-10.95f, 0.05f, 4.20f, -10.82f, 3.85f, 4.52f, magentaSoft);

    // 4. Secondary walls (+X and +Z) cyan/magenta accent strips for cohesive 360-degree orbit
    emitBox(10.55f, 3.45f, -7.50f, 10.63f, 3.53f, 7.50f, cyanSoft);
    emitBox(-5.10f, 3.92f, 10.48f, 5.10f, 4.02f, 10.56f, cyanCore); // garage door header bar
    if (detailed) {
        emitBox(10.55f, 2.95f, -5.40f, 10.63f, 3.01f, 1.80f, magentaSoft);
        // Under-cabinet warm LED shop work-light strip above tool workbench
        emitBox(4.55f, 2.24f, -10.35f, 8.20f, 2.30f, -10.22f, warmWork);
        // Wheel display rack top LED bar on left wall
        emitBox(-10.32f, 2.68f, -5.30f, -10.20f, 2.74f, -0.35f, whiteTube);
        // Tripod portable work lamp glowing LED heads (left & right corners)
        emitBox(-8.62f, 1.62f, -5.92f, -8.38f, 1.84f, -5.72f, warmWork);
        emitBox( 8.32f, 1.62f, -6.32f,  8.56f, 1.84f, -6.12f, warmWork);
    }

    // 5. Structural pillar vertical light slits
    emitBox(-1.95f, 0.12f, -9.12f, -1.87f, 4.25f, -9.04f, pillarLight);
    if (detailed) {
        emitBox(8.98f, 0.12f, -2.05f, 9.06f, 4.25f, -1.95f, pillarLight);
        emitBox(-9.06f, 0.12f, 7.85f, -8.98f, 4.25f, 7.95f, cyanSoft);
    }

    // 6. Ceiling linear LED studio & shop work-light tubes
    const float sy0 = CEIL_SOFFIT_Y - 0.06f;
    const float sy1 = CEIL_SOFFIT_Y - 0.01f;
    emitBox(-10.15f, sy0, -6.50f, -10.03f, sy1, 5.80f, whiteTube);
    emitBox(-6.00f, sy0, -10.15f, 8.50f, sy1, -10.03f, whiteTube);
    emitBox(10.03f, sy0, -6.50f, 10.15f, sy1, 6.50f, whiteTube);
    emitBox(-6.50f, sy0, 10.03f, 6.50f, sy1, 10.15f, whiteTube);

    const float cy0 = CEIL_MAIN_Y - 0.08f;
    const float cy1 = CEIL_MAIN_Y - 0.02f;
    emitBox(-2.45f, cy0, -5.80f, -2.31f, cy1, 5.80f, whiteTube);
    emitBox(-0.07f, cy0, -5.80f,  0.07f, cy1, 5.80f, whiteTube);
    emitBox( 2.31f, cy0, -5.80f,  2.45f, cy1, 5.80f, whiteTube);

    // 7. Track spotlight glowing emitters
    if (detailed) {
        static const float SPOT_POS[6][3] = {
            { -6.5f, CEIL_SOFFIT_Y - 0.14f, -8.8f },
            { -1.8f, CEIL_SOFFIT_Y - 0.14f, -8.8f },
            {  3.8f, CEIL_SOFFIT_Y - 0.14f, -8.8f },
            { -8.8f, CEIL_SOFFIT_Y - 0.14f, -3.5f },
            {  8.8f, CEIL_SOFFIT_Y - 0.14f, -2.5f },
            {  0.0f, CEIL_SOFFIT_Y - 0.14f,  8.8f },
        };
        for (int i = 0; i < 6; i++) {
            const float sx = SPOT_POS[i][0], sy = SPOT_POS[i][1], sz = SPOT_POS[i][2];
            emitBox(sx - 0.055f, sy - 0.03f, sz - 0.055f, sx + 0.055f, sy + 0.02f, sz + 0.055f, spotLamp);
        }
    }

    // 8. Glowing cyan LED perimeter ring around the circular turntable
    const int segs = detailed ? 64 : 36;
    const float yRingTop = TURNTABLE_TOP_Y - 0.002f;
    const float yRingBot = TURNTABLE_TOP_Y - 0.012f;
    const Color ringCol = mirror
        ? Color{ cyanCore.r * 0.90f, cyanCore.g * 0.92f, cyanCore.b * 0.95f, MAT_EMISSIVE }
        : cyanCore;
    for (int s = 0; s < segs; s++) {
        float a0 = 2.f * PI_F * float(s) / float(segs);
        float a1 = 2.f * PI_F * float(s + 1) / float(segs);
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        float yt = mirror ? (2.f * FLOOR_Y - yRingTop) : yRingTop;
        float yb = mirror ? (2.f * FLOOR_Y - yRingBot) : yRingBot;
        float R0[3] = { c0 * TURNTABLE_RIM_IN, yt, s0 * TURNTABLE_RIM_IN };
        float R1[3] = { c1 * TURNTABLE_RIM_IN, yt, s1 * TURNTABLE_RIM_IN };
        float R2[3] = { c1 * TURNTABLE_RIM_OUT, yb, s1 * TURNTABLE_RIM_OUT };
        float R3[3] = { c0 * TURNTABLE_RIM_OUT, yb, s0 * TURNTABLE_RIM_OUT };
        if (mirror) {
            mb.quad3(R0, R3, R2, R1, ringCol);
        } else {
            mb.quad3(R0, R1, R2, R3, ringCol);
        }
    }
}

// Build complete 360-degree "极夜改装" tuning shop static geometry into one merged MeshBatch:
//   - Dark industrial garage enclosure, feature walls, concrete pillars, ceiling soffit
//   - Two-post hydraulic car lift columns & overhead equalizer beam
//   - Mechanic rolling red tool cabinet, workbench & pegboard tool wall
//   - 3-tier alloy wheel display rack (6 3D multi-spoke wheels)
//   - Stacked rubber tire piles in multiple bays
//   - Aftermarket spoiler & aero parts storage shelving
//   - Brand-free abstract geometric motorsport art posters
//   - Industrial roll-up garage shutter door (+Z front wall)
//   - Galvanized ceiling HVAC ducts & overhead exhaust fan
//   - Tripod portable work lamps & glowing 「极夜改装」 neon sign
static inline void buildShowroomOpaque(MeshBatch& out, bool detailed) {
    out.clear();
    const Color wallDark = wsCol(0x161B24, MAT_WALL);
    const Color wallPanel = wsCol(0x1C2330, MAT_WALL);
    const Color pillarCol = wsCol(0x232B38, MAT_WALL);
    const Color ceilingDark = wsCol(0x10141C, MAT_WALL);
    const Color soffitCol = wsCol(0x181F2B, MAT_WALL);
    const Color frameDark = wsCol(0x0D1118, MAT_WALL);
    const Color skirtCol = wsCol(0x161C26, MAT_WALL);
    const Color trimCol = wsCol(0x2A3444, MAT_WALL);
    const Color steelMed = wsCol(0x4A5668, MAT_WALL);
    const Color steelBright = wsCol(0x76859A, MAT_WALL);
    const Color liftYellow = wsCol(0xE2A01E, MAT_WALL);
    const Color liftRed = wsCol(0xC62834, MAT_WALL);
    const Color toolRed = wsCol(0xB8202C, MAT_WALL);
    const Color rackBlue = wsCol(0x1E4B80, MAT_WALL);
    const Color tireRub = wsCol(0x14171D, MAT_WALL);
    const Color posterWhite = wsCol(0xD8E2F0, MAT_WALL);
    const Color posterCyan = wsCol(0x1AC8E8, MAT_WALL);
    const Color posterRed = wsCol(0xD82842, MAT_WALL);
    const Color posterAmber = wsCol(0xEA9A22, MAT_WALL);

    const float R = ROOM_HALF;
    const float T = 0.35f;
    const float yBot = FLOOR_Y - 0.05f;

    // ---- 1. Outer enclosing garage shell (4 walls + main ceiling) ----
    addBoxOut(out, Mat4::identity(), -R - T, yBot, -R - T, -R, CEIL_MAIN_Y + 0.3f,  R + T, wallDark);
    addBoxOut(out, Mat4::identity(),  R,     yBot, -R - T,  R + T, CEIL_MAIN_Y + 0.3f,  R + T, wallDark);
    addBoxOut(out, Mat4::identity(), -R,     yBot, -R - T,  R, CEIL_MAIN_Y + 0.3f, -R, wallDark);
    addBoxOut(out, Mat4::identity(), -R,     yBot,  R,      R, CEIL_MAIN_Y + 0.3f,  R + T, wallDark);
    addBoxOut(out, Mat4::identity(), -R - T, CEIL_MAIN_Y, -R - T, R + T, CEIL_MAIN_Y + 0.3f, R + T, ceilingDark);

    // ---- 2. Stepped feature walls + neon sign dark backboard ----
    addBoxOut(out, Mat4::identity(), -R, yBot, -R, -10.60f, CEIL_SOFFIT_Y, 2.20f, wallPanel);
    addBoxOut(out, Mat4::identity(), -10.60f, yBot, -R, -2.20f, CEIL_SOFFIT_Y, -10.60f, wallPanel);
    // Dark recessed panel directly behind 「极夜改装」 neon sign for crisp contrast
    addBoxOut(out, Mat4::identity(), -5.65f, 2.30f, -10.62f, -0.75f, 3.80f, -10.52f, frameDark);
    addBoxOut(out, Mat4::identity(), 10.65f, yBot, -8.20f, R, CEIL_SOFFIT_Y, 8.20f, wallPanel);
    addBoxOut(out, Mat4::identity(), -8.20f, yBot, 10.65f, 8.20f, CEIL_SOFFIT_Y, R, wallPanel);

    // ---- 3. Concrete architectural pillars ----
    addBoxOut(out, Mat4::identity(), -2.02f, yBot, -10.15f, -0.95f, CEIL_SOFFIT_Y, -9.12f, pillarCol);
    if (detailed) {
        addBoxOut(out, Mat4::identity(), 9.06f, yBot, -2.55f, 10.10f, CEIL_SOFFIT_Y, -1.45f, pillarCol);
        addBoxOut(out, Mat4::identity(), -10.10f, yBot, 7.40f, -9.06f, CEIL_SOFFIT_Y, 8.55f, pillarCol);
        addBoxOut(out, Mat4::identity(), -R, yBot, 2.85f, -10.96f, CEIL_SOFFIT_Y, 6.20f, frameDark);
    }

    // ---- 4. Two-Post Hydraulic Car Lift (举升机立柱, strictly outside camera orbit r >= 9.2m) ----
    {
        const float liftZ = -8.75f;
        const float liftXs[2] = { -7.60f, -3.70f };
        for (float lx : liftXs) {
            // Base anchor plate
            addBoxOut(out, Mat4::identity(), lx - 0.34f, FLOOR_Y, liftZ - 0.32f,
                      lx + 0.34f, FLOOR_Y + 0.06f, liftZ + 0.32f, frameDark);
            // Main industrial yellow H-post column
            addBoxOut(out, Mat4::identity(), lx - 0.18f, FLOOR_Y + 0.06f, liftZ - 0.20f,
                      lx + 0.18f, 3.85f, liftZ + 0.20f, liftYellow);
            // Hydraulic power-pack cylinder & dark carriage sleeve
            addBoxOut(out, Mat4::identity(), lx - 0.22f, 0.42f, liftZ - 0.23f,
                      lx + 0.22f, 1.05f, liftZ + 0.23f, liftRed);
            if (detailed) {
                // Parked swing-out lift arms pointing inward toward bay
                float dir = (lx < -5.5f) ? 1.f : -1.f;
                addBoxOut(out, Mat4::identity(), lx + (dir > 0 ? 0.18f : -0.95f), 0.22f, liftZ + 0.02f,
                          lx + (dir > 0 ? 0.95f : -0.18f), 0.34f, liftZ + 0.24f, steelMed);
                addBoxOut(out, Mat4::identity(), lx + (dir > 0 ? 0.18f : -0.82f), 0.22f, liftZ - 0.24f,
                          lx + (dir > 0 ? 0.82f : -0.18f), 0.34f, liftZ - 0.04f, steelMed);
                // Control motor unit on left column
                if (dir > 0) {
                    addBoxOut(out, Mat4::identity(), lx - 0.38f, 1.25f, liftZ - 0.14f,
                              lx - 0.18f, 1.85f, liftZ + 0.14f, frameDark);
                }
            }
        }
        // Overhead equalizer gantry crossbar connecting the two lift posts
        addBoxOut(out, Mat4::identity(), liftXs[0] - 0.18f, 3.72f, liftZ - 0.16f,
                  liftXs[1] + 0.18f, 3.94f, liftZ + 0.16f, liftYellow);
    }

    // ---- 5. Mechanic Rolling Tool Cabinet, Workbench & Pegboard Tool Wall (工具柜 / 工具墙, back-right -Z) ----
    {
        // Red rolling 5-drawer tool chest at X=[1.8, 3.7], Z=[-10.9, -10.1]
        addBoxOut(out, Mat4::identity(), 1.85f, FLOOR_Y + 0.08f, -10.95f, 3.65f, 1.04f, -10.10f, toolRed);
        addBoxOut(out, Mat4::identity(), 1.82f, 1.04f, -10.98f, 3.68f, 1.10f, -10.06f, frameDark); // rubber top mat
        // Caster wheels under tool chest
        addBoxOut(out, Mat4::identity(), 1.92f, FLOOR_Y, -10.88f, 2.08f, FLOOR_Y + 0.08f, -10.72f, frameDark);
        addBoxOut(out, Mat4::identity(), 3.42f, FLOOR_Y, -10.88f, 3.58f, FLOOR_Y + 0.08f, -10.72f, frameDark);
        addBoxOut(out, Mat4::identity(), 1.92f, FLOOR_Y, -10.30f, 2.08f, FLOOR_Y + 0.08f, -10.14f, frameDark);
        addBoxOut(out, Mat4::identity(), 3.42f, FLOOR_Y, -10.30f, 3.58f, FLOOR_Y + 0.08f, -10.14f, frameDark);
        if (detailed) {
            // Chrome drawer handle strips (5 drawers)
            for (int d = 0; d < 5; d++) {
                float dy = 0.18f + float(d) * 0.165f;
                addBoxOut(out, Mat4::identity(), 1.96f, dy, -10.10f, 3.54f, dy + 0.035f, -10.05f, steelBright);
            }
        }
        // Heavy steel workbench + dark pegboard tool wall at X=[4.1, 8.5], Z=[-11.0, -10.1]
        addBoxOut(out, Mat4::identity(), 4.10f, 0.88f, -11.05f, 8.50f, 0.98f, -10.10f, steelMed); // bench top
        addBoxOut(out, Mat4::identity(), 4.18f, FLOOR_Y, -10.98f, 4.32f, 0.88f, -10.18f, frameDark);
        addBoxOut(out, Mat4::identity(), 8.28f, FLOOR_Y, -10.98f, 8.42f, 0.88f, -10.18f, frameDark);
        addBoxOut(out, Mat4::identity(), 4.32f, 0.24f, -10.92f, 8.28f, 0.30f, -10.22f, trimCol);
        // Pegboard panel on back wall
        addBoxOut(out, Mat4::identity(), 4.15f, 1.15f, -11.15f, 8.45f, 2.55f, -11.02f, frameDark);
        addBoxOut(out, Mat4::identity(), 4.10f, 2.55f, -11.18f, 8.50f, 2.66f, -10.65f, trimCol); // top valance
        if (detailed) {
            // Hanging wrench / ratchet / torque-bar silhouettes across the pegboard
            for (int t = 0; t < 8; t++) {
                float tx = 4.45f + float(t) * 0.48f;
                float th = 0.42f + float(t % 3) * 0.18f;
                addBoxOut(out, Mat4::identity(), tx - 0.04f, 1.48f, -11.02f, tx + 0.04f, 1.48f + th, -10.95f, steelBright);
                addBoxOut(out, Mat4::identity(), tx - 0.09f, 1.48f + th - 0.08f, -11.02f, tx + 0.09f, 1.48f + th + 0.04f, -10.94f,
                          (t % 2 == 0) ? steelBright : toolRed);
            }
            // Small red toolbox & impact wrench resting on workbench
            addBoxOut(out, Mat4::identity(), 4.65f, 0.98f, -10.75f, 5.45f, 1.32f, -10.28f, toolRed);
            addBoxOut(out, Mat4::identity(), 6.30f, 0.98f, -10.65f, 6.75f, 1.24f, -10.35f, liftYellow);
        }
    }

    // ---- 6. Alloy Wheel Display Rack (轮毂展示架, left -X wall, X=[-10.5,-9.5], Z=[-5.4,-0.2]) ----
    {
        // Vertical dark steel frame posts + 3 horizontal shelf rails
        const float rx0 = -10.50f, rx1 = -9.65f;
        addBoxOut(out, Mat4::identity(), rx0, FLOOR_Y, -5.35f, rx1, 2.72f, -5.23f, frameDark);
        addBoxOut(out, Mat4::identity(), rx0, FLOOR_Y, -0.35f, rx1, 2.72f, -0.23f, frameDark);
        addBoxOut(out, Mat4::identity(), rx0, 0.30f, -5.35f, rx1, 0.38f, -0.23f, steelMed);
        addBoxOut(out, Mat4::identity(), rx0, 1.42f, -5.35f, rx1, 1.50f, -0.23f, steelMed);
        addBoxOut(out, Mat4::identity(), rx0, 2.62f, -5.35f, rx1, 2.72f, -0.23f, trimCol);

        // Display wheels: 2 tiers x 3 wheels on detailed, 1 tier x 3 on low
        static const uint32_t RIM_HEX[6] = { 0xC8D4E4, 0xD8AA46, 0x9C6B42, 0x262C36, 0xBCC6D6, 0xE2B852 };
        const int rows = detailed ? 2 : 1;
        for (int row = 0; row < rows; row++) {
            float wy = (row == 0) ? 0.78f : 1.90f;
            for (int col = 0; col < 3; col++) {
                float wz = -4.35f + float(col) * 1.55f;
                int idx = row * 3 + col;
                addDisplayWheelX(out, -9.98f, wy, wz, 0.38f, 0.27f, 0.24f,
                                 tireRub, wsCol(RIM_HEX[idx], MAT_WALL),
                                 wsCol((idx % 2 == 0) ? 0xD82838 : 0x22C8E8, MAT_WALL));
            }
        }
    }

    // ---- 7. Aftermarket Spoiler & Parts Storage Shelving (尾翼/配件货架, right +X wall) ----
    {
        const float sx0 = 9.45f, sx1 = 10.55f;
        const float sz0 = -5.50f, sz1 = 1.60f;
        // Blue industrial rack uprights
        addBoxOut(out, Mat4::identity(), sx0, FLOOR_Y, sz0, sx0 + 0.12f, 3.15f, sz0 + 0.12f, rackBlue);
        addBoxOut(out, Mat4::identity(), sx1 - 0.12f, FLOOR_Y, sz0, sx1, 3.15f, sz0 + 0.12f, rackBlue);
        addBoxOut(out, Mat4::identity(), sx0, FLOOR_Y, sz1 - 0.12f, sx0 + 0.12f, 3.15f, sz1, rackBlue);
        addBoxOut(out, Mat4::identity(), sx1 - 0.12f, FLOOR_Y, sz1 - 0.12f, sx1, 3.15f, sz1, rackBlue);
        // 3 orange-accented heavy shelving decks
        const float shelfYs[3] = { 0.45f, 1.48f, 2.52f };
        for (float sy : shelfYs) {
            addBoxOut(out, Mat4::identity(), sx0, sy, sz0, sx1, sy + 0.08f, sz1, liftYellow);
            addBoxOut(out, Mat4::identity(), sx0 + 0.06f, sy + 0.08f, sz0 + 0.08f, sx1 - 0.06f, sy + 0.11f, sz1 - 0.08f, trimCol);
        }
        // Spare GT Spoilers / Wings displayed on middle & upper shelves
        auto addShelfSpoiler = [&](float yBase, float zMid, Color bladeCol) {
            addBoxOut(out, Mat4::identity(), 9.75f, yBase + 0.24f, zMid - 0.95f, 10.18f, yBase + 0.30f, zMid + 0.95f, bladeCol);
            // Endplates
            addBoxOut(out, Mat4::identity(), 9.68f, yBase + 0.14f, zMid - 0.98f, 10.22f, yBase + 0.42f, zMid - 0.92f, frameDark);
            addBoxOut(out, Mat4::identity(), 9.68f, yBase + 0.14f, zMid + 0.92f, 10.22f, yBase + 0.42f, zMid + 0.98f, frameDark);
            // Mounting struts
            addBoxOut(out, Mat4::identity(), 9.90f, yBase, zMid - 0.44f, 10.04f, yBase + 0.24f, zMid - 0.38f, steelMed);
            addBoxOut(out, Mat4::identity(), 9.90f, yBase, zMid + 0.38f, 10.04f, yBase + 0.24f, zMid + 0.44f, steelMed);
        };
        addShelfSpoiler(1.59f, -3.70f, frameDark);
        addShelfSpoiler(1.59f, -0.50f, posterRed);
        if (detailed) {
            addShelfSpoiler(2.63f, -2.10f, posterCyan);
            // Paint & racing oil canisters + exhaust pipes on bottom shelf
            for (int k = 0; k < 5; k++) {
                float cz = -4.80f + float(k) * 0.55f;
                Color canCol = (k % 3 == 0) ? posterCyan : ((k % 3 == 1) ? liftYellow : toolRed);
                addBoxOut(out, Mat4::identity(), 9.68f, 0.56f, cz - 0.14f, 10.02f, 1.04f, cz + 0.14f, canCol);
            }
            // Twin chrome aftermarket exhaust mufflers on bottom shelf
            addBoxOut(out, Mat4::identity(), 9.65f, 0.58f, -1.30f, 10.20f, 0.84f, 0.70f, steelBright);
            addBoxOut(out, Mat4::identity(), 9.62f, 0.88f, -1.10f, 10.16f, 1.08f, 0.50f, steelMed);
        }
    }

    // ---- 8. Stacked Rubber Tire Piles (轮胎堆, placed in safe corners r >= 9.6m) ----
    {
        const int tSeg = detailed ? 12 : 8;
        // Stack A: back-left corner (-9.3, -7.8) — 4 tires high
        for (int i = 0; i < (detailed ? 4 : 2); i++) {
            float ox = (i == 2) ? 0.05f : ((i == 3) ? -0.04f : 0.f);
            float oz = (i == 1) ? -0.04f : ((i == 3) ? 0.05f : 0.f);
            addTireRingY(out, -9.25f + ox, FLOOR_Y + float(i) * 0.27f, -7.65f + oz,
                         0.40f, 0.22f, 0.26f, tSeg, tireRub);
        }
        // Stack B: right-front bay (+9.25, +3.65) — 3 tires high
        for (int i = 0; i < (detailed ? 3 : 2); i++) {
            float ox = (i == 1) ? -0.05f : 0.f;
            addTireRingY(out, 9.25f + ox, FLOOR_Y + float(i) * 0.27f, 3.65f,
                         0.40f, 0.22f, 0.26f, tSeg, tireRub);
        }
        // Stack C (detailed): left-front beside posters (-9.45, +2.05) — 3 tires high
        if (detailed) {
            for (int i = 0; i < 3; i++) {
                addTireRingY(out, -9.45f, FLOOR_Y + float(i) * 0.27f, 2.05f,
                             0.39f, 0.21f, 0.26f, tSeg, tireRub);
            }
        }
    }

    // ---- 9. Framed Brand-Free Abstract Motorsport Art Posters (墙上海报框) ----
    if (detailed) {
        // Poster 1 & 2 on -X wall (Z = +5.6..+7.6, +8.1..+9.9) facing +X
        auto addWallPosterX = [&](float xWall, float z0, float z1, float y0, float y1,
                                  Color cA, Color cB, Color cC, bool facePosX) {
            float xBack = facePosX ? xWall : (xWall - 0.06f);
            float xArt  = facePosX ? (xWall + 0.04f) : (xWall - 0.09f);
            // Dark frame
            addBoxOut(out, Mat4::identity(), xBack, y0, z0, xBack + 0.06f, y1, z1, frameDark);
            // Inner canvas background
            addBoxOut(out, Mat4::identity(), xArt, y0 + 0.08f, z0 + 0.08f,
                      xArt + 0.02f, y1 - 0.08f, z1 - 0.08f, posterWhite);
            // Abstract bold racing color blocks (zero text/brand)
            float zm = (z0 + z1) * 0.5f, ym = (y0 + y1) * 0.5f;
            addBoxOut(out, Mat4::identity(), xArt + (facePosX ? 0.015f : -0.015f), ym - 0.12f, z0 + 0.14f,
                      xArt + (facePosX ? 0.032f : 0.002f), y1 - 0.16f, zm + 0.12f, cA);
            addBoxOut(out, Mat4::identity(), xArt + (facePosX ? 0.015f : -0.015f), y0 + 0.16f, zm - 0.25f,
                      xArt + (facePosX ? 0.032f : 0.002f), ym + 0.05f, z1 - 0.14f, cB);
            addBoxOut(out, Mat4::identity(), xArt + (facePosX ? 0.020f : -0.020f), y0 + 0.22f, z0 + 0.18f,
                      xArt + (facePosX ? 0.036f : -0.004f), y0 + 0.42f, z1 - 0.18f, cC);
        };
        addWallPosterX(-10.60f, 5.20f, 6.80f, 1.35f, 3.25f, posterRed, posterCyan, frameDark, true);
        addWallPosterX( 10.62f, 5.00f, 6.70f, 1.35f, 3.25f, posterCyan, posterAmber, frameDark, false);
        addWallPosterX( 10.62f, 7.10f, 8.70f, 1.35f, 3.25f, posterRed, frameDark, posterAmber, false);
    }

    // ---- 10. Front Wall (+Z) Industrial Roll-Up Garage Shutter Door (complete 360-degree enclosure) ----
    {
        const float doorZ = 10.56f;
        // Side steel guide rails
        addBoxOut(out, Mat4::identity(), -5.00f, FLOOR_Y, doorZ - 0.18f, -4.80f, 3.92f, doorZ + 0.06f, frameDark);
        addBoxOut(out, Mat4::identity(),  4.80f, FLOOR_Y, doorZ - 0.18f,  5.00f, 3.92f, doorZ + 0.06f, frameDark);
        // Overhead shutter roller housing box
        addBoxOut(out, Mat4::identity(), -5.05f, 3.85f, doorZ - 0.26f, 5.05f, 4.32f, doorZ + 0.08f, trimCol);
        // Horizontal slatted shutter panels
        const int slats = detailed ? 10 : 5;
        for (int s = 0; s < slats; s++) {
            float sy0 = FLOOR_Y + float(s) * (3.85f / float(slats));
            float sy1 = sy0 + (3.85f / float(slats)) - 0.035f;
            Color sc = (s % 2 == 0) ? pillarCol : trimCol;
            addBoxOut(out, Mat4::identity(), -4.80f, sy0, doorZ - 0.06f, 4.80f, sy1, doorZ + 0.04f, sc);
        }
        // Yellow industrial corner safety bollards beside garage door
        addBoxOut(out, Mat4::identity(), -5.32f, FLOOR_Y, doorZ - 0.50f, -5.12f, 0.92f, doorZ - 0.30f, liftYellow);
        addBoxOut(out, Mat4::identity(),  5.12f, FLOOR_Y, doorZ - 0.50f,  5.32f, 0.92f, doorZ - 0.30f, liftYellow);
    }

    // ---- 11. Tripod Portable LED Work Lamps (工作灯, left & right back corners) ----
    if (detailed) {
        const float lampPos[2][2] = { { -8.50f, -5.82f }, { 8.44f, -6.22f } };
        for (int k = 0; k < 2; k++) {
            float lx = lampPos[k][0], lz = lampPos[k][1];
            // Central telescoping mast
            addBoxOut(out, Mat4::identity(), lx - 0.03f, FLOOR_Y + 0.22f, lz - 0.03f, lx + 0.03f, 1.62f, lz + 0.03f, frameDark);
            // 3 splayed tripod feet
            addBoxOut(out, Mat4::identity(), lx - 0.36f, FLOOR_Y, lz - 0.04f, lx + 0.36f, FLOOR_Y + 0.06f, lz + 0.04f, liftYellow);
            addBoxOut(out, Mat4::identity(), lx - 0.04f, FLOOR_Y, lz - 0.36f, lx + 0.04f, FLOOR_Y + 0.06f, lz + 0.36f, liftYellow);
            // Lamp housing shroud
            addBoxOut(out, Mat4::identity(), lx - 0.16f, 1.56f, lz - 0.14f, lx + 0.16f, 1.90f, lz + 0.08f, liftYellow);
        }
    }

    // ---- 12. Ceiling Soffit, Structural Beams, HVAC Ducts & Industrial Ceiling Fan (吊扇 / 通风管) ----
    addBoxOut(out, Mat4::identity(), -R, CEIL_SOFFIT_Y, -R, -SOFFIT_INNER, CEIL_MAIN_Y,  R, soffitCol);
    addBoxOut(out, Mat4::identity(),  SOFFIT_INNER, CEIL_SOFFIT_Y, -R,  R, CEIL_MAIN_Y,  R, soffitCol);
    addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_SOFFIT_Y, -R,  SOFFIT_INNER, CEIL_MAIN_Y, -SOFFIT_INNER, soffitCol);
    addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_SOFFIT_Y,  SOFFIT_INNER, SOFFIT_INNER, CEIL_MAIN_Y,  R, soffitCol);

    if (detailed) {
        // Structural cross-beams
        addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_MAIN_Y - 0.18f, -4.60f, SOFFIT_INNER, CEIL_MAIN_Y, -4.38f, frameDark);
        addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_MAIN_Y - 0.18f,  4.38f, SOFFIT_INNER, CEIL_MAIN_Y,  4.60f, frameDark);

        // Twin galvanized steel HVAC ventilation ducts along X = +-6.8m
        for (int side = -1; side <= 1; side += 2) {
            float dx = float(side) * 6.85f;
            addBoxOut(out, Mat4::identity(), dx - 0.42f, CEIL_MAIN_Y - 0.56f, -8.50f,
                      dx + 0.42f, CEIL_MAIN_Y - 0.08f, 8.50f, steelMed);
            // Duct flange rings every 3.5m
            for (float fz = -7.0f; fz <= 7.01f; fz += 3.5f) {
                addBoxOut(out, Mat4::identity(), dx - 0.48f, CEIL_MAIN_Y - 0.61f, fz - 0.06f,
                          dx + 0.48f, CEIL_MAIN_Y - 0.04f, fz + 0.06f, frameDark);
            }
        }

        // Overhead industrial ceiling exhaust fan centered at (0, 4.92, 0)
        const float fanY = CEIL_MAIN_Y - 0.36f;
        addBoxOut(out, Mat4::identity(), -0.06f, fanY, -0.06f, 0.06f, CEIL_MAIN_Y, 0.06f, frameDark); // downrod
        addBoxOut(out, Mat4::identity(), -0.26f, fanY - 0.12f, -0.26f, 0.26f, fanY + 0.08f, 0.26f, trimCol); // motor hub
        // 6 industrial fan blades radiating out to 1.65m
        for (int b = 0; b < 6; b++) {
            float ang = float(b) * (PI_F / 3.f) + 0.25f;
            Mat4 rot = Mat4::mul(Mat4::translate(0.f, fanY - 0.04f, 0.f),
                       Mat4::mul(Mat4::rotY(ang), Mat4::rotX(0.18f)));
            addBoxOut(out, rot, -0.11f, -0.015f, 0.24f, 0.11f, 0.015f, 1.62f, steelMed);
        }

        // Track spotlight housings
        static const float SPOT_POS[6][3] = {
            { -6.5f, CEIL_SOFFIT_Y - 0.09f, -8.8f },
            { -1.8f, CEIL_SOFFIT_Y - 0.09f, -8.8f },
            {  3.8f, CEIL_SOFFIT_Y - 0.09f, -8.8f },
            { -8.8f, CEIL_SOFFIT_Y - 0.09f, -3.5f },
            {  8.8f, CEIL_SOFFIT_Y - 0.09f, -2.5f },
            {  0.0f, CEIL_SOFFIT_Y - 0.09f,  8.8f },
        };
        for (int i = 0; i < 6; i++) {
            const float sx = SPOT_POS[i][0], sy = SPOT_POS[i][1], sz = SPOT_POS[i][2];
            addBoxOut(out, Mat4::identity(), sx - 0.09f, sy - 0.05f, sz - 0.09f, sx + 0.09f, sy + 0.12f, sz + 0.09f, frameDark);
        }
    }

    // ---- 13. Circular turntable outer metallic bezel & beveled dark skirt ----
    const int segs = detailed ? 64 : 36;
    for (int s = 0; s < segs; s++) {
        float a0 = 2.f * PI_F * float(s) / float(segs);
        float a1 = 2.f * PI_F * float(s + 1) / float(segs);
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        float T0[3] = { c0 * TURNTABLE_RADIUS, TURNTABLE_TOP_Y, s0 * TURNTABLE_RADIUS };
        float T1[3] = { c1 * TURNTABLE_RADIUS, TURNTABLE_TOP_Y, s1 * TURNTABLE_RADIUS };
        float T2[3] = { c1 * TURNTABLE_RIM_IN, TURNTABLE_TOP_Y - 0.002f, s1 * TURNTABLE_RIM_IN };
        float T3[3] = { c0 * TURNTABLE_RIM_IN, TURNTABLE_TOP_Y - 0.002f, s0 * TURNTABLE_RIM_IN };
        out.quad3(T0, T1, T2, T3, trimCol);
        float B0[3] = { c0 * TURNTABLE_RIM_OUT, TURNTABLE_TOP_Y - 0.012f, s0 * TURNTABLE_RIM_OUT };
        float B1[3] = { c1 * TURNTABLE_RIM_OUT, TURNTABLE_TOP_Y - 0.012f, s1 * TURNTABLE_RIM_OUT };
        float B2[3] = { c1 * TURNTABLE_SKIRT_OUT, FLOOR_Y + 0.001f, s1 * TURNTABLE_SKIRT_OUT };
        float B3[3] = { c0 * TURNTABLE_SKIRT_OUT, FLOOR_Y + 0.001f, s0 * TURNTABLE_SKIRT_OUT };
        out.quad3(B0, B1, B2, B3, skirtCol);
    }

    // ---- 14. All glowing neon signs, wall strips, ceiling tubes, work lamps & cyan turntable ring ----
    emitShowroomLightsAndRing(out, detailed, false);
}

// Build semi-transparent polished showroom floor (Y = FLOOR_Y) and circular dark brushed
// turntable deck (Y = TURNTABLE_TOP_Y). Rendered in Pass 2 over the Pass 1 mirror reflection.
static inline void buildShowroomFloorAndDeck(MeshBatch& out, bool detailed) {
    out.clear();
    const Color floorBase = wsCol(0x0E131B, MAT_FLOOR);
    const Color deckBase = wsCol(0x1D222B, MAT_DECK);

    const float R = ROOM_HALF + 0.1f;
    float F0[3] = { -R, FLOOR_Y, -R };
    float F1[3] = { -R, FLOOR_Y,  R };
    float F2[3] = {  R, FLOOR_Y,  R };
    float F3[3] = {  R, FLOOR_Y, -R };
    float nUp[3] = { 0.f, 1.f, 0.f };
    out.quadN(F0, nUp, F1, nUp, F2, nUp, F3, nUp, floorBase);

    const int segs = detailed ? 64 : 36;
    for (int s = 0; s < segs; s++) {
        float a0 = 2.f * PI_F * float(s) / float(segs);
        float a1 = 2.f * PI_F * float(s + 1) / float(segs);
        float x0 = cosf(a0) * TURNTABLE_RADIUS, z0 = sinf(a0) * TURNTABLE_RADIUS;
        float x1 = cosf(a1) * TURNTABLE_RADIUS, z1 = sinf(a1) * TURNTABLE_RADIUS;
        out.tri(0.f, TURNTABLE_TOP_Y, 0.f, x1, TURNTABLE_TOP_Y, z1, x0, TURNTABLE_TOP_Y, z0,
                0.f, 1.f, 0.f, deckBase);
    }
}

// Build mirrored tuning-shop light strips, 「极夜改装」 neon sign, lift columns, tool chest & turntable ring for Pass 1.
static inline void buildShowroomMirrorProps(MeshBatch& out, bool detailed) {
    out.clear();
    const Color mPillar = wsCol(0x11151C, MAT_WALL);
    const Color mLift = wsCol(0x705012, MAT_WALL);
    const Color mTool = wsCol(0x5E121A, MAT_WALL);
    addMirroredBox(out, -2.02f, FLOOR_Y, -10.15f, -0.95f, CEIL_SOFFIT_Y, -9.12f, mPillar);
    // Mirrored lift posts & tool cabinet silhouettes so the shop feels deeply grounded in the glossy floor
    addMirroredBox(out, -7.78f, FLOOR_Y, -8.95f, -7.42f, 3.85f, -8.55f, mLift);
    addMirroredBox(out, -3.88f, FLOOR_Y, -8.95f, -3.52f, 3.85f, -8.55f, mLift);
    if (detailed) {
        addMirroredBox(out, 1.85f, FLOOR_Y, -10.95f, 3.65f, 1.04f, -10.10f, mTool);
        addMirroredBox(out, 9.06f, FLOOR_Y, -2.55f, 10.10f, CEIL_SOFFIT_Y, -1.45f, mPillar);
    }
    emitShowroomLightsAndRing(out, detailed, true);
}

// Soft feathered elliptical shadow disc: center has full alpha, perimeter fades smoothly to 0.
static inline void addFeatheredOval(MeshBatch& alphaFx, const Mat4& root,
                                    float cx, float y, float cz,
                                    float rx, float rz, float centerAlpha, int segs) {
    const Color cCenter = { 0.006f, 0.010f, 0.018f, centerAlpha };
    const Color cEdge = { 0.006f, 0.010f, 0.018f, 0.0f };
    float C[3];
    xformPt(root, cx, y, cz, C);
    for (int s = 0; s < segs; s++) {
        float a0 = 2.f * PI_F * float(s) / float(segs);
        float a1 = 2.f * PI_F * float(s + 1) / float(segs);
        float P0[3], P1[3];
        xformPt(root, cx + cosf(a0) * rx, y, cz + sinf(a0) * rz, P0);
        xformPt(root, cx + cosf(a1) * rx, y, cz + sinf(a1) * rz, P1);
        alphaFx.vert(C[0], C[1], C[2], 0.f, 1.f, 0.f, cCenter);
        alphaFx.vert(P0[0], P0[1], P0[2], 0.f, 1.f, 0.f, cEdge);
        alphaFx.vert(P1[0], P1[1], P1[2], 0.f, 1.f, 0.f, cEdge);
    }
}

// Multi-layered soft contact shadow tailored to each vehicle's exact wheel footprint & track width.
static inline void buildWorkshopContactShadow(MeshBatch& alphaFx, const Mat4& root, int bodyModel) {
    const CarCustom::VehicleMounts mounts = CarCustom::vehicleMounts(bodyModel);
    const float trackHalf = 0.5f * (fabsf(mounts.wheelPos[0][0]) + fabsf(mounts.wheelPos[1][0]));
    const float bodyRx = trackHalf + 0.34f;
    // 1. Wide ambient penumbra + dense chassis core AO + deep underbody sill shadow
    addFeatheredOval(alphaFx, root, 0.f, 0.0040f, -0.02f, bodyRx + 0.36f, 2.72f, 0.40f, 24);
    addFeatheredOval(alphaFx, root, 0.f, 0.0050f, -0.02f, bodyRx,         2.32f, 0.68f, 24);
    addFeatheredOval(alphaFx, root, 0.f, 0.0058f, -0.02f, trackHalf * 0.94f, 1.96f, 0.80f, 20);
    // 2. Per-tire deep grounded contact patches (outer rubber penumbra + razor-tight contact pad)
    for (int w = 0; w < 4; w++) {
        const float wx = mounts.wheelPos[w][0];
        const float wz = mounts.wheelPos[w][2];
        const float tireR = mounts.wheelRadius;
        addFeatheredOval(alphaFx, root, wx, 0.0066f, wz, 0.34f, tireR * 1.55f, 0.54f, 16);
        addFeatheredOval(alphaFx, root, wx, 0.0074f, wz, 0.22f, tireR * 0.98f, 0.92f, 16);
        addFeatheredOval(alphaFx, root, wx, 0.0080f, wz, 0.14f, tireR * 0.56f, 0.96f, 12);
    }
}

// Additive holographic pulse ring / install flash when customizing parts in the workshop.
// progress in [0..1] (0 = fresh swap, 1 = faded out).
static inline void buildSwapFlashFx(MeshBatch& fx, int bodyModel, int tabCategory, float progress) {
    if (progress <= 0.f || progress >= 1.f) return;
    const float fade = (1.f - progress) * (1.f - progress);
    const Color cCore = (tabCategory == 1 || tabCategory == 2)
        ? Color{ 0.35f, 0.92f, 1.00f, 0.72f * fade }
        : ((tabCategory == 3 || tabCategory == 4)
            ? Color{ 1.00f, 0.78f, 0.24f, 0.78f * fade }
            : Color{ 0.95f, 0.32f, 0.88f, 0.70f * fade });
    const Color cZero = { cCore.r, cCore.g, cCore.b, 0.f };

    auto emitGroundRing = [&](float cx, float y, float cz, float rIn, float rOut, int segs) {
        for (int s = 0; s < segs; s++) {
            float a0 = 2.f * PI_F * float(s) / float(segs);
            float a1 = 2.f * PI_F * float(s + 1) / float(segs);
            float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
            float I0[3] = { cx + c0 * rIn,  y, cz + s0 * rIn  };
            float I1[3] = { cx + c1 * rIn,  y, cz + s1 * rIn  };
            float O0[3] = { cx + c0 * rOut, y, cz + s0 * rOut };
            float O1[3] = { cx + c1 * rOut, y, cz + s1 * rOut };
            fx.vert(I0[0], I0[1], I0[2], 0.f, 1.f, 0.f, cCore);
            fx.vert(I1[0], I1[1], I1[2], 0.f, 1.f, 0.f, cCore);
            fx.vert(O1[0], O1[1], O1[2], 0.f, 1.f, 0.f, cZero);
            fx.vert(I0[0], I0[1], I0[2], 0.f, 1.f, 0.f, cCore);
            fx.vert(O1[0], O1[1], O1[2], 0.f, 1.f, 0.f, cZero);
            fx.vert(O0[0], O0[1], O0[2], 0.f, 1.f, 0.f, cZero);
        }
    };

    const CarCustom::VehicleMounts mounts = CarCustom::vehicleMounts(bodyModel);
    if (tabCategory == 4) {
        // Expanding energy rings around all 4 wheels
        float r0 = 0.25f + progress * 0.65f;
        for (int w = 0; w < 4; w++) {
            emitGroundRing(mounts.wheelPos[w][0], 0.025f, mounts.wheelPos[w][2], r0, r0 + 0.28f, 20);
        }
    } else if (tabCategory == 3 || tabCategory == 6) {
        // Focused halo pulse at rear deck / spoiler / plate
        float r0 = 0.35f + progress * 1.15f;
        emitGroundRing(0.f, mounts.spoilerPos[1] - 0.02f, mounts.spoilerPos[2], r0 * 0.6f, r0 + 0.35f, 24);
    } else {
        // Full turntable expanding shockwave ring + rising scan halo around vehicle
        float r0 = 1.65f + progress * 1.75f;
        emitGroundRing(0.f, 0.022f, 0.f, r0, r0 + 0.45f, 36);
        float scanY = 0.12f + progress * 1.35f;
        emitGroundRing(0.f, scanY, 0.f, 1.25f, 1.55f, 28);
    }
}

} // namespace Workshop
