// Pure C++17 procedural high-resolution texture & normal-map generators for NeonRush 1.2.2.
// Zero third-party dependencies, host-testable without GLES2:
//   * Vehicle-specific headlight & taillight cavity maps (baseColor, emissive, optical normal)
//     tailored to Xiaomi SU7, Lynk & Co 08, and Ferrari 458.
//   * Performance tire tread + sidewall atlas (albedo + bump normal).
//   * Brushed metallic rim + hub center cap + lug pockets (albedo + bump normal).
//   * Cross-drilled & slotted brake rotor (albedo + bump normal).
//   * 2x Catmull-Rom bicubic + mild unsharp upscaler for low-res embedded GLB textures.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ProcTex {

struct ImageRGBA {
    int w = 0;
    int h = 0;
    std::vector<uint8_t> data; // w * h * 4 RGBA8

    void resize(int width, int height) {
        w = width;
        h = height;
        data.assign(size_t(w) * size_t(h) * 4, 0);
    }

    inline void set(int x, int y, float r, float g, float b, float a = 1.f) {
        if (x < 0 || x >= w || y < 0 || y >= h) return;
        size_t idx = (size_t(y) * size_t(w) + size_t(x)) * 4;
        data[idx + 0] = toU8(r);
        data[idx + 1] = toU8(g);
        data[idx + 2] = toU8(b);
        data[idx + 3] = toU8(a);
    }

    static inline uint8_t toU8(float v) {
        float c = v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
        return static_cast<uint8_t>(c * 255.f + 0.5f);
    }
};

struct TextureTriplet {
    ImageRGBA base;
    ImageRGBA emissive;
    ImageRGBA normal;
};

struct TexturePair {
    ImageRGBA base;
    ImageRGBA normal;
};

namespace detail {

static constexpr float PI = 3.14159265358979f;

static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float smooth(float e0, float e1, float x) {
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.f - 2.f * t);
}

static inline float hash2(float x, float y) {
    float s = sinf(x * 127.1f + y * 311.7f) * 43758.5453f;
    return s - floorf(s);
}

static inline float vnoise(float x, float y) {
    float ix = floorf(x), iy = floorf(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3.f - 2.f * fx);
    fy = fy * fy * (3.f - 2.f * fy);
    float a = hash2(ix, iy);
    float b = hash2(ix + 1.f, iy);
    float c = hash2(ix, iy + 1.f);
    float d = hash2(ix + 1.f, iy + 1.f);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}

static inline float sdBox(float px, float py, float bx, float by) {
    float dx = fabsf(px) - bx;
    float dy = fabsf(py) - by;
    float ox = dx > 0.f ? dx : 0.f;
    float oy = dy > 0.f ? dy : 0.f;
    return sqrtf(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.f);
}

static inline float sdSeg(float px, float py, float ax, float ay, float bx, float by) {
    float pax = px - ax, pay = py - ay;
    float bax = bx - ax, bay = by - ay;
    float denom = bax * bax + bay * bay;
    float h = denom > 1e-8f ? clamp01((pax * bax + pay * bay) / denom) : 0.f;
    float dx = pax - bax * h, dy = pay - bay * h;
    return sqrtf(dx * dx + dy * dy);
}

// Convert a scalar height field [w*h] to a tangent-space normal map.
static inline void heightToNormal(const std::vector<float>& h, int w, int ht, float strength,
                                  bool wrapX, bool wrapY, ImageRGBA& out) {
    out.resize(w, ht);
    auto sample = [&](int x, int y) -> float {
        if (wrapX) x = ((x % w) + w) % w;
        else x = std::max(0, std::min(w - 1, x));
        if (wrapY) y = ((y % ht) + ht) % ht;
        else y = std::max(0, std::min(ht - 1, y));
        return h[size_t(y) * size_t(w) + size_t(x)];
    };
    for (int y = 0; y < ht; y++) {
        for (int x = 0; x < w; x++) {
            float dx = (sample(x + 1, y) - sample(x - 1, y)) * strength;
            float dy = (sample(x, y + 1) - sample(x, y - 1)) * strength;
            float nx = -dx, ny = -dy, nz = 1.f;
            float len = sqrtf(nx * nx + ny * ny + nz * nz);
            nx /= len; ny /= len; nz /= len;
            out.set(x, y, nx * 0.5f + 0.5f, ny * 0.5f + 0.5f, nz * 0.5f + 0.5f, 1.f);
        }
    }
}

static inline float catmullRom(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.f * p1) +
                   (-p0 + p2) * t +
                   (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 +
                   (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3);
}

} // namespace detail

