// Native unit tests for workshop customization sanitization, palettes, mount geometry,
// quality budgets (AA/aniso/live menu), procedural 360-deg tuning shop geometry & planar mirror,
// focus camera presets, swap flash FX, and procedural high-res vehicle textures (proctex.h).
#include "../app/src/main/cpp/carcustom.h"
#include "../app/src/main/cpp/proctex.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

// Minimal host-only geometry types matching glrender.h so workshop.h can be tested without GLES2.
static constexpr float PI_F = 3.14159265358979f;
struct Color { float r, g, b, a; };
struct Mat4 {
    float m[16];
    static Mat4 identity() { Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f; return r; }
    static Mat4 translate(float x, float y, float z) { Mat4 r = identity(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
    static Mat4 scale(float x, float y, float z) { Mat4 r = identity(); r.m[0] = x; r.m[5] = y; r.m[10] = z; return r; }
    static Mat4 rotY(float a) {
        Mat4 r = identity(); float c = cosf(a), s = sinf(a);
        r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r;
    }
    static Mat4 rotX(float a) {
        Mat4 r = identity(); float c = cosf(a), s = sinf(a);
        r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r;
    }
    static Mat4 mul(const Mat4& a, const Mat4& b) {
        Mat4 r{};
        for (int c = 0; c < 4; c++)
            for (int row = 0; row < 4; row++) {
                float s = 0.f;
                for (int k = 0; k < 4; k++) s += a.m[k * 4 + row] * b.m[c * 4 + k];
                r.m[c * 4 + row] = s;
            }
        return r;
    }
};
struct MeshBatch {
    std::vector<float> v;
    void clear() { v.clear(); }
    bool empty() const { return v.empty(); }
    void vert(float x, float y, float z, float nx, float ny, float nz, Color c) {
        v.push_back(x); v.push_back(y); v.push_back(z);
        v.push_back(nx); v.push_back(ny); v.push_back(nz);
        v.push_back(c.r); v.push_back(c.g); v.push_back(c.b); v.push_back(c.a);
    }
    void tri(float ax, float ay, float az, float bx, float by, float bz,
             float cx, float cy, float cz, float nx, float ny, float nz, Color c) {
        vert(ax, ay, az, nx, ny, nz, c);
        vert(bx, by, bz, nx, ny, nz, c);
        vert(cx, cy, cz, nx, ny, nz, c);
    }
    void quad3(const float* a, const float* b, const float* c, const float* d, Color cc) {
        float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
        float vx = d[0] - a[0], vy = d[1] - a[1], vz = d[2] - a[2];
        float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        float l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-7f) l = 1.f;
        nx /= l; ny /= l; nz /= l;
        tri(a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2], nx, ny, nz, cc);
        tri(a[0], a[1], a[2], c[0], c[1], c[2], d[0], d[1], d[2], nx, ny, nz, cc);
    }
    void quadN(const float* a, const float* na, const float* b, const float* nb,
               const float* c, const float* nc, const float* d, const float* nd, Color cc) {
        vert(a[0], a[1], a[2], na[0], na[1], na[2], cc);
        vert(b[0], b[1], b[2], nb[0], nb[1], nb[2], cc);
        vert(c[0], c[1], c[2], nc[0], nc[1], nc[2], cc);
        vert(a[0], a[1], a[2], na[0], na[1], na[2], cc);
        vert(c[0], c[1], c[2], nc[0], nc[1], nc[2], cc);
        vert(d[0], d[1], d[2], nd[0], nd[1], nd[2], cc);
    }
};
#include "../app/src/main/cpp/workshop.h"

