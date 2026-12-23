// Procedural luxury automotive showroom geometry, planar mirror matrix,
// turntable with glowing cyan perimeter ring, and per-tire grounded contact shadows.
// Designed for OpenGL ES 2.0 with zero external dependencies and low triangle count.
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
static constexpr float SOFFIT_INNER = 8.85f; // Strictly outside max camera orbit radius (~6.95m at max zoom)

// Hero front 3/4 camera defaults matching the dark luxury showroom reference framing.
static constexpr float DEFAULT_YAW = 0.72f;     // Front-left 3/4 view (+X, +Z quadrant)
static constexpr float DEFAULT_PITCH = 0.145f;  // Slightly low heroic stance (~8.3 deg)
static constexpr float DEFAULT_DIST = 5.85f;    // Shows full car + cyan turntable ring + floor reflection
static constexpr float TARGET_Y = 0.14f;        // Keeps car & reflection centered above bottom UI dock
static constexpr float CAM_Y_BIAS = 0.10f;
static constexpr float MIN_PITCH = 0.06f;
static constexpr float MAX_PITCH = 0.56f;
static constexpr float MIN_DIST = 3.35f;
static constexpr float MAX_DIST = 8.20f;
static constexpr float AUTO_ORBIT_SPEED = 0.18f;

// Material class encoded in vertex Color.a for the dedicated showroom fragment shader:
//   <= 0.15 : Emissive LED strips / cyan ring / ceiling light tubes / spotlight cores
//   0.15..0.45 : Polished dark showroom floor (alpha-blended over Pass 1 mirror reflection)
//   0.45..0.70 : Circular dark brushed-slate turntable deck (subtle reflection + radial grain)
//   > 0.70 : Architectural dark walls, pillars, glass mullions, ceiling soffit, turntable skirt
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