// ---------------------------------------------------------------------------
// 1. Vehicle-Specific Procedural Headlight Cavity Textures (256x256)
//    bodyModel: 0 = Xiaomi SU7, 1 = Lynk & Co 08, 2 = Ferrari 458,
//               3 = Tesla Model 3, 4 = Tesla Model Y
//    UV convention: u in [0,1] runs inner->outer across single lamp unit;
//                   v in [0,1] runs bottom->top across lamp height.
// ---------------------------------------------------------------------------
static inline TextureTriplet generateHeadlightTextures(int bodyModel, int size = 256) {
    using namespace detail;
    TextureTriplet out;
    out.base.resize(size, size);
    out.emissive.resize(size, size);
    std::vector<float> height(size_t(size) * size_t(size), 0.5f);

    for (int y = 0; y < size; y++) {
        const float v = (float(y) + 0.5f) / float(size);
        for (int x = 0; x < size; x++) {
            const float u = (float(x) + 0.5f) / float(size);
            // Dark smoked metallic reflector housing base (visible when lights are OFF)
            float rib = 0.5f + 0.5f * sinf((u * 46.f + v * 6.f) * PI);
            float micro = vnoise(u * 28.f, v * 28.f);
            float br = 0.055f + 0.025f * rib + 0.015f * micro;
            float bg = 0.062f + 0.028f * rib + 0.015f * micro;
            float bb = 0.078f + 0.036f * rib + 0.020f * micro;
            float er = 0.f, eg = 0.f, eb = 0.f;
            float hVal = 0.42f + 0.06f * rib;

            // Outer dark metallic bezel frame
            float edge = std::min(std::min(u, 1.f - u), std::min(v, 1.f - v));
            float bezel = 1.f - smooth(0.02f, 0.06f, edge);
            br = lerpf(br, 0.18f, bezel * 0.75f);
            bg = lerpf(bg, 0.20f, bezel * 0.75f);
            bb = lerpf(bb, 0.24f, bezel * 0.75f);
            hVal = lerpf(hVal, 0.78f, bezel);

            if (bodyModel == 0) {
                // ---- XIAOMI SU7: Waterdrop Matrix Headlight ("米" split DRL + 4x2 projector pods + amber turn) ----
                // Horizontal central DRL blade + angled outer winglet
                float dMainBar = sdSeg(u, v, 0.07f, 0.50f, 0.88f, 0.52f);
                float dWingUp = sdSeg(u, v, 0.72f, 0.515f, 0.93f, 0.66f);
                float dWingDn = sdSeg(u, v, 0.72f, 0.515f, 0.91f, 0.36f);
                float dDrl = std::min(dMainBar, std::min(dWingUp, dWingDn));
                float drlCore = 1.f - smooth(0.018f, 0.034f, dDrl);
                float drlHalo = 1.f - smooth(0.030f, 0.072f, dDrl);
                float drlHousing = 1.f - smooth(0.032f, 0.052f, dDrl);

                // Chrome optical guide visible when OFF
                br = lerpf(br, 0.36f, drlHousing * 0.8f);
                bg = lerpf(bg, 0.40f, drlHousing * 0.8f);
                bb = lerpf(bb, 0.46f, drlHousing * 0.8f);
                hVal = std::max(hVal, 0.5f + 0.35f * drlHousing);

                // 4 upper + 4 lower ADB matrix LED projector cubes with Fresnel rings
                for (int row = 0; row < 2; row++) {
                    float py = row == 0 ? 0.28f : 0.72f;
                    for (int col = 0; col < 4; col++) {
                        float px = 0.18f + float(col) * 0.175f;
                        float dx = u - px, dy = v - py;
                        float r = sqrtf(dx * dx + dy * dy);
                        float podHousing = 1.f - smooth(0.068f, 0.082f, r);
                        float chromeRing = (1.f - smooth(0.052f, 0.064f, r)) * smooth(0.040f, 0.050f, r);
                        float lensGlass = 1.f - smooth(0.044f, 0.054f, r);
                        float fresnelRing = 0.5f + 0.5f * cosf(r * 210.f);
                        float ledCore = 1.f - smooth(0.016f, 0.036f, r);

                        // Dark recess + machined chrome bezel + bluish optical projector lens when OFF
                        br = lerpf(br, 0.03f, podHousing * 0.85f);
                        bg = lerpf(bg, 0.035f, podHousing * 0.85f);
                        bb = lerpf(bb, 0.045f, podHousing * 0.85f);
                        br = lerpf(br, 0.55f, chromeRing);
                        bg = lerpf(bg, 0.58f, chromeRing);
                        bb = lerpf(bb, 0.64f, chromeRing);
                        br = lerpf(br, 0.10f + 0.08f * fresnelRing, lensGlass);
                        bg = lerpf(bg, 0.16f + 0.12f * fresnelRing, lensGlass);
                        bb = lerpf(bb, 0.26f + 0.16f * fresnelRing, lensGlass);

                        hVal += chromeRing * 0.26f + lensGlass * (0.28f * (1.f - r / 0.055f) + 0.04f * fresnelRing);

                        // Bright cool-white projector LED core when ON
                        float intensity = (row == 1 ? 0.95f : 0.72f) * (ledCore * 0.90f + lensGlass * 0.28f);
                        er += intensity * 0.94f;
                        eg += intensity * 0.98f;
                        eb += intensity * 1.05f;
                    }
                }

                // Segmented amber turn-signal pips along outer upper corner
                for (int k = 0; k < 4; k++) {
                    float tx = 0.79f + float(k) * 0.042f;
                    float ty = 0.74f + float(k) * 0.025f;
                    float d = sdBox(u - tx, v - ty, 0.013f, 0.022f);
                    float pip = 1.f - smooth(0.0f, 0.008f, d);
                    br = lerpf(br, 0.36f, pip);
                    bg = lerpf(bg, 0.19f, pip);
                    bb = lerpf(bb, 0.04f, pip);
                    er += pip * 0.58f;
                    eg += pip * 0.28f;
                    eb += pip * 0.03f;
                    hVal += pip * 0.14f;
                }

                // Add DRL crisp white emission
                er += drlCore * 1.15f + drlHalo * 0.24f;
                eg += drlCore * 1.18f + drlHalo * 0.28f;
                eb += drlCore * 1.25f + drlHalo * 0.34f;

            } else if (bodyModel == 1) {
                // ---- LYNK & CO 08: Split "破晓之光" Y-shaped Aurora DRL + Lower Matrix Projector Bay ----
                // Upper region (v > 0.54): iconic twin-forked Aurora DRL blade + pixel matrix segments
                float dStem = sdSeg(u, v, 0.08f, 0.74f, 0.68f, 0.74f);
                float dFork1 = sdSeg(u, v, 0.48f, 0.74f, 0.92f, 0.88f);
                float dFork2 = sdSeg(u, v, 0.58f, 0.74f, 0.92f, 0.64f);
                float dY = std::min(dStem, std::min(dFork1, dFork2));
                float segTick = 0.78f + 0.22f * smooth(-0.2f, 0.2f, sinf(u * 44.f * PI));
                float yCore = (1.f - smooth(0.017f, 0.032f, dY)) * segTick;
                float yHousing = 1.f - smooth(0.028f, 0.046f, dY);
                br = lerpf(br, 0.42f, yHousing * 0.8f);
                bg = lerpf(bg, 0.46f, yHousing * 0.8f);
                bb = lerpf(bb, 0.52f, yHousing * 0.8f);
                hVal = std::max(hVal, 0.52f + 0.32f * yHousing);
                er += yCore * 1.18f + yHousing * 0.20f;
                eg += yCore * 1.22f + yHousing * 0.24f;
                eb += yCore * 1.30f + yHousing * 0.30f;

                // Divider dark smoked bar between split upper DRL & lower main beam cavity
                float divBar = 1.f - smooth(0.025f, 0.050f, fabsf(v - 0.52f));
                br = lerpf(br, 0.02f, divBar);
                bg = lerpf(bg, 0.024f, divBar);
                bb = lerpf(bb, 0.03f, divBar);
                hVal -= divBar * 0.18f;

                // Lower region (v < 0.48): 3 deep rectangular-bezel optical matrix projectors + honeycomb heat sink
                float hexU = fabsf(fmodf(u * 26.f, 1.f) - 0.5f);
                float hexV = fabsf(fmodf(v * 26.f, 1.f) - 0.5f);
                float mesh = smooth(0.28f, 0.42f, std::max(hexU, hexV)) * (1.f - smooth(0.45f, 0.52f, v));
                hVal += mesh * 0.08f;

                for (int col = 0; col < 3; col++) {
                    float px = 0.22f + float(col) * 0.26f;
                    float py = 0.27f;
                    float dx = u - px, dy = v - py;
                    float r = sqrtf(dx * dx + dy * dy);
                    float boxD = sdBox(dx, dy, 0.095f, 0.115f);
                    float frame = (1.f - smooth(0.0f, 0.015f, fabsf(boxD))) * 0.9f;
                    float lens = 1.f - smooth(0.062f, 0.075f, r);
                    float rings = 0.5f + 0.5f * cosf(r * 175.f);
                    float core = 1.f - smooth(0.024f, 0.052f, r);

                    br = lerpf(br, 0.46f, frame);
                    bg = lerpf(bg, 0.50f, frame);
                    bb = lerpf(bb, 0.56f, frame);
                    br = lerpf(br, 0.09f + 0.07f * rings, lens);
                    bg = lerpf(bg, 0.15f + 0.10f * rings, lens);
                    bb = lerpf(bb, 0.25f + 0.15f * rings, lens);
                    hVal += frame * 0.22f + lens * (0.30f * (1.f - r / 0.075f) + 0.04f * rings);

                    er += (core * 0.92f + lens * 0.22f) * 0.95f;
                    eg += (core * 0.92f + lens * 0.22f) * 0.98f;
                    eb += (core * 0.92f + lens * 0.22f) * 1.06f;
                }

                // Segmented amber turn indicator strip along bottom edge
                for (int k = 0; k < 5; k++) {
                    float tx = 0.16f + float(k) * 0.16f;
                    float d = sdBox(u - tx, v - 0.09f, 0.055f, 0.018f);
                    float seg = 1.f - smooth(0.0f, 0.009f, d);
                    br = lerpf(br, 0.34f, seg);
                    bg = lerpf(bg, 0.17f, seg);
                    bb = lerpf(bb, 0.03f, seg);
                    er += seg * 0.45f;
                    eg += seg * 0.21f;
                    eb += seg * 0.02f;
                }
            } else if (bodyModel == 3 || bodyModel == 4) {
                // ---- TESLA MODEL 3 (3) & MODEL Y (4): Slim Swept-Back Matrix LED Headlight ----
                const bool isModelY = (bodyModel == 4);
                // Signature sleek upper DRL light blade sweeping outward & upward (subtle hockey-stick brow)
                float browY0 = isModelY ? 0.68f : 0.66f;
                float browY1 = isModelY ? 0.80f : 0.78f;
                float dBrow1 = sdSeg(u, v, 0.08f, browY0, 0.62f, browY0 + 0.05f);
                float dBrow2 = sdSeg(u, v, 0.62f, browY0 + 0.05f, 0.93f, browY1);
                // Lower subtle contour blade framing the dark projector trough
                float dLowBlade = sdSeg(u, v, 0.12f, 0.26f, 0.86f, 0.32f);
                float dDrl = std::min(dBrow1, dBrow2);
                float drlW = isModelY ? 0.024f : 0.019f;
                float drlCore = 1.f - smooth(drlW, drlW + 0.018f, dDrl);
                float drlHalo = 1.f - smooth(drlW + 0.012f, drlW + 0.060f, dDrl);
                float drlHousing = 1.f - smooth(drlW + 0.014f, drlW + 0.036f, dDrl);
                float lowCore = (1.f - smooth(0.012f, 0.024f, dLowBlade)) * 0.72f;

                // Machined satin-silver optical diffuser blade visible when OFF
                br = lerpf(br, 0.44f, drlHousing * 0.85f);
                bg = lerpf(bg, 0.48f, drlHousing * 0.85f);
                bb = lerpf(bb, 0.54f, drlHousing * 0.85f);
                hVal = std::max(hVal, 0.54f + 0.32f * drlHousing);

                // Dark recessed horizontal reflector trough with crisp chrome dividers
                float trough = 1.f - smooth(0.16f, 0.22f, fabsf(v - 0.48f));
                br = lerpf(br, 0.028f, trough * 0.75f);
                bg = lerpf(bg, 0.034f, trough * 0.75f);
                bb = lerpf(bb, 0.044f, trough * 0.75f);

                // Twin crisp rectangular/oval LED matrix projector modules (outer low-beam + inner high-beam)
                const float podXs[2] = { 0.36f, 0.70f };
                const float podY = isModelY ? 0.47f : 0.48f;
                const float boxW = isModelY ? 0.108f : 0.098f;
                const float boxH = isModelY ? 0.105f : 0.088f;
                for (int k = 0; k < 2; k++) {
                    float dx = u - podXs[k], dy = v - podY;
                    float r = sqrtf(dx * dx + dy * dy);
                    float bDist = sdBox(dx, dy, boxW, boxH);
                    float shroud = 1.f - smooth(0.0f, 0.018f, fabsf(bDist));
                    float lens = 1.f - smooth(0.0f, 0.014f, bDist + 0.014f);
                    float fresnel = 0.5f + 0.5f * cosf(r * 195.f);
                    float core = 1.f - smooth(0.018f, 0.056f, r);

                    // Crisp machined chrome projector frame + sapphire-tinted optical lens
                    br = lerpf(br, 0.56f, shroud * 0.90f);
                    bg = lerpf(bg, 0.60f, shroud * 0.90f);
                    bb = lerpf(bb, 0.66f, shroud * 0.90f);
                    br = lerpf(br, 0.09f + 0.07f * fresnel, lens);
                    bg = lerpf(bg, 0.16f + 0.11f * fresnel, lens);
                    bb = lerpf(bb, 0.28f + 0.16f * fresnel, lens);
                    hVal += shroud * 0.24f + lens * (0.28f * (1.f - clamp01(r / 0.12f)) + 0.04f * fresnel);

                    float pwr = (k == 1 ? 1.05f : 0.88f) * (core * 0.96f + lens * 0.30f);
                    er += pwr * 0.95f;
                    eg += pwr * 0.98f;
                    eb += pwr * 1.06f;
                }

                // Subtle amber side-marker pip at outer corner
                float dAmb = sdBox(u - 0.90f, v - 0.50f, 0.026f, 0.068f);
                float amb = 1.f - smooth(0.0f, 0.010f, dAmb);
                br = lerpf(br, 0.42f, amb);
                bg = lerpf(bg, 0.20f, amb);
                bb = lerpf(bb, 0.03f, amb);
                er += amb * 0.55f;
                eg += amb * 0.26f;
                eb += amb * 0.02f;

                er += (drlCore * 1.22f + drlHalo * 0.24f + lowCore * 0.62f) * 0.96f;
                eg += (drlCore * 1.24f + drlHalo * 0.28f + lowCore * 0.66f) * 0.99f;
                eb += (drlCore * 1.30f + drlHalo * 0.34f + lowCore * 0.72f) * 1.05f;
            } else {
                // ---- FERRARI 458: Swept 10-Bead LED DRL Array + Large Bi-Xenon Projector + Amber Turn ----
                // Large central-lower Bi-Xenon projector lens with coated sapphire-blue ring & chrome shroud
                {
                    float px = 0.44f, py = 0.42f;
                    float dx = u - px, dy = v - py;
                    float r = sqrtf(dx * dx + dy * dy);
                    float shroud = (1.f - smooth(0.185f, 0.215f, r)) * smooth(0.145f, 0.175f, r);
                    float innerBezel = (1.f - smooth(0.148f, 0.162f, r)) * smooth(0.128f, 0.140f, r);
                    float lens = 1.f - smooth(0.132f, 0.145f, r);
                    float rings = 0.5f + 0.5f * cosf(r * 135.f);
                    float coatBlue = smooth(0.085f, 0.132f, r) * lens;
                    float core = 1.f - smooth(0.045f, 0.105f, r);

                    br = lerpf(br, 0.48f, shroud * 0.9f);
                    bg = lerpf(bg, 0.51f, shroud * 0.9f);
                    bb = lerpf(bb, 0.56f, shroud * 0.9f);
                    br = lerpf(br, 0.72f, innerBezel);
                    bg = lerpf(bg, 0.76f, innerBezel);
                    bb = lerpf(bb, 0.82f, innerBezel);

                    br = lerpf(br, 0.08f + 0.08f * rings, lens);
                    bg = lerpf(bg, 0.14f + 0.10f * rings + 0.08f * coatBlue, lens);
                    bb = lerpf(bb, 0.24f + 0.14f * rings + 0.24f * coatBlue, lens);
                    hVal += shroud * 0.25f + innerBezel * 0.30f + lens * (0.35f * (1.f - r / 0.145f));

                    er += (core * 1.05f + lens * 0.25f) * 0.92f;
                    eg += (core * 1.05f + lens * 0.28f) * 0.97f;
                    eb += (core * 1.05f + lens * 0.35f) * 1.08f;
                }

                // Iconic sweeping arc of 10 individual crystal LED DRL beads along outer/upper sweep
                for (int k = 0; k < 10; k++) {
                    float t = float(k) / 9.f;
                    float bx = lerpf(0.12f, 0.89f, t);
                    float by = 0.16f + 0.68f * powf(t, 1.35f);
                    float dx = u - bx, dy = v - by;
                    float r = sqrtf(dx * dx + dy * dy);
                    float cup = (1.f - smooth(0.032f, 0.042f, r)) * smooth(0.020f, 0.028f, r);
                    float bead = 1.f - smooth(0.015f, 0.026f, r);
                    float halo = 1.f - smooth(0.024f, 0.052f, r);

                    br = lerpf(br, 0.58f, cup);
                    bg = lerpf(bg, 0.62f, cup);
                    bb = lerpf(bb, 0.68f, cup);
                    br = lerpf(br, 0.68f, bead);
                    bg = lerpf(bg, 0.72f, bead);
                    bb = lerpf(bb, 0.78f, bead);
                    hVal += cup * 0.24f + bead * 0.32f;

                    er += bead * 1.25f + halo * 0.22f;
                    eg += bead * 1.26f + halo * 0.24f;
                    eb += bead * 1.32f + halo * 0.28f;
                }

                // Secondary inner amber turn-signal pod
                for (int k = 0; k < 3; k++) {
                    float tx = 0.14f + float(k) * 0.058f;
                    float ty = 0.74f + float(k) * 0.035f;
                    float r = sqrtf((u - tx) * (u - tx) + (v - ty) * (v - ty));
                    float dot = 1.f - smooth(0.016f, 0.025f, r);
                    br = lerpf(br, 0.45f, dot);
                    bg = lerpf(bg, 0.22f, dot);
                    bb = lerpf(bb, 0.04f, dot);
                    er += dot * 0.62f;
                    eg += dot * 0.30f;
                    eb += dot * 0.03f;
                    hVal += dot * 0.20f;
                }
            }

            out.base.set(x, y, br, bg, bb, 1.f);
            out.emissive.set(x, y, clamp01(er), clamp01(eg), clamp01(eb), 1.f);
            height[size_t(y) * size_t(size) + size_t(x)] = clamp01(hVal);
        }
    }
    heightToNormal(height, size, size, 3.2f, false, false, out.normal);
    return out;
}

