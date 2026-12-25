#include "../app/src/main/cpp/fixedstep.h"
#include "../app/src/main/cpp/racemechanics.h"
#include "../app/src/main/cpp/track.h"
#include "../app/src/main/cpp/vehiclecatalog.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <string_view>

int main() {
    RaceMech::HandlingConfig cfg;
    const float tick = cfg.fixedDt;
    auto simulate = [&](int hz) {
        FixedStep clock;
        int steps = 0;
        for (int i = 0; i < hz * 2; ++i) {
            clock.advance(double(tick) * 120.0 / hz, tick, cfg.maxSubsteps, [&](float dt) {
                assert(dt == tick);
                ++steps;
            });
        }
        return steps;
    };
    for (int hz : {30, 60, 90, 120, 144}) assert(simulate(hz) == 240);
    FixedStep clock;
    int steps = 0;
    const auto count = [&](float dt) { assert(dt == tick); ++steps; };
    clock.advance(tick * 0.5f, tick, 6, count);
    assert(steps == 0);
    clock.advance(tick * 0.5f, tick, 6, count);
    assert(steps == 1);
    clock.advance(10.f, tick, 6, count);
    clock.advance(0.f, tick, 6, count);
    assert(steps == 7);
    clock.advance(tick * 0.5f, tick, 6, count);
    clock.reset();
    clock.advance(std::numeric_limits<float>::quiet_NaN(), tick, 6, count);
    clock.advance(tick * 0.75f, tick, 6, count);
    assert(steps == 7);

    static_assert(TRACK_COUNT == 3);
    static_assert(NUM_SPECS == 6);
    const char* names[] = {"落日山谷", "盘山公路", "霓虹竞技场"};
    const float widths[] = {5.6f, 5.f, 6.2f};
    const float grips[] = {1.f, 0.96f, 1.04f};
    const float lengths[] = {1188.f, 1176.f, 1294.f};
    Track track;
    for (int i = 0; i < TRACK_COUNT; ++i) {
        const TrackDef& def = TRACK_DEFS[i];
        assert(std::string_view(def.name) == names[i]);
        assert(def.halfWidth == widths[i] && def.gripMul == grips[i]);
        assert(def.kenneyArena == (i == 2));
        track.build(def);
        assert(track.count() == int(def.ctrl.size()) * 26);
        assert(std::abs(track.length - lengths[i]) < 2.f);
        assert(track.sample(0.f).x == track.sample(track.length).x);
        std::vector<RaceMech::TrackSample> samples;
        for (auto p : track.pts) samples.push_back({p.x,p.z,p.tx,p.tz,p.nx,p.nz,p.dist,p.curvature});
        auto pads = RaceMech::placeBoostPads(samples, track.length, def.halfWidth, def.boostPadCount);
        assert(pads.size() == size_t(i == 2 ? 6 : 5));
    }
    std::puts("PASS: fixed-step pacing/reset/catch-up and production track catalog");
}
