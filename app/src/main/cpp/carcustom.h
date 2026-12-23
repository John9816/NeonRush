// Shared vehicle workshop customization model, palettes, measured mount tables,
// interactive workshop door/hood/trunk hinge pivots, and performance quality presets.
#pragma once
#include <cstdint>

namespace CarCustom {

static constexpr int BODY_SU7 = 0;
static constexpr int BODY_LYNK08 = 1;
static constexpr int BODY_FERRARI458 = 2;
static constexpr int BODY_MODEL3 = 3;
static constexpr int BODY_MODELY = 4;
static constexpr int BODY_COUNT = 5;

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

static constexpr int QUALITY_LOW = 0;     // 流畅
static constexpr int QUALITY_MEDIUM = 1;  // 均衡
static constexpr int QUALITY_HIGH = 2;    // 高清
static constexpr int QUALITY_COUNT = 3;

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

// Preview-only workshop interactive state (never persisted to save keys).
struct InteractState {
    bool doorsOpen = false;
    bool hoodOpen = false;
    bool trunkOpen = false;
    bool lightsOn = true;
    float doorAnim = 0.f;   // 0..1 smooth animation progress
    float hoodAnim = 0.f;   // 0..1 smooth animation progress
    float trunkAnim = 0.f;  // 0..1 smooth animation progress
};

// Calibrated hinge pivots & capability flags per vehicle (in normalized 4.50m car-local coords).
struct VehicleInteract {
    bool hasDoors = true;
    bool hasRearDoors = true;
    bool hasHood = true;
    bool hasTrunk = true;
    float doorFLPivot[3];
    float doorFRPivot[3];
    float doorRLPivot[3];
    float doorRRPivot[3];
    float hoodPivot[3];
    float trunkPivot[3];
    float doorMaxRad;
    float hoodMaxRad;
    float trunkMaxRad;
    float headlightPos[2][3]; // left (+X), right (-X)
    float taillightPos[2][3]; // left (+X), right (-X)
    bool fullWidthTaillight;  // true for SU7 Star-Ring & Lynk 08 bar; false for Ferrari twin round
};

// Graphics & FX budget derived from QualityTier.
struct QualityBudget {
    int maxParticles;
    int maxSkids;
    bool enableShadows;
    float reflectionQuality;  // 0.0 = low (simple sky), 0.5 = medium, 1.0 = high (full neon env + dual clearcoat)
    float detailedCarDist;    // max distance (m) for detailed GLB AI cars
    int aaMode;               // 0 = Off (流畅), 1 = FXAA Standard (均衡), 2 = FXAA High + Sharpen (高清)
    float maxAniso;           // Max anisotropic filtering level (1.0 / 4.0 / 8.0)
    bool liveMenuScene;       // True = live 3D vehicle showroom in main menu; False = static backdrop
};

// Workshop showroom rendering budget derived from QualityTier.
struct WorkshopQuality {
    bool enablePlanarReflection; // Mirror pass of car + turntable + showroom lights
    bool mirrorUseHighPoly;      // True = mirror uses high-poly preview GLB even when panels closed
    bool detailedShowroom;       // True = full architectural walls/pillars/alcove/ceiling tracks
    float reflectQuality;        // Shader studio reflection quality [0..1]
    float floorAlphaMin;         // Polished floor minimum opacity at grazing angles (lower = stronger reflection)
    float floorAlphaMax;         // Polished floor opacity at steep/far angles
    float deckAlpha;             // Turntable dark brushed deck opacity (1.0 when planar reflection is off)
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

static inline QualityBudget qualityBudget(int tier) {
    switch (clampInt(tier, 0, QUALITY_COUNT - 1)) {
        case QUALITY_LOW:
            return { 64, 32, false, 0.15f, 42.f, 0, 1.f, false };
        case QUALITY_MEDIUM:
            return { 128, 64, true, 0.60f, 58.f, 1, 4.f, true };
        default:
            return { 192, 96, true, 1.00f, 72.f, 2, 8.f, true };
    }
}

static inline WorkshopQuality workshopQuality(int tier) {
    switch (clampInt(tier, 0, QUALITY_COUNT - 1)) {
        case QUALITY_LOW:
            return { false, false, false, 0.62f, 1.00f, 1.00f, 1.00f };
        case QUALITY_MEDIUM:
            return { true,  false, true,  0.92f, 0.52f, 0.86f, 0.86f };
        default:
            return { true,  true,  true,  1.00f, 0.42f, 0.82f, 0.82f };
    }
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
        return luma > 165u ? 0x141820u : 0xF2F6FCu;
    }
    if (wrapStyle == WRAP_NEON_EDGE) {
        if (b >= r && b >= g) return 0x00F0FFu;
        if (r > g + 35u && r > b + 20u) return 0xFF3898u;
        if (g > r + 20u) return 0x28FF88u;
        return 0x20E8FFu;
    }
    if (wrapStyle == WRAP_GRADIENT) {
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
    if (bodyModel == BODY_MODELY) {
        // Measured from normalized TeslaModelY.glb (1.922 x 1.563 x 4.500 m):
        //   Wheel centers: FL(+0.731,0.377,+1.389), FR(-0.731,0.377,+1.389),
        //                  RL(+0.731,0.377,-1.344), RR(-0.731,0.377,-1.344)
        //   Tire outer diam 0.753m (r=0.377m); Uberturbine rim outer diam 0.543m, width 0.256m
        //   Rear hatchback lip at Z=-2.11m, Y=1.182m; rear tailgate plate recess at Y=0.730m, Z=-2.254m
        return {
            {
                {  0.731f, 0.377f,  1.389f },
                { -0.731f, 0.377f,  1.389f },
                {  0.731f, 0.377f, -1.344f },
                { -0.731f, 0.377f, -1.344f },
            },
            0.543f,
            0.256f,
            0.377f,
            { 0.f, 1.182f, -2.11f },
            1.24f,
            0.03f,
            { 0.f, 0.730f, -2.254f },
            0.210f,
            0.058f,
            0.04f,
            0.46f,
            0.28f,
            -2.23f,
        };
    }
    if (bodyModel == BODY_MODEL3) {
        // Measured from normalized TeslaModel3.glb (2.010 x 1.396 x 4.500 m):
        //   Wheel centers: FL(+0.771,0.352,+1.485), FR(-0.771,0.352,+1.485),
        //                  RL(+0.771,0.352,-1.347), RR(-0.771,0.352,-1.347)
        //   Tire outer diam 0.704m (r=0.352m); Sport rim outer diam 0.554m, width 0.229m
        //   Rear trunk ducktail deck at Z=-2.06m, Y=1.072m; rear trunk plate recess at Y=0.720m, Z=-2.254m
        return {
            {
                {  0.771f, 0.352f,  1.485f },
                { -0.771f, 0.352f,  1.485f },
                {  0.771f, 0.352f, -1.347f },
                { -0.771f, 0.352f, -1.347f },
            },
            0.554f,
            0.229f,
            0.352f,
            { 0.f, 1.072f, -2.06f },
            1.34f,
            0.01f,
            { 0.f, 0.720f, -2.254f },
            0.210f,
            0.058f,
            0.04f,
            0.44f,
            0.25f,
            -2.22f,
        };
    }
    if (bodyModel == BODY_FERRARI458) {
        // Measured from normalized Ferrari458-preview/race.glb (2.245 x 1.195 x 4.500 m):
        //   P_Zero__vulcanised_rubber centers: FL(+0.833,0.352,+1.151), FR(-0.820,0.352,+1.150),
        //                                      RL(+0.811,0.352,-1.482), RR(-0.815,0.352,-1.483)
        //   Tire outer diam 0.704m; Paris__anthracite/diamond_cut rim outer diam 0.560m, width 0.256..0.282m
        //   Rear deck behind V8 glass cover (z=-1.58..-0.49): flat deck at Z=-2.01m, Y~0.895m
        //   Rear bumper plate recess at Y~0.505m, Z=-2.241m; center triple exhaust at X=±0.14m, Y=0.28m, Z=-2.22m
        return {
            {
                {  0.833f, 0.352f,  1.151f },
                { -0.820f, 0.352f,  1.150f },
                {  0.811f, 0.352f, -1.482f },
                { -0.815f, 0.352f, -1.483f },
            },
            0.558f,
            0.258f,
            0.352f,
            { 0.f, 0.885f, -2.01f },
            1.42f,
            0.02f,
            { 0.f, 0.505f, -2.256f },
            0.205f,
            0.056f,
            0.04f,
            0.14f,
            0.28f,
            -2.22f,
        };
    }
    if (bodyModel == BODY_LYNK08) {
        // Measured from normalized LynkCo08.glb (2.025 x 1.567 x 4.500 m):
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

static inline VehicleInteract vehicleInteract(int bodyModel) {
    if (bodyModel == BODY_MODELY) {
        return {
            true, true, true, true,
            {  0.830f, 0.680f,  0.880f },
            { -0.830f, 0.680f,  0.880f },
            {  0.835f, 0.720f, -0.230f },
            { -0.835f, 0.720f, -0.230f },
            {  0.000f, 1.025f,  1.110f },
            {  0.000f, 1.410f, -1.275f },
            0.90f,
            0.56f,
            0.80f,
            { {  0.68f, 0.82f, 1.88f }, { -0.68f, 0.82f, 1.88f } },
            { {  0.58f, 1.00f, -2.08f }, { -0.58f, 1.00f, -2.08f } },
            false
        };
    }
    if (bodyModel == BODY_MODEL3) {
        return {
            true, true, true, true,
            {  0.845f, 0.620f,  0.960f },
            { -0.845f, 0.620f,  0.960f },
            {  0.845f, 0.640f, -0.175f },
            { -0.845f, 0.640f, -0.175f },
            {  0.000f, 0.915f,  1.080f },
            {  0.000f, 1.095f, -1.720f },
            0.92f,
            0.56f,
            0.76f,
            { {  0.64f, 0.71f, 1.86f }, { -0.64f, 0.71f, 1.86f } },
            { {  0.55f, 0.89f, -2.04f }, { -0.55f, 0.89f, -2.04f } },
            false
        };
    }
    if (bodyModel == BODY_FERRARI458) {
        return {
            true, false, true, true,
            {  0.845f, 0.540f,  0.705f },
            { -0.845f, 0.540f,  0.705f },
            {  0.845f, 0.540f,  0.705f },
            { -0.845f, 0.540f,  0.705f },
            {  0.000f, 0.805f,  0.885f },
            {  0.000f, 1.165f, -0.515f },
            0.96f,
            0.58f,
            0.66f,
            { {  0.69f, 0.59f, 1.86f }, { -0.69f, 0.59f, 1.86f } },
            { {  0.76f, 0.82f, -2.06f }, { -0.76f, 0.82f, -2.06f } },
            false
        };
    }
    if (bodyModel == BODY_LYNK08) {
        return {
            true, true, true, true,
            {  0.840f, 0.720f,  0.905f },
            { -0.840f, 0.720f,  0.905f },
            {  0.840f, 0.720f, -0.095f },
            { -0.840f, 0.720f, -0.095f },
            {  0.000f, 1.060f,  1.105f },
            {  0.000f, 1.485f, -1.430f },
            0.92f,
            0.56f,
            0.78f,
            { {  0.66f, 0.88f, 2.10f }, { -0.66f, 0.88f, 2.10f } },
            { {  0.68f, 0.96f, -2.18f }, { -0.68f, 0.96f, -2.18f } },
            true
        };
    }
    // Xiaomi SU7
    return {
        true, true, true, true,
        {  0.840f, 0.550f,  0.810f },
        { -0.840f, 0.550f,  0.810f },
        {  0.840f, 0.550f, -0.195f },
        { -0.840f, 0.550f, -0.195f },
        {  0.000f, 0.848f,  0.935f },
        {  0.000f, 0.968f, -1.725f },
        0.92f,
        0.58f,
        0.74f,
        { {  0.68f, 0.56f, 2.06f }, { -0.68f, 0.56f, 2.06f } },
        { {  0.66f, 0.75f, -2.19f }, { -0.66f, 0.75f, -2.19f } },
        true
    };
}

// Smooth exponential approach for workshop door/hood/trunk open animations (zero alloc).
static inline float stepInteractAnim(float current, bool targetOpen, float dt) {
    const float target = targetOpen ? 1.f : 0.f;
    if (dt <= 0.f) return current;
    const float rate = 7.5f;
    float next = current + (target - current) * (1.f - (dt * rate > 10.f ? 0.f : 1.f / (1.f + dt * rate + 0.5f * dt * rate * dt * rate)));
    if (next < 0.001f && !targetOpen) next = 0.f;
    if (next > 0.999f && targetOpen) next = 1.f;
    return next < 0.f ? 0.f : (next > 1.f ? 1.f : next);
}

} // namespace CarCustom