// ---------------------------------------------------------------------------
// 2. Vehicle-Specific Procedural Taillight Cavity Textures (256x256)
//    bodyModel: 0 = Xiaomi SU7 ("星环尾灯" full-width halo + optical blades)
//               1 = Lynk & Co 08 ("盈能晶体" full-width segmented crystal blocks)
//               2 = Ferrari 458 (iconic circular 24-LED "炮筒" ring + reflector cup)
//               3 = Tesla Model 3 (iconic sculpted C-shaped LED wrap-around taillight)
//               4 = Tesla Model Y (bolder SUV C-shaped 3D LED taillight)
// ---------------------------------------------------------------------------
static inline TextureTriplet generateTaillightTextures(int bodyModel, int size = 256) {
    using namespace detail;
    TextureTriplet out;
    out.base.resize(size, size);
    out.emissive.resize(size, size);
    std::vector<float> height(size_t(size) * size_t(size), 0.5f);

    for (int y = 0; y < size; y++) {
        const float v = (float(y) + 0.5f) / float(size);
        for (int x = 0; x < size; x++) {
            const float u = (float(x) + 0.5f) / float(size);
            // Deep smoked ruby-black polycarbonate cavity base (rich & structured when OFF!)
            float micro = 0.5f + 0.5f * sinf(u * 90.f * PI);
            float br = 0.14f + 0.03f * micro;
            float bg = 0.018f + 0.005f * micro;
            float bb = 0.022f + 0.006f * micro;
            float er = 0.f, eg = 0.f, eb = 0.f;
            float hVal = 0.44f + 0.04f * micro;

            if (bodyModel == 0) {
                // ---- XIAOMI SU7: Iconic "星环尾灯" (Double Halo Ring + Full-Width Sweeping Ribbon) ----
                // Symmetric around u = 0.5 (car centerline)
                float au = fabsf(u - 0.5f) * 2.f; // 0 = center, 1 = outer fender wrap
                // Upper sweeping light ribbon arching slightly upward toward outer halo
                float archY = 0.64f + 0.10f * smooth(0.45f, 0.92f, au);
                float dUpper = fabsf(v - archY);
                // Lower horizontal return bar forming closed Star-Ring loop at outer ends
                float lowerY = 0.34f - 0.05f * smooth(0.45f, 0.92f, au);
                float dLower = fabsf(v - lowerY);
                // Outer curved loop connecting upper & lower bars at au ~ 0.90
                float loopCx = 0.82f, loopCy = 0.495f;
                float lx = (au - loopCx) / 0.14f;
                float ly = (v - loopCy) / 0.245f;
                float loopR = sqrtf(lx * lx + ly * ly);
                float dLoop = fabsf(loopR - 1.f) * 0.14f;
                float loopMask = smooth(0.78f, 0.85f, au);

                float dRibbon = std::min(
                    (au < 0.84f ? dUpper : 1.f),
                    std::min((au < 0.84f ? dLower : 1.f), loopMask > 0.01f ? dLoop : 1.f));
                // Inner secondary concentric star-ring blade
                float dInner = fabsf(v - 0.50f);
                float innerBlade = (1.f - smooth(0.018f, 0.038f, dInner)) * (1.f - smooth(0.76f, 0.86f, au));
                float seg = 0.72f + 0.28f * smooth(-0.15f, 0.25f, sinf(u * 58.f * PI));

                float ringCore = 1.f - smooth(0.022f, 0.046f, dRibbon);
                float ringHalo = 1.f - smooth(0.040f, 0.095f, dRibbon);

                // Dark ruby housing + bright crimson optical guides visible when OFF
                br = lerpf(br, 0.42f, clamp01(ringCore + innerBlade * 0.7f));
                bg = lerpf(bg, 0.04f, clamp01(ringCore + innerBlade * 0.7f));
                bb = lerpf(bb, 0.05f, clamp01(ringCore + innerBlade * 0.7f));
                hVal += (ringCore * 0.32f + innerBlade * 0.20f) * seg;

                // Crisp emissive crimson Star-Ring + subtle orange-red core hotspot
                float emit = ringCore * 1.15f + innerBlade * 0.72f * seg + ringHalo * 0.24f;
                er += emit * 1.12f;
                eg += emit * 0.09f + ringCore * 0.08f;
                eb += emit * 0.05f;

                // Fine segmented amber turn-signal ticks tucked below lower outer bar
                if (au > 0.56f && au < 0.88f) {
                    float tTick = smooth(0.15f, 0.45f, sinf(au * 48.f * PI));
                    float tBand = (1.f - smooth(0.014f, 0.026f, fabsf(v - 0.18f))) * tTick;
                    br = lerpf(br, 0.42f, tBand);
                    bg = lerpf(bg, 0.20f, tBand);
                    er += tBand * 0.42f;
                    eg += tBand * 0.18f;
                }
            } else if (bodyModel == 1) {
                // ---- LYNK & CO 08: "盈能晶体" Full-Width Energy Crystal Segmented Light Bar ----
                float au = fabsf(u - 0.5f) * 2.f;
                // Continuous razor-thin upper red horizontal light guide
                float topBar = 1.f - smooth(0.024f, 0.048f, fabsf(v - 0.70f));
                float botBar = (1.f - smooth(0.018f, 0.036f, fabsf(v - 0.26f))) * smooth(0.42f, 0.52f, au);
                // 18 distinct vertical "energy crystal" LED blocks across full width
                float cell = u * 18.f;
                float cf = fabsf(cell - floorf(cell) - 0.5f);
                float blockW = 1.f - smooth(0.24f, 0.34f, cf);
                float blockH = (1.f - smooth(0.14f, 0.20f, fabsf(v - 0.48f))) * (0.75f + 0.25f * smooth(0.4f, 0.9f, au));
                float crystal = blockW * blockH;
                // Subtle center emblem gap around au < 0.08
                float centerGap = smooth(0.05f, 0.09f, au);
                crystal *= centerGap;

                float bevel = (1.f - smooth(0.0f, 0.06f, fabsf(cf - 0.29f))) * blockH * centerGap;
                br = lerpf(br, 0.46f, clamp01(crystal + topBar * 0.9f + botBar * 0.8f));
                bg = lerpf(bg, 0.045f, clamp01(crystal + topBar));
                bb = lerpf(bb, 0.055f, clamp01(crystal + topBar));
                hVal += crystal * 0.36f + topBar * 0.26f + bevel * 0.14f;

                float emit = crystal * 1.10f + topBar * 1.05f + botBar * 0.70f;
                er += emit * 1.15f;
                eg += emit * 0.08f + crystal * 0.06f;
                eb += emit * 0.05f;
            } else if (bodyModel == 3 || bodyModel == 4) {
                // ---- TESLA MODEL 3 (3) & MODEL Y (4): Iconic Sculpted C-Shaped LED Taillight ----
                // UV convention per side: u=0 inner trunk edge -> u=1 outer fender corner; v=0 bottom -> v=1 top.
                const bool isModelY = (bodyModel == 4);
                const float pipeW = isModelY ? 0.054f : 0.044f;
                // Outer C-shaped light pipe: top horizontal blade + curved outer fender wrap + bottom blade
                float dTop = sdSeg(u, v, 0.14f, 0.78f, 0.78f, 0.80f);
                float dOuter = sdSeg(u, v, 0.78f, 0.80f, 0.86f, 0.50f);
                float dOuter2 = sdSeg(u, v, 0.86f, 0.50f, 0.76f, 0.22f);
                float dBot = sdSeg(u, v, 0.76f, 0.22f, 0.16f, 0.24f);
                float dC = std::min(std::min(dTop, dBot), std::min(dOuter, dOuter2));

                float cCore = 1.f - smooth(pipeW * 0.55f, pipeW, dC);
                float cHalo = 1.f - smooth(pipeW * 0.90f, pipeW * 2.10f, dC);
                float cBezel = (1.f - smooth(pipeW * 0.85f, pipeW * 1.35f, dC)) * (1.f - cCore);

                // Inner horizontal brake LED bar tucked cleanly inside the C-opening
                float dBrake = sdBox(u - 0.44f, v - 0.54f, isModelY ? 0.25f : 0.23f, isModelY ? 0.068f : 0.056f);
                float brakeSeg = 0.78f + 0.22f * smooth(-0.2f, 0.2f, sinf(u * 36.f * PI));
                float brakeBar = (1.f - smooth(0.0f, 0.016f, dBrake)) * brakeSeg;

                // Subtle recessed clear-white reverse / amber-turn strip below inner brake bar
                float dRev = sdBox(u - 0.34f, v - 0.37f, 0.16f, 0.028f);
                float revStrip = 1.f - smooth(0.0f, 0.010f, dRev);

                // Deep smoked ruby-black cavity + satin crimson optical pipe visible when OFF
                br = lerpf(br, 0.06f, cBezel * 0.85f);
                bg = lerpf(bg, 0.012f, cBezel * 0.85f);
                bb = lerpf(bb, 0.015f, cBezel * 0.85f);

                float redGuide = clamp01(cCore + brakeBar * 0.85f);
                br = lerpf(br, 0.52f, redGuide);
                bg = lerpf(bg, 0.038f, redGuide);
                bb = lerpf(bb, 0.045f, redGuide);

                // Subtle silver-tinted clear reverse optics visible when OFF
                br = lerpf(br, 0.34f, revStrip * 0.75f);
                bg = lerpf(bg, 0.30f, revStrip * 0.75f);
                bb = lerpf(bb, 0.32f, revStrip * 0.75f);

                hVal += cCore * 0.36f + brakeBar * 0.24f + revStrip * 0.14f - cBezel * 0.10f;

                // Crisp crimson C-signature + vivid inner brake glow when ON
                float emit = cCore * 1.24f + cHalo * 0.28f + brakeBar * 0.92f;
                er += emit * 1.16f + revStrip * 0.30f;
                eg += emit * 0.075f + cCore * 0.08f + revStrip * 0.22f;
                eb += emit * 0.045f + revStrip * 0.18f;
            } else {
                // ---- FERRARI 458: Iconic Twin Circular "炮筒" Round Taillights (24-LED Halo + Inner Cup) ----
                float dx = (u - 0.5f) * 2.f;
                float dy = (v - 0.5f) * 2.f;
                float r = sqrtf(dx * dx + dy * dy);
                float ang = atan2f(dy, dx);

                // Outer machined dark-chrome housing ring
                float outerBezel = (1.f - smooth(0.84f, 0.94f, r)) * smooth(0.76f, 0.84f, r);
                // Concentric crimson optical reflector ridges
                float reflector = (1.f - smooth(0.0f, 0.78f, r)) * (0.5f + 0.5f * cosf(r * 52.f));
                // 24 discrete circular LED diodes evenly arranged along r = 0.66
                float sector = (ang + PI) / (2.f * PI) * 24.f;
                float nearestAng = (floorf(sector + 0.5f) / 24.f) * 2.f * PI - PI;
                float bx = cosf(nearestAng) * 0.66f;
                float by = sinf(nearestAng) * 0.66f;
                float bd = sqrtf((dx - bx) * (dx - bx) + (dy - by) * (dy - by));
                float ledDot = 1.f - smooth(0.036f, 0.064f, bd);
                float ringGlow = 1.f - smooth(0.05f, 0.14f, fabsf(r - 0.66f));
                // Inner concentric brake LED ring at r = 0.34 + central optical diffuser jewel
                float innerRing = 1.f - smooth(0.035f, 0.075f, fabsf(r - 0.34f));
                float centerJewel = 1.f - smooth(0.14f, 0.21f, r);

                br = lerpf(br, 0.24f + 0.16f * reflector, 1.f - smooth(0.74f, 0.80f, r));
                bg = lerpf(bg, 0.025f + 0.02f * reflector, 1.f - smooth(0.74f, 0.80f, r));
                bb = lerpf(bb, 0.030f + 0.02f * reflector, 1.f - smooth(0.74f, 0.80f, r));
                // Metallic outer bezel
                br = lerpf(br, 0.38f, outerBezel);
                bg = lerpf(bg, 0.40f, outerBezel);
                bb = lerpf(bb, 0.44f, outerBezel);
                // Clear inner center reverse-lamp jewel (subtle silver-red when OFF)
                br = lerpf(br, 0.34f, centerJewel * 0.7f);
                bg = lerpf(bg, 0.18f, centerJewel * 0.7f);
                bb = lerpf(bb, 0.18f, centerJewel * 0.7f);

                hVal = 0.40f + reflector * 0.16f + outerBezel * 0.32f + ledDot * 0.28f + innerRing * 0.18f;

                float emit = ledDot * 1.25f + ringGlow * 0.45f + innerRing * 0.85f + centerJewel * 0.25f;
                er += emit * 1.15f;
                eg += emit * 0.07f + ledDot * 0.14f;
                eb += emit * 0.04f;
            }

            out.base.set(x, y, br, bg, bb, 1.f);
            out.emissive.set(x, y, clamp01(er), clamp01(eg), clamp01(eb), 1.f);
            height[size_t(y) * size_t(size) + size_t(x)] = clamp01(hVal);
        }
    }
    heightToNormal(height, size, size, 3.0f, false, false, out.normal);
    return out;
}

