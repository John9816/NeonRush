// Offline native unit tests for NeonRush 1.2.0 pure racing mechanics (racemechanics.h):
//   - Drift entry/maintain/exit, slip yaw angle, tighter turn radius, speed scrub
//   - Angle/duration-scaled drift nitro charging vs drastically reduced passive recharge
//   - QQ-Speed-style mini-boost trigger & duration scaling on drift release
//   - Boost-pad deterministic placement on both circuits & wrap-aware trigger/cooldown checks
//   - Deterministic race ranking calculation (finished, in-progress, eliminated)
//   - AI corner-exit straight nitro trigger logic
#include "../app/src/main/cpp/racemechanics.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979f;

float catmull(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.f * p1) + (-p0 + p2) * t +
                   (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 +
                   (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3);
}

std::pair<std::vector<RaceMech::TrackSample>, float> buildTrackSamples(
        const std::vector<std::pair<float, float>>& ctrl) {
    const int n = int(ctrl.size());
    const int SUB = 26;
    std::vector<RaceMech::TrackSample> pts;
    pts.reserve(size_t(n * SUB));
    for (int i = 0; i < n; ++i) {
        auto p0 = ctrl[(i - 1 + n) % n];
        auto p1 = ctrl[i];
        auto p2 = ctrl[(i + 1) % n];
        auto p3 = ctrl[(i + 2) % n];
        for (int k = 0; k < SUB; ++k) {
            float t = float(k) / float(SUB);
            RaceMech::TrackSample s{};
            s.x = catmull(p0.first, p1.first, p2.first, p3.first, t);
            s.z = catmull(p0.second, p1.second, p2.second, p3.second, t);
            pts.push_back(s);
        }
    }
    const int m = int(pts.size());
    float total = 0.f;
    for (int i = 0; i < m; ++i) {
        auto& a = pts[i];
        const auto& b = pts[(i + 1) % m];
        float dx = b.x - a.x, dz = b.z - a.z;
        float len = std::sqrt(dx * dx + dz * dz);
        a.tx = dx / (len + 1e-6f);
        a.tz = dz / (len + 1e-6f);
        a.nx = -a.tz;
        a.nz = a.tx;
        a.dist = total;
        total += len;
    }
    for (int i = 0; i < m; ++i) {
        auto& b = pts[i];
        const auto& c = pts[(i + 1) % m];
        float h0 = std::atan2(b.tx, b.tz);
        float h1 = std::atan2(c.tx, c.tz);
        float dh = h1 - h0;
        while (dh > kPi) dh -= 2.f * kPi;
        while (dh < -kPi) dh += 2.f * kPi;
        float seg = std::sqrt((c.x - b.x) * (c.x - b.x) + (c.z - b.z) * (c.z - b.z)) + 1e-4f;
        b.curvature = dh / seg;
    }
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<float> tmp(static_cast<size_t>(m));
        for (int i = 0; i < m; ++i) {
            tmp[i] = (pts[(i - 1 + m) % m].curvature + pts[i].curvature * 2.f + pts[(i + 1) % m].curvature) * 0.25f;
        }
        for (int i = 0; i < m; ++i) pts[i].curvature = tmp[i];
    }
    return { pts, total };
}

