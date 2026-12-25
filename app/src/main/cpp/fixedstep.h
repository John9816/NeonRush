#pragma once

#include <algorithm>
#include <cmath>

// Retain a fractional tick across frames. Bound catch-up to the existing frame budget.
class FixedStep {
    double remaining = 0.0;
    static constexpr double tolerance = 1e-9;

public:
    void reset() { remaining = 0.0; }

    template<class Step>
    void advance(double elapsed, float tick, int budget, Step step) {
        if (!std::isfinite(elapsed) || elapsed <= 0.f) return;
        remaining += std::min(elapsed, double(tick) * budget);
        for (int i = 0; i < budget && remaining + tolerance >= tick; ++i) {
            remaining = std::max(0.0, remaining - tick);
            step(tick);
        }
    }
};
