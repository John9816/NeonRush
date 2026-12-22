// Pure, header-only arcade racing mechanics (zero GL/Android deps) for NeonRush 1.2.0.
// Covers QQ-Speed-style drift & mini-boost, drift-driven nitro charging,
// boost-pad placement & trigger detection, AI nitro decision, and race ranking.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace RaceMech {

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float wrapS(float s, float length) {
    if (length <= 1e-4f) return 0.f;
    while (s < 0.f) s += length;
    while (s >= length) s -= length;
    return s;
}

static inline float sDelta(float from, float to, float length) {
    float d = to - from;
    if (length <= 1e-4f) return d;
    while (d > length * 0.5f) d -= length;
    while (d < -length * 0.5f) d += length;
    return d;
}

// ---------------------------------------------------------------------------
// 1. Drift & Nitro Charging + Mini-Boost (QQ 飞车式漂移与小喷)
// ---------------------------------------------------------------------------
struct DriftConfig {
    float minEntrySpeed = 16.0f;       // m/s (~58 km/h) needed to initiate drift
    float minMaintainSpeed = 10.0f;    // m/s (~36 km/h) below which drift ends
    float minEntrySteer = 0.22f;       // |steer| threshold to enter drift
    float maxVisualAngle = 0.50f;      // max chassis slip yaw offset (rad, ~28.6 deg)
    float minMiniBoostTime = 0.45f;    // minimum drift seconds to earn a mini-boost
    float miniBoostMinDur = 0.65f;     // shortest mini-boost duration (s)
    float miniBoostMaxDur = 1.10f;     // longest mini-boost duration (s)
    float baseChargePerSec = 0.19f;    // base nitro gain/s while drifting
    float angleChargeBonus = 0.21f;    // extra nitro gain/s at full drift angle
    float maxDurationMult = 1.50f;     // multiplier cap for sustained drifts
    float passiveRechargeScale = 0.12f;// drastic reduction of passive auto-recharge
    float driftDragMul = 0.095f;       // mild speed scrub during drift
    float driftTurnBoost = 1.52f;      // tighter turning radius multiplier
};

struct DriftState {
    bool drifting = false;
    int dir = 0;                 // -1 or +1 (heading rotation direction)
    float angle = 0.f;           // visual chassis slip yaw (rad)
    float duration = 0.f;        // seconds in current drift
    float intensity = 0.f;       // 0..1 normalized intensity (for smoke & audio)
    float miniBoostTimer = 0.f;  // remaining mini-boost seconds
};

struct DriftStepOutput {
    bool triggeredMiniBoost = false;
    float chargeGain = 0.f;        // nitro charge gained this step (0..1 scale)
    float yawMultiplier = 1.f;     // multiplier on bicycle yaw rate
    float extraYawBias = 0.f;      // inward drift angular bias (rad/s)
    float dragPenalty = 0.f;       // extra deceleration (m/s^2) while drifting
};