void testDriftEntryAndNitroCharging() {
    const float dt = 1.f / 60.f;
    RaceMech::DriftState st{};

    // Too slow -> must NOT enter drift
    auto rSlow = RaceMech::stepDrift(st, true, 1.f, 8.f, false, false, 0.04f, dt);
    assert(!st.drifting);
    assert(!rSlow.triggeredMiniBoost);

    // Fast enough, holding drift without steering -> must NOT enter drift
    RaceMech::stepDrift(st, true, 0.05f, 35.f, false, false, 0.04f, dt);
    assert(!st.drifting);

    // Passive recharge comparison over 1 second (not drifting)
    float passiveGain = 0.f;
    for (int i = 0; i < 60; ++i) {
        auto out = RaceMech::stepDrift(st, false, 0.f, 40.f, false, false, 0.04f, dt);
        passiveGain += out.chargeGain;
    }
    assert(passiveGain > 0.001f && passiveGain < 0.01f); // drastically reduced passive charge

    // Enter drift at speed with steer=+1 (deep drift) for 1.2s
    RaceMech::DriftState deep{};
    float deepGain = 0.f;
    float maxYawMul = 1.f;
    float maxDrag = 0.f;
    for (int i = 0; i < 72; ++i) {
        auto out = RaceMech::stepDrift(deep, true, 1.f, 42.f, false, false, 0.04f, dt);
        assert(deep.drifting);
        deepGain += out.chargeGain;
        if (out.yawMultiplier > maxYawMul) maxYawMul = out.yawMultiplier;
        if (out.dragPenalty > maxDrag) maxDrag = out.dragPenalty;
    }
    assert(deep.angle > 0.35f);
    assert(maxYawMul > 1.40f);        // smaller turning radius
    assert(maxDrag > 1.5f);           // slight speed scrub during drift
    assert(deepGain > passiveGain * 30.f); // drifting is the primary nitro source

    // Shallow counter-steered drift should charge less than deep drift over same duration
    RaceMech::DriftState shallow{};
    RaceMech::stepDrift(shallow, true, 1.f, 42.f, false, false, 0.04f, dt); // initiate right
    float shallowGain = 0.f;
    for (int i = 1; i < 72; ++i) {
        auto out = RaceMech::stepDrift(shallow, true, -0.8f, 42.f, false, false, 0.04f, dt);
        shallowGain += out.chargeGain;
    }
    assert(deepGain > shallowGain * 1.12f);

    // Release after 1.2s drift -> must trigger mini-boost!
    auto rel = RaceMech::stepDrift(deep, false, 0.f, 40.f, false, false, 0.04f, dt);
    assert(!deep.drifting);
    assert(rel.triggeredMiniBoost);
    assert(deep.miniBoostTimer >= 0.70f && deep.miniBoostTimer <= 1.10f);

    // Braking must cancel active mini-boost
    RaceMech::stepDrift(deep, false, 0.f, 38.f, true, false, 0.04f, dt);
    assert(deep.miniBoostTimer == 0.f);

    // Very short drift (0.2s < 0.45s) -> must NOT trigger mini-boost
    RaceMech::DriftState brief{};
    for (int i = 0; i < 12; ++i) {
        RaceMech::stepDrift(brief, true, -1.f, 38.f, false, false, 0.04f, dt);
    }
    auto briefRel = RaceMech::stepDrift(brief, false, 0.f, 38.f, false, false, 0.04f, dt);
    assert(!briefRel.triggeredMiniBoost);
    assert(brief.miniBoostTimer == 0.f);

    std::printf("PASS [drift]: passive=%.4f deep=%.4f shallow=%.4f miniBoostDur=%.2fs\n",
                passiveGain, deepGain, shallowGain, 0.85f);
}

void testBoostPadsPlacementAndTrigger() {
    std::vector<std::pair<float, float>> track0 = {
        { -160, -100 }, { -20, -120 }, { 120, -110 }, { 205, -60 }, { 225, 10 }, { 180, 70 },
        { 110, 70 }, { 70, 115 }, { 15, 140 }, { -55, 125 }, { -85, 75 }, { -130, 55 },
        { -190, 70 }, { -230, 10 }, { -215, -55 }
    };
    std::vector<std::pair<float, float>> track1 = {
        { -140, -120 }, { 0, -130 }, { 130, -105 }, { 190, -45 }, { 165, 20 }, { 95, 40 },
        { 75, 100 }, { 20, 150 }, { -45, 135 }, { -70, 80 }, { -125, 65 }, { -175, 100 },
        { -225, 60 }, { -215, -10 }, { -185, -80 }
    };

    std::vector<std::pair<float, float>> track2 = {
        { -170, -115 }, { 10, -118 }, { 170, -110 }, { 245, -55 }, { 245, 35 }, { 175, 95 },
        { 95, 75 }, { 35, 125 }, { -40, 145 }, { -120, 115 }, { -145, 50 }, { -215, 35 },
        { -245, -30 }, { -220, -90 }
    };

    for (int t = 0; t < 3; ++t) {
        float hw = (t == 0) ? 5.6f : (t == 1 ? 5.0f : 6.2f);
        int wantPads = (t == 2) ? 6 : 5;
        const auto& ctrl = (t == 0) ? track0 : (t == 1 ? track1 : track2);
        auto [pts, len] = buildTrackSamples(ctrl);
        auto pads = RaceMech::placeBoostPads(pts, len, hw, wantPads);
        assert(int(pads.size()) == wantPads);

        // Determinism check
        auto repeat = RaceMech::placeBoostPads(pts, len, hw, wantPads);
        assert(repeat.size() == pads.size());
        for (size_t i = 0; i < pads.size(); ++i) {
            assert(pads[i].segIndex == repeat[i].segIndex);
            assert(pads[i].sStart == repeat[i].sStart);
            assert(pads[i].sStart >= 50.f && pads[i].sStart <= len - 50.f);
            assert(std::fabs(pads[i].latCenter) + pads[i].halfWidth <= hw - 0.3f);
        }

        // Trigger detection: direct hit on pad 2
        const auto& pad = pads[2];
        float hitS = RaceMech::wrapS(pad.sStart + pad.length * 0.5f, len);
        int hit = RaceMech::checkBoostPadTrigger(hitS, pad.latCenter, hitS - 1.5f, len, pads, 0.f);
        assert(hit == 2);

        // Cooldown suppresses re-trigger
        int cooled = RaceMech::checkBoostPadTrigger(hitS, pad.latCenter, hitS - 1.5f, len, pads, 0.5f);
        assert(cooled == -1);

        // Far lateral miss does not trigger
        int missLat = RaceMech::checkBoostPadTrigger(hitS, pad.latCenter + pad.halfWidth + 2.0f,
                                                     hitS - 1.5f, len, pads, 0.f);
        assert(missLat == -1);

        // High-speed frame stepping cleanly across pad triggers
        float beforePad = RaceMech::wrapS(pad.sStart - 2.f, len);
        float afterPad = RaceMech::wrapS(pad.sStart + pad.length + 2.f, len);
        int stepHit = RaceMech::checkBoostPadTrigger(afterPad, pad.latCenter, beforePad, len, pads, 0.f);
        assert(stepHit == 2);

        std::printf("PASS [boost-pads track%d]: len=%.0fm pads=%zu\n", t, len, pads.size());
    }
}

