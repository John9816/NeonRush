#include "../app/src/main/cpp/raceinput.h"
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <thread>

int main() {
    for (int i = -1000; i <= 1000; ++i) {
        float steer = float(i) / 1000.f;
        float throttle = float(i + 1000) / 2000.f;
        RaceInput state = RaceInput::unpack(RaceInput::pack(steer, throttle, false, false));
        assert(std::fabs(state.steer - steer) <= 1.f / 32767.f);
        assert(std::fabs(state.throttle - throttle) <= 1.f / 255.f);
        assert(!state.brake && !state.boost);
    }
    auto brake = RaceInput::unpack(RaceInput::pack(1, 1, true, true));
    assert(brake.steer == 1 && brake.throttle == 0 && brake.brake && !brake.boost);
    auto invalid = RaceInput::unpack(RaceInput::pack(std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(), false, true));
    assert(invalid.steer == 0 && invalid.throttle == 0 && !invalid.boost);
    auto clamp = RaceInput::unpack(RaceInput::pack(-20, 20, false, true));
    assert(clamp.steer == -1 && clamp.throttle == 1 && clamp.boost && !clamp.drift);
    auto idle = RaceInput::unpack(0);
    assert(idle.steer == 0 && idle.throttle == 0 && !idle.brake && !idle.boost && !idle.drift);
    // Drift bit round-trip & brake override
    auto drifting = RaceInput::unpack(RaceInput::pack(-0.75f, 1.f, false, false, true));
    assert(std::fabs(drifting.steer + 0.75f) <= 1.f / 32767.f && drifting.throttle == 1.f && !drifting.brake && !drifting.boost && drifting.drift);
    auto driftBrake = RaceInput::unpack(RaceInput::pack(0.5f, 1.f, true, true, true));
    assert(driftBrake.brake && !driftBrake.boost && !driftBrake.drift && driftBrake.throttle == 0.f);

    const uint32_t accelerating = RaceInput::pack(1, 1, false, true, true);
    const uint32_t braking = RaceInput::pack(-1, 0, true, false, false);
    std::atomic<uint32_t> shared{accelerating};
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for (int i = 0; i < 200000; ++i) shared.store(i % 2 ? accelerating : braking);
        done.store(true);
    });
    while (!done.load()) {
        uint32_t value = shared.load();
        assert(value == accelerating || value == braking);
        RaceInput state = RaceInput::unpack(value);
        assert((state.steer == 1 && state.throttle == 1 && state.boost && state.drift && !state.brake)
                || (state.steer == -1 && state.throttle == 0 && state.brake && !state.boost && !state.drift));
    }
    writer.join();
    std::puts("PASS: 2001 input round trips, drift bit & brake priority, invalid/clamped/neutral input, 200000 concurrent updates");
}
