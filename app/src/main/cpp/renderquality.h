#pragma once

// A slow race can shed one tier at a time. Keep the player's saved preference
// intact and retry it next race, avoiding reallocations around the threshold.
struct RenderQuality {
    int requested = -1, active = 0, frames = 0;
    float elapsed = 0;
    void reset(int tier) {
        requested = active = tier;
        frames = 0;
        elapsed = 0;
    }
    int update(int tier, bool racing, float dt) {
        if (!racing || requested != tier) reset(tier);
        if (racing && active && dt > 0.f && dt < 0.25f) {
            elapsed += dt;
            ++frames;
            if (elapsed >= 4.f) {
                if (frames < elapsed * 26.f) --active;
                elapsed = 0;
                frames = 0;
            }
        }
        return active;
    }
};