static void testSanitizeBounds() {
    CarCustom::Config dirty;
    dirty.bodyModel = 99;
    dirty.paintRgb = 0xFF123456u;
    dirty.wrapStyle = -4;
    dirty.spoilerStyle = 17;
    dirty.wheelStyle = -1;
    dirty.wheelColor = 8;
    dirty.underglowColor = 100;
    dirty.exhaustColor = -9;

    CarCustom::Config clean = CarCustom::sanitize(dirty);
    assert(CarCustom::BODY_COUNT == 5);
    assert(clean.bodyModel == CarCustom::BODY_MODELY);
    assert(clean.bodyModel == CarCustom::BODY_COUNT - 1);
    assert(clean.paintRgb == 0x123456u);
    assert(clean.wrapStyle == 0);
    assert(clean.spoilerStyle == CarCustom::SPOILER_COUNT - 1);
    assert(clean.wheelStyle == 0);
    assert(clean.wheelColor == CarCustom::WHEEL_COL_COUNT - 1);
    assert(clean.underglowColor == CarCustom::UNDERGLOW_COUNT - 1);
    assert(clean.exhaustColor == 0);

    // Legacy save compatibility: existing body indices 0..2 survive sanitize unchanged
    for (int legacyBody = 0; legacyBody <= CarCustom::BODY_FERRARI458; legacyBody++) {
        CarCustom::Config leg{};
        leg.bodyModel = legacyBody;
        assert(CarCustom::sanitize(leg).bodyModel == legacyBody);
    }
}

static void testPalettesDistinct() {
    // 4 wheel colors must be distinct and non-zero
    uint32_t wc[CarCustom::WHEEL_COL_COUNT];
    for (int i = 0; i < CarCustom::WHEEL_COL_COUNT; i++) {
        wc[i] = CarCustom::wheelColorRgb(i);
        assert(wc[i] != 0u);
        for (int j = 0; j < i; j++) assert(wc[i] != wc[j]);
    }
    // Underglow: index 0 is off (0x0), 1..5 are vivid non-zero distinct colors
    assert(CarCustom::underglowRgb(0) == 0u);
    uint32_t ug[CarCustom::UNDERGLOW_COUNT];
    for (int i = 1; i < CarCustom::UNDERGLOW_COUNT; i++) {
        ug[i] = CarCustom::underglowRgb(i);
        assert(ug[i] != 0u);
        for (int j = 1; j < i; j++) assert(ug[i] != ug[j]);
    }
    // Exhaust: 4 distinct palettes
    for (int i = 0; i < CarCustom::EXHAUST_COUNT; i++) {
        auto p = CarCustom::exhaustPalette(i);
        assert(p.outer != 0u && p.inner != 0u && p.fin != 0u);
        for (int j = 0; j < i; j++) {
            assert(p.outer != CarCustom::exhaustPalette(j).outer);
        }
    }
    // Secondary wrap colors contrast with dark & light paints
    assert(CarCustom::wrapSecondaryRgb(0xECEFF4u, CarCustom::WRAP_STRIPES) == 0x141820u);
    assert(CarCustom::wrapSecondaryRgb(0x1A1E26u, CarCustom::WRAP_STRIPES) == 0xF2F6FCu);
    assert(CarCustom::wrapSecondaryRgb(0x1CA6D4u, CarCustom::WRAP_GRADIENT) != 0x1CA6D4u);
    assert(CarCustom::wrapSecondaryRgb(0x1CA6D4u, CarCustom::WRAP_NEON_EDGE) != 0u);
}

