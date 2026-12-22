// Native unit tests for workshop customization sanitization, palettes, and mount geometry.
#include "../app/src/main/cpp/carcustom.h"
#include <cassert>
#include <cmath>
#include <cstdio>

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
    assert(clean.bodyModel == CarCustom::BODY_LYNK08);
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
    assert(lynk.spoilerPos[1] > su7.spoilerPos[1] + 0.4f);
    assert(lynk.rimDiam > su7.rimDiam);
}

int main() {
    testSanitizeBounds();
    testPalettesDistinct();
    testVehicleMountsSanity();
    std::printf("carcustom_test: ALL PASSED\n");
    return 0;
}
