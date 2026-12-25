#pragma once
#include <algorithm>
#include "trackdata.h"

namespace Challenge {
constexpr int DRIFT = 3, SPRINT = 4, GATES = 8;
inline bool solo(int mode) { return mode == 0 || mode == DRIFT || mode == SPRINT; }

struct Run {
    float remaining = 0, score = 0, chain = 0;
    int gates = 0;
    bool done = false;

    explicit Run(int mode = 0, int track = 0) {
        remaining = mode == DRIFT ? 60.f : mode == SPRINT
                ? TRACK_DEFS[std::clamp(track, 0, TRACK_COUNT - 1)].sprintSeconds : 0.f;
    }

    float nextGate(float length) const { return length * float(gates + 1) / GATES; }

    void step(int mode, float dt, float oldS, float distance, float length, bool onRoad,
              bool drifting, float speed, float intensity) {
        if (done || (mode != DRIFT && mode != SPRINT)) return;
        const float active = std::min(dt, remaining);
        if (mode == DRIFT) {
            if (onRoad && drifting && speed > 10.f) {
                chain += active;
                score += active * (30.f + 3.f * std::min(speed, 60.f)) * std::clamp(intensity, 0.f, 1.f)
                        * (1.f + 0.25f * std::min(chain, 4.f));
            } else chain = 0;
        } else if (onRoad && speed > 0 && distance > 0 && remaining >= dt) {
            float gate = nextGate(length);
            if (gate >= length) gate = 0;
            float ahead = gate - oldS;
            if (ahead <= 0) ahead += length;
            if (ahead <= distance && ++gates < GATES) remaining += 5.f;
        }
        remaining = std::max(0.f, remaining - dt);
        done = remaining <= 0.f || gates == GATES;
    }
};
}