static void testVehicleMountsSanity() {
    for (int body = 0; body < CarCustom::BODY_COUNT; body++) {
        const auto m = CarCustom::vehicleMounts(body);
        // 4 wheel positions: FL(+X,+Z), FR(-X,+Z), RL(+X,-Z), RR(-X,-Z)
        assert(m.wheelPos[0][0] > 0.6f && m.wheelPos[0][2] > 1.0f);
        assert(m.wheelPos[1][0] < -0.6f && m.wheelPos[1][2] > 1.0f);
        assert(m.wheelPos[2][0] > 0.6f && m.wheelPos[2][2] < -1.0f);
        assert(m.wheelPos[3][0] < -0.6f && m.wheelPos[3][2] < -1.0f);
        for (int w = 0; w < 4; w++) {
            assert(m.wheelPos[w][1] > 0.25f && m.wheelPos[w][1] < 0.45f);
            assert(fabsf(m.wheelPos[w][0]) < 0.90f);
        }
        // Rim diameter fits inside rolling diameter
        assert(m.rimDiam > 0.45f && m.rimDiam < m.wheelRadius * 2.0f);
        assert(m.rimWidth > 0.18f && m.rimWidth < 0.30f);
        // Spoiler sits on rear deck / roof within car length
        assert(m.spoilerPos[2] < -1.5f && m.spoilerPos[2] > -2.2f);
        assert(m.spoilerWidth > 1.0f && m.spoilerWidth < 1.65f);
        // Plate recesses sit up to 9 cm inboard of the rear extremity
        assert(m.platePos[2] <= -2.16f && m.platePos[2] >= -2.28f);
        assert(m.platePos[1] > 0.40f && m.platePos[1] < 0.75f);
        assert(m.plateHalfW > 0.18f && m.plateHalfH > 0.05f);
    }
    // Lynk & Co 08 is taller than SU7 -> higher roof spoiler & larger wheel diameter
    const auto su7 = CarCustom::vehicleMounts(CarCustom::BODY_SU7);
    const auto lynk = CarCustom::vehicleMounts(CarCustom::BODY_LYNK08);
    const auto ferrari = CarCustom::vehicleMounts(CarCustom::BODY_FERRARI458);
    const auto model3 = CarCustom::vehicleMounts(CarCustom::BODY_MODEL3);
    const auto modely = CarCustom::vehicleMounts(CarCustom::BODY_MODELY);
    assert(lynk.spoilerPos[1] > su7.spoilerPos[1] + 0.4f);
    assert(lynk.rimDiam > su7.rimDiam);
    // Ferrari 458 is wider track with center exhaust close to X=0
    assert(ferrari.wheelPos[0][0] > su7.wheelPos[0][0]);
    assert(ferrari.exhaustX < su7.exhaustX);
    // Tesla Model Y SUV sits higher than Model 3 sedan with taller spoiler & tire radius
    assert(modely.spoilerPos[1] > model3.spoilerPos[1] + 0.03f);
    assert(modely.wheelRadius > model3.wheelRadius);
    assert(model3.platePos[1] > 0.70f && modely.platePos[1] > 0.70f);
}

static void testVehicleInteractAndAnimation() {
    for (int body = 0; body < CarCustom::BODY_COUNT; body++) {
        const auto inter = CarCustom::vehicleInteract(body);
        const bool su7 = body == CarCustom::BODY_SU7;
        assert(inter.hasDoors);
        assert(inter.hasHood == !su7 && inter.hasTrunk == !su7);
        assert(inter.hasRearDoors == (!su7 && body != CarCustom::BODY_FERRARI458));
        // Symmetric left/right door hinge pivots (+X left, -X right)
        assert(inter.doorFLPivot[0] > 0.7f && fabsf(inter.doorFLPivot[0] + inter.doorFRPivot[0]) < 1e-4f);
        assert(inter.hoodPivot[2] > 0.7f && inter.trunkPivot[2] < -0.4f);
        assert(inter.doorMaxRad > 0.6f && inter.doorMaxRad < 1.3f);
        assert(inter.hoodMaxRad > 0.4f && inter.hoodMaxRad < 1.0f);
        assert(inter.trunkMaxRad > 0.4f && inter.trunkMaxRad < 1.1f);
        assert(inter.headlightPos[0][0] > 0.5f && inter.headlightPos[1][0] < -0.5f);
        assert(inter.headlightPos[0][2] > 1.6f);
        assert(inter.taillightPos[0][0] > 0.5f && inter.taillightPos[1][0] < -0.5f);
        assert(inter.taillightPos[0][2] < -1.9f);
        const bool expectFullWidth = (body == CarCustom::BODY_SU7 || body == CarCustom::BODY_LYNK08);
        assert(inter.fullWidthTaillight == expectFullWidth);
    }

    // Smooth open & close animation monotonically approaches target within [0, 1]
    float v = 0.f;
    for (int i = 0; i < 60; i++) {
        float next = CarCustom::stepInteractAnim(v, true, 1.f / 60.f);
        assert(next >= v && next <= 1.f);
        v = next;
    }
    assert(v > 0.98f);
    for (int i = 0; i < 60; i++) {
        float next = CarCustom::stepInteractAnim(v, false, 1.f / 60.f);
        assert(next <= v && next >= 0.f);
        v = next;
    }
    assert(v < 0.02f);
}

