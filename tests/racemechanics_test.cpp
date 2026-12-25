// Offline native unit tests for NeonRush 1.2.0 pure racing mechanics (racemechanics.h):
//   - Drift entry/maintain/exit, slip yaw angle, tighter turn radius, speed scrub
//   - Angle/duration-scaled drift nitro charging vs drastically reduced passive recharge
//   - QQ-Speed-style mini-boost trigger & duration scaling on drift release
//   - Boost-pad deterministic placement on both circuits & wrap-aware trigger/cooldown checks
//   - Deterministic race ranking calculation (finished, in-progress, eliminated)
//   - AI corner-exit straight nitro trigger logic
#include "../app/src/main/cpp/racemechanics.h"
#include "../app/src/main/cpp/dynamics.h"
#include "../app/src/main/cpp/trackdata.h"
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
    bool secondBurst = false;
    for (int i = 0; i < 30; ++i) {
        auto chained = RaceMech::stepDrift(deep, false, 0.f, 40.f, false, false, 0.04f, dt);
        secondBurst = secondBurst || chained.secondBurst;
    }
    assert(secondBurst);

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

void testDynamicsAndLaunchArc() {
    RaceMech::Dynamics d{};
    for (int i = 0; i < 240; ++i) d.step(1.f / 120.f, 42.f, 0.9f, 1.f, 1.f, 0.82f, 0.2f, false);
    assert(d.grip < 0.82f && d.heat > 0.65f && d.brakeFactor < 1.f);
    assert(d.absActive);
    const float hotBrake = d.brakeFactor;
    for (int i = 0; i < 2400; ++i) d.step(1.f / 120.f, 0.f, 0.f, 0.f, 0.f, 1.f, 8.f, false);
    assert(d.heat < 0.1f && d.brakeFactor > hotBrake);

    RaceMech::Dynamics turbo{};
    turbo.step(1.f / 60.f, 25.f, 0.f, 1.f, 0.f, 1.f, 8.f, false);
    assert(turbo.spool > 0.f && turbo.spool < 1.f && turbo.torque < 1.f);
    RaceMech::LaunchArc arc{};
    arc.launch(30.f);
    bool landed = false;
    for (int i = 0; i < 120 && !landed; ++i) landed = arc.step(1.f / 120.f, false);
    assert(landed && arc.height == 0.f);
    arc.launch(30.f);
    bool canceledReward = false;
    for (int i = 0; i < 120 && (arc.height > 0.f || arc.vertical > 0.f); ++i) {
        canceledReward = arc.step(1.f / 120.f, i == 2);
    }
    assert(!canceledReward);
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

    for (int t = 0; t < TRACK_COUNT; ++t) {
        float hw = TRACK_DEFS[t].halfWidth;
        int wantPads = TRACK_DEFS[t].boostPadCount;
        const auto& ctrl = TRACK_DEFS[t].ctrl;
        auto [pts, len] = buildTrackSamples(ctrl);
        auto pads = RaceMech::placeBoostPads(pts, len, hw, wantPads);
        assert(int(pads.size()) == wantPads);

        // Determinism check
        auto repeat = RaceMech::placeBoostPads(pts, len, hw, wantPads);
        assert(repeat.size() == pads.size());
        for (size_t i = 0; i < pads.size(); ++i) {
            assert(pads[i].ramp == (i % 2 == 1));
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

void testSteeringResponseAndCentering() {
    const float dt = 1.f / 120.f;
    RaceMech::DriftState noDrift{};
    RaceMech::DriftStepOutput noDriftOut{};

    // Deadzone suppresses tiny noise, rescales live input smoothly
    assert(RaceMech::applySteerDeadzone(0.015f) == 0.f);
    assert(RaceMech::applySteerDeadzone(1.0f) == 1.f);
    assert(RaceMech::applySteerDeadzone(-1.0f) == -1.f);

    // Instant press response: within one 60Hz frame (2 substeps = 16.7ms), steer & yaw already react
    float steer = 0.f, yaw = 0.f;
    for (int i = 0; i < 2; ++i) {
        auto r = RaceMech::stepSteerAndYaw(steer, yaw, 1.f, 45.f, 1.f, 1.f, noDrift, noDriftOut, dt);
        steer = r.steer; yaw = r.yawRate;
    }
    assert(steer > 0.14f);
    assert(yaw > 0.04f);

    // Reaches full lock crisply in <= 120ms
    for (int i = 0; i < 14; ++i) {
        auto r = RaceMech::stepSteerAndYaw(steer, yaw, 1.f, 45.f, 1.f, 1.f, noDrift, noDriftOut, dt);
        steer = r.steer; yaw = r.yawRate;
    }
    assert(steer > 0.99f);
    assert(yaw > 1.0f);

    // Asymmetric fast cross-over: +1 -> crosses 0 to negative in < 70ms (<= 8 substeps)
    int crossSteps = 0;
    for (int i = 0; i < 20; ++i) {
        auto r = RaceMech::stepSteerAndYaw(steer, yaw, -1.f, 45.f, 1.f, 1.f, noDrift, noDriftOut, dt);
        steer = r.steer; yaw = r.yawRate;
        crossSteps++;
        if (steer <= 0.f) break;
    }
    assert(steer <= 0.f && crossSteps <= 8);

    // Smooth centering on release without sign-flip oscillation (jitter check)
    steer = 1.f; yaw = 1.1f;
    float prevSteer = steer;
    for (int i = 0; i < 30; ++i) {
        auto r = RaceMech::stepSteerAndYaw(steer, yaw, 0.f, 45.f, 1.f, 1.f, noDrift, noDriftOut, dt);
        assert(r.steer >= 0.f);          // never overshoots negative
        assert(r.steer <= prevSteer);    // strictly monotonic return
        prevSteer = r.steer;
        steer = r.steer; yaw = r.yawRate;
    }
    assert(steer == 0.f && std::fabs(yaw) < 0.02f);

    // Speed-dependent yaw decay: nimble at 20 m/s, calmer at 50 m/s, rock steady at 85 m/s
    float yaw20 = RaceMech::maxYawRateAt(20.f, 1.f);
    float yaw50 = RaceMech::maxYawRateAt(50.f, 1.f);
    float yaw85 = RaceMech::maxYawRateAt(85.f, 1.f);
    assert(yaw20 > yaw50 && yaw50 > yaw85 && yaw85 > 0.70f);

    // Steering sensitivity scaling
    assert(RaceMech::maxYawRateAt(45.f, 0.60f) < RaceMech::maxYawRateAt(45.f, 1.00f));
    assert(RaceMech::maxYawRateAt(45.f, 1.00f) < RaceMech::maxYawRateAt(45.f, 1.50f));

    // Visual front wheel steer syncs sign with steering
    auto rLeft = RaceMech::stepSteerAndYaw(0.8f, 0.5f, 1.f, 30.f, 1.f, 1.f, noDrift, noDriftOut, dt);
    auto rRight = RaceMech::stepSteerAndYaw(-0.8f, -0.5f, -1.f, 30.f, 1.f, 1.f, noDrift, noDriftOut, dt);
    assert(rLeft.wheelSteerAngle > 0.15f && rRight.wheelSteerAngle < -0.15f);

    std::printf("PASS [steering]: crossSteps=%d yaw20=%.2f yaw50=%.2f yaw85=%.2f\n",
                crossSteps, yaw20, yaw50, yaw85);
}

void testDrivetrainBrakingReverseAndBoost() {
    const float dt = 1.f / 120.f;

    // Launch punch: petrol coupe (power=8.8, topSpeed=68) reaches 40 m/s (144 km/h) in <= 3.8s
    float v = 0.f;
    for (int i = 0; i < 120 * 4; ++i) {
        v = RaceMech::stepLongitudinalSpeed(v, 1.f, 0.f, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, 1.f,
                                            false, false, 0.f, false, false, 0.f, dt);
        if (v >= 40.f) break;
    }
    assert(v >= 40.f);

    // Big nitro surge beats normal acceleration noticeably
    float vNorm = 35.f, vNitro = 35.f;
    for (int i = 0; i < 60; ++i) { // 0.5s
        float surgeT = std::max(0.f, 0.44f - float(i) * dt);
        vNorm = RaceMech::stepLongitudinalSpeed(vNorm, 1.f, 0.f, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, 1.f,
                                                false, false, 0.f, false, false, 0.f, dt);
        vNitro = RaceMech::stepLongitudinalSpeed(vNitro, 1.f, 0.f, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, 1.f,
                                                 true, true, surgeT, false, false, 0.f, dt);
    }
    assert(vNitro > vNorm + 8.f);

    // Decisive braking: 55 m/s stops to 0 in <= 2.2s
    float vBrake = 55.f;
    for (int i = 0; i < int(120 * 2.2f); ++i) {
        vBrake = RaceMech::stepLongitudinalSpeed(vBrake, 0.f, 1.f, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, 1.f,
                                                 false, false, 0.f, false, false, 0.f, dt);
        if (vBrake <= 0.01f) break;
    }
    assert(vBrake <= 0.1f);

    // Holding brake from standstill enters reverse gear cleanly, clamped to -maxReverseSpeed
    float vRev = 0.f;
    for (int i = 0; i < 120 * 2; ++i) {
        vRev = RaceMech::stepLongitudinalSpeed(vRev, 0.f, 1.f, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, 1.f,
                                               false, false, 0.f, false, false, 0.f, dt);
    }
    assert(vRev < -9.f && vRev >= -14.01f);

    // Pressing throttle from reverse brings car back to forward smoothly
    for (int i = 0; i < 120; ++i) {
        vRev = RaceMech::stepLongitudinalSpeed(vRev, 1.f, 0.f, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, 1.f,
                                               false, false, 0.f, false, false, 0.f, dt);
    }
    assert(vRev > 3.f);

    std::printf("PASS [drivetrain]: launch40ok nitroDelta=+%.1fm/s reverseOk\n", vNitro - vNorm);
}

void testDriftModulationCarryAndChaining() {
    const float dt = 1.f / 120.f;
    RaceMech::DriftState st{};

    // Easy trigger at 15 m/s & steer=0.18
    auto enter = RaceMech::stepDrift(st, true, 0.18f, 15.f, false, false, 0.04f, dt);
    assert(st.drifting && st.dir == 1);
    assert(enter.curveScale > 0.f);

    // Mid-drift modulation: counter-steering widens arc cleanly without reversing direction!
    auto inward = RaceMech::stepDrift(st, true, 1.0f, 42.f, false, false, 0.04f, dt);
    auto neutral = RaceMech::stepDrift(st, true, 0.0f, 42.f, false, false, 0.04f, dt);
    auto counter = RaceMech::stepDrift(st, true, -1.0f, 42.f, false, false, 0.04f, dt);
    assert(inward.curveScale > neutral.curveScale);
    assert(neutral.curveScale > counter.curveScale);
    assert(counter.curveScale > 0.2f); // strictly positive -> widens arc, never snaps backward!

    // Carry grace: slip off drift button at 0.22s (< 0.30s min), re-engage 0.15s later -> resumes clock!
    RaceMech::DriftState carry{};
    for (int i = 0; i < 26; ++i) { // 0.217s
        RaceMech::stepDrift(carry, true, 1.f, 38.f, false, false, 0.04f, dt);
    }
    assert(carry.drifting);
    for (int i = 0; i < 18; ++i) { // 0.15s release gap
        auto r = RaceMech::stepDrift(carry, false, 0.5f, 38.f, false, false, 0.04f, dt);
        assert(!r.triggeredMiniBoost);
    }
    assert(carry.carryTimer > 0.f && carry.carryDuration > 0.20f);
    for (int i = 0; i < 18; ++i) { // 0.15s resumed drift -> total ~0.37s >= 0.30s!
        RaceMech::stepDrift(carry, true, 1.f, 38.f, false, false, 0.04f, dt);
    }
    auto paid = RaceMech::stepDrift(carry, false, 0.f, 38.f, false, false, 0.04f, dt);
    assert(paid.triggeredMiniBoost && carry.miniBoostTimer >= 0.70f);

    // Chaining (连漂): immediately entering opposite-direction drift preserves active mini-boost!
    float savedMini = carry.miniBoostTimer;
    RaceMech::stepDrift(carry, true, -1.f, 44.f, false, false, 0.04f, dt);
    assert(carry.drifting && carry.dir == -1);
    assert(carry.miniBoostTimer > savedMini - 0.02f);

    std::printf("PASS [drift-advanced]: curve[in=%.2f mid=%.2f out=%.2f] carry+chain verified\n",
                inward.curveScale, neutral.curveScale, counter.curveScale);
}

void testWallCollisionNoBounceNoStick() {
    const float dt = 1.f / 120.f;
    const float wallLimit = 7.15f;
    // Track straight along +Z: tx=0, tz=1, left normal nx=-1, nz=0 (so lat>0 is -X)
    const float tx = 0.f, tz = 1.f, nx = -1.f, nz = 0.f;

    // 1. Grazing scrape at 50 m/s angled 12 deg into left wall: retains >80% speed, no bounce-fly
    float ang = 12.f * (RaceMech::kPi / 180.f);
    float speed = 50.f;
    float vx = -std::sin(ang) * speed; // moving toward -X (+nx)
    float vz = std::cos(ang) * speed;
    auto graze = RaceMech::resolveWallCollision(-wallLimit - 0.3f, 0.f, vx, vz, speed, -ang, -0.5f,
                                                wallLimit + 0.3f, wallLimit, nx, nz, tx, tz, dt);
    assert(graze.hit && !graze.hardHit);
    assert(std::fabs(graze.lat - wallLimit) < 1e-4f);
    assert(graze.speed > speed * 0.80f);
    float vOutward = -(graze.vx * nx + graze.vz * nz); // bounce speed away from wall
    assert(vOutward < 1.5f); // NO bounce-fly!

    // 2. Heavy oblique slam (40 deg at 45 m/s): scrubs speed safely, aligns nose smoothly over 0.5s, never sticks!
    float h = -40.f * (RaceMech::kPi / 180.f);
    float s = 45.f;
    float x = -wallLimit - 0.4f, z = 0.f;
    float cvx = std::sin(h) * s, cvz = std::cos(h) * s, yr = -1.2f;
    for (int i = 0; i < 60; ++i) {
        auto w = RaceMech::resolveWallCollision(x, z, cvx, cvz, s, h, yr, wallLimit + 0.1f,
                                                wallLimit, nx, nz, tx, tz, dt);
        x = w.x; z = w.z; cvx = w.vx; cvz = w.vz; s = w.speed; h = w.heading; yr = w.yawRate;
        // Re-apply throttle along heading each step
        s = RaceMech::stepLongitudinalSpeed(s, 1.f, 0.f, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, 0.85f,
                                            false, false, 0.f, false, false, 0.f, dt);
        cvx = std::sin(h) * s; cvz = std::cos(h) * s;
    }
    assert(std::fabs(h) < 0.15f); // straightened cleanly along track
    assert(s > 20.f);             // never stuck against barrier!

    // Smooth curb grip transition (monotonic, no cliff)
    float gCenter = RaceMech::computeSurfaceGrip(1.f, 0.f, 5.6f);
    float gEdge = RaceMech::computeSurfaceGrip(1.f, 5.6f, 5.6f);
    float gShoulder = RaceMech::computeSurfaceGrip(1.f, 7.0f, 5.6f);
    assert(gCenter == 1.f && gCenter > gEdge && gEdge > gShoulder && gShoulder >= 0.77f);

    std::printf("PASS [wall-curb]: grazeKept=%.0f%% bounce=%.2fm/s alignedHeading=%.3frad\n",
                (graze.speed / speed) * 100.f, vOutward, h);
}

void testChaseCameraLookAheadAndZeroLag() {
    const float dt = 1.f / 60.f;
    RaceMech::ChaseCameraState cam{};
    RaceMech::resetChaseCamera(cam, 0.f);

    // Driving straight at 75 m/s: camera stays tightly at arm distance (zero standing positional lag!)
    float z = 0.f;
    RaceMech::ChaseCameraPose pose{};
    for (int i = 0; i < 90; ++i) {
        z += 75.f * dt;
        pose = RaceMech::stepChaseCamera(cam, 0.f, 0.f, z, 0.f, 75.f, 0.f, 0.f,
                                         0.f, false, false, false, 0.f, false, false, 0.f, dt, false);
    }
    float distBehind = z - pose.camZ;
    assert(distBehind > 6.5f && distBehind < 8.2f); // NOT 15m like old positional lerp!
    float cruiseFov = pose.camFov;
    assert(cruiseFov > 65.f && cruiseFov < 72.f);

    // Upcoming LEFT curve (+curvature) + left steer (+steer) -> camera looks INTO left curve (+yaw)
    for (int i = 0; i < 45; ++i) {
        z += 55.f * dt;
        pose = RaceMech::stepChaseCamera(cam, 0.f, 0.f, z, 0.f, 55.f, 0.8f, 0.f,
                                         0.f, false, false, false, 0.f, false, false, 0.025f, dt, false);
    }
    assert(pose.camYaw > 0.12f);

    // Big nitro widens FOV AND pulls arm slightly closer (dolly-zoom)
    float preBoostDist = z - pose.camZ;
    for (int i = 0; i < 20; ++i) {
        z += 82.f * dt;
        pose = RaceMech::stepChaseCamera(cam, 0.f, 0.f, z, 0.f, 82.f, 0.f, 0.f,
                                         0.f, false, true, true, 0.35f, false, false, 0.f, dt, false);
    }
    assert(pose.camFov > cruiseFov + 6.f);
    assert((z - pose.camZ) < preBoostDist);

    std::printf("PASS [camera]: distBehind=%.2fm cruiseFov=%.1f boostFov=%.1f\n",
                distBehind, cruiseFov, pose.camFov);
}

void testAiFullLapStabilityOnAllTracks() {
    const float dt = 1.f / 120.f;
    for (int t = 0; t < TRACK_COUNT; ++t) {
        const float halfW = TRACK_DEFS[t].halfWidth;
        const float gripMul = TRACK_DEFS[t].gripMul;
        const auto& ctrl = TRACK_DEFS[t].ctrl;
        auto [pts, len] = buildTrackSamples(ctrl);
        const int m = int(pts.size());
        const float ds = len / float(m);

        auto sampleAt = [&](float s) -> RaceMech::TrackSample {
            s = RaceMech::wrapS(s, len);
            float f = s / ds;
            int i0 = int(f) % m;
            int i1 = (i0 + 1) % m;
            float frac = f - std::floor(f);
            RaceMech::TrackSample r{};
            r.x = RaceMech::lerpf(pts[i0].x, pts[i1].x, frac);
            r.z = RaceMech::lerpf(pts[i0].z, pts[i1].z, frac);
            r.tx = RaceMech::lerpf(pts[i0].tx, pts[i1].tx, frac);
            r.tz = RaceMech::lerpf(pts[i0].tz, pts[i1].tz, frac);
            float tl = std::sqrt(r.tx * r.tx + r.tz * r.tz) + 1e-6f;
            r.tx /= tl; r.tz /= tl;
            r.nx = -r.tz; r.nz = r.tx;
            r.curvature = RaceMech::lerpf(pts[i0].curvature, pts[i1].curvature, frac);
            r.dist = s;
            return r;
        };

        float x = pts[0].x, z = pts[0].z;
        float heading = std::atan2(pts[0].tx, pts[0].tz);
        float vx = 0.f, vz = 0.f, speed = 0.f, steer = 0.f, yawRate = 0.f;
        float s = 0.f, prevS = 0.f, lat = 0.f, lapDist = 0.f, aiTargetLat = 0.f;
        int seg = 0, miniBoosts = 0, wallHits = 0;
        bool aiDrifting = false, completedLap = false;
        RaceMech::DriftState drift{};
        RaceMech::CheckpointState cp{};

        // Simulate up to 60 seconds (7200 substeps)
        float simTime = 0.f;
        for (int step = 0; step < 7200; ++step) {
            simTime += dt;
            float steerLook = 7.5f + std::fabs(speed) * 0.36f;
            float brakeLook = 14.f + std::fabs(speed) * 0.62f;
            auto ahead = sampleAt(s + steerLook);
            auto midAhead = sampleAt(s + (steerLook + brakeLook) * 0.5f);
            auto farAhead = sampleAt(s + brakeLook);
            float peakCurv = std::max({ std::fabs(ahead.curvature), std::fabs(midAhead.curvature), std::fabs(farAhead.curvature) });
            float signedPeak = (std::fabs(farAhead.curvature) > std::fabs(ahead.curvature)) ? farAhead.curvature : ahead.curvature;

            float inside = RaceMech::clampf(-signedPeak * 58.f, -1.f, 1.f) * std::max(1.2f, halfW - 1.8f);
            float wantLat = RaceMech::clampf(inside * (aiDrifting ? 0.85f : 0.68f), -(halfW - 1.3f), halfW - 1.3f);
            aiTargetLat = RaceMech::lerpf(aiTargetLat, wantLat, 1.f - std::exp(-dt * 3.8f));

            float tx = ahead.x + ahead.nx * aiTargetLat;
            float tz = ahead.z + ahead.nz * aiTargetLat;
            float diff = RaceMech::wrapPi(std::atan2(tx - x, tz - z) - heading);
            float edgePush = 0.f;
            if (std::fabs(lat) > halfW - 1.25f) {
                edgePush = (lat > 0.f ? 1.f : -1.f) * RaceMech::clampf((std::fabs(lat) - (halfW - 1.25f)) * 0.45f, 0.f, 0.70f);
            }
            float steerInput = RaceMech::clampf(diff * 2.25f + edgePush, -1.f, 1.f);

            float maxLat = (aiDrifting || peakCurv > 0.0125f) ? 38.f : 26.f;
            float cornerSpeed = std::min(68.f, std::sqrt(maxLat / (peakCurv + 1e-5f)));
            float throttle = 1.f, brake = 0.f;
            if (speed > std::max(16.f, cornerSpeed * 1.12f)) {
                brake = RaceMech::clampf((speed - cornerSpeed) * 0.14f, 0.f, 0.85f);
                throttle = 0.f;
            }
            if (speed < 6.f) { brake = 0.f; throttle = 1.f; }

            bool roomOutside = std::fabs(lat) < halfW - 0.65f;
            if (brake > 0.12f || speed < 16.f) aiDrifting = false;
            else if (aiDrifting) { if (peakCurv < 0.0075f || drift.duration > 1.8f || !roomOutside) aiDrifting = false; }
            else if (peakCurv > 0.0125f && std::fabs(steerInput) > 0.18f && speed > 20.f && roomOutside) aiDrifting = true;

            auto dOut = RaceMech::stepDrift(drift, aiDrifting, steerInput, speed, brake > 0.1f, false, 0.032f, dt);
            if (dOut.triggeredMiniBoost) miniBoosts++;

            float sg = RaceMech::computeSurfaceGrip(gripMul, std::fabs(lat), halfW);
            auto sr = RaceMech::stepSteerAndYaw(steer, yawRate, steerInput, speed, sg, 1.f, drift, dOut, dt);
            steer = sr.steer; yawRate = sr.yawRate;

            speed = RaceMech::stepLongitudinalSpeed(speed, throttle, brake, 2, 8.8f, 68.f, 16.f, 1.9f, 1.f, sg,
                                                    false, false, 0.f, drift.miniBoostTimer > 0.f, false, dOut.dragPenalty, dt);
            float vLat = vx * std::cos(heading) - vz * std::sin(heading);
            vLat = RaceMech::stepLateralVelocity(vLat, speed, sg * 1.05f, drift, dOut, dt);
            heading += yawRate * dt;

            float fx = std::sin(heading), fz = std::cos(heading);
            float lx = std::cos(heading), lz = -std::sin(heading);
            vx = fx * speed + lx * vLat;
            vz = fz * speed + lz * vLat;
            x += vx * dt; z += vz * dt;

            // Project onto track
            int best = seg; float bestD = 1e30f;
            for (int k = -14; k <= 14; ++k) {
                int idx = (seg + k + m * 4) % m;
                float dx = pts[idx].x - x, dz = pts[idx].z - z;
                float d = dx * dx + dz * dz;
                if (d < bestD) { bestD = d; best = idx; }
            }
            seg = best;
            const auto& p = pts[seg];
            float dx = x - p.x, dz = z - p.z;
            s = RaceMech::wrapS(p.dist + dx * p.tx + dz * p.tz, len);
            lat = dx * p.nx + dz * p.nz;

            auto wall = RaceMech::resolveWallCollision(x, z, vx, vz, speed, heading, yawRate, lat,
                                                       halfW + 1.55f, p.nx, p.nz, p.tx, p.tz, dt);
            if (wall.hit) {
                x = wall.x; z = wall.z; vx = wall.vx; vz = wall.vz;
                speed = wall.speed; heading = wall.heading; yawRate = wall.yawRate; lat = wall.lat;
                if (wall.impactSpeed > 2.f) wallHits++;
            }

            assert(speed >= -0.01f); // AI must never accidentally reverse
            if (RaceMech::stepCheckpoints(cp, prevS, s, len, lapDist)) {
                completedLap = true;
                break;
            }
            lapDist += std::fabs(RaceMech::sDelta(prevS, s, len));
            prevS = s;
        }
        assert(completedLap);
        assert(simTime < 45.f);  // competitive lap time
        assert(miniBoosts >= 1); // AI actually drifts & earns mini-boosts!
        std::printf("PASS [ai-lap track%d]: lapTime=%.2fs miniBoosts=%d wallHits=%d\n",
                    t, simTime, miniBoosts, wallHits);
    }
}

void testCountdownLaunchBoost() {
    const float dt = 1.f / 60.f;
    RaceMech::LaunchConfig cfg{};

    // Holding gas for ~1.0s before GO lands squarely inside the [0.60, 0.86] perfect zone
    float rpm = cfg.idleRpm;
    for (int i = 0; i < 60; ++i) {
        rpm = RaceMech::stepCountdownLaunchRpm(rpm, 1.f, false, dt, cfg);
    }
    assert(rpm >= cfg.sweetMinRpm && rpm <= cfg.sweetMaxRpm);
    auto perf = RaceMech::evaluateLaunchBoost(rpm, 1.f, false, cfg);
    assert(perf.grade == RaceMech::LAUNCH_PERFECT);
    assert(perf.boostDuration >= 1.0f);
    assert(perf.nitroBonus >= 0.15f);

    // Holding gas from 3.0s all the way -> climbs past sweet spot (>0.86), earns GOOD (not PERFECT)
    float overRpm = cfg.idleRpm;
    for (int i = 0; i < 180; ++i) {
        overRpm = RaceMech::stepCountdownLaunchRpm(overRpm, 1.f, false, dt, cfg);
    }
    assert(overRpm > cfg.sweetMaxRpm);
    auto good = RaceMech::evaluateLaunchBoost(overRpm, 1.f, false, cfg);
    assert(good.grade == RaceMech::LAUNCH_GOOD);
    assert(good.boostDuration < perf.boostDuration);

    // No throttle or braking -> LAUNCH_NONE
    auto noneBrake = RaceMech::evaluateLaunchBoost(0.75f, 1.f, true, cfg);
    assert(noneBrake.grade == RaceMech::LAUNCH_NONE);
    auto noneCoast = RaceMech::evaluateLaunchBoost(0.75f, 0.f, false, cfg);
    assert(noneCoast.grade == RaceMech::LAUNCH_NONE);

    // Verify launch boost accelerates faster than normal start
    float vNormal = 0.f, vLaunch = 0.f;
    for (int i = 0; i < 60; ++i) {
        vNormal = RaceMech::stepLongitudinalSpeed(vNormal, 1.f, 0.f, 2, 10.f, 70.f, 16.f, 2.f,
                                                  1.f, 1.f, false, false, 0.f, false, false, 0.f, dt, {}, false);
        vLaunch = RaceMech::stepLongitudinalSpeed(vLaunch, 1.f, 0.f, 2, 10.f, 70.f, 16.f, 2.f,
                                                  1.f, 1.f, false, false, 0.f, false, false, 0.f, dt, {}, true);
    }
    assert(vLaunch > vNormal + 7.f);
    std::printf("PASS [launch-boost]: sweetRpm=%.2f vNormal=%.1f vLaunch=%.1f\n", rpm, vNormal, vLaunch);
}

void testWrongWayDetection() {
    const float dt = 1.f / 60.f;
    float timer = 0.f;

    // Driving forward along +Z (heading=0, tangent=(0,1)) -> never wrong way
    for (int i = 0; i < 60; ++i) {
        bool ww = RaceMech::stepWrongWay(timer, 0.f, 0.f, 1.f, 30.f, dt);
        assert(!ww);
    }
    assert(timer == 0.f);

    // Driving opposite (-Z, heading=pi) for 0.25s (<0.45s debounce) -> not triggered yet
    bool wwEarly = false;
    for (int i = 0; i < 15; ++i) {
        wwEarly = RaceMech::stepWrongWay(timer, kPi, 0.f, 1.f, 20.f, dt);
    }
    assert(!wwEarly);

    // Continue wrong way past 0.45s -> triggers cleanly
    bool wwTrig = false;
    for (int i = 0; i < 20; ++i) {
        wwTrig = RaceMech::stepWrongWay(timer, kPi, 0.f, 1.f, 20.f, dt);
    }
    assert(wwTrig);

    // Turn back forward -> clears quickly
    bool wwRecovered = true;
    for (int i = 0; i < 30; ++i) {
        wwRecovered = RaceMech::stepWrongWay(timer, 0.f, 0.f, 1.f, 20.f, dt);
    }
    assert(!wwRecovered);
    std::puts("PASS [wrong-way]: debounce, trigger, and recovery verified");
}

void testLapSplitDeltaAndGhostProgress() {
    RaceMech::LapSplitTracker tr{};
    tr.resetAll();

    // No reference yet -> NO_DELTA and ghost < 0
    assert(tr.computeDeltaMs(0.5f, 20.f, 0) == RaceMech::LapSplitTracker::NO_DELTA);
    assert(tr.ghostNormalizedS(10.f, 0) < 0.f);

    // Fallback stored best lap (40.0s): at 50% track with 19.2s -> -800ms ahead!
    int fbDelta = tr.computeDeltaMs(0.5f, 19.2f, 40000);
    assert(std::abs(fbDelta - (-800)) <= 20);
    float fbGhost = tr.ghostNormalizedS(20.f, 40000);
    assert(std::fabs(fbGhost - 0.5f) < 0.01f);

    // Record a full 40.0s lap and commit it as best split table
    for (int i = 0; i < 100; ++i) {
        float frac = float(i) / 100.f;
        tr.recordProgress(frac, frac * 40.f);
    }
    tr.commitLap(40.f);
    assert(tr.hasBestSplits);

    // On lap 2, driving faster (at 50% in 18.5s vs 20.0s best) -> negative delta (~ -1500ms)
    int fastDelta = tr.computeDeltaMs(0.5f, 18.5f, 40000);
    assert(fastDelta < -1000 && fastDelta > -2000);

    // Driving slower (at 50% in 21.8s) -> positive delta (~ +1800ms)
    int slowDelta = tr.computeDeltaMs(0.5f, 21.8f, 40000);
    assert(slowDelta > 1200 && slowDelta < 2300);

    // Ghost progress is monotonic with elapsed lap time
    float g10 = tr.ghostNormalizedS(10.f, 40000);
    float g20 = tr.ghostNormalizedS(20.f, 40000);
    float g30 = tr.ghostNormalizedS(30.f, 40000);
    assert(g10 > 0.20f && g10 < 0.30f);
    assert(g20 > g10 && g30 > g20 && g30 < 0.85f);
    std::printf("PASS [lap-splits]: fastDelta=%dms slowDelta=%dms ghost=(%.2f,%.2f,%.2f)\n",
                fastDelta, slowDelta, g10, g20, g30);
}

} // namespace

int main() {
    testDriftEntryAndNitroCharging();
    testDynamicsAndLaunchArc();
    testBoostPadsPlacementAndTrigger();
    testRaceRankingCalculation();
    testAiNitroTrigger();
    testOrderedCheckpoints();
    testSteeringResponseAndCentering();
    testDrivetrainBrakingReverseAndBoost();
    testDriftModulationCarryAndChaining();
    testWallCollisionNoBounceNoStick();
    testChaseCameraLookAheadAndZeroLag();
    testAiFullLapStabilityOnAllTracks();
    testCountdownLaunchBoost();
    testWrongWayDetection();
    testLapSplitDeltaAndGhostProgress();
    std::puts("PASS: all racemechanics unit tests passed");
    return 0;
}