// Build emissive cyan neon wall strips, ceiling LED tubes, spotlight emitters & turntable ring.
// Shared between the real showroom pass (mirror=false) and Pass 1 reflection pass (mirror=true).
static inline void emitShowroomLightsAndRing(MeshBatch& mb, bool detailed, bool mirror) {
    const Color cyanCore = wsCol(0x6AF4FF, MAT_EMISSIVE);
    const Color cyanSoft = wsCol(0x1EC8F0, MAT_EMISSIVE);
    const Color whiteTube = wsCol(0xEEF6FF, MAT_EMISSIVE);
    const Color spotLamp = wsCol(0xFFFBF2, MAT_EMISSIVE);
    const Color warmAlcove = wsCol(0xC98D56, MAT_EMISSIVE);
    const Color pillarLight = wsCol(0xC6ECFF, MAT_EMISSIVE);

    auto emitBox = [&](float x0, float y0, float z0, float x1, float y1, float z1, Color c) {
        if (mirror) {
            // Attenuate reflected light intensity slightly for realistic dark epoxy absorption
            Color mc = { c.r * 0.82f, c.g * 0.84f, c.b * 0.88f, c.a };
            addMirroredBox(mb, x0, y0, z0, x1, y1, z1, mc);
        } else {
            addBoxOut(mb, Mat4::identity(), x0, y0, z0, x1, y1, z1, c);
        }
    };

    // 1. Iconic double horizontal cyan neon wall strips wrapping around the (-X, -Z) feature corner
    const float wX = -10.55f;
    const float wZ = -10.55f;
    // Along X = -10.55 wall (Z from -10.55 to +1.8)
    emitBox(wX, 2.98f, -10.55f, wX + 0.08f, 3.06f, 1.80f, cyanCore);
    emitBox(wX, 2.52f, -10.55f, wX + 0.08f, 2.60f, 1.80f, cyanCore);
    // Wrap onto Z = -10.55 wall (X from -10.55 to -2.4)
    emitBox(-10.55f, 2.98f, wZ, -2.40f, 3.06f, wZ + 0.08f, cyanCore);
    emitBox(-10.55f, 2.52f, wZ, -2.40f, 2.60f, wZ + 0.08f, cyanCore);
    // Vertical cyan drop accent connecting lower horizontal strip toward floor
    emitBox(-6.60f, 0.20f, wZ, -6.52f, 2.56f, wZ + 0.08f, cyanCore);
    emitBox(wX, 0.25f, -3.90f, wX + 0.08f, 2.56f, -3.82f, cyanSoft);

    // 2. Tall vertical cyan light columns on far-left wall (matches reference left vertical glow bars)
    emitBox(-10.95f, 0.05f, 3.20f, -10.82f, 3.85f, 3.55f, cyanCore);
    emitBox(-10.95f, 0.05f, 4.30f, -10.82f, 3.85f, 4.65f, cyanSoft);
    if (detailed) {
        emitBox(-10.95f, 0.05f, 5.40f, -10.82f, 3.85f, 5.62f, cyanSoft);
    }

    // 3. Secondary walls (+X and +Z) cyan accent strips so 360-degree orbiting stays cohesive
    emitBox(10.55f, 2.75f, -7.50f, 10.63f, 2.83f, 7.50f, cyanSoft);
    emitBox(-7.50f, 2.75f, 10.55f, 7.50f, 2.83f, 10.63f, cyanSoft);
    if (detailed) {
        emitBox(10.55f, 2.32f, -4.50f, 10.63f, 2.38f, 4.50f, cyanCore);
        emitBox(-4.50f, 2.32f, 10.55f, 4.50f, 2.38f, 10.63f, cyanCore);
    }

    // 4. Architectural concrete pillar vertical light slits
    emitBox(-1.95f, 0.12f, -9.12f, -1.85f, 4.25f, -9.04f, pillarLight);
    if (detailed) {
        emitBox(8.98f, 0.12f, -2.05f, 9.06f, 4.25f, -1.95f, pillarLight);
        emitBox(1.85f, 0.12f, 9.04f, 1.95f, 4.25f, 9.12f, cyanSoft);
        emitBox(-9.06f, 0.12f, 7.85f, -8.98f, 4.25f, 7.95f, cyanSoft);
    }

    // 5. Right-side recessed luxury display alcove subtle warm accent strips (depth & warm/cool balance)
    if (detailed) {
        emitBox(3.40f, 2.48f, -11.35f, 8.20f, 2.55f, -11.28f, warmAlcove);
        emitBox(3.60f, 1.52f, -11.35f, 8.00f, 1.57f, -11.29f, warmAlcove);
        emitBox(3.60f, 0.65f, -11.35f, 8.00f, 0.69f, -11.29f, warmAlcove);
    }

    // 6. Ceiling recessed linear LED light tubes (visible along upper frame & reflected in floor)
    // Perimeter soffit tubes at Y = CEIL_SOFFIT_Y - 0.04
    const float sy0 = CEIL_SOFFIT_Y - 0.06f;
    const float sy1 = CEIL_SOFFIT_Y - 0.01f;
    // Left perimeter linear tubes
    emitBox(-10.15f, sy0, -6.50f, -10.03f, sy1, 5.80f, whiteTube);
    // Back-right perimeter linear tubes
    emitBox(-6.00f, sy0, -10.15f, 8.50f, sy1, -10.03f, whiteTube);
    emitBox(1.50f, sy0, -9.25f, 8.20f, sy1, -9.15f, whiteTube);
    // Opposite perimeter tubes for 360 orbit
    emitBox(10.03f, sy0, -6.50f, 10.15f, sy1, 6.50f, whiteTube);
    emitBox(-6.50f, sy0, 10.03f, 6.50f, sy1, 10.15f, whiteTube);

    // Central high ceiling linear studio light bars directly above the car
    const float cy0 = CEIL_MAIN_Y - 0.08f;
    const float cy1 = CEIL_MAIN_Y - 0.02f;
    emitBox(-2.45f, cy0, -5.80f, -2.31f, cy1, 5.80f, whiteTube);
    emitBox(-0.07f, cy0, -5.80f,  0.07f, cy1, 5.80f, whiteTube);
    emitBox( 2.31f, cy0, -5.80f,  2.45f, cy1, 5.80f, whiteTube);

    // 7. Track spotlight glowing emitters (8 perimeter + 4 inner)
    if (detailed) {
        static const float SPOT_POS[8][3] = {
            { -6.5f, CEIL_SOFFIT_Y - 0.14f, -8.8f },
            { -3.2f, CEIL_SOFFIT_Y - 0.14f, -8.8f },
            {  0.8f, CEIL_SOFFIT_Y - 0.14f, -8.8f },
            {  4.6f, CEIL_SOFFIT_Y - 0.14f, -8.8f },
            { -8.8f, CEIL_SOFFIT_Y - 0.14f, -4.5f },
            { -8.8f, CEIL_SOFFIT_Y - 0.14f,  0.5f },
            {  8.8f, CEIL_SOFFIT_Y - 0.14f, -2.5f },
            {  0.0f, CEIL_SOFFIT_Y - 0.14f,  8.8f },
        };
        for (int i = 0; i < 8; i++) {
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

// Build opaque showroom architectural enclosure: dark walls, stepped feature wall,
// concrete pillars, glass-framed right display alcove, ceiling soffits/beams/spotlights,
// turntable beveled outer rim/skirt, and all glowing cyan/white light strips.
static inline void buildShowroomOpaque(MeshBatch& out, bool detailed) {
    out.clear();
    const Color wallDark = wsCol(0x161B24, MAT_WALL);
    const Color wallPanel = wsCol(0x1C2330, MAT_WALL);
    const Color pillarCol = wsCol(0x222A36, MAT_WALL);
    const Color ceilingDark = wsCol(0x10141C, MAT_WALL);
    const Color soffitCol = wsCol(0x181F2B, MAT_WALL);
    const Color frameDark = wsCol(0x0D1118, MAT_WALL);
    const Color alcoveBack = wsCol(0x1F1B18, MAT_WALL);
    const Color skirtCol = wsCol(0x161C26, MAT_WALL);
    const Color trimCol = wsCol(0x283242, MAT_WALL);

    const float R = ROOM_HALF;
    const float T = 0.35f;
    const float yBot = FLOOR_Y - 0.05f;

    // ---- 1. Outer enclosing room shell (4 walls + main ceiling) ----
    addBoxOut(out, Mat4::identity(), -R - T, yBot, -R - T, -R, CEIL_MAIN_Y + 0.3f,  R + T, wallDark); // -X wall
    addBoxOut(out, Mat4::identity(),  R,     yBot, -R - T,  R + T, CEIL_MAIN_Y + 0.3f,  R + T, wallDark); // +X wall
    addBoxOut(out, Mat4::identity(), -R,     yBot, -R - T,  R, CEIL_MAIN_Y + 0.3f, -R, wallDark); // -Z wall
    addBoxOut(out, Mat4::identity(), -R,     yBot,  R,      R, CEIL_MAIN_Y + 0.3f,  R + T, wallDark); // +Z wall
    addBoxOut(out, Mat4::identity(), -R - T, CEIL_MAIN_Y, -R - T, R + T, CEIL_MAIN_Y + 0.3f, R + T, ceilingDark);

    // ---- 2. Stepped architectural feature wall in (-X, -Z) corner (holds double cyan strips) ----
    addBoxOut(out, Mat4::identity(), -R, yBot, -R, -10.60f, CEIL_SOFFIT_Y, 2.00f, wallPanel);
    addBoxOut(out, Mat4::identity(), -10.60f, yBot, -R, -2.20f, CEIL_SOFFIT_Y, -10.60f, wallPanel);
    // Secondary wall panel cladding on +X and +Z for 360-degree richness
    addBoxOut(out, Mat4::identity(), 10.65f, yBot, -8.20f, R, CEIL_SOFFIT_Y, 8.20f, wallPanel);
    addBoxOut(out, Mat4::identity(), -8.20f, yBot, 10.65f, 8.20f, CEIL_SOFFIT_Y, R, wallPanel);

    // ---- 3. Structural dark architectural concrete pillars ----
    // Hero center-right pillar behind car (matches concrete pillar with vertical light in ref-workshop.webp)
    addBoxOut(out, Mat4::identity(), -2.02f, yBot, -10.15f, -0.78f, CEIL_SOFFIT_Y, -9.12f, pillarCol);
    if (detailed) {
        addBoxOut(out, Mat4::identity(), 9.06f, yBot, -2.55f, 10.10f, CEIL_SOFFIT_Y, -1.45f, pillarCol);
        addBoxOut(out, Mat4::identity(), 1.35f, yBot, 9.12f, 2.55f, CEIL_SOFFIT_Y, 10.15f, pillarCol);
        addBoxOut(out, Mat4::identity(), -10.10f, yBot, 7.40f, -9.06f, CEIL_SOFFIT_Y, 8.55f, pillarCol);
        // Far-left vertical light column dark frames
        addBoxOut(out, Mat4::identity(), -R, yBot, 2.85f, -10.96f, CEIL_SOFFIT_Y, 6.20f, frameDark);
    }

    // ---- 4. Right-side recessed luxury display alcove & wheel stand silhouette ----
    if (detailed) {
        // Warm-tinted dark back wall inside alcove
        addBoxOut(out, Mat4::identity(), 2.80f, yBot, -R + 0.05f, 9.00f, CEIL_SOFFIT_Y, -11.38f, alcoveBack);
        // Dark shelf plinths & glass partition mullions
        addBoxOut(out, Mat4::identity(), 3.30f, 0.52f, -11.38f, 8.40f, 0.62f, -10.65f, frameDark);
        addBoxOut(out, Mat4::identity(), 3.30f, 1.44f, -11.38f, 8.40f, 1.50f, -10.82f, frameDark);
        addBoxOut(out, Mat4::identity(), 3.30f, 2.40f, -11.38f, 8.40f, 2.46f, -10.82f, frameDark);
        // Display pedestal + sculptural wheel display silhouette on right
        addBoxOut(out, Mat4::identity(), 5.30f, yBot, -9.80f, 6.25f, 0.92f, -9.00f, pillarCol);
        addBoxOut(out, Mat4::identity(), 5.55f, 0.92f, -9.52f, 6.00f, 1.58f, -9.28f, trimCol);
        // Glass partition vertical dark steel mullions
        for (int m = 0; m < 4; m++) {
            float mx = 2.40f + float(m) * 2.25f;
            addBoxOut(out, Mat4::identity(), mx - 0.05f, yBot, -9.30f, mx + 0.05f, CEIL_SOFFIT_Y, -9.20f, frameDark);
        }
    }

    // ---- 5. Lowered perimeter ceiling soffit & central structural cross-beams ----
    // Perimeter soffit lies strictly outside SOFFIT_INNER (8.85m), never clipping camera!
    addBoxOut(out, Mat4::identity(), -R, CEIL_SOFFIT_Y, -R, -SOFFIT_INNER, CEIL_MAIN_Y,  R, soffitCol);
    addBoxOut(out, Mat4::identity(),  SOFFIT_INNER, CEIL_SOFFIT_Y, -R,  R, CEIL_MAIN_Y,  R, soffitCol);
    addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_SOFFIT_Y, -R,  SOFFIT_INNER, CEIL_MAIN_Y, -SOFFIT_INNER, soffitCol);
    addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_SOFFIT_Y,  SOFFIT_INNER, SOFFIT_INNER, CEIL_MAIN_Y,  R, soffitCol);

    if (detailed) {
        // Dark ceiling structural ribs running across central bay
        addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_MAIN_Y - 0.18f, -4.60f, SOFFIT_INNER, CEIL_MAIN_Y, -4.38f, frameDark);
        addBoxOut(out, Mat4::identity(), -SOFFIT_INNER, CEIL_MAIN_Y - 0.18f,  4.38f, SOFFIT_INNER, CEIL_MAIN_Y,  4.60f, frameDark);
        // Track spotlight housings along perimeter soffit
        static const float SPOT_POS[8][3] = {
            { -6.5f, CEIL_SOFFIT_Y - 0.09f, -8.8f },
            { -3.2f, CEIL_SOFFIT_Y - 0.09f, -8.8f },
            {  0.8f, CEIL_SOFFIT_Y - 0.09f, -8.8f },
            {  4.6f, CEIL_SOFFIT_Y - 0.09f, -8.8f },
            { -8.8f, CEIL_SOFFIT_Y - 0.09f, -4.5f },
            { -8.8f, CEIL_SOFFIT_Y - 0.09f,  0.5f },
            {  8.8f, CEIL_SOFFIT_Y - 0.09f, -2.5f },
            {  0.0f, CEIL_SOFFIT_Y - 0.09f,  8.8f },
        };
        for (int i = 0; i < 8; i++) {
            const float sx = SPOT_POS[i][0], sy = SPOT_POS[i][1], sz = SPOT_POS[i][2];
            addBoxOut(out, Mat4::identity(), sx - 0.09f, sy - 0.05f, sz - 0.09f, sx + 0.09f, sy + 0.12f, sz + 0.09f, frameDark);
        }
    }

    // ---- 6. Circular turntable outer metallic bezel & beveled dark skirt ----
    const int segs = detailed ? 64 : 36;
    for (int s = 0; s < segs; s++) {
        float a0 = 2.f * PI_F * float(s) / float(segs);
        float a1 = 2.f * PI_F * float(s + 1) / float(segs);
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        // Thin dark metallic trim between deck and glowing cyan ring
        float T0[3] = { c0 * TURNTABLE_RADIUS, TURNTABLE_TOP_Y, s0 * TURNTABLE_RADIUS };
        float T1[3] = { c1 * TURNTABLE_RADIUS, TURNTABLE_TOP_Y, s1 * TURNTABLE_RADIUS };
        float T2[3] = { c1 * TURNTABLE_RIM_IN, TURNTABLE_TOP_Y - 0.002f, s1 * TURNTABLE_RIM_IN };
        float T3[3] = { c0 * TURNTABLE_RIM_IN, TURNTABLE_TOP_Y - 0.002f, s0 * TURNTABLE_RIM_IN };
        out.quad3(T0, T1, T2, T3, trimCol);
        // Outer dark beveled apron sloping smoothly to polished floor (+1mm avoids 16-bit z-fighting)
        float B0[3] = { c0 * TURNTABLE_RIM_OUT, TURNTABLE_TOP_Y - 0.012f, s0 * TURNTABLE_RIM_OUT };
        float B1[3] = { c1 * TURNTABLE_RIM_OUT, TURNTABLE_TOP_Y - 0.012f, s1 * TURNTABLE_RIM_OUT };
        float B2[3] = { c1 * TURNTABLE_SKIRT_OUT, FLOOR_Y + 0.001f, s1 * TURNTABLE_SKIRT_OUT };
        float B3[3] = { c0 * TURNTABLE_SKIRT_OUT, FLOOR_Y + 0.001f, s0 * TURNTABLE_SKIRT_OUT };
        out.quad3(B0, B1, B2, B3, skirtCol);
    }

    // ---- 7. All glowing cyan wall strips, ceiling tubes, spotlight cores & cyan turntable ring ----
    emitShowroomLightsAndRing(out, detailed, false);
}