// ---------------------------------------------------------------------------
// 3. Procedural Performance Tire Tread + Sidewall Atlas (512x512)
//    Top half    (v in [0.0, 0.5]): cylindrical tread wrap (u = tire width, v*2 = circumference)
//    Bottom half (v in [0.5, 1.0]): radial sidewall (u = angle 0..1, (v-0.5)*2 = radial r 0..1)
// ---------------------------------------------------------------------------
static inline TexturePair generateTireTextures(int size = 512) {
    using namespace detail;
    TexturePair out;
    out.base.resize(size, size);
    std::vector<float> height(size_t(size) * size_t(size), 0.5f);

    for (int y = 0; y < size; y++) {
        const float v = (float(y) + 0.5f) / float(size);
        for (int x = 0; x < size; x++) {
            const float u = (float(x) + 0.5f) / float(size);
            float grain = vnoise(u * 96.f, v * 96.f) * 0.06f + vnoise(u * 220.f, v * 220.f) * 0.04f;
            float rub = 0.095f + grain * 0.22f;
            float hVal = 0.62f + grain * 0.20f;

            if (v < 0.5f) {
                // ---- TREAD HALF: 4 circumferential rain channels + angled V-grooves + shoulder sipes ----
                float tw = u;          // across tread width [0..1]
                float tc = v * 2.f;    // around circumference [0..1]
                float groove = 0.f;

                // 4 deep circumferential rain channels
                static const float CH[4] = { 0.23f, 0.41f, 0.59f, 0.77f };
                for (float ch : CH) {
                    groove = std::max(groove, 1.f - smooth(0.016f, 0.028f, fabsf(tw - ch)));
                }
                // Angled directional V-grooves along shoulders & center ribs
                float symX = fabsf(tw - 0.5f);
                float vWave = fmodf(tc * 22.f + symX * 3.8f, 1.f);
                float vGroove = (1.f - smooth(0.06f, 0.13f, fabsf(vWave - 0.5f))) * smooth(0.08f, 0.16f, symX);
                // Fine diagonal micro-sipes
                float sipeWave = fmodf(tc * 44.f - symX * 6.0f + 10.f, 1.f);
                float sipe = (1.f - smooth(0.02f, 0.055f, fabsf(sipeWave - 0.5f))) * 0.45f;

                groove = clamp01(std::max(groove, std::max(vGroove * 0.85f, sipe)));
                hVal = lerpf(0.76f + grain * 0.22f, 0.14f, groove);
                rub = lerpf(0.115f + grain * 0.25f, 0.032f, groove);
            } else {
                // ---- SIDEWALL HALF: radial bands, rim-guard ridge, embossed racing-spec lettering blocks ----
                float ang = u;                   // [0..1] around wheel
                float rad = (v - 0.5f) * 2.f;    // 0 = rim bead, 1 = tire outer shoulder

                // Concentric rim-protector lip & twin sidewall styling rings
                float rimLip = 1.f - smooth(0.02f, 0.055f, fabsf(rad - 0.14f));
                float midRing1 = 1.f - smooth(0.008f, 0.022f, fabsf(rad - 0.34f));
                float midRing2 = 1.f - smooth(0.008f, 0.022f, fabsf(rad - 0.72f));
                float shoulderBlock = smooth(0.80f, 0.88f, rad) * (0.5f + 0.5f * sinf(ang * 36.f * 2.f * PI));

                // Embossed sidewall lettering band (two opposite arcs with crisp block-glyph silhouettes)
                float arcA = smooth(0.06f, 0.10f, ang) * (1.f - smooth(0.36f, 0.40f, ang));
                float arcB = smooth(0.56f, 0.60f, ang) * (1.f - smooth(0.86f, 0.90f, ang));
                float letterZone = (arcA + arcB) * smooth(0.41f, 0.45f, rad) * (1.f - smooth(0.62f, 0.66f, rad));

                // Deterministic crisp geometric glyph-like strokes (simulates raised sidewall tire typography)
                float gx = fmodf(ang * 68.f, 1.f);
                float gy = clamp01((rad - 0.43f) / 0.20f);
                float cellId = floorf(ang * 68.f);
                float h0 = hash2(cellId, 1.3f);
                float h1 = hash2(cellId, 4.7f);
                float stroke = 0.f;
                if (gx > 0.14f && gx < 0.86f) {
                    float leftBar = 1.f - smooth(0.14f, 0.28f, gx);
                    float rightBar = smooth(0.72f, 0.86f, gx);
                    float topBar = smooth(0.74f, 0.88f, gy);
                    float botBar = 1.f - smooth(0.12f, 0.26f, gy);
                    float midBar = 1.f - smooth(0.08f, 0.18f, fabsf(gy - 0.50f));
                    stroke = std::max(leftBar * (h0 > 0.25f ? 1.f : 0.f),
                             std::max(rightBar * (h1 > 0.30f ? 1.f : 0.f),
                             std::max(topBar * (h0 > 0.35f ? 1.f : 0.f),
                             std::max(botBar * (h1 > 0.40f ? 1.f : 0.f),
                                      midBar * (h0 + h1 > 0.95f ? 1.f : 0.f)))));
                }
                float emboss = letterZone * stroke;

                // Fine radial serrated traction ribs between lettering arcs
                float ribZone = (1.f - clamp01(arcA + arcB)) * smooth(0.38f, 0.42f, rad) * (1.f - smooth(0.66f, 0.70f, rad));
                float radRibs = ribZone * (0.5f + 0.5f * sinf(ang * 180.f * 2.f * PI));

                hVal = 0.52f + rimLip * 0.26f + (midRing1 + midRing2) * 0.12f
                       + emboss * 0.22f + radRibs * 0.08f + shoulderBlock * 0.16f + grain * 0.15f;
                rub = 0.095f + emboss * 0.095f + (midRing1 + midRing2) * 0.025f
                      + radRibs * 0.015f + shoulderBlock * 0.020f + grain * 0.18f;
            }

            out.base.set(x, y, rub * 0.98f, rub, rub * 1.05f, 1.f);
            height[size_t(y) * size_t(size) + size_t(x)] = clamp01(hVal);
        }
    }
    heightToNormal(height, size, size, 3.6f, true, false, out.normal);
    return out;
}