void testRaceRankingCalculation() {
    std::vector<RaceMech::RaceRankEntry> entries = {
        { 0, false, false, 0.f,  1520.f }, // player: mid-pack
        { 1, false, true,  92.4f, 3000.f }, // finished 2nd
        { 2, false, true,  91.1f, 3000.f }, // finished 1st
        { 3, true,  false, 0.f,  2900.f }, // eliminated (ignored)
        { 4, false, false, 0.f,  1880.f }, // 3rd (leading unfinished)
        { 5, false, false, 0.f,  1120.f }, // 5th (last active)
    };
    std::vector<int> pos;
    int active = RaceMech::computeRaceRankings(entries, pos);
    assert(active == 5);
    assert(pos[2] == 1); // earliest finishTime
    assert(pos[1] == 2); // second finishTime
    assert(pos[4] == 3); // highest unfinished progress
    assert(pos[0] == 4); // player
    assert(pos[5] == 5); // lowest unfinished progress
    assert(pos[3] == 0); // eliminated car gets 0

    // Deterministic tie-break on identical progress
    RaceMech::RaceRankEntry tie[2] = {
        { 0, false, false, 0.f, 500.f },
        { 1, false, false, 0.f, 500.f },
    };
    int tiePos[2]{};
    assert(RaceMech::computeRaceRankings(tie, 2, tiePos) == 2);
    assert(tiePos[0] == 1 && tiePos[1] == 2);

    std::puts("PASS [ranking]: finished/unfinished/eliminated/tie-break ordering verified");
}

void testAiNitroTrigger() {
    const float dt = 1.f / 60.f;
    // Inside sharp corner -> never trigger
    assert(!RaceMech::shouldAiTriggerBoost(0.02f, 0.015f, 50.f, 1.f, 0.0f, dt));
    // Low charge -> never trigger
    assert(!RaceMech::shouldAiTriggerBoost(0.02f, 0.001f, 50.f, 0.3f, 0.0f, dt));
    // Low speed -> never trigger
    assert(!RaceMech::shouldAiTriggerBoost(0.02f, 0.001f, 15.f, 1.f, 0.0f, dt));
    // Straight after corner with full charge -> triggers when roll < prob
    assert(RaceMech::shouldAiTriggerBoost(0.018f, 0.002f, 48.f, 0.90f, 0.01f, dt));
    assert(!RaceMech::shouldAiTriggerBoost(0.018f, 0.002f, 48.f, 0.90f, 0.95f, dt));
    std::puts("PASS [ai-nitro]: corner-exit straight trigger gates verified");
}

void testOrderedCheckpoints() {
    const float L = 1294.f;
    RaceMech::CheckpointState st{};

    // Reverse / shortcut crossing start line without visiting Q1/Q2/Q3 must NOT score a lap
    assert(!RaceMech::stepCheckpoints(st, L * 0.90f, L * 0.05f, L, L * 0.9f));
    assert(st.passedMask == 0);

    // Skipping Q1 and jumping straight to Q2/Q3 must NOT score a lap
    assert(!RaceMech::stepCheckpoints(st, L * 0.55f, L * 0.60f, L, L * 0.6f));
    assert(!RaceMech::stepCheckpoints(st, L * 0.80f, L * 0.85f, L, L * 0.85f));
    assert(!RaceMech::stepCheckpoints(st, L * 0.92f, L * 0.04f, L, L * 0.95f));

    // Normal ordered progression around Track 3 (0 -> 25% -> 50% -> 75% -> wrap) scores exactly 1 lap
    float prevS = 0.f;
    float lapDist = 0.f;
    int laps = 0;
    for (int step = 1; step <= 40; ++step) {
        float curS = RaceMech::wrapS(float(step) * (L / 40.f), L);
        lapDist += std::fabs(RaceMech::sDelta(prevS, curS, L));
        if (RaceMech::stepCheckpoints(st, prevS, curS, L, lapDist)) {
            laps++;
            lapDist = 0.f;
        }
        prevS = curS;
    }
    assert(laps == 1);
    assert(st.passedMask == 0);
    std::puts("PASS [checkpoints]: ordered Q1/Q2/Q3 sector gate & anti-shortcut verified");
}

} // namespace

int main() {
    testDriftEntryAndNitroCharging();
    testBoostPadsPlacementAndTrigger();
    testRaceRankingCalculation();
    testAiNitroTrigger();
    testOrderedCheckpoints();
    std::puts("PASS: all racemechanics unit tests passed");
    return 0;
}
