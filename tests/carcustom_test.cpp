// Native unit tests for workshop customization sanitization, palettes, mount geometry,
// quality budgets, and procedural luxury showroom geometry & planar mirror invariants.
#include "../app/src/main/cpp/carcustom.h"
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
    assert(clean.bodyModel == CarCustom::BODY_FERRARI458);
    assert(clean.bodyModel == CarCustom::BODY_COUNT - 1);
    assert(clean.paintRgb == 0x123456u);
    assert(clean.wrapStyle == 0);
    assert(clean.spoilerStyle == CarCustom::SPOILER_COUNT - 1);
    assert(clean.wheelStyle == 0);
    assert(clean.wheelColor == CarCustom::WHEEL_COL_COUNT - 1);
    assert(clean.underglowColor == CarCustom::UNDERGLOW_COUNT - 1);
    assert(clean.exhaustColor == 0);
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
        // Rear license plate sits just proud of rear bumper (-2.25m)
        assert(m.platePos[2] <= -2.25f && m.platePos[2] >= -2.28f);
        assert(m.platePos[1] > 0.40f && m.platePos[1] < 0.75f);
        assert(m.plateHalfW > 0.18f && m.plateHalfH > 0.05f);
    }
    // Lynk & Co 08 is taller than SU7 -> higher roof spoiler & larger wheel diameter
    const auto su7 = CarCustom::vehicleMounts(CarCustom::BODY_SU7);
    const auto lynk = CarCustom::vehicleMounts(CarCustom::BODY_LYNK08);
    const auto ferrari = CarCustom::vehicleMounts(CarCustom::BODY_FERRARI458);
    assert(lynk.spoilerPos[1] > su7.spoilerPos[1] + 0.4f);
    assert(lynk.rimDiam > su7.rimDiam);
    // Ferrari 458 is wider track with center exhaust close to X=0
    assert(ferrari.wheelPos[0][0] > su7.wheelPos[0][0]);
    assert(ferrari.exhaustX < su7.exhaustX);
}

static void testVehicleInteractAndAnimation() {
    for (int body = 0; body < CarCustom::BODY_COUNT; body++) {
        const auto inter = CarCustom::vehicleInteract(body);
        assert(inter.hasDoors && inter.hasHood && inter.hasTrunk);
        assert(inter.hasRearDoors == (body != CarCustom::BODY_FERRARI458));
        // Symmetric left/right door hinge pivots (+X left, -X right)
        assert(inter.doorFLPivot[0] > 0.7f && fabsf(inter.doorFLPivot[0] + inter.doorFRPivot[0]) < 1e-4f);
        assert(inter.hoodPivot[2] > 0.7f && inter.trunkPivot[2] < -0.4f);
        assert(inter.doorMaxRad > 0.6f && inter.doorMaxRad < 1.3f);
        assert(inter.hoodMaxRad > 0.4f && inter.hoodMaxRad < 1.0f);
        assert(inter.trunkMaxRad > 0.4f && inter.trunkMaxRad < 1.1f);
        assert(inter.headlightPos[0][0] > 0.5f && inter.headlightPos[1][0] < -0.5f);
        assert(inter.headlightPos[0][2] > 1.6f);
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
    assert(trisOpLo > 100 && trisOpLo < trisOpHi);
    assert(trisOpHi + trisFlHi + trisMrHi < 3000); // stays very lightweight on mid-range mobile GPUs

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

    // Contact shadows for all 3 vehicles: valid triangles, safe 16-bit depth lift above turntable, feathered edges.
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

int main() {
    testSanitizeBounds();
    testPalettesDistinct();
    testVehicleMountsSanity();
    testVehicleInteractAndAnimation();
    testQualityBudgets();
    testWorkshopQualityAndShowroom();
    std::printf("carcustom_test: ALL PASSED\n");
    return 0;
}
