#pragma once
#include <algorithm>
#include <cmath>

namespace RaceMech {
struct Dynamics {
    float heat = 0, spool = 0, shift = 0, phase = 0, load = 0;
    float grip = 1, brakeFactor = 1, torque = 1;
    bool curb = false, absActive = false;

    void step(float dt, float speed, float steer, float throttle, float brake,
              float surface, float edgeDistance, bool electric) {
        const float v = std::max(speed, 0.f);
        curb = v > 6 && edgeDistance < .82f && edgeDistance > -1.6f;
        float demand = std::abs(steer) * v * v / (2100.f * std::max(.5f, surface));
        load += (std::min(1.5f, demand) - load) * (1 - std::exp(-14 * dt));
        grip = surface * (1 - .15f * std::clamp(load - .45f, 0.f, 1.f));
        heat = std::clamp(heat + dt * (.56f * brake * std::min(v / 45.f, 1.5f) - .065f), 0.f, 1.f);
        absActive = brake > .85f && v > 12 && (grip < .97f || load > .6f || v > 45);
        phase = absActive ? std::fmod(phase + dt * 12, 1.f) : 0.f;
        brakeFactor = (1 - .24f * std::clamp((heat - .65f) / .35f, 0.f, 1.f))
                * (absActive && phase < .33f ? .86f : 1.f);
        spool += ((brake > .1f ? 0.f : throttle) - spool) * (1 - std::exp(-dt * 4.5f));
        shift = std::max(0.f, shift - dt);
        torque = electric ? 1.f : (.82f + .18f * spool) * (shift > 0 ? .55f : 1.f);
    }
};

struct LaunchArc {
    float height = 0, vertical = 0;
    bool eligible = false;
    void launch(float speed) {
        if (height > 0 || speed < 20) return;
        vertical = std::min(3.6f, speed * .085f);
        eligible = true;
    }
    bool step(float dt, bool cancel) {
        if (cancel) eligible = false;
        if (height <= 0 && vertical <= 0) return false;
        height += vertical * dt - 8.f * dt * dt;
        vertical -= 16.f * dt;
        if (height > 0) return false;
        height = vertical = 0;
        bool reward = eligible;
        eligible = false;
        return reward;
    }
};
}