inline DriftStepOutput stepDrift(DriftState& st,
                                 bool driftHeld,
                                 float steerInput,
                                 float speed,
                                 bool braking,
                                 bool boosting,
                                 float passiveCarRate,
                                 float dt,
                                 const DriftConfig& cfg = DriftConfig{}) {
    DriftStepOutput out{};
    if (dt <= 0.f) return out;

    const bool wasDrifting = st.drifting;
    const float prevDuration = st.duration;

    // Tick down any active mini-boost
    if (st.miniBoostTimer > 0.f) {
        st.miniBoostTimer = std::max(0.f, st.miniBoostTimer - dt);
        if (braking) st.miniBoostTimer = 0.f;
    }

    // Determine whether drift is active this frame
    if (braking || speed < cfg.minMaintainSpeed) {
        st.drifting = false;
    } else if (wasDrifting) {
        // Stay in drift while drift button held and speed holds up
        st.drifting = driftHeld;
    } else {
        // Enter drift when holding drift + steering at sufficient speed
        if (driftHeld && speed >= cfg.minEntrySpeed && std::fabs(steerInput) >= cfg.minEntrySteer) {
            st.drifting = true;
            st.dir = (steerInput > 0.f) ? 1 : -1;
            st.duration = 0.f;
        }
    }

    if (st.drifting) {
        // Allow player to tighten (same dir) or widen (counter-steer) the drift arc
        const float dirF = float(st.dir);
        const float into = steerInput * dirF; // +1 = deeper into corner, -1 = counter-steer
        const float depth = clampf(0.68f + 0.32f * into, 0.30f, 1.0f);
        const float speedFactor = clampf((speed - cfg.minMaintainSpeed) / 36.f, 0.25f, 1.f);
        const float targetAngle = dirF * cfg.maxVisualAngle * depth * (0.72f + 0.28f * speedFactor);

        st.angle += (targetAngle - st.angle) * (1.f - std::exp(-dt * 9.5f));
        st.duration += dt;
        st.intensity = clampf(std::fabs(st.angle) / cfg.maxVisualAngle, 0.f, 1.f);

        // Smaller turning radius while drifting
        out.yawMultiplier = 1.f + (cfg.driftTurnBoost - 1.f) * depth;
        // Subtle inward angular bias so drifting locks into hairpins crisply
        out.extraYawBias = dirF * (0.34f + 0.30f * depth) * speedFactor;
        // Slight speed loss during drift (scales gently with angle)
        out.dragPenalty = speed * cfg.driftDragMul * (0.55f + 0.45f * st.intensity);

        // Nitro gain: faster with deeper drift angle & longer drift chain
        const float durMult = std::min(cfg.maxDurationMult, 1.f + st.duration * 0.22f);
        out.chargeGain = (cfg.baseChargePerSec + cfg.angleChargeBonus * st.intensity) * durMult * dt;
    } else {
        // Released drift -> check QQ-Speed mini-boost reward!
        if (wasDrifting && !braking && prevDuration >= cfg.minMiniBoostTime && speed >= cfg.minMaintainSpeed) {
            const float dur = clampf(cfg.miniBoostMinDur + (prevDuration - cfg.minMiniBoostTime) * 0.26f,
                                     cfg.miniBoostMinDur, cfg.miniBoostMaxDur);
            st.miniBoostTimer = std::max(st.miniBoostTimer, dur);
            out.triggeredMiniBoost = true;
        }
        st.dir = 0;
        st.duration = 0.f;
        st.angle *= std::exp(-dt * 11.f);
        if (std::fabs(st.angle) < 0.002f) st.angle = 0.f;
        st.intensity = clampf(std::fabs(st.angle) / cfg.maxVisualAngle, 0.f, 1.f);

        // Drastically reduced passive recharge when not boosting
        if (!boosting && !braking && speed > 1.f) {
            out.chargeGain = passiveCarRate * cfg.passiveRechargeScale * dt;
        }
    }

    return out;
}

// ---------------------------------------------------------------------------
// 2. Boost Pads (赛道加速带布局与触发检测)
// ---------------------------------------------------------------------------
struct TrackSample {
    float x = 0.f;
    float z = 0.f;
    float tx = 0.f;
    float tz = 1.f;
    float nx = -1.f;
    float nz = 0.f;
    float dist = 0.f;
    float curvature = 0.f;
};

struct BoostPad {
    int segIndex = 0;
    float sStart = 0.f;
    float sEnd = 0.f;
    float latCenter = 0.f;
    float halfWidth = 2.0f;
    float length = 14.0f;
    float x = 0.f;
    float z = 0.f;
    float tx = 0.f;
    float tz = 1.f;
    float nx = -1.f;
    float nz = 0.f;
};