static void testQualityBudgets() {
    const auto lo = CarCustom::qualityBudget(CarCustom::QUALITY_LOW);
    const auto med = CarCustom::qualityBudget(CarCustom::QUALITY_MEDIUM);
    const auto hi = CarCustom::qualityBudget(CarCustom::QUALITY_HIGH);
    assert(lo.maxParticles < med.maxParticles && med.maxParticles < hi.maxParticles);
    assert(lo.maxSkids < med.maxSkids && med.maxSkids < hi.maxSkids);
    assert(!lo.enableShadows && med.enableShadows && hi.enableShadows);
    assert(lo.reflectionQuality < med.reflectionQuality && med.reflectionQuality < hi.reflectionQuality);
    assert(lo.detailedCarDist < med.detailedCarDist && med.detailedCarDist < hi.detailedCarDist);
    // AA mode (0=off, 1=FXAA standard, 2=FXAA high), anisotropy, and live 3D menu control
    assert(lo.aaMode == 0 && med.aaMode == 1 && hi.aaMode == 2);
    assert(lo.maxAniso < med.maxAniso && med.maxAniso < hi.maxAniso);
    assert(!lo.liveMenuScene && med.liveMenuScene && hi.liveMenuScene);
    // Out-of-bounds tiers clamp safely
    assert(CarCustom::qualityBudget(-5).maxParticles == lo.maxParticles);
    assert(CarCustom::qualityBudget(99).maxParticles == hi.maxParticles);
}

