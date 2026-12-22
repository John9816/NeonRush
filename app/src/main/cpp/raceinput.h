#pragma once
#include <cmath>
#include <cstdint>

// One atomic word carries the complete UI input, so multi-touch cannot tear a frame.
struct RaceInput {
    float steer = 0, throttle = 0;
    bool brake = false, boost = false, drift = false;
    static float bounded(float v, float lo, float hi) {
        return std::isfinite(v) ? (v < lo ? lo : (v > hi ? hi : v)) : 0.f;
    }
    static uint32_t pack(float steer, float throttle, bool brake, bool boost, bool drift = false) {
        int s = int(std::lround(bounded(steer, -1.f, 1.f) * 32767.f));
        unsigned t = brake ? 0u : unsigned(std::lround(bounded(throttle, 0.f, 1.f) * 255.f));
        return uint16_t(int16_t(s)) | (t << 16) | (uint32_t(brake) << 24)
                | (uint32_t(boost && !brake && t > 0) << 25)
                | (uint32_t(drift && !brake) << 26);
    }
    static RaceInput unpack(uint32_t value) {
        return {float(int16_t(value & 0xffff)) / 32767.f,
                float((value >> 16) & 255) / 255.f,
                (value & (1u << 24)) != 0,
                (value & (1u << 25)) != 0,
                (value & (1u << 26)) != 0};
    }
};
