#pragma once
#include <cmath>
#include <atomic>
#include <cstdint>

// One atomic word carries the complete UI input, so multi-touch cannot tear a frame.
struct RaceInput {
    float steer = 0, throttle = 0;
    bool brake = false, boost = false, drift = false, automatic = false;
    static float bounded(float v, float lo, float hi) {
        return std::isfinite(v) ? (v < lo ? lo : (v > hi ? hi : v)) : 0.f;
    }
    static uint32_t pack(float steer, float throttle, bool brake, bool boost, bool drift = false, bool automatic = false) {
        int s = int(std::lround(bounded(steer, -1.f, 1.f) * 32767.f));
        unsigned t = brake ? 0u : unsigned(std::lround(bounded(throttle, 0.f, 1.f) * 255.f));
        return uint16_t(int16_t(s)) | (t << 16) | (uint32_t(brake) << 24)
                | (uint32_t(boost && !brake && t > 0) << 25)
                | (uint32_t(drift && !brake) << 26) | (uint32_t(automatic) << 27);
    }
    static RaceInput unpack(uint32_t value) {
        return {float(int16_t(value & 0xffff)) / 32767.f,
                float((value >> 16) & 255) / 255.f,
                (value & (1u << 24)) != 0,
                (value & (1u << 25)) != 0,
                (value & (1u << 26)) != 0, (value & (1u << 27)) != 0};
    }
};

// Upper word retains presses until the next physics step. A reset drops both words.
class RaceControls {
    std::atomic<uint64_t> words{0};
public:
    void store(uint32_t value) { words.store(value); }
    uint32_t load() const { return uint32_t(words.load()); }
    void publish(uint32_t value) {
        uint64_t old = words.load();
        do {
            uint32_t pending = uint32_t(old >> 32);
            // A brake cancels all pending drive actions. Latest live direction always wins.
            if (value & (1u << 24)) pending = value;
            else {
                if (value & 0xffff) pending = (pending & 0xffff0000u) | (value & 0xffff);
                pending |= value & 0x06ff0000u;
            }
            if (words.compare_exchange_weak(old, (uint64_t(pending) << 32) | value)) return;
        } while (true);
    }
    RaceInput sample() {
        uint64_t value = words.fetch_and(0xffffffffull);
        RaceInput live = RaceInput::unpack(uint32_t(value));
        RaceInput tap = RaceInput::unpack(uint32_t(value >> 32));
        if (!live.steer) live.steer = tap.steer;
        if (tap.brake || live.brake) return {live.steer, 0.f, true};
        if (!live.throttle) live.throttle = tap.throttle;
        live.boost |= tap.boost;
        live.drift |= tap.drift;
        return live;
    }
};