static void testWorkshopQualityAndShowroom() {
    const auto wLo = CarCustom::workshopQuality(CarCustom::QUALITY_LOW);
    const auto wMed = CarCustom::workshopQuality(CarCustom::QUALITY_MEDIUM);
    const auto wHi = CarCustom::workshopQuality(CarCustom::QUALITY_HIGH);
    assert(!wLo.enablePlanarReflection && wMed.enablePlanarReflection && wHi.enablePlanarReflection);
    assert(!wLo.detailedShowroom && wMed.detailedShowroom && wHi.detailedShowroom);
    assert(!wMed.mirrorUseHighPoly && wHi.mirrorUseHighPoly);
    assert(wLo.reflectQuality < wMed.reflectQuality && wMed.reflectQuality < wHi.reflectQuality);
    assert(wLo.floorAlphaMin >= 0.99f && wHi.floorAlphaMin < wMed.floorAlphaMin);
    assert(CarCustom::workshopQuality(-3).enablePlanarReflection == wLo.enablePlanarReflection);
    assert(CarCustom::workshopQuality(42).mirrorUseHighPoly == wHi.mirrorUseHighPoly);

    // Mirror matrix across FLOOR_Y must reflect points accurately and be its own inverse.
    const Mat4 M = Workshop::mirrorMatrix(Workshop::FLOOR_Y);
    const Mat4 M2 = Mat4::mul(M, M);
    for (int i = 0; i < 16; i++) {
        float expected = (i % 5 == 0) ? 1.f : 0.f;
        assert(fabsf(M2.m[i] - expected) < 1e-5f);
    }
    float pOut[3];
    Workshop::xformPt(M, 1.25f, 0.75f, -2.10f, pOut);
    assert(fabsf(pOut[0] - 1.25f) < 1e-5f);
    assert(fabsf(pOut[1] - (2.f * Workshop::FLOOR_Y - 0.75f)) < 1e-5f);
    assert(fabsf(pOut[2] - (-2.10f)) < 1e-5f);

    // Camera max orbit must stay strictly inside walls and below central ceiling & soffit.
    const float maxCamHoriz = cosf(Workshop::MAX_PITCH) * Workshop::MAX_DIST;
    const float maxCamY = Workshop::TARGET_Y + sinf(Workshop::MAX_PITCH) * Workshop::MAX_DIST + Workshop::CAM_Y_BIAS;
    assert(Workshop::MAX_DIST < Workshop::ROOM_HALF - 2.0f);
    assert(maxCamHoriz < Workshop::SOFFIT_INNER - 1.0f);
    assert(maxCamY < Workshop::CEIL_MAIN_Y - 0.35f);

    // Build showroom meshes for low and high detail; verify low-poly budget & mirrored bounds.
    MeshBatch opLo, flLo, mrLo, opHi, flHi, mrHi;
    Workshop::buildShowroomOpaque(opLo, false);
    Workshop::buildShowroomFloorAndDeck(flLo, false);
    Workshop::buildShowroomMirrorProps(mrLo, false);
    Workshop::buildShowroomOpaque(opHi, true);
    Workshop::buildShowroomFloorAndDeck(flHi, true);
    Workshop::buildShowroomMirrorProps(mrHi, true);

    const size_t trisOpLo = opLo.v.size() / 30;
    const size_t trisOpHi = opHi.v.size() / 30;
    const size_t trisFlHi = flHi.v.size() / 30;
    const size_t trisMrHi = mrHi.v.size() / 30;
    std::printf("tuning-shop tris: low=%zu high_opaque=%zu floor=%zu mirror=%zu total_high=%zu\n",
                trisOpLo, trisOpHi, trisFlHi, trisMrHi, trisOpHi + trisFlHi + trisMrHi);
    assert(trisOpLo > 200 && trisOpLo < trisOpHi);
    assert(trisOpHi + trisFlHi + trisMrHi < 8000); // merged single-VBO tuning shop stays lightweight on mobile GPUs

    auto verifyBatch = [](const MeshBatch& mb) {
        assert(mb.v.size() % 30 == 0);
        for (size_t i = 0; i < mb.v.size(); i += 10) {
            for (int k = 0; k < 10; k++) assert(std::isfinite(mb.v[i + k]));
            float nl = sqrtf(mb.v[i + 3] * mb.v[i + 3] + mb.v[i + 4] * mb.v[i + 4] + mb.v[i + 5] * mb.v[i + 5]);
            assert(nl > 0.9f && nl < 1.1f);
        }
    };
    verifyBatch(opLo); verifyBatch(flLo); verifyBatch(mrLo);
    verifyBatch(opHi); verifyBatch(flHi); verifyBatch(mrHi);

    // Every mirrored showroom prop vertex must lie at or below FLOOR_Y + 2mm (zero leak above floor).
    for (size_t i = 0; i < mrHi.v.size(); i += 10) {
        assert(mrHi.v[i + 1] <= Workshop::FLOOR_Y + 0.002f);
    }

    // Focus presets for all 7 workshop tabs: valid distances and distinct targeted views.
    const auto fpBody = Workshop::focusPreset(0);
    const auto fpSpoiler = Workshop::focusPreset(3);
    const auto fpWheel = Workshop::focusPreset(4);
    const auto fpPlate = Workshop::focusPreset(6);
    for (int tab = 0; tab < 7; tab++) {
        const auto fp = Workshop::focusPreset(tab);
        assert(fp.dist >= Workshop::MIN_DIST && fp.dist <= Workshop::MAX_DIST);
        assert(fp.pitch >= Workshop::MIN_PITCH && fp.pitch <= Workshop::MAX_PITCH);
    }
    assert(fpWheel.dist < fpBody.dist && fpWheel.tgtZ > 0.5f);      // zooms in on front wheel
    assert(fpSpoiler.dist < fpBody.dist && fpSpoiler.tgtZ < -0.8f); // focuses on rear spoiler
    assert(fpPlate.dist < fpBody.dist && fpPlate.tgtZ < -1.0f);     // focuses on rear plate

    // Swap flash FX emits valid triangles across categories and fades cleanly.
    for (int cat = 0; cat < 7; cat++) {
        MeshBatch flash;
        Workshop::buildSwapFlashFx(flash, CarCustom::BODY_SU7, cat, 0.35f);
        assert(!flash.empty() && flash.v.size() % 30 == 0);
        verifyBatch(flash);
    }

    // Left-60% home menu showcase framing: close-up hero distance & off-axis horizontal shift
    assert(Workshop::MENU_DIST > Workshop::MIN_DIST && Workshop::MENU_DIST < 6.0f);
    assert(Workshop::MENU_PROJ_SHIFT_X > 0.20f && Workshop::MENU_PROJ_SHIFT_X < 0.50f);

    // Contact shadows for all 5 vehicles: valid triangles, safe 16-bit depth lift above turntable, feathered edges.
    for (int body = 0; body < CarCustom::BODY_COUNT; body++) {
        MeshBatch sh;
        Workshop::buildWorkshopContactShadow(sh, Mat4::identity(), body);
        assert(sh.v.size() > 0 && sh.v.size() % 30 == 0);
        bool sawOpaqueCenter = false, sawZeroEdge = false;
        for (size_t i = 0; i < sh.v.size(); i += 10) {
            assert(sh.v[i + 1] > Workshop::TURNTABLE_TOP_Y + 0.005f);
            assert(sh.v[i + 1] < 0.02f);
            if (sh.v[i + 9] > 0.7f) sawOpaqueCenter = true;
            if (sh.v[i + 9] < 0.001f) sawZeroEdge = true;
        }
        assert(sawOpaqueCenter && sawZeroEdge);
    }
}

