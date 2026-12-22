// Shared vehicle workshop customization model, palettes, and measured mount tables.
#pragma once
#include <cstdint>

namespace CarCustom {

static constexpr int BODY_SU7 = 0;
static constexpr int BODY_LYNK08 = 1;
static constexpr int BODY_COUNT = 2;

static constexpr int WRAP_SOLID = 0;
static constexpr int WRAP_GRADIENT = 1;
static constexpr int WRAP_STRIPES = 2;
static constexpr int WRAP_CARBON = 3;
static constexpr int WRAP_MATTE = 4;
static constexpr int WRAP_NEON_EDGE = 5;
static constexpr int WRAP_COUNT = 6;

static constexpr int SPOILER_NONE = 0;
static constexpr int SPOILER_LIP = 1;
static constexpr int SPOILER_STREET = 2;
static constexpr int SPOILER_DUAL = 3;
static constexpr int SPOILER_GT = 4;
static constexpr int SPOILER_COUNT = 5;

static constexpr int WHEEL_STOCK = 0;
static constexpr int WHEEL_FORGED = 1;
static constexpr int WHEEL_WORK = 2;
static constexpr int WHEEL_COUNT = 3;

static constexpr int WHEEL_COL_SILVER = 0;
static constexpr int WHEEL_COL_BLACK = 1;
static constexpr int WHEEL_COL_GOLD = 2;
static constexpr int WHEEL_COL_BRONZE = 3;
static constexpr int WHEEL_COL_COUNT = 4;

static constexpr int UNDERGLOW_OFF = 0;
static constexpr int UNDERGLOW_CYAN = 1;
static constexpr int UNDERGLOW_MAGENTA = 2;
static constexpr int UNDERGLOW_PURPLE = 3;
static constexpr int UNDERGLOW_GREEN = 4;
static constexpr int UNDERGLOW_ORANGE = 5;
static constexpr int UNDERGLOW_COUNT = 6;

static constexpr int EXHAUST_BLUE = 0;
static constexpr int EXHAUST_PURPLE = 1;
static constexpr int EXHAUST_GREEN = 2;
static constexpr int EXHAUST_ORANGE = 3;
static constexpr int EXHAUST_COUNT = 4;

struct Config {
    int bodyModel = BODY_SU7;
    uint32_t paintRgb = 0x1CA6D4;
    int wrapStyle = WRAP_SOLID;
    int spoilerStyle = SPOILER_NONE;
    int wheelStyle = WHEEL_STOCK;
    int wheelColor = WHEEL_COL_SILVER;
    int underglowColor = UNDERGLOW_OFF;
    int exhaustColor = EXHAUST_BLUE;
};

static inline int clampInt(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline Config sanitize(Config c) {
    c.bodyModel = clampInt(c.bodyModel, 0, BODY_COUNT - 1);
    c.paintRgb &= 0xFFFFFFu;
    c.wrapStyle = clampInt(c.wrapStyle, 0, WRAP_COUNT - 1);
    c.spoilerStyle = clampInt(c.spoilerStyle, 0, SPOILER_COUNT - 1);
    c.wheelStyle = clampInt(c.wheelStyle, 0, WHEEL_COUNT - 1);
    c.wheelColor = clampInt(c.wheelColor, 0, WHEEL_COL_COUNT - 1);
    c.underglowColor = clampInt(c.underglowColor, 0, UNDERGLOW_COUNT - 1);
    c.exhaustColor = clampInt(c.exhaustColor, 0, EXHAUST_COUNT - 1);
    return c;
}

static inline uint32_t wheelColorRgb(int idx) {
    switch (clampInt(idx, 0, WHEEL_COL_COUNT - 1)) {
        case WHEEL_COL_BLACK:  return 0x20242C;
        case WHEEL_COL_GOLD:   return 0xD8AA46;
        case WHEEL_COL_BRONZE: return 0x9C6B42;
        default:               return 0xC8D1DD; // silver
    }
}

static inline uint32_t underglowRgb(int idx) {
    switch (clampInt(idx, 0, UNDERGLOW_COUNT - 1)) {
        case UNDERGLOW_CYAN:    return 0x00E8FF;
        case UNDERGLOW_MAGENTA: return 0xFF28A8;
        case UNDERGLOW_PURPLE:  return 0x9B3CFF;
        case UNDERGLOW_GREEN:   return 0x22FF66;
        case UNDERGLOW_ORANGE:  return 0xFF7A18;
        default:                return 0x000000;
    }
}

struct ExhaustPalette {
    uint32_t outer;
    uint32_t inner;
    uint32_t fin;
};

static inline ExhaustPalette exhaustPalette(int idx) {
    switch (clampInt(idx, 0, EXHAUST_COUNT - 1)) {
        case EXHAUST_PURPLE: return { 0x9C2EFF, 0xEBD4FF, 0xC25EFF };
        case EXHAUST_GREEN:  return { 0x18E868, 0xCEFFE0, 0x42FF8A };
        case EXHAUST_ORANGE: return { 0xFF5A10, 0xFFE6B4, 0xFF8C24 };
        default:             return { 0x00B8FF, 0xC8FAFF, 0x1CE0FF }; // blue
    }
}

// Secondary wrap color derived from primary paint & wrap style.
static inline uint32_t wrapSecondaryRgb(uint32_t paintRgb, int wrapStyle) {
    const unsigned r = (paintRgb >> 16) & 255u;
    const unsigned g = (paintRgb >> 8) & 255u;
    const unsigned b = paintRgb & 255u;
    const unsigned luma = (r * 77u + g * 150u + b * 29u) >> 8;
    if (wrapStyle == WRAP_STRIPES) {
        // High-contrast racing stripes: crisp white on dark paints, deep carbon-black on light paints.
        return luma > 165u ? 0x141820u : 0xF2F6FCu;
    }
    if (wrapStyle == WRAP_NEON_EDGE) {
        // Vivid cyber glow color: pick bright neon tint matching or complementing paint hue.
        if (b >= r && b >= g) return 0x00F0FFu;
        if (r > g + 35u && r > b + 20u) return 0xFF3898u;
        if (g > r + 20u) return 0x28FF88u;
        return 0x20E8FFu;
    }
    if (wrapStyle == WRAP_GRADIENT) {
        // Harmonious rear-to-front contrasting tone.
        if (luma < 45u) return 0x2468A8u;
        if (luma > 195u) return 0x1E6BA8u;
        if (b > r + 20u) return 0x7E2CE0u; // blue -> violet
        if (r > b + 40u) return 0xFFB828u; // orange/red -> gold
        if (g > r + 15u) return 0x14A8B8u; // green -> teal
        return 0x18B8E8u;                  // neutral/purple -> cyan
    }
    return paintRgb;
}

// Measured attachment points in normalized 4.50m car-local space (+Z forward, Y=0 ground, X centered).
struct VehicleMounts {
    float wheelPos[4][3];   // FL(+X,+Z), FR(-X,+Z), RL(+X,-Z), RR(-X,-Z)
    float rimDiam;          // alloy rim outer diameter matching tire inner bead
    float rimWidth;         // alloy rim width along axle
    float wheelRadius;      // tire rolling radius (for visual spin)
    float spoilerPos[3];    // mount point for spoiler base (minY=0)
    float spoilerWidth;     // target spoiler span along X
    float spoilerPitchRad;  // slight pitch adjustment around X
    float platePos[3];      // rear license plate center
    float plateHalfW;       // plate half-width
    float plateHalfH;       // plate half-height
    float plateTiltRad;     // tilt about X so plate lies flush with bumper
    float exhaustX;
    float exhaustY;
    float exhaustZ;
};

static inline VehicleMounts vehicleMounts(int bodyModel) {
    if (bodyModel == BODY_LYNK08) {
        // Measured from normalized LynkCo08.glb (2.025 x 1.567 x 4.500 m):
        //   TireMtl centers: (±0.760, 0.348, +1.373 / -1.283), outer diam 0.695m, inner bead ~0.483..0.582m
        //   RimMtl outer diam 0.582m, width 0.234m
        //   Rear roof/tailgate upper edge: X[-0.636,+0.637], Y~1.480m, Z~-1.72m
        //   Rear bumper plate recess (EXT_5_106): X[-0.22,+0.22], Y[0.515,0.645], Z=-2.244m
        return {
            {
                {  0.760f, 0.348f,  1.373f },
                { -0.760f, 0.348f,  1.373f },
                {  0.760f, 0.348f, -1.283f },
                { -0.760f, 0.348f, -1.283f },
            },
            0.576f,
            0.232f,
            0.348f,
            { 0.f, 1.452f, -1.70f },
            1.18f,
            0.03f,
            { 0.f, 0.580f, -2.256f },
            0.215f,
            0.062f,
            0.05f,
            0.46f,
            0.26f,
            -2.23f,
        };
    }
    // Measured from normalized XiaomiSU7.glb (2.018 x 1.294 x 4.500 m):
    //   Mesh3Mtl centers: FL(+0.774,0.325,+1.355), FR(-0.755,0.325,+1.361),
    //                     RL(+0.778,0.325,-1.358), RR(-0.781,0.325,-1.337)
    //   Mesh3Mtl outer diam 0.505m, width 0.219m; tire outer diam 0.649m
    //   Rear trunk deck at Z=-2.02m: Y~0.905m, trunk width ~1.48m
    //   Rear bumper plate recess at Y[0.46,0.58]: Z=-2.244m
    return {
        {
            {  0.774f, 0.325f,  1.355f },
            { -0.755f, 0.325f,  1.361f },
            {  0.778f, 0.325f, -1.358f },
            { -0.781f, 0.325f, -1.337f },
        },
        0.506f,
        0.218f,
        0.325f,
        { 0.f, 0.885f, -2.03f },
        1.42f,
        0.0f,
        { 0.f, 0.520f, -2.258f },
        0.210f,
        0.058f,
        0.04f,
        0.42f,
        0.24f,
        -2.17f,
    };
}

} // namespace CarCustom