// ---------------------------------------------------------------------------
// 4. Procedural Brushed Alloy Rim + Center Hub Cap + 5 Lug Bolts (256x256)
//    Mapped radially on wheel face: (u,v) in [0,1]^2 with hub center at (0.5, 0.5).
// ---------------------------------------------------------------------------
static inline TexturePair generateRimBrushedTextures(int size = 256) {
    using namespace detail;
    TexturePair out;
    out.base.resize(size, size);
    std::vector<float> height(size_t(size) * size_t(size), 0.5f);

    for (int y = 0; y < size; y++) {
        const float v = (float(y) + 0.5f) / float(size);
        for (int x = 0; x < size; x++) {
            const float u = (float(x) + 0.5f) / float(size);
            float dx = (u - 0.5f) * 2.f;
            float dy = (v - 0.5f) * 2.f;
            float r = sqrtf(dx * dx + dy * dy);
            float ang = atan2f(dy, dx);

            // Anisotropic circular + radial brushed metal lathe streaks
            float lathe = 0.5f + 0.5f * sinf(r * 220.f + vnoise(r * 40.f, ang * 6.f) * 2.2f);
            float radialBrush = 0.5f + 0.5f * sinf(ang * 90.f + vnoise(dx * 16.f, dy * 16.f) * 1.5f);
            float metalVal = 0.84f + 0.09f * lathe + 0.05f * radialBrush;
            float hVal = 0.55f + 0.08f * lathe + 0.04f * radialBrush;

            float cr = metalVal * 0.98f;
            float cg = metalVal * 0.99f;
            float cb = metalVal * 1.02f;

            // Center hub cap (r < 0.16) with dark carbon/anodized disc, metallic rim ring & racing crest
            if (r < 0.17f) {
                float capRing = (1.f - smooth(0.135f, 0.165f, r)) * smooth(0.115f, 0.138f, r);
                float capFace = 1.f - smooth(0.118f, 0.132f, r);
                // Stylized 3-bar abstract crest inside hub cap (brand-free)
                float crest = (1.f - smooth(0.012f, 0.022f, fabsf(dx))) * (1.f - smooth(0.055f, 0.072f, fabsf(dy)))
                            + (1.f - smooth(0.010f, 0.018f, fabsf(dy + dx * 0.55f))) * (1.f - smooth(0.048f, 0.062f, r));
                crest = clamp01(crest) * capFace;
                cr = lerpf(cr, 0.14f, capFace);
                cg = lerpf(cg, 0.16f, capFace);
                cb = lerpf(cb, 0.20f, capFace);
                cr = lerpf(cr, 0.92f, clamp01(capRing + crest));
                cg = lerpf(cg, 0.84f, clamp01(capRing * 0.3f + crest));
                cb = lerpf(cb, 0.42f, crest);
                hVal = lerpf(hVal, 0.72f, capFace) + capRing * 0.22f + crest * 0.16f;
            }

            // 5 recessed lug-nut bolt holes on pitch circle r = 0.255
            for (int k = 0; k < 5; k++) {
                float a = float(k) * (2.f * PI / 5.f) - PI * 0.5f;
                float lx = cosf(a) * 0.255f;
                float ly = sinf(a) * 0.255f;
                float ld = sqrtf((dx - lx) * (dx - lx) + (dy - ly) * (dy - ly));
                float pocket = 1.f - smooth(0.036f, 0.052f, ld);
                float boltHead = 1.f - smooth(0.016f, 0.028f, ld);
                cr = lerpf(cr, 0.16f, pocket);
                cg = lerpf(cg, 0.18f, pocket);
                cb = lerpf(cb, 0.22f, pocket);
                cr = lerpf(cr, 0.78f, boltHead);
                cg = lerpf(cg, 0.80f, boltHead);
                cb = lerpf(cb, 0.84f, boltHead);
                hVal -= pocket * 0.28f;
                hVal += boltHead * 0.22f;
            }

            // Outer lip machined chamfer accent
            float lip = (1.f - smooth(0.92f, 0.99f, r)) * smooth(0.84f, 0.91f, r);
            cr = lerpf(cr, 0.98f, lip * 0.45f);
            cg = lerpf(cg, 0.99f, lip * 0.45f);
            cb = lerpf(cb, 1.00f, lip * 0.45f);
            hVal += lip * 0.14f;

            out.base.set(x, y, cr, cg, cb, 1.f);
            height[size_t(y) * size_t(size) + size_t(x)] = clamp01(hVal);
        }
    }
    heightToNormal(height, size, size, 2.6f, false, false, out.normal);
    return out;
}