// Deterministically places 5..6 boost pads on straight exits after corners.
inline std::vector<BoostPad> placeBoostPads(const std::vector<TrackSample>& pts,
                                            float trackLength,
                                            float roadHalfWidth,
                                            int desiredCount = 5) {
    std::vector<BoostPad> pads;
    const int n = int(pts.size());
    if (n < 16 || trackLength < 120.f || desiredCount <= 0) return pads;

    const float padLen = 14.0f;
    const float padHalfW = std::min(2.15f, std::max(1.35f, roadHalfWidth * 0.42f));
    const float startClear = 70.f; // avoid start/finish grid & gantry
    const float minSpacing = trackLength / float(desiredCount + 1) * 0.78f;

    struct Candidate {
        int idx;
        float score;
        float s;
    };
    std::vector<Candidate> cands;
    cands.reserve(size_t(n));

    const int lookBack = std::max(4, n / 28);
    const int lookFwd = std::max(3, n / 36);

    for (int i = 0; i < n; ++i) {
        const float s = pts[i].dist;
        if (s < startClear || s > trackLength - startClear) continue;

        // Straightness on the pad itself + shortly ahead
        float straightCurv = 0.f;
        for (int k = -1; k <= lookFwd; ++k) {
            straightCurv = std::max(straightCurv, std::fabs(pts[(i + k + n) % n].curvature));
        }
        if (straightCurv > 0.011f) continue;

        // Curvature just behind (prefer corner exits!)
        float behindCurv = 0.f;
        for (int k = 2; k <= lookBack; ++k) {
            behindCurv = std::max(behindCurv, std::fabs(pts[(i - k + n) % n].curvature));
        }

        const float score = behindCurv * 80.f - straightCurv * 40.f;
        cands.push_back({ i, score, s });
    }

    // Sort best corner-exit straights first (deterministic tie-break by index)
    std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) {
        if (std::fabs(a.score - b.score) > 1e-5f) return a.score > b.score;
        return a.idx < b.idx;
    });

    auto tooClose = [&](float s) -> bool {
        for (const auto& p : pads) {
            float mid = wrapS(p.sStart + p.length * 0.5f, trackLength);
            if (std::fabs(sDelta(mid, s, trackLength)) < minSpacing) return true;
        }
        return false;
    };

    auto pushPad = [&](int idx, float latOffset) {
        const TrackSample& pt = pts[idx];
        BoostPad bp{};
        bp.segIndex = idx;
        bp.length = padLen;
        bp.halfWidth = padHalfW;
        bp.latCenter = latOffset;
        bp.sStart = wrapS(pt.dist - padLen * 0.35f, trackLength);
        bp.sEnd = wrapS(bp.sStart + padLen, trackLength);
        bp.x = pt.x + pt.nx * latOffset;
        bp.z = pt.z + pt.nz * latOffset;
        bp.tx = pt.tx;
        bp.tz = pt.tz;
        bp.nx = pt.nx;
        bp.nz = pt.nz;
        pads.push_back(bp);
    };

    // Alternate slight left/center/right offsets so pads sit along natural racing exits
    static const float LAT_PATTERN[6] = { 0.f, -0.85f, 0.85f, 0.f, -0.75f, 0.75f };
    for (const auto& c : cands) {
        if (int(pads.size()) >= desiredCount) break;
        if (tooClose(c.s)) continue;
        float lat = LAT_PATTERN[pads.size() % 6];
        if (std::fabs(lat) + padHalfW > roadHalfWidth - 0.55f) lat = 0.f;
        pushPad(c.idx, lat);
    }

    // Fallback: if track is very curvy and fewer than desiredCount were found, add evenly spaced spots
    if (int(pads.size()) < desiredCount) {
        for (int slot = 0; slot < desiredCount && int(pads.size()) < desiredCount; ++slot) {
            float targetS = startClear + (trackLength - 2.f * startClear) * (float(slot) + 0.5f) / float(desiredCount);
            if (tooClose(targetS)) continue;
            int bestIdx = 0;
            float bestDiff = 1e30f;
            for (int i = 0; i < n; ++i) {
                float d = std::fabs(sDelta(pts[i].dist, targetS, trackLength));
                if (d < bestDiff) { bestDiff = d; bestIdx = i; }
            }
            pushPad(bestIdx, 0.f);
        }
    }

    std::sort(pads.begin(), pads.end(), [](const BoostPad& a, const BoostPad& b) {
        return a.sStart < b.sStart;
    });
    return pads;
}