// Build semi-transparent polished showroom floor (Y = FLOOR_Y) and circular dark brushed
// turntable deck (Y = TURNTABLE_TOP_Y). Rendered in Pass 2 over the Pass 1 mirror reflection.
static inline void buildShowroomFloorAndDeck(MeshBatch& out, bool detailed) {
    out.clear();
    const Color floorBase = wsCol(0x0E131B, MAT_FLOOR);
    const Color deckBase = wsCol(0x1D222B, MAT_DECK);

    // 1. Polished showroom floor quad (upward normal +Y)
    const float R = ROOM_HALF + 0.1f;
    float F0[3] = { -R, FLOOR_Y, -R };
    float F1[3] = { -R, FLOOR_Y,  R };
    float F2[3] = {  R, FLOOR_Y,  R };
    float F3[3] = {  R, FLOOR_Y, -R };
    float nUp[3] = { 0.f, 1.f, 0.f };
    out.quadN(F0, nUp, F1, nUp, F2, nUp, F3, nUp, floorBase);

    // 2. Circular dark brushed turntable surface (top at Y = TURNTABLE_TOP_Y)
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

// Build mirrored showroom light strips, ceiling tubes, pillars & turntable cyan ring for Pass 1.
static inline void buildShowroomMirrorProps(MeshBatch& out, bool detailed) {
    out.clear();
    // Dark pillar silhouettes mirrored below floor for grounded depth in floor reflection
    const Color mPillar = wsCol(0x11151C, MAT_WALL);
    addMirroredBox(out, -2.02f, FLOOR_Y, -10.15f, -0.78f, CEIL_SOFFIT_Y, -9.12f, mPillar);
    if (detailed) {
        addMirroredBox(out, 9.06f, FLOOR_Y, -2.55f, 10.10f, CEIL_SOFFIT_Y, -1.45f, mPillar);
        addMirroredBox(out, 1.35f, FLOOR_Y, 9.12f, 2.55f, CEIL_SOFFIT_Y, 10.15f, mPillar);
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

// Multi-layered soft contact shadow tailored to each vehicle's exact wheel footprint:
//   - Broad soft under-chassis ambient occlusion
//   - Tight dark floorpan core shadow
//   - 4 dedicated per-tire dark contact patches + outer penumbras
static inline void buildWorkshopContactShadow(MeshBatch& alphaFx, const Mat4& root, int bodyModel) {
    const CarCustom::VehicleMounts mounts = CarCustom::vehicleMounts(bodyModel);
    // 1. Broad chassis AO feather (offsets >= 6mm above TURNTABLE_TOP_Y for 16-bit depth safety)
    addFeatheredOval(alphaFx, root, 0.f, 0.0045f, -0.04f, 1.42f, 2.66f, 0.44f, 24);
    // 2. Tight under-body dark core
    addFeatheredOval(alphaFx, root, 0.f, 0.0055f, -0.04f, 1.02f, 2.22f, 0.66f, 24);
    // 3. Per-wheel tire contact shadows (exact mount positions for SU7 / Lynk 08 / Ferrari 458)
    for (int w = 0; w < 4; w++) {
        const float wx = mounts.wheelPos[w][0];
        const float wz = mounts.wheelPos[w][2];
        // Outer soft tire penumbra
        addFeatheredOval(alphaFx, root, wx, 0.0065f, wz, 0.34f, 0.56f, 0.48f, 16);
        // Tight pitch-dark rubber contact patch directly under tread
        addFeatheredOval(alphaFx, root, wx, 0.0075f, wz, 0.21f, 0.35f, 0.86f, 16);
    }
}

} // namespace Workshop