// ---------------------------------------------------------------------------
// 5. Procedural Cross-Drilled & Slotted Brake Disc Rotor (256x256)
// ---------------------------------------------------------------------------
static inline TexturePair generateBrakeDiscTextures(int size = 256) {
    using namespace detail;
    TexturePair out;
    out.base.resize(size, size);
    std::vector<float> height(size_t(size) * size_t(size), 0.5f);

    for (int y = 0; y < size; y++) {
        const float v = (float(y) + 0.5f) / float(size);
        for (int x = 0; x < size; x++) {
            const float u = (float(x) + 0.5f) / float(size);
            float dx = (u - 0.5f) * 2.f;
            float dy = (v - 0.5f) * 2.f;
            float r = sqrtf(dx * dx + dy * dy);
            float ang = atan2f(dy, dx);

            // Lathe-turned concentric brushed steel wear grooves
            float grooves = 0.5f + 0.5f * sinf(r * 280.f) * 0.65f + 0.35f * sinf(r * 115.f);
            float steel = 0.54f + 0.14f * grooves;
            float hVal = 0.62f + 0.08f * grooves;

            // Dark anodized rotor hat (r < 0.46) with 8 mounting bobbins
            float hatMask = 1.f - smooth(0.43f, 0.47f, r);
            float cr = lerpf(steel, 0.16f, hatMask);
            float cg = lerpf(steel * 0.99f, 0.17f, hatMask);
            float cb = lerpf(steel * 1.03f, 0.20f, hatMask);
            hVal = lerpf(hVal, 0.78f, hatMask);

            // Floating rotor aluminum bobbins around r = 0.465
            {
                float bSec = (ang + PI) / (2.f * PI) * 10.f;
                float bAng = (floorf(bSec + 0.5f) / 10.f) * 2.f * PI - PI;
                float bd = sqrtf((dx - cosf(bAng) * 0.465f) * (dx - cosf(bAng) * 0.465f)
                               + (dy - sinf(bAng) * 0.465f) * (dy - sinf(bAng) * 0.465f));
                float bob = 1.f - smooth(0.022f, 0.036f, bd);
                cr = lerpf(cr, 0.72f, bob);
                cg = lerpf(cg, 0.62f, bob);
                cb = lerpf(cb, 0.30f, bob);
                hVal += bob * 0.14f;
            }

            // Spiral cross-drilled cooling holes in swept friction band (r in [0.54, 0.93])
            if (r > 0.52f && r < 0.94f) {
                float holes = 0.f;
                for (int ring = 0; ring < 3; ring++) {
                    float rr = 0.60f + float(ring) * 0.125f;
                    float shift = float(ring) * 0.15f;
                    float sec = (ang + PI + shift) / (2.f * PI) * 12.f;
                    float hAng = (floorf(sec + 0.5f) / 12.f) * 2.f * PI - PI - shift;
                    float hx = cosf(hAng) * rr;
                    float hy = sinf(hAng) * rr;
                    float hd = sqrtf((dx - hx) * (dx - hx) + (dy - hy) * (dy - hy));
                    holes = std::max(holes, 1.f - smooth(0.016f, 0.026f, hd));
                }
                // Angled ventilation slots (6 curved slots)
                float slotPhase = fmodf((ang + PI) / (2.f * PI) * 6.f + r * 0.55f, 1.f);
                float slot = (1.f - smooth(0.012f, 0.026f, fabsf(slotPhase - 0.5f)))
                           * smooth(0.54f, 0.58f, r) * (1.f - smooth(0.89f, 0.93f, r));
                float cut = clamp01(std::max(holes, slot * 0.85f));
                cr = lerpf(cr, 0.04f, cut);
                cg = lerpf(cg, 0.045f, cut);
                cb = lerpf(cb, 0.055f, cut);
                hVal = lerpf(hVal, 0.08f, cut);
            }

            out.base.set(x, y, cr, cg, cb, 1.f);
            height[size_t(y) * size_t(size) + size_t(x)] = clamp01(hVal);
        }
    }
    heightToNormal(height, size, size, 3.8f, false, false, out.normal);
    return out;
}