static void testProceduralTextures() {
    auto verifyNormalMap = [](const ProcTex::ImageRGBA& nrm) {
        assert(nrm.w > 0 && nrm.h > 0 && nrm.data.size() == size_t(nrm.w) * size_t(nrm.h) * 4);
        int nonFlat = 0;
        for (size_t i = 0; i < nrm.data.size(); i += 4) {
            float nx = nrm.data[i] / 127.5f - 1.f;
            float ny = nrm.data[i + 1] / 127.5f - 1.f;
            float nz = nrm.data[i + 2] / 127.5f - 1.f;
            float len = sqrtf(nx * nx + ny * ny + nz * nz);
            assert(len > 0.85f && len < 1.15f);
            assert(nz > 0.0f);
            if (fabsf(nx) > 0.08f || fabsf(ny) > 0.08f) nonFlat++;
        }
        assert(nonFlat > (nrm.w * nrm.h) / 40);
    };

    auto diffImages = [](const ProcTex::ImageRGBA& a, const ProcTex::ImageRGBA& b) -> double {
        assert(a.data.size() == b.data.size());
        double sum = 0.0;
        for (size_t i = 0; i < a.data.size(); i += 4) {
            sum += std::abs(int(a.data[i]) - int(b.data[i]))
                 + std::abs(int(a.data[i + 1]) - int(b.data[i + 1]))
                 + std::abs(int(a.data[i + 2]) - int(b.data[i + 2]));
        }
        return sum / double(a.w * a.h * 3);
    };

    // 1. Bespoke headlights & taillights for all 5 vehicles: distinct patterns, non-white OFF base, crisp ON emission
    ProcTex::TextureTriplet hl[CarCustom::BODY_COUNT], tl[CarCustom::BODY_COUNT];
    for (int b = 0; b < CarCustom::BODY_COUNT; b++) {
        hl[b] = ProcTex::generateHeadlightTextures(b, 128);
        tl[b] = ProcTex::generateTaillightTextures(b, 128);
        verifyNormalMap(hl[b].normal);
        verifyNormalMap(tl[b].normal);

        // Verify OFF base housing is dark & structured (mean luma < 0.35 -> never washes out white!)
        double hlMean = 0.0, tlMean = 0.0;
        int hlEmitBright = 0, tlEmitRed = 0;
        for (size_t i = 0; i < hl[b].base.data.size(); i += 4) {
            hlMean += (hl[b].base.data[i] + hl[b].base.data[i + 1] + hl[b].base.data[i + 2]) / (3.0 * 255.0);
            tlMean += (tl[b].base.data[i] + tl[b].base.data[i + 1] + tl[b].base.data[i + 2]) / (3.0 * 255.0);
            if (hl[b].emissive.data[i] > 180 && hl[b].emissive.data[i + 2] > 180) hlEmitBright++;
            if (tl[b].emissive.data[i] > 180 && tl[b].emissive.data[i] > tl[b].emissive.data[i + 2] * 3) tlEmitRed++;
        }
        hlMean /= double(128 * 128);
        tlMean /= double(128 * 128);
        assert(hlMean > 0.04 && hlMean < 0.35);
        assert(tlMean > 0.04 && tlMean < 0.35);
        assert(hlEmitBright > 250);
        assert(tlEmitRed > 250);
    }
    // Verify distinct headlight & taillight cavities across SU7, Lynk08, Ferrari458, Model 3, and Model Y
    assert(diffImages(hl[0].emissive, hl[1].emissive) > 8.0);
    assert(diffImages(hl[0].emissive, hl[2].emissive) > 8.0);
    assert(diffImages(hl[1].emissive, hl[2].emissive) > 8.0);
    assert(diffImages(hl[0].emissive, hl[3].emissive) > 8.0);
    assert(diffImages(hl[1].emissive, hl[3].emissive) > 8.0);
    assert(diffImages(hl[2].emissive, hl[3].emissive) > 8.0);
    assert(diffImages(hl[3].emissive, hl[4].emissive) > 1.5);
    assert(diffImages(tl[0].emissive, tl[1].emissive) > 8.0);
    assert(diffImages(tl[0].emissive, tl[2].emissive) > 8.0);
    assert(diffImages(tl[1].emissive, tl[2].emissive) > 8.0);
    assert(diffImages(tl[0].emissive, tl[3].emissive) > 8.0);
    assert(diffImages(tl[1].emissive, tl[3].emissive) > 8.0);
    assert(diffImages(tl[2].emissive, tl[3].emissive) > 8.0);
    assert(diffImages(tl[3].emissive, tl[4].emissive) > 1.5);

    // 2. Tire tread+sidewall, brushed rim+hubcap, cross-drilled brake rotor
    auto tire = ProcTex::generateTireTextures(256);
    auto rim = ProcTex::generateRimBrushedTextures(128);
    auto brake = ProcTex::generateBrakeDiscTextures(128);
    verifyNormalMap(tire.normal);
    // Circumference wraps along U on both islands. A rain groove stays
    // dark all the way around, and the two sidewall inscriptions agree.
    auto rubber = [&](int x, int y) { return tire.base.data[4 * (y * 256 + x) + 1]; };
    for (int x = 0; x < 256; ++x) {
        assert(rubber(x, 29) < 14);
        assert(rubber(x, 64) > rubber(x, 29) + 8);  // allow shallow transverse sipes
    }
    int raised = 0;
    for (int x = 32; x < 95; ++x) {
        for (int y = 185; y < 207; ++y) {
            bool letter = rubber(x,y) > 42;
            assert(letter == (rubber(x+128,y) > 42));
            raised += letter;
        }
    }
    assert(raised > 250 && raised < 850);
    verifyNormalMap(rim.normal);
    verifyNormalMap(brake.normal);

    // 3. 2x Catmull-Rom + unsharp upscaler
    std::vector<uint8_t> src(64 * 64 * 4, 120);
    for (int y = 16; y < 48; y++)
        for (int x = 16; x < 48; x++)
            src[(y * 64 + x) * 4 + 0] = 220;
    std::vector<uint8_t> dst;
    int outW = 0, outH = 0;
    ProcTex::upscale2xSharpen(src.data(), 64, 64, dst, outW, outH);
    assert(outW == 128 && outH == 128 && dst.size() == 128 * 128 * 4);
    assert(dst[(64 * 128 + 64) * 4 + 0] >= 215);
    assert(dst[(8 * 128 + 8) * 4 + 0] <= 125);
}

int main() {
    testSanitizeBounds();
    testPalettesDistinct();
    testVehicleMountsSanity();
    testVehicleInteractAndAnimation();
    testQualityBudgets();
    testWorkshopQualityAndShowroom();
    testProceduralTextures();
    std::printf("carcustom_test: ALL PASSED\n");
    return 0;
}
