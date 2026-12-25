// Pure, header-only arcade racing mechanics & handling physics (zero GL/Android deps) for NeonRush 1.2.4.
// Covers QQ-Speed-style steering rack, arcade grip/longitudinal/reverse/wall physics,
// drift & mini-boost with chaining, drift-driven nitro charging, zero-lag chase camera,
// boost-pad placement & trigger detection, AI nitro decision, and race ranking.
// Handling/camera/drift carry concepts informed by kart-royale (MIT, Ryan Campbell).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace RaceMech {

static constexpr float kPi = 3.14159265358979f;

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline float approachf(float cur, float target, float maxDelta) {
    float d = target - cur;
    if (d > maxDelta) return cur + maxDelta;
    if (d < -maxDelta) return cur - maxDelta;
    return target;
}

static inline float wrapPi(float a) {
    while (a > kPi) a -= 2.f * kPi;
    while (a < -kPi) a += 2.f * kPi;
    return a;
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
// 1. Drift & Nitro Charging + Mini-Boost (QQ 飞车式漂移与小喷/连漂)
// ---------------------------------------------------------------------------
struct DriftConfig {
    float minEntrySpeed = 12.0f;       // m/s (~43 km/h) needed to initiate drift
    float minMaintainSpeed = 8.0f;     // m/s (~29 km/h) below which drift ends
    float minEntrySteer = 0.13f;       // |steer| threshold to enter drift (easy & snappy)
    float maxVisualAngle = 0.49f;      // max chassis slip yaw offset (rad, ~28.1 deg)
    float minMiniBoostTime = 0.25f;    // forgiving minimum drift seconds to earn a mini-boost
    float miniBoostMinDur = 0.72f;     // shortest mini-boost duration (s)
    float miniBoostMaxDur = 1.10f;     // longest mini-boost duration (s)
    float carryGraceTime = 0.8f;      // grace seconds preserving unbanked drift charge across brief dips
    float baseChargePerSec = 0.24f;    // base nitro gain/s while drifting
    float angleChargeBonus = 0.25f;    // extra nitro gain/s at full drift angle
    float maxDurationMult = 1.55f;     // multiplier cap for sustained drifts
    float passiveRechargeScale = 0.12f;// drastic reduction of passive auto-recharge
    float driftDragMul = 0.05f;       // mild speed scrub during drift (preserves corner momentum)
    float driftTurnBoost = 1.68f;      // tight turning radius multiplier at full inward lock
    float driftCurveNeutral = 1.04f;   // steady corner arc multiplier with neutral stick
    float driftCurveOut = 0.22f;       // widened arc multiplier at full counter-steer (never flips)
};

struct DriftState {
    float secondWindow = 0.f;
    bool drifting = false;
    int dir = 0;                 // -1 or +1 (heading rotation direction)
    float angle = 0.f;           // visual chassis slip yaw (rad)
    float duration = 0.f;        // seconds in current drift
    float intensity = 0.f;       // 0..1 normalized intensity (for smoke & audio)
    float miniBoostTimer = 0.f;  // remaining mini-boost seconds
    float carryDuration = 0.f;   // carried unbanked drift duration across micro-gaps
    float carryTimer = 0.f;      // remaining grace window for carried duration
};

struct DriftStepOutput {
    bool secondBurst = false;
    bool triggeredMiniBoost = false;
    float chargeGain = 0.f;        // nitro charge gained this step (0..1 scale)
    float yawMultiplier = 1.f;     // multiplier on turning authority
    float curveScale = 0.f;        // direct drift yaw factor in [driftCurveOut .. driftTurnBoost]
    float depth = 0.f;             // 0.30..1.0 normalized inward drift depth
    float extraYawBias = 0.f;      // legacy inward bias (kept for callers/tests)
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

    // Tick down active mini-boost (entering a new drift preserves active mini-boost for chaining!)
    if (st.miniBoostTimer > 0.f) {
        st.miniBoostTimer = std::max(0.f, st.miniBoostTimer - dt);
        if (braking) st.miniBoostTimer = 0.f;
    }

    if (driftHeld || braking || speed < cfg.minMaintainSpeed) st.secondWindow = 0;
    if (st.secondWindow > 0) {
        st.secondWindow = std::max(0.f, st.secondWindow - dt);
        if (st.secondWindow > 0 && st.secondWindow <= .36f && std::fabs(steerInput) <= .28f) {
            st.secondWindow = 0;
            st.miniBoostTimer += .46f;
            out.triggeredMiniBoost = out.secondBurst = true;
        }
    }

    // Tick down unbanked drift carry grace window
    if (st.carryTimer > 0.f) {
        st.carryTimer = std::max(0.f, st.carryTimer - dt);
        if (st.carryTimer <= 0.f || braking || speed < cfg.minMaintainSpeed * 0.7f) {
            st.carryDuration = 0.f;
            st.carryTimer = 0.f;
        }
    }

    // Determine whether drift is active this step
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
            // Resume carried unbanked charge if player slipped briefly and re-engaged quickly
            st.duration = (st.carryTimer > 0.f) ? st.carryDuration : 0.f;
            st.carryDuration = 0.f;
            st.carryTimer = 0.f;
        }
    }

    if (st.drifting) {
        // Allow player to tighten (same dir -> +1) or widen (counter-steer -> -1) the drift arc
        const float dirF = float(st.dir);
        const float into = clampf(steerInput * dirF, -1.f, 1.f); // +1 = deeper into corner, -1 = counter-steer
        const float depth = clampf(0.66f + 0.34f * into, 0.30f, 1.0f);
        const float speedFactor = clampf((speed - cfg.minMaintainSpeed) / 34.f, 0.30f, 1.f);
        const float targetAngle = dirF * cfg.maxVisualAngle * depth * (0.76f + 0.24f * speedFactor);

        st.angle += (targetAngle - st.angle) * (1.f - std::exp(-dt * 15.f));
        st.duration += dt;
        st.intensity = clampf(std::fabs(st.angle) / cfg.maxVisualAngle, 0.f, 1.f);

        // Smooth piecewise curveScale: counter-steer widens arc cleanly; inward lock carves hairpins!
        const float curveScale = (into >= 0.f)
                ? lerpf(cfg.driftCurveNeutral, cfg.driftTurnBoost, into)
                : lerpf(cfg.driftCurveNeutral, cfg.driftCurveOut, -into);

        out.depth = depth;
        out.curveScale = lerpf(cfg.driftCurveOut, curveScale,
                               .83f + .17f * std::min(1.f, st.duration / .12f));
        out.yawMultiplier = 1.f + (cfg.driftTurnBoost - 1.f) * depth;
        out.extraYawBias = dirF * (0.28f + 0.26f * depth) * speedFactor;
        // Mild speed scrub during drift so corner momentum stays high
        out.dragPenalty = speed * cfg.driftDragMul * (0.50f + 0.50f * st.intensity);

        // Nitro gain: faster with deeper drift angle & sustained drift chain
        const float durMult = std::min(cfg.maxDurationMult, 1.f + st.duration * 0.24f);
        out.chargeGain = (boosting ? 0.45f : 1.f) * (cfg.baseChargePerSec + cfg.angleChargeBonus * st.intensity) * durMult * (.78f + .22f * speedFactor) * dt;
    } else {
        // Released drift -> check forgiving QQ-Speed mini-boost reward!
        if (wasDrifting && !braking && !driftHeld && prevDuration + 1e-6f >= cfg.minMiniBoostTime
                && speed >= cfg.minMaintainSpeed * 0.75f) {
            const float dur = clampf(cfg.miniBoostMinDur + (prevDuration - cfg.minMiniBoostTime) * 0.28f,
                                     cfg.miniBoostMinDur, cfg.miniBoostMaxDur);
            st.miniBoostTimer = std::max(st.miniBoostTimer, dur);
            out.triggeredMiniBoost = true;
            if (prevDuration >= .65f) st.secondWindow = .62f;
            st.carryDuration = 0.f;
            st.carryTimer = 0.f;
        } else if (wasDrifting && !braking && prevDuration > 0.025f && speed >= cfg.minMaintainSpeed * 0.7f) {
            // Preserve unbanked drift progress briefly across micro-slips (never doubles payouts)
            st.carryDuration = prevDuration;
            st.carryTimer = cfg.carryGraceTime;
        }
        st.dir = 0;
        st.duration = 0.f;
        st.angle *= std::exp(-dt * 17.f);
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
// 1b. QQ-Speed Arcade Handling Physics (Steering Rack, Grip, Longitudinal, Reverse, Wall)
// ---------------------------------------------------------------------------
struct HandlingConfig {
    // Fixed physics step
    float fixedDt = 1.f / 120.f;
    int maxSubsteps = 6;

    // Steering rack (asymmetric linear rates: instant press, fast cross-over, crisp non-jitter return)
    float steerDeadzone = 0.02f;
    float steerLoadLow = 14.0f;      // units/s loading at low speed
    float steerLoadHigh = 7.5f;      // units/s loading at top speed
    float steerCrossRate = 28.0f;    // units/s counter-steering across centre
    float steerReturnRate = 18.0f;   // units/s returning to centre on release
    float steerReturnSoftBand = 0.10f; // smooth settling band near 0 to prevent twitch

    // Speed-decayed yaw authority (rad/s)
    float maxYawBase = 2.15f;        // rad/s base agility
    float yawSpeedDecay = 0.0155f;   // decay per m/s (calm at 250+ km/h, nimble in corners)
    float lowSpeedYawRamp = 6.5f;    // m/s for full steering authority
    float yawTrackRate = 26.0f;      // 1/s crisp yaw response (eliminates double-lag)
    float driftYawTrackRate = 23.0f; // 1/s smooth drift yaw response

    // Drivetrain, braking, reverse & boosts
    float powerScale = 1.48f;        // punchy arcade acceleration ("推背感")
    float brakeScale = 1.95f;        // decisive arcade braking
    float reverseAccel = 12.5f;      // m/s^2 reverse gear acceleration
    float maxReverseSpeed = 14.0f;   // m/s (~50 km/h max reverse)
    float coastDecel = 3.2f;         // m/s^2 natural coast slowdown
    float miniBoostAccel = 10.5f;    // m/s^2 drift mini-boost burst
    float miniBoostSpeedMul = 0.16f;
    float padBoostAccel = 12.0f;     // m/s^2 boost-pad sprint
    float padBoostSpeedMul = 0.20f;
    float smallNitroSpeedMul = 0.22f;
    float bigNitroSpeedMul = 0.32f;
    float smallNitroSurgeAccel = 7.0f;  // m/s^2 initial nitro ignition kick
    float bigNitroSurgeAccel = 12.5f;   // m/s^2 explosive full-tank nitro surge
    float maxSpeedMulCap = 1.48f;

    // Arcade grip & curb shoulder
    float latGripDamp = 9.5f;        // 1/s high arcade grip (no uncontrollable spinouts)
    float driftLatDamp = 5.5f;       // 1/s controlled slide damping
    float driftLatSlideFrac = 0.085f;// bounded outward slide fraction while drifting
    float shoulderGripMin = 0.78f;   // smooth curb grip floor (no sudden snap)

    // Wall collision (no bounce-fly, no wall-stick)
    float wallBounce = 0.04f;        // tiny separation cushion only
    float wallScrubMax = 0.36f;      // max speed fraction lost on hard impact
    float wallAlignRate = 7.5f;      // 1/s heading alignment when nose points into wall
    float wallHardDriftBail = 13.5f; // m/s normal impact above which drift cancels cleanly
};

// Apply tiny deadzone and rescale cleanly so first live input has zero jump.
inline float applySteerDeadzone(float raw, float deadzone = 0.02f) {
    float v = clampf(raw, -1.f, 1.f);
    float a = std::fabs(v);
    if (a <= deadzone) return 0.f;
    float rescaled = (a - deadzone) / std::max(1e-4f, 1.f - deadzone);
    return (v >= 0.f) ? rescaled : -rescaled;
}

// Compute peak normal-grip yaw rate (rad/s) at a given speed.
inline float maxYawRateAt(float absSpeed, float sensitivity = 1.f, const HandlingConfig& cfg = HandlingConfig{}) {
    const float sens = clampf(sensitivity, 0.60f, 1.50f);
    const float yawSensScale = lerpf(0.78f, 1.22f, (sens - 0.60f) / 0.90f);
    const float lowRamp = clampf(absSpeed / std::max(0.5f, cfg.lowSpeedYawRamp), 0.f, 1.f);
    return (cfg.maxYawBase / (1.f + cfg.yawSpeedDecay * absSpeed)) * lowRamp * yawSensScale;
}

// Smooth curb/shoulder grip multiplier: 1.0 on tarmac, smoothly tapering to shoulderGripMin off-road.
inline float computeSurfaceGrip(float trackGripMul, float absLat, float roadHalfWidth,
                                const HandlingConfig& cfg = HandlingConfig{}) {
    const float curbStart = roadHalfWidth - 0.35f;
    const float curbEnd = roadHalfWidth + 1.15f;
    const float t = clampf((absLat - curbStart) / std::max(0.1f, curbEnd - curbStart), 0.f, 1.f);
    const float smoothT = t * t * (3.f - 2.f * t);
    return trackGripMul * lerpf(1.f, cfg.shoulderGripMin, smoothT);
}

struct SteerYawResult {
    float steer = 0.f;
    float yawRate = 0.f;
    float wheelSteerAngle = 0.f; // visual front-wheel yaw (rad, same sign as heading turn)
};

// Advances steering rack and yaw rate for one physics step.
// `steerInput` is in car heading convention (+1 = turn left / +yaw, -1 = turn right / -yaw).
inline SteerYawResult stepSteerAndYaw(float curSteer,
                                      float curYawRate,
                                      float steerInput,
                                      float speed,
                                      float surfaceGrip,
                                      float sensitivity,
                                      const DriftState& drift,
                                      const DriftStepOutput& driftOut,
                                      float dt,
                                      const HandlingConfig& cfg = HandlingConfig{}) {
    SteerYawResult res{ curSteer, curYawRate, 0.f };
    if (dt <= 0.f) return res;

    const float sens = clampf(sensitivity, 0.60f, 1.50f);
    const float rateSensScale = lerpf(0.80f, 1.26f, (sens - 0.60f) / 0.90f);
    const float target = applySteerDeadzone(steerInput, cfg.steerDeadzone);
    const float absSpeed = std::fabs(speed);
    const float u = clampf(absSpeed / 75.f, 0.f, 1.f);
    const float speedT = u * u * (3.f - 2.f * u);

    float rackRate;
    if (std::fabs(target) < 1e-4f) {
        // Centering: crisp linear unwind, softly eased in the final 0.10 band for zero jitter
        const float nearFactor = (std::fabs(curSteer) < cfg.steerReturnSoftBand) ? 0.72f : 1.0f;
        rackRate = cfg.steerReturnRate * nearFactor;
    } else if (curSteer * target < -0.001f) {
        // Counter-steering across centre: very fast cross-over so direction changes feel instant
        rackRate = cfg.steerCrossRate * rateSensScale;
    } else if (std::fabs(target) < std::fabs(curSteer)) {
        // Unwinding partially toward centre
        rackRate = cfg.steerReturnRate;
    } else {
        // Loading into turn: speed-scaled so low speed is agile and high speed is never twitchy
        rackRate = lerpf(cfg.steerLoadLow, cfg.steerLoadHigh, speedT) * rateSensScale;
    }

    res.steer = approachf(curSteer, target, rackRate * dt);
    if (std::fabs(target) < 1e-4f && std::fabs(res.steer) < 0.0015f) {
        res.steer = 0.f;
    }

    // Compute desired yaw rate
    float yawTarget = 0.f;
    const float gripAuthority = clampf(0.55f + 0.45f * surfaceGrip, 0.60f, 1.15f);
    if (absSpeed > 0.25f) {
        const float peakYaw = maxYawRateAt(absSpeed, sens, cfg) * gripAuthority;
        if (drift.drifting && speed > 1.f && drift.dir != 0) {
            // While drifting, car always arcs smoothly in drift.dir; steer modulates radius cleanly!
            const float curveScale = driftOut.curveScale > 0.f ? driftOut.curveScale : 1.12f;
            yawTarget = float(drift.dir) * peakYaw * curveScale;
        } else {
            const float dirSign = (speed >= 0.f) ? 1.f : -1.f; // reversing flips yaw direction
            yawTarget = dirSign * res.steer * peakYaw;
        }
    }

    const bool unwind = std::fabs(target) < 1e-4f || curYawRate * yawTarget < 0.f;
    const float trackRate = drift.drifting ? cfg.driftYawTrackRate : (unwind ? 34.f : cfg.yawTrackRate);
    res.yawRate = lerpf(curYawRate, yawTarget, 1.f - std::exp(-dt * trackRate));
    if (std::fabs(yawTarget) < 1e-4f && std::fabs(res.yawRate) < 0.003f) {
        res.yawRate = 0.f;
    }

    // Visual front wheel steer angle (rad): turns with steer, naturally counter-steers slightly in deep drift
    const float maxVisWheel = lerpf(0.46f, 0.24f, speedT);
    float visSteer = res.steer * maxVisWheel;
    if (drift.drifting) {
        visSteer = clampf(res.steer * 0.44f - drift.angle * 0.30f, -0.50f, 0.50f);
    }
    res.wheelSteerAngle = visSteer;
    return res;
}

inline bool waitingForReverse(float speed, float brake, float& held, float dt) {
    if (brake <= 0.05f || speed > 0.45f || speed < 0.f) {
        held = 0.f;
        return false;
    }
    held += dt;
    return held < 0.16f;
}

// Longitudinal drivetrain step with punchy acceleration, decisive braking, reverse gear, and explosive boost.
// driveType: 0 = EV, 1 = HYBRID, 2 = PETROL
inline float stepLongitudinalSpeed(float speed,
                                   float throttle,
                                   float brake,
                                   int driveType,
                                   float specPower,
                                   float specTopSpeed,
                                   float specBrakeG,
                                   float specBoostMul,
                                   float pace,
                                   float surfaceGrip,
                                   bool boosting,
                                   bool bigNitro,
                                   float boostSurgeTimer,
                                   bool hasMiniBoost,
                                   bool hasPadBoost,
                                   float driftDragPenalty,
                                   float dt,
                                   const HandlingConfig& cfg = HandlingConfig{},
                                   bool hasLaunchBoost = false) {
    if (dt <= 0.f) return speed;

    float speedMul = 1.f
            + (boosting ? (bigNitro ? cfg.bigNitroSpeedMul : cfg.smallNitroSpeedMul) : 0.f)
            + (hasMiniBoost ? cfg.miniBoostSpeedMul : 0.f)
            + (hasPadBoost ? cfg.padBoostSpeedMul : 0.f)
            + (hasLaunchBoost ? 0.18f : 0.f);
    speedMul = std::min(speedMul, cfg.maxSpeedMulCap);

    const float topSpeed = specTopSpeed * pace * speedMul;
    const float effectiveThrottle = (hasPadBoost || hasMiniBoost || hasLaunchBoost || boosting)
            ? std::max(throttle, 0.90f)
            : throttle;

    float accel = 0.f;
    const float absV = std::fabs(speed);
    const float vRatio = absV / std::max(10.f, specTopSpeed);
    const float aeroDrag = 4.2f * vRatio * vRatio;

    if (brake > 0.05f) {
        if (speed > 0.45f) {
            // Decisive forward braking
            accel -= specBrakeG * cfg.brakeScale * brake * clampf(surfaceGrip, 0.72f, 1.15f);
            accel -= aeroDrag;
        } else {
            // Smooth transition into reverse gear when stopped / nearly stopped
            const float revNorm = clampf(-speed / cfg.maxReverseSpeed, 0.f, 1.f);
            accel -= cfg.reverseAccel * brake * (1.f - 0.65f * revNorm);
        }
    } else if (speed < 0.f) {
        // Currently reversing
        if (effectiveThrottle > 0.05f) {
            // Gas pressed while reversing -> brake quickly back to forward
            accel += (specBrakeG * 1.45f + specPower) * effectiveThrottle;
        } else {
            // Coasting in reverse -> roll smoothly to stop
            accel += cfg.coastDecel * 1.8f;
        }
    } else {
        // Forward driving / coasting
        if (effectiveThrottle > 0.01f) {
            const float vNorm = clampf(speed / std::max(1.f, specTopSpeed * speedMul), 0.f, 1.f);
            float curve;
            if (driveType == 0) { // EV: instant launch shove, strong mid-range
                curve = 1.12f - 0.62f * vNorm;
            } else if (driveType == 2) { // PETROL: eager launch + meaty mid-high pull
                curve = 0.94f + 0.34f * vNorm - 0.76f * vNorm * vNorm;
            } else { // HYBRID: balanced punch throughout
                curve = 1.04f + 0.16f * vNorm - 0.68f * vNorm * vNorm;
            }
            float driveAccel = specPower * cfg.powerScale * effectiveThrottle * curve;
            if (boosting) {
                driveAccel *= (bigNitro ? specBoostMul * 1.24f : specBoostMul * 1.08f);
                if (boostSurgeTimer > 0.f) {
                    const float surgeK = clampf(boostSurgeTimer / 0.40f, 0.f, 1.f);
                    driveAccel += (bigNitro ? cfg.bigNitroSurgeAccel : cfg.smallNitroSurgeAccel) * surgeK;
                }
            }
            accel += driveAccel * clampf(surfaceGrip, 0.72f, 1.15f);
        } else if (speed > 0.f) {
            accel -= cfg.coastDecel;
        }

        if (hasMiniBoost) accel += cfg.miniBoostAccel * clampf(surfaceGrip, 0.75f, 1.15f);
        if (hasPadBoost) accel += cfg.padBoostAccel * clampf(surfaceGrip, 0.75f, 1.15f);
        if (hasLaunchBoost) accel += 12.0f * clampf(surfaceGrip, 0.75f, 1.15f);
        if (speed > 0.f) {
            accel -= aeroDrag + 0.30f;
            accel -= driftDragPenalty;
        }
    }

    float nextSpeed = speed + accel * dt;
    // Prevent braking from overshooting past zero in one step when stopping from forward
    if (speed > 0.45f && brake > 0.05f && nextSpeed < 0.f) nextSpeed = 0.f;
    // Prevent coasting from flipping sign around 0
    if (effectiveThrottle <= 0.01f && brake <= 0.05f && speed * nextSpeed < 0.f) nextSpeed = 0.f;
    return clampf(nextSpeed, -cfg.maxReverseSpeed, topSpeed);
}

// Arcade lateral velocity step: strong grip in normal driving, controlled bounded slide in drift.
inline float stepLateralVelocity(float vLat,
                                 float speed,
                                 float surfaceGrip,
                                 const DriftState& drift,
                                 const DriftStepOutput& driftOut,
                                 float dt,
                                 const HandlingConfig& cfg = HandlingConfig{}) {
    if (dt <= 0.f) return vLat;
    if (drift.drifting && speed > 4.f && drift.dir != 0) {
        const float depth = driftOut.depth > 0.f ? driftOut.depth : 0.65f;
        // Slight outward slide (-dir in car +X-left frame when turning +yaw=left -> slide toward -X=right)
        const float targetLat = -float(drift.dir) * std::min(speed, 65.f) * cfg.driftLatSlideFrac * depth;
        return lerpf(vLat, targetLat, 1.f - std::exp(-dt * cfg.driftLatDamp));
    }
    const float damp = cfg.latGripDamp * clampf(surfaceGrip, 0.65f, 1.25f);
    float next = vLat * std::exp(-dt * damp);
    return (std::fabs(next) < 0.02f) ? 0.f : next;
}

struct WallCollisionResult {
    bool hit = false;
    bool hardHit = false;
    float impactSpeed = 0.f;
    float x = 0.f, z = 0.f;
    float vx = 0.f, vz = 0.f;
    float speed = 0.f;
    float heading = 0.f;
    float yawRate = 0.f;
    float lat = 0.f;
};

// Arcade wall collision: clamps inside corridor, scrubs speed proportional to impact angle,
// NEVER bounces flying and NEVER gets wedged/stuck nose-first into the barrier.
inline WallCollisionResult resolveWallCollision(float x, float z,
                                                float vx, float vz,
                                                float speed,
                                                float heading,
                                                float yawRate,
                                                float lat,
                                                float wallLimit,
                                                float nx, float nz,
                                                float tx, float tz,
                                                float dt,
                                                const HandlingConfig& cfg = HandlingConfig{}) {
    WallCollisionResult out{};
    out.x = x; out.z = z; out.vx = vx; out.vz = vz;
    out.speed = speed; out.heading = heading; out.yawRate = yawRate; out.lat = lat;

    if (std::fabs(lat) <= wallLimit) return out;
    out.hit = true;

    const float sign = (lat > 0.f) ? 1.f : -1.f;
    const float push = std::fabs(lat) - wallLimit;
    out.x -= nx * sign * push;
    out.z -= nz * sign * push;
    out.lat = sign * wallLimit;

    // Velocity component INTO the wall (>0 means moving into barrier) and ALONG the track
    const float vInto = (vx * nx + vz * nz) * sign;
    const float vAlong = vx * tx + vz * tz;
    out.impactSpeed = std::max(0.f, vInto);

    const float fx = std::sin(heading), fz = std::cos(heading);
    const float noseIntoWall = (fx * nx + fz * nz) * sign;
    const float trackHeading = std::atan2(tx, tz);
    const float headingErr = wrapPi(trackHeading - heading);

    if (vInto > 0.f) {
        // Guardrail cancels normal velocity (tiny separation cushion only -> NO bounce-fly!)
        // Tangential component naturally reflects impact angle (cos(theta)) + continuous dt-scaled scrape friction.
        const float scrapeDecel = (5.5f + std::min(vInto, 20.f) * 0.65f) * dt;
        const float alongSign = (vAlong >= 0.f) ? 1.f : -1.f;
        const float keptAlong = alongSign * std::max(0.f, std::fabs(vAlong) - scrapeDecel);
        const float cushion = std::min(1.2f, vInto * cfg.wallBounce);
        out.vx = tx * keptAlong - nx * sign * cushion;
        out.vz = tz * keptAlong - nz * sign * cushion;
        out.hardHit = (vInto >= cfg.wallHardDriftBail);
        out.speed = (speed >= 0.f) ? std::max(0.f, keptAlong) : keptAlong;
    } else {
        // Scraping parallel or moving away: light dt-scaled barrier friction
        const float friction = 1.f - clampf(dt * 1.2f, 0.f, 0.08f);
        out.vx = vx * friction;
        out.vz = vz * friction;
        out.speed = speed * friction;
    }

    // Anti-stick guardrail redirection: when nose points INTO the barrier, physically deflect bumper
    // along the rail so the car smoothly slides out instead of wedging nose-first!
    if (noseIntoWall > 0.02f) {
        // Immediate partial deflection proportional to penetration angle + fast continuous alignment
        const float deflect = clampf(0.45f * noseIntoWall + (1.f - std::exp(-dt * cfg.wallAlignRate * 2.2f)), 0.f, 0.92f);
        out.heading = heading + headingErr * deflect;
    } else {
        out.heading = heading + headingErr * (1.f - std::exp(-dt * cfg.wallAlignRate * 0.35f));
    }
    out.yawRate = yawRate * std::exp(-dt * 14.f);
    return out;
}

// ---------------------------------------------------------------------------
// 1c. Zero-Lag Chase Camera with Look-Ahead, Drift Framing & Speed FOV
// ---------------------------------------------------------------------------
struct ChaseCameraState {
    float heading = 0.f;      // smoothed bearing behind car (rad)
    float lookAhead = 0.f;    // smoothed corner + steer look-ahead angle (rad)
    float driftLat = 0.f;     // smoothed lateral drift offset (m)
    float dist = 7.2f;        // smoothed arm distance (m)
    float height = 2.65f;     // smoothed arm height (m)
    float fov = 55.f;         // vertical FOV (deg)
    float pitch = -0.115f;    // pitch angle (rad)
    float shake = 0.f;        // restrained shake intensity (0..0.35)
    bool initialized = false;
};

struct ChaseCameraPose {
    float camX = 0.f, camY = 0.f, camZ = 0.f;
    float camYaw = 0.f, camPitch = -0.115f;
    float camFov = 55.f;
};

inline void resetChaseCamera(ChaseCameraState& st, float carHeading) {
    st.heading = carHeading;
    st.lookAhead = 0.f;
    st.driftLat = 0.f;
    st.dist = 7.2f;
    st.height = 2.65f;
    st.fov = 55.f;
    st.pitch = -0.115f;
    st.shake = 0.f;
    st.initialized = true;
}

// Computes chase camera pose directly from car position + smoothed bearing/scalars (zero standing lag!).
inline ChaseCameraPose stepChaseCamera(ChaseCameraState& st,
                                       float carX, float carY, float carZ,
                                       float carHeading,
                                       float speed,
                                       float steer,
                                       float brake,
                                       float driftAngle,
                                       bool drifting,
                                       bool boosting,
                                       bool bigNitro,
                                       float boostSurgeTimer,
                                       bool hasMiniBoost,
                                       bool hasPadBoost,
                                       float upcomingCurv,
                                       float dt,
                                       bool frozen) {
    if (!st.initialized) {
        resetChaseCamera(st, carHeading);
    }

    const float absSpeed = std::fabs(speed);
    const float speedFrac = clampf(absSpeed / 78.f, 0.f, 1.15f);

    if (!frozen && dt > 0.f) {
        // 1. Bearing follows car heading (slightly trailing in drift so side profile shows)
        const float targetBearing = carHeading - driftAngle * (drifting ? 0.14f : 0.f);
        const float bearErr = wrapPi(targetBearing - st.heading);
        const float bearRate = drifting ? 10.f : 14.f;
        float bearStep = bearErr * (1.f - std::exp(-dt * bearRate));
        // Rate limit bearing swing so collisions never whip the camera (max ~170 deg/s)
        const float maxBearStep = 3.0f * dt;
        bearStep = clampf(bearStep, -maxBearStep, maxBearStep);
        st.heading += bearStep;
        // Hard max lag clamp (24 deg) so the car never leaves frame
        const float lagAfter = wrapPi(carHeading - st.heading);
        if (std::fabs(lagAfter) > 0.42f) {
            st.heading = carHeading - (lagAfter > 0.f ? 0.42f : -0.42f);
        }

        // 2. Corner look-ahead: peek into upcoming road bend + current steering direction!
        // Note: in NeonRush +Z-forward / +X-left coords, positive curvature & positive steer both mean LEFT (+yaw).
        const float curvLead = clampf(upcomingCurv * 7.2f, -0.16f, 0.16f) * clampf(absSpeed / 18.f, 0.f, 1.f);
        const float steerLead = steer * 0.065f * clampf(absSpeed / 16.f, 0.f, 1.f);
        const float driftLead = driftAngle * 0.24f;
        const float wantLook = clampf(curvLead + steerLead + driftLead, -0.26f, 0.26f);
        st.lookAhead = lerpf(st.lookAhead, wantLook, 1.f - std::exp(-dt * 9.f));

        // 3. Drift lateral swing (to the outside of the slide for clean 3/4 drift composition)
        const float wantDriftLat = -driftAngle * 1.8f;
        st.driftLat = lerpf(st.driftLat, wantDriftLat, 1.f - std::exp(-dt * 7.5f));

        // 4. Arm distance & height (dolly-zoom IN slightly on boost so car stays heroic while world stretches!)
        const float surgeK = clampf(boostSurgeTimer / 0.40f, 0.f, 1.f);
        const bool anyBoost = boosting || hasMiniBoost || hasPadBoost;
        float wantDist = 7.15f + speedFrac * 0.45f
                + (drifting ? 0.25f : 0.f)
                - (anyBoost ? (0.32f + surgeK * 0.48f) : 0.f)
                - (brake > 0.1f && speed > 5.f ? 0.35f : 0.f);
        float wantHeight = 2.68f - speedFrac * 0.16f
                - (drifting ? 0.10f : 0.f)
                - (anyBoost ? (0.12f + surgeK * 0.10f) : 0.f);
        st.dist = lerpf(st.dist, wantDist, 1.f - std::exp(-dt * 7.0f));
        st.height = lerpf(st.height, wantHeight, 1.f - std::exp(-dt * 7.0f));

        // 5. Speed FOV + Boost surge FOV - Braking tighten
        float boostFov = (boosting ? (bigNitro ? 12.f : 8.f) : 0.f)
                + (hasPadBoost ? 6.5f : 0.f)
                + (hasMiniBoost ? 5.5f : 0.f)
                + surgeK * 2.5f;
        boostFov = std::min(boostFov, 15.0f);
        const float brakeFov = (brake > 0.1f && speed > 5.f) ? -2.5f : 0.f;
        const float wantFov = clampf(55.f + speedFrac * 13.5f + boostFov + brakeFov, 50.f, 84.f);
        st.fov = lerpf(st.fov, wantFov, 1.f - std::exp(-dt * (wantFov > st.fov ? 10.f : 6.f)));

        const float wantPitch = -0.112f - clampf(absSpeed / 360.f, 0.f, 0.032f);
        st.pitch = lerpf(st.pitch, wantPitch, 1.f - std::exp(-dt * 7.0f));

        // 6. Restrained exponential shake decay
        st.shake *= std::exp(-dt * 11.0f);
        if (st.shake < 0.002f) st.shake = 0.f;
    }

    const float bFx = std::sin(st.heading), bFz = std::cos(st.heading);
    const float bLx = std::cos(st.heading), bLz = -std::sin(st.heading); // +X local left

    ChaseCameraPose pose{};
    pose.camX = carX - bFx * st.dist + bLx * st.driftLat;
    pose.camZ = carZ - bFz * st.dist + bLz * st.driftLat;
    pose.camY = carY + st.height;
    pose.camYaw = st.heading + st.lookAhead;
    pose.camPitch = st.pitch;
    pose.camFov = st.fov;
    return pose;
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
    bool ramp = false;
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

    auto tooClose = [&](float s, float spacing) -> bool {
        for (const auto& p : pads) {
            float mid = wrapS(p.sStart + p.length * 0.5f, trackLength);
            if (std::fabs(sDelta(mid, s, trackLength)) < spacing) return true;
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
        bp.ramp = pads.size() % 2 == 1;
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
        if (tooClose(c.s, minSpacing)) continue;
        float lat = LAT_PATTERN[pads.size() % 6];
        if (std::fabs(lat) + padHalfW > roadHalfWidth - 0.55f) lat = 0.f;
        pushPad(c.idx, lat);
    }

    // Fallback: if track is very curvy and fewer than desiredCount were found, add evenly spaced spots
    if (int(pads.size()) < desiredCount) {
        for (int slot = 0; slot < desiredCount && int(pads.size()) < desiredCount; ++slot) {
            float targetS = startClear + (trackLength - 2.f * startClear) * (float(slot) + 0.5f) / float(desiredCount);
            if (tooClose(targetS, minSpacing)) continue;
            int bestIdx = 0;
            float bestDiff = 1e30f;
            for (int i = 0; i < n; ++i) {
                float d = std::fabs(sDelta(pts[i].dist, targetS, trackLength));
                if (d < bestDiff) { bestDiff = d; bestIdx = i; }
            }
            pushPad(bestIdx, 0.f);
        }
    }

    // Rally layouts can have fewer long straights. Fill remaining slots with
    // reduced spacing while preserving distinct, drivable positions.
    if (int(pads.size()) < desiredCount) {
        const float relaxedSpacing = minSpacing * 0.55f;
        for (int slot = 0; slot < desiredCount && int(pads.size()) < desiredCount; ++slot) {
            float targetS = startClear + (trackLength - 2.f * startClear) * (float(slot) + 0.5f) / float(desiredCount);
            if (tooClose(targetS, relaxedSpacing)) continue;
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
    for (size_t i = 0; i < pads.size(); ++i) pads[i].ramp = i % 2 == 1;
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

// ---------------------------------------------------------------------------
// 6. Countdown Launch Boost (起步弹射：倒计时油门时机奖励)
// ---------------------------------------------------------------------------
enum LaunchGrade : uint8_t {
    LAUNCH_NONE = 0,
    LAUNCH_GOOD = 1,
    LAUNCH_PERFECT = 2
};

struct LaunchConfig {
    float idleRpm = 0.16f;
    float riseRate = 0.62f;           // RPM units/s while holding throttle during countdown
    float fallRate = 0.85f;           // RPM units/s while releasing throttle
    float sweetMinRpm = 0.56f;        // lower bound of green perfect-launch sweet spot
    float sweetMaxRpm = 0.9f;        // upper bound of green perfect-launch sweet spot
    float goodMinRpm = 0.3f;         // lower bound of good-launch zone
    float perfectDuration = 1.05f;    // seconds of explosive launch boost
    float goodDuration = 0.55f;       // seconds of mild launch boost
    float perfectNitroBonus = 0.18f;  // extra nitro tank reward
    float goodNitroBonus = 0.08f;
};

struct LaunchResult {
    LaunchGrade grade = LAUNCH_NONE;
    float boostDuration = 0.f;
    float nitroBonus = 0.f;
};

// Advances countdown launch RPM gauge. Pressing gas ~0.65-1.19s before GO lands in [0.56, 0.90].
// Holding from 3.0s climbs into red over-rev (>0.90), rewarding feathering or timed press.
inline float launchThrottle(float throttle, bool automatic, float countdown) {
    return automatic && countdown > 0.50f ? 0.f : throttle;
}

inline float stepCountdownLaunchRpm(float curRpm,
                                    float throttle,
                                    bool brake,
                                    float dt,
                                    const LaunchConfig& cfg = LaunchConfig{}) {
    if (dt <= 0.f) return clampf(curRpm, cfg.idleRpm, 1.f);
    const bool revving = !brake && throttle > 0.1f;
    if (revving) {
        float next = curRpm + cfg.riseRate * clampf(throttle, 0.f, 1.f) * dt;
        if (next > 0.96f) next = 0.96f;
        return clampf(next, cfg.idleRpm, 0.98f);
    }
    return approachf(curRpm, cfg.idleRpm, cfg.fallRate * dt);
}

// Evaluates launch reward at the exact instant countdown reaches 0 (GO!).
inline LaunchResult evaluateLaunchBoost(float rpm,
                                        float throttle,
                                        bool brake,
                                        const LaunchConfig& cfg = LaunchConfig{}) {
    LaunchResult res{};
    if (brake || throttle <= 0.1f) return res;
    if (rpm >= cfg.sweetMinRpm && rpm <= cfg.sweetMaxRpm) {
        res.grade = LAUNCH_PERFECT;
        res.boostDuration = cfg.perfectDuration;
        res.nitroBonus = cfg.perfectNitroBonus;
    } else if (rpm >= cfg.goodMinRpm) {
        res.grade = LAUNCH_GOOD;
        res.boostDuration = cfg.goodDuration;
        res.nitroBonus = cfg.goodNitroBonus;
    }
    return res;
}

// ---------------------------------------------------------------------------
// 7. Wrong-Way Detection (逆行检测)
// ---------------------------------------------------------------------------
// Returns true once the car has driven opposite the track tangent for >= 0.45s.
inline bool stepWrongWay(float& wrongWayTimer,
                         float heading,
                         float tx, float tz,
                         float speed,
                         float dt) {
    if (dt <= 0.f) return wrongWayTimer >= 0.45f;
    const float fx = std::sin(heading);
    const float fz = std::cos(heading);
    const float forwardDot = fx * tx + fz * tz;
    const bool drivingWrong = (speed > 3.0f && forwardDot < -0.35f)
            || (speed < -3.5f && forwardDot > 0.35f);
    if (drivingWrong) {
        wrongWayTimer = std::min(3.0f, wrongWayTimer + dt);
    } else {
        wrongWayTimer = std::max(0.f, wrongWayTimer - dt * 3.2f);
    }
    return wrongWayTimer >= 0.45f;
}

// ---------------------------------------------------------------------------
// 8. Best-Lap Split Table, Live Delta & Ghost Progress (最佳圈差值与幽灵进度)
// ---------------------------------------------------------------------------
struct LapSplitTracker {
    static constexpr int NUM_SPLITS = 32;
    static constexpr int NO_DELTA = -2147483647 - 1; // INT32_MIN

    float curSplits[NUM_SPLITS]{};
    float bestSplits[NUM_SPLITS]{};
    float bestLapSec = 0.f;
    bool hasBestSplits = false;

    void resetAll() {
        hasBestSplits = false;
        bestLapSec = 0.f;
        for (int i = 0; i < NUM_SPLITS; ++i) {
            curSplits[i] = -1.f;
            bestSplits[i] = -1.f;
        }
    }

    void resetCurrentLap() {
        for (int i = 0; i < NUM_SPLITS; ++i) curSplits[i] = -1.f;
    }

    void recordProgress(float normS, float lapElapsedSec) {
        if (lapElapsedSec < 0.f) return;
        const float n = clampf(normS, 0.f, 0.9999f);
        const int idx = clampf(int(n * float(NUM_SPLITS)), 0, NUM_SPLITS - 1);
        if (curSplits[idx] < 0.f) {
            curSplits[idx] = lapElapsedSec;
        }
    }

    // Commits completed lap as new best reference if faster than previous bestLapSec.
    void commitLap(float lapTimeSec) {
        if (lapTimeSec <= 0.1f) return;
        if (!hasBestSplits || lapTimeSec < bestLapSec) {
            bestLapSec = lapTimeSec;
            // Fill any missed buckets cleanly by monotonic interpolation
            float lastVal = 0.f;
            for (int i = 0; i < NUM_SPLITS; ++i) {
                if (curSplits[i] >= lastVal) {
                    bestSplits[i] = curSplits[i];
                    lastVal = curSplits[i];
                } else {
                    const float fallback = lapTimeSec * (float(i) / float(NUM_SPLITS));
                    bestSplits[i] = std::max(lastVal, fallback);
                    lastVal = bestSplits[i];
                }
            }
            hasBestSplits = true;
        }
        resetCurrentLap();
    }

    // Returns signed delta in ms (negative = faster than best, positive = slower),
    // or NO_DELTA if no reference lap exists yet.
    int computeDeltaMs(float normS, float curLapSec, int fallbackBestMs) const {
        const float n = clampf(normS, 0.f, 0.9999f);
        if (n < 0.02f || curLapSec <= 0.05f) return NO_DELTA;
        float refSec = -1.f;
        if (hasBestSplits && bestLapSec > 0.1f) {
            const float f = n * float(NUM_SPLITS);
            const int i0 = std::max(0, std::min(NUM_SPLITS - 1, int(f)));
            const float frac = f - float(i0);
            const float t0 = bestSplits[i0];
            const float t1 = (i0 + 1 < NUM_SPLITS) ? bestSplits[i0 + 1] : bestLapSec;
            refSec = lerpf(t0, t1, frac);
        } else if (fallbackBestMs > 1000) {
            refSec = (float(fallbackBestMs) * 0.001f) * n;
        }
        if (refSec <= 0.f) return NO_DELTA;
        return int(std::lround((curLapSec - refSec) * 1000.f));
    }

    // Returns normalized track progress [0..1) of the best-lap ghost at curLapSec, or -1 if unavailable.
    float ghostNormalizedS(float curLapSec, int fallbackBestMs) const {
        if (curLapSec < 0.f) return -1.f;
        if (hasBestSplits && bestLapSec > 0.1f) {
            if (curLapSec >= bestLapSec) return 0.999f;
            for (int i = 0; i < NUM_SPLITS; ++i) {
                const float t0 = bestSplits[i];
                const float t1 = (i + 1 < NUM_SPLITS) ? bestSplits[i + 1] : bestLapSec;
                if (curLapSec <= t1) {
                    const float span = std::max(1e-4f, t1 - t0);
                    const float frac = clampf((curLapSec - t0) / span, 0.f, 1.f);
                    return clampf((float(i) + frac) / float(NUM_SPLITS), 0.f, 0.999f);
                }
            }
            return 0.999f;
        }
        if (fallbackBestMs > 1000) {
            const float total = float(fallbackBestMs) * 0.001f;
            return clampf(curLapSec / total, 0.f, 0.999f);
        }
        return -1.f;
    }
};

} // namespace RaceMech