// ---------------------------------------------------------------------------
// 6. 2x Catmull-Rom Bicubic + Gentle Unsharp Upscaler (sharpens <=256px GLB textures)
// ---------------------------------------------------------------------------
static inline void upscale2xSharpen(const uint8_t* src, int w, int h,
                                    std::vector<uint8_t>& dst, int& outW, int& outH) {
    using namespace detail;
    outW = w * 2;
    outH = h * 2;
    dst.resize(size_t(outW) * size_t(outH) * 4);
    auto sampleCh = [&](int sx, int sy, int c) -> float {
        sx = std::max(0, std::min(w - 1, sx));
        sy = std::max(0, std::min(h - 1, sy));
        return float(src[(size_t(sy) * size_t(w) + size_t(sx)) * 4 + size_t(c)]) * (1.f / 255.f);
    };

    // Pass 1: Catmull-Rom 2x bicubic interpolation
    std::vector<float> tmp(size_t(outW) * size_t(outH) * 4);
    for (int y = 0; y < outH; y++) {
        float gy = (float(y) + 0.5f) * 0.5f - 0.5f;
        int iy = int(floorf(gy));
        float fy = gy - float(iy);
        for (int x = 0; x < outW; x++) {
            float gx = (float(x) + 0.5f) * 0.5f - 0.5f;
            int ix = int(floorf(gx));
            float fx = gx - float(ix);
            size_t di = (size_t(y) * size_t(outW) + size_t(x)) * 4;
            for (int c = 0; c < 4; c++) {
                float rows[4];
                for (int ry = -1; ry <= 2; ry++) {
                    rows[ry + 1] = catmullRom(
                        sampleCh(ix - 1, iy + ry, c),
                        sampleCh(ix + 0, iy + ry, c),
                        sampleCh(ix + 1, iy + ry, c),
                        sampleCh(ix + 2, iy + ry, c),
                        fx);
                }
                tmp[di + size_t(c)] = clamp01(catmullRom(rows[0], rows[1], rows[2], rows[3], fy));
            }
        }
    }

    // Pass 2: Gentle 3x3 unsharp mask on RGB (alpha untouched) so details pop without ringing
    const float sharpAmt = 0.28f;
    for (int y = 0; y < outH; y++) {
        int ym = std::max(0, y - 1), yp = std::min(outH - 1, y + 1);
        for (int x = 0; x < outW; x++) {
            int xm = std::max(0, x - 1), xp = std::min(outW - 1, x + 1);
            size_t di = (size_t(y) * size_t(outW) + size_t(x)) * 4;
            for (int c = 0; c < 3; c++) {
                float center = tmp[di + size_t(c)];
                float blur = 0.25f * (
                    tmp[(size_t(ym) * size_t(outW) + size_t(x)) * 4 + size_t(c)] +
                    tmp[(size_t(yp) * size_t(outW) + size_t(x)) * 4 + size_t(c)] +
                    tmp[(size_t(y) * size_t(outW) + size_t(xm)) * 4 + size_t(c)] +
                    tmp[(size_t(y) * size_t(outW) + size_t(xp)) * 4 + size_t(c)]);
                float sharpened = clamp01(center + (center - blur) * sharpAmt);
                dst[di + size_t(c)] = ImageRGBA::toU8(sharpened);
            }
            dst[di + 3] = ImageRGBA::toU8(tmp[di + 3]);
        }
    }
}

} // namespace ProcTex