// Returns triggered boost pad index (>= 0), or -1 if none triggered.
inline int checkBoostPadTrigger(float curS,
                                float curLat,
                                float prevS,
                                float trackLength,
                                const std::vector<BoostPad>& pads,
                                float cooldownTimer,
                                float carHalfWidth = 0.85f) {
    if (cooldownTimer > 0.f || pads.empty() || trackLength <= 1e-4f) return -1;
    const float wCur = wrapS(curS, trackLength);
    const float wPrev = wrapS(prevS, trackLength);
    const float stepForward = sDelta(wPrev, wCur, trackLength);

    for (size_t i = 0; i < pads.size(); ++i) {
        const BoostPad& pad = pads[i];
        if (std::fabs(curLat - pad.latCenter) > pad.halfWidth + carHalfWidth) continue;

        // Check if current s is inside [sStart, sStart + length] modulo trackLength
        const float relCur = wrapS(wCur - pad.sStart, trackLength);
        if (relCur <= pad.length) {
            return int(i);
        }
        // Also check if high-speed frame stepped cleanly over the pad
        if (stepForward > 0.f) {
            const float distToStart = wrapS(pad.sStart - wPrev, trackLength);
            if (distToStart <= stepForward) {
                return int(i);
            }
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// 3. Deterministic Race Ranking Calculation (实时排名计算)
// ---------------------------------------------------------------------------
struct RaceRankEntry {
    int id = 0;
    bool out = false;
    bool finished = false;
    float finishTime = 0.f;
    float progress = 0.f;
};

// Writes 1-based position into outPositions[i] for each active entry; returns active car count.
// Zero-allocation overload operating on caller-provided buffers (max 32 cars).
inline int computeRaceRankings(const RaceRankEntry* entries, int count, int* outPositions) {
    if (!entries || !outPositions || count <= 0) return 0;
    int activeIdx[32];
    int activeCount = 0;
    const int n = count < 32 ? count : 32;
    for (int i = 0; i < n; ++i) {
        outPositions[i] = 0;
        if (!entries[i].out) activeIdx[activeCount++] = i;
    }
    std::sort(activeIdx, activeIdx + activeCount, [&](int a, int b) {
        const auto& ea = entries[a];
        const auto& eb = entries[b];
        if (ea.finished != eb.finished) return ea.finished;
        if (ea.finished && eb.finished) {
            if (std::fabs(ea.finishTime - eb.finishTime) > 1e-5f) {
                return ea.finishTime < eb.finishTime;
            }
            return ea.id < eb.id;
        }
        if (std::fabs(ea.progress - eb.progress) > 1e-4f) {
            return ea.progress > eb.progress;
        }
        return ea.id < eb.id;
    });
    for (int k = 0; k < activeCount; ++k) {
        outPositions[activeIdx[k]] = k + 1;
    }
    return activeCount;
}

// Vector convenience wrapper for tests and callers.
inline int computeRaceRankings(const std::vector<RaceRankEntry>& entries,
                               std::vector<int>& outPositions) {
    outPositions.assign(entries.size(), 0);
    if (entries.empty()) return 0;
    return computeRaceRankings(entries.data(), int(entries.size()), outPositions.data());
}

// ---------------------------------------------------------------------------
// 4. AI Nitro Trigger Logic (弯道后直道概率触发大喷)
// ---------------------------------------------------------------------------
inline bool shouldAiTriggerBoost(float pastCornerCurvAbs,
                                 float aheadCurvAbs,
                                 float speed,
                                 float boostCharge,
                                 float rand01,
                                 float dt) {
    // Must be on a straight ahead, with sufficient speed and charge
    if (aheadCurvAbs >= 0.0055f || speed < 32.f || boostCharge < 0.55f) return false;
    // Higher trigger probability right after exiting a corner; modest chance on long straights
    const bool justExitedCorner = pastCornerCurvAbs > 0.009f;
    const float ratePerSec = justExitedCorner ? 1.85f : (boostCharge >= 0.92f ? 0.75f : 0.25f);
    const float prob = clampf(ratePerSec * dt, 0.f, 0.85f);
    return rand01 < prob;
}

// ---------------------------------------------------------------------------
// 5. Ordered Circuit Checkpoints (赛道有序检查点防跳圈校验)
// ---------------------------------------------------------------------------
// Divides any closed circuit into 4 ordered sectors (Q0: 0..25%, Q1: 25..50%,
// Q2: 50..75%, Q3: 75..100%). Cars must visit Q1, Q2, and Q3 in order before
// crossing start/finish (Q3 -> Q0) to score a valid lap.
struct CheckpointState {
    uint8_t passedMask = 0; // bit0=Q1(25%), bit1=Q2(50%), bit2=Q3(75%)
};

// Advances checkpoint state and returns true iff a valid full lap was just completed.
inline bool stepCheckpoints(CheckpointState& st, float prevS, float curS, float trackLength, float lapDist) {
    if (trackLength <= 1e-4f) return false;
    const float wPrev = wrapS(prevS, trackLength);
    const float wCur = wrapS(curS, trackLength);
    const float frac = wCur / trackLength;

    if (frac >= 0.25f && frac < 0.55f) {
        st.passedMask |= 1u;
    } else if (frac >= 0.50f && frac < 0.80f && (st.passedMask & 1u)) {
        st.passedMask |= 2u;
    } else if (frac >= 0.75f && (st.passedMask & 2u)) {
        st.passedMask |= 4u;
    }

    const bool crossedStart = (wPrev > trackLength * 0.75f && wCur < trackLength * 0.25f);
    if (crossedStart && (st.passedMask == 7u) && lapDist > trackLength * 0.5f) {
        st.passedMask = 0;
        return true;
    }
    return false;
}

} // namespace RaceMech
