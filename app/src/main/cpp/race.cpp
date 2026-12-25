#include "game.h"

void Game::setupGrid() {
    for (auto& c : cars) { c = Car(); c.ai = true; }
    int n = NUM_CARS;
    // Rivals take the remaining 5 specs so all 6 cars always wear distinct SU7 paints.
    static const int RIVAL_ORDER[NUM_SPECS] = { 5, 1, 3, 0, 2, 4 };
    int rivalSpecs[NUM_SPECS - 1]{};
    int rCount = 0;
    for (int idx : RIVAL_ORDER) {
        if (idx != playerSpec && rCount < NUM_SPECS - 1) rivalSpecs[rCount++] = idx;
    }
    for (int i = 0; i < n; i++) {
        Car& c = cars[i];
        int specIdx = (i == 0) ? playerSpec : rivalSpecs[(i - 1) % (NUM_SPECS - 1)];
        c.spec = specIdx;
        const CarSpec& sp = CAR_SPECS[specIdx];
        c.paint = (i == 0) ? col(playerCustom.paintRgb) : col(sp.paint);
        c.accent = col(sp.accent);
        c.style = sp.style;
        c.ai = (i != 0);
        // Rivals are normalised to the player's pace so any car gives a fair race.
        c.pace = (i == 0) ? 1.f : 0.93f + 0.025f * i + 0.065f * (difficulty - 1);
        c.skill = (i == 0) ? 1.f : 0.86f + 0.03f * i + 0.09f * (difficulty - 1);
        c.lineOffset = (i == 0) ? 0.f : ((i % 2) ? 1.6f : -1.6f);
        c.lap = 0; c.bestLap = 0; c.lastLap = 0; c.finished = false; c.out = false;
        c.boostCharge = 0.5f;
        c.dynamics = RaceMech::Dynamics{};
        c.launchArc = RaceMech::LaunchArc{};
    }
    if (Challenge::solo(mode)) { for (int i = 1; i < n; i++) cars[i].out = true; playerIdx = 0; }
    else { playerIdx = 0; }
    // place on grid: staggered rows behind the start line (s = length - offset)
    float rowGap = 9.5f;
    for (int i = 0; i < n; i++) {
        if (cars[i].out) continue;
        int slot = Challenge::solo(mode) ? 0 : (i == playerIdx ? n - 1 : i - 1);
        int row = slot / 2, col = slot % 2; // player last, no overlapping start slots
        float back = 14.f + row * rowGap + col * 2.5f;
        float s = track.wrap(track.length - back);
        SplinePt p = track.sample(s);
        float lat = (col == 0 ? -1.9f : 1.9f);
        Car& c = cars[i];
        c.s = s; c.prevS = s; c.lat = lat;
        c.x = p.x + p.nx * lat; c.z = p.z + p.nz * lat;
        c.heading = atan2f(p.tx, p.tz);
        c.vx = c.vz = 0; c.speed = 0;
        c.seg = track.segmentAt(s);
        c.progress = s - track.length; // negative before the line
    }
    // the player is the first car (index 0)
    playerIdx = 0;
    cars[playerIdx].ai = false;
    if (Challenge::solo(mode)) {
        // time trial: player alone, starting on the line
        Car& c = cars[0];
        float s = track.wrap(track.length - 14.f);
        SplinePt p = track.sample(s);
        c.s = s; c.lat = 0; c.x = p.x; c.z = p.z; c.heading = atan2f(p.tx, p.tz);
        c.progress = s - track.length;
    }
    for (int i = 0; i < n; i++) {
        cars[i].visY = 0.f; // grid sits on the asphalt, above the recessed terrain
    }
    RaceMech::resetChaseCamera(chaseCam, cars[playerIdx].heading);
    updatePositions();
}

void Game::updateRace(float dt) {
    bool racing = countdown <= 0.f;
    if (!racing) {
        const RaceInput input = controls.sample();
        int ci = int(ceilf(countdown));
        if (ci != lastCountdownInt && ci >= 1 && ci <= 3) {
            lastCountdownInt = ci;
            events |= EV_TICK;
        }
        countdown -= dt;
        // Hold cars on the grid, and drive the interactive launch RPM gauge
        for (int i = 0; i < NUM_CARS; i++) {
            if (!cars[i].out) {
                cars[i].speed = 0.f;
                cars[i].vx = 0.f;
                cars[i].vz = 0.f;
            }
        }
        Car& pl = cars[playerIdx];
        pl.rpm = RaceMech::stepCountdownLaunchRpm(pl.rpm, RaceMech::launchThrottle(input.throttle, input.automatic, countdown), input.brake, dt);
        if (countdown <= 0.f) {
            countdown = 0.f;
            events |= EV_GO;
            const RaceMech::LaunchResult launch =
                    RaceMech::evaluateLaunchBoost(pl.rpm, input.throttle, input.brake);
            playerLaunchGrade = int(launch.grade);
            if (launch.grade != RaceMech::LAUNCH_NONE) {
                pl.launchBoostTimer = launch.boostDuration;
                pl.boostCharge = std::min(1.f, pl.boostCharge + launch.nitroBonus);
                pl.boostSurgeTimer = std::max(
                        pl.boostSurgeTimer,
                        launch.grade == RaceMech::LAUNCH_PERFECT ? 0.36f : 0.22f);
                chaseCam.shake = std::max(
                        chaseCam.shake,
                        launch.grade == RaceMech::LAUNCH_PERFECT ? 0.11f : 0.06f);
                events |= (launch.grade == RaceMech::LAUNCH_PERFECT) ? EV_LAUNCH_PERFECT : EV_LAUNCH_GOOD;
            }
        }
        return;
    }

    stepRacePhysics(dt);

    // Brief finish-line celebration window before transitioning to result overlay
    if (playerFinished && state == ST_PLAYING) {
        finishTimer -= dt;
        if (finishTimer <= 0.f) {
            finishTimer = 0.f;
            state = ST_RESULT;
        }
    }

}

void Game::stepRacePhysics(float dt) {
    const RaceInput input = controls.sample();
    raceTime += dt;
    // elimination timer
    if (mode == MODE_ELIM) {
        elimTimer -= dt;
        if (elimTimer <= 0.f) {
            elimTimer = 15.f;
            eliminateLast();
            if (state == ST_RESULT) return;
        }
    }
    // player input (sampled fresh each physics step for instant press response)
    Car& pl = cars[playerIdx];
    // A +Z chase camera sees +X on its left: UI right must decrease yaw.
    pl.steerInput = -input.steer;
    pl.brake = input.brake ? 1.f : 0.f;
    pl.driftInput = input.drift && !input.brake && !pl.finished;

    if (!pl.finished) {
        if (input.boost && !input.brake && pl.speed >= 0.f) {
            if (!pl.boosting && pl.boostCharge >= 0.94f) {
                // Full-tank QQ-Speed big nitro burst: latches automatically with explosive surge!
                pl.boosting = true;
                pl.bigNitro = true;
                pl.nitroLatchTimer = 2.65f;
                pl.boostSurgeTimer = 0.44f;
                pl.boostTime = 0.f;
                chaseCam.shake = std::max(chaseCam.shake, 0.12f);
                events |= EV_BOOST;
            } else if (!pl.boosting && pl.boostCharge > 0.05f) {
                // Partial nitro while held with snappy ignition surge
                pl.boosting = true;
                pl.bigNitro = false;
                pl.nitroLatchTimer = 0.12f;
                pl.boostSurgeTimer = 0.28f;
                pl.boostTime = 0.f;
                chaseCam.shake = std::max(chaseCam.shake, 0.07f);
                events |= EV_BOOST;
            }
        }
        if (pl.nitroLatchTimer > 0.f) {
            pl.nitroLatchTimer = std::max(0.f, pl.nitroLatchTimer - dt);
            if (input.brake || pl.boostCharge <= 0.01f) {
                pl.nitroLatchTimer = 0.f;
                pl.boosting = false;
                pl.bigNitro = false;
            } else {
                pl.boosting = true;
            }
        } else if (!input.boost || input.brake || pl.boostCharge <= 0.01f) {
            pl.boosting = false;
            pl.bigNitro = false;
        }
        pl.throttle = (pl.nitroLatchTimer > 0.f && !input.brake) ? 1.f : input.throttle;
    } else {
        pl.throttle = 0.25f;
        pl.ai = true;
        pl.pace = 0.5f;
        pl.boosting = false;
        pl.bigNitro = false;
        pl.nitroLatchTimer = 0.f;
        pl.boostSurgeTimer = 0.f;
        pl.driftInput = false;
    }

    for (int i = 0; i < NUM_CARS; i++) {
        Car& c = cars[i];
        if (c.out) continue;
        c.padBoostTimer = std::max(0.f, c.padBoostTimer - dt);
        c.padCooldown = std::max(0.f, c.padCooldown - dt);
        c.launchBoostTimer = std::max(0.f, c.launchBoostTimer - dt);
        c.boostSurgeTimer = std::max(0.f, c.boostSurgeTimer - dt);
        c.crashCooldown = std::max(0.f, c.crashCooldown - dt);
        if (c.brake > 0.1f) c.launchArc.eligible = false;
        if (c.brake > 0.1f) {
            c.launchBoostTimer = c.padBoostTimer = c.boostSurgeTimer = 0.f;
        }

        if (c.ai) driveAI(c, dt, false);

        // Step drift, mini-boost & nitro charging via pure mechanics module
        RaceMech::DriftStepOutput driftOut = RaceMech::stepDrift(
                c.drift, c.driftInput, c.steerInput, c.speed,
                c.brake > 0.1f, c.boosting, CAR_SPECS[c.spec].chargeRate, dt);
        c.boostCharge = clampf(c.boostCharge + driftOut.chargeGain, 0.f, 1.f);
        if (i == playerIdx && !c.finished) {
            if (c.drift.drifting && c.drift.duration >= 0.25f && !playerDriftCounted) {
                playerDriftCount++;
                playerDriftCounted = true;
            } else if (!c.drift.drifting) {
                playerDriftCounted = false;
            }
        }
        if (driftOut.triggeredMiniBoost) {
            c.boostSurgeTimer = std::max(c.boostSurgeTimer, 0.24f);
            if (i == playerIdx) {
                playerMiniBoostCount++;
                chaseCam.shake = std::max(chaseCam.shake, 0.06f);
                events |= EV_MINI_BOOST;
            }
        }

        integrate(c, dt, false, driftOut);
        c.wheelTravel += c.speed * dt;
        if (i == playerIdx && !c.finished) {
            const float spKmh = fabsf(c.speed) * 3.6f;
            if (spKmh > playerMaxSpeedKmh) playerMaxSpeedKmh = spKmh;
            if (c.lapDist > 2.f && track.length > 1.f) {
                const float curLapSec = (c.lapStart > 0.f) ? (raceTime - c.lapStart) : raceTime;
                playerSplits.recordProgress(c.s / track.length, curLapSec);
            }
        }

        if (c.boosting) {
            float drain = c.bigNitro ? 0.37f : 0.34f;
            c.boostCharge = std::max(0.f, c.boostCharge - dt * drain);
            c.boostTime += dt;
            if (c.boostCharge <= 0.f) {
                c.boosting = false;
                c.bigNitro = false;
                c.nitroLatchTimer = 0.f;
            }
        }

        // Boost-pad check (applies to both player and AI)
        int padIdx = RaceMech::checkBoostPadTrigger(
                c.s, c.lat, c.prevS, track.length, boostPads, c.padCooldown);
        if (padIdx >= 0 && c.brake <= 0.1f && c.speed > 0.f) {
            c.padBoostTimer = 1.25f;
            if (boostPads[size_t(padIdx)].ramp) c.launchArc.launch(c.speed);
            c.padCooldown = 1.0f;
            c.boostSurgeTimer = std::max(c.boostSurgeTimer, 0.26f);
            c.boostCharge = std::min(1.f, c.boostCharge + 0.10f);
            if (i == playerIdx) {
                events |= EV_PAD_BOOST;
                chaseCam.shake = std::max(chaseCam.shake, 0.10f);
            }
        }

        if (i == playerIdx && mode >= Challenge::DRIFT && !c.finished) {
            const int prior = challenge.gates;
            challenge.step(mode, dt, c.prevS, track.sDelta(c.prevS, c.s), track.length,
                    fabsf(c.lat) < track.def->halfWidth, c.drift.drifting, c.speed, c.drift.intensity);
            if (challenge.gates > prior) events |= EV_CHECKPOINT;
            if (challenge.done) {
                c.finished = true;
                c.finishTime = raceTime;
                playerFinished = true;
                finishTimer = 0.55f;
                events |= EV_FINISH;
            }
        }

        // lap detection: ordered sector checkpoints (Q1 -> Q2 -> Q3) + start/finish crossing.
        float prevWrapped = c.prevS, curWrapped = c.s;
        if (!c.finished && RaceMech::stepCheckpoints(c.checkpoints, prevWrapped, curWrapped, track.length, c.lapDist)) {
            c.lap++;
            float lapT = raceTime - c.lapStart;
            c.lastLap = lapT;
            if (c.bestLap <= 0.f || lapT < c.bestLap) c.bestLap = lapT;
            if (i == playerIdx) {
                playerLapTimesMs.push_back(int(std::lround(lapT * 1000.f)));
                playerSplits.commitLap(lapT);
                events |= EV_LAP;
            }
            c.lapStart = raceTime;
            c.lapDist = 0.f;
            if (c.lap >= totalLaps && !c.finished) {
                c.finished = true;
                c.finishTime = raceTime;
                if (i == playerIdx) {
                    playerFinished = true;
                    finishTimer = 1.25f;
                    events |= EV_FINISH;
                    // Celebratory finish-line spark burst
                    for (int k = 0; k < 24; k++) {
                        float ang = (float(k) / 24.f) * 2.f * PI;
                        uint32_t colHex = (k % 3 == 0) ? 0xFFDF40 : ((k % 3 == 1) ? 0x00F0FF : 0xFF38C4);
                        spawnParticle(PT_SPARK, c.x, 0.9f, c.z,
                                      cosf(ang) * effectsRng.range(5.f, 11.f),
                                      effectsRng.range(4.5f, 9.5f),
                                      sinf(ang) * effectsRng.range(5.f, 11.f),
                                      effectsRng.range(0.55f, 1.05f), effectsRng.range(0.18f, 0.30f), colHex);
                    }
                    LOGI("player finished P%d time %.2f best %.2f maxKmh=%.0f drifts=%d",
                         c.position, c.finishTime, c.bestLap, playerMaxSpeedKmh, playerDriftCount);
                }
            }
        }
        // accumulate distance travelled along the centreline (for lap scoring)
        c.lapDist += fabsf(track.sDelta(prevWrapped, curWrapped));
        c.prevS = c.s;
        c.progress += track.sDelta(prevWrapped, curWrapped);
    }
    updatePositions();
    if (playerFinished && finalRanks[0] == 0) {
        for (int i = 0; i < NUM_CARS; i++) finalRanks[i] = cars[i].position;
    }
    // rubber-band AI a touch toward the player
    if (!playerFinished) {
        Car& p = cars[playerIdx];
        for (int i = 1; i < NUM_CARS; i++) {
            if (cars[i].out || cars[i].finished) continue;
            float gap = p.progress - cars[i].progress;
            float base = 0.93f + 0.025f * i + 0.065f * (difficulty - 1);
            cars[i].pace = base + clampf(gap * 0.00018f, -0.04f, 0.05f);
        }
    }
}

void Game::eliminateLast() {
    updatePositions();
    int worst = -1, active = 0;
    for (int i = 0; i < NUM_CARS; i++) {
        if (cars[i].out || cars[i].finished) continue;
        active++;
        if (worst < 0 || cars[i].position > cars[worst].position) worst = i;
    }
    if (active <= 1) return;
    cars[worst].position = active;
    cars[worst].out = true;
    updatePositions();
    if (worst == playerIdx || active == 2) {
        Car& p = cars[playerIdx];
        p.finished = true;
        p.finishTime = raceTime;
        playerFinished = true;
        for (int i = 0; i < NUM_CARS; i++) finalRanks[i] = cars[i].position;
        events |= EV_FINISH;
        state = ST_RESULT;
    }
}

void Game::updatePositions() {
    RaceMech::RaceRankEntry entries[NUM_CARS];
    int positions[NUM_CARS]{};
    for (int i = 0; i < NUM_CARS; i++) {
        entries[i] = { i, cars[i].out, cars[i].finished, cars[i].finishTime, cars[i].progress };
    }
    RaceMech::computeRaceRankings(entries, NUM_CARS, positions);
    for (int i = 0; i < NUM_CARS; i++) {
        if (positions[i] > 0) cars[i].position = positions[i];
    }
}

void Game::integrate(Car& c, float dt, bool attract, const RaceMech::DriftStepOutput& driftOut) {
    const float halfW = track.def->halfWidth;
    bool off = fabsf(c.lat) > halfW - 0.15f;
    if (off != c.offTrack) {
        c.offTrack = off;
        if (!c.ai && off) events |= EV_OFFTRACK;
    }
    // Smooth curb/shoulder grip transition (no sudden snap when riding road edges)
    float surfaceGrip = RaceMech::computeSurfaceGrip(track.def->gripMul * (weather == 2 ? 0.94f : 1.f), fabsf(c.lat), halfW, handling);
    c.dynamics.step(dt, c.speed, c.steerInput, c.throttle, c.brake, surfaceGrip,
                    halfW - fabsf(c.lat), CAR_SPECS[c.spec].drive == DRV_EV);
    surfaceGrip = c.dynamics.grip;
    if (c.launchArc.height > 0.f) surfaceGrip *= 0.72f;

    // --- steering rack & yaw rate (instant press, asymmetric cross-over, speed-decayed yaw) ---
    const float sens = c.ai ? 1.0f : steerSensitivity.load();
    const RaceMech::SteerYawResult steerRes = RaceMech::stepSteerAndYaw(
            c.steer, c.yawRate, c.steerInput, c.speed, surfaceGrip, sens,
            c.drift, driftOut, dt, handling);
    c.steer = steerRes.steer;
    c.yawRate = steerRes.yawRate;
    c.wheelSteer = steerRes.wheelSteerAngle;

    // --- drivetrain (punchy launch/mid torque, decisive brake, reverse gear, explosive boost) ---
    const CarSpec& sp = CAR_SPECS[c.spec];
    const bool hasMini = c.drift.miniBoostTimer > 0.f;
    const bool hasPad = c.padBoostTimer > 0.f;
    const bool hasLaunch = c.launchBoostTimer > 0.f;
    c.prevSpeed = c.speed;
    const bool stopped = !c.ai && RaceMech::waitingForReverse(c.speed, c.brake, c.reverseHold, dt);
    c.speed = stopped ? 0.f : RaceMech::stepLongitudinalSpeed(
            c.speed, c.throttle, c.brake, int(sp.drive),
            sp.power, sp.topSpeed, sp.brakeG, sp.boostMul,
            c.pace, surfaceGrip,
            c.boosting, c.bigNitro, c.boostSurgeTimer,
            hasMini, hasPad, driftOut.dragPenalty, dt, handling, hasLaunch);
    c.speed += (c.throttle * (c.dynamics.torque - 1.f) * CAR_SPECS[c.spec].power
            - c.brake * CAR_SPECS[c.spec].brakeG * (1.f - c.dynamics.brakeFactor)) * dt;

    // --- arcade lateral grip & world velocity ---
    float vLat = c.vx * cosf(c.heading) - c.vz * sinf(c.heading);
    vLat = RaceMech::stepLateralVelocity(vLat, c.speed, surfaceGrip * sp.grip, c.drift, driftOut, dt, handling);
    c.heading += c.yawRate * dt;

    const float fx = sinf(c.heading), fz = cosf(c.heading);
    const float lx = cosf(c.heading), lz = -sinf(c.heading);
    c.vx = fx * c.speed + lx * vLat;
    c.vz = fz * c.speed + lz * vLat;
    c.x += c.vx * dt;
    c.z += c.vz * dt;

    const float slipAngle = atan2f(vLat, fabsf(c.speed) + 1.5f);
    c.slip = clampf(std::max(fabsf(slipAngle) * 2.8f, c.drift.intensity), 0.f, 1.f);

    // --- project onto track & arcade wall collision (no bounce-fly, no wall-stick) ---
    track.project(c.x, c.z, c.seg, c.s, c.lat, c.seg);
    const float wallLimit = halfW + 1.55f;
    const SplinePt& segPt = track.pts[c.seg];
    if (!c.ai && !c.finished && !attract) {
        c.wrongWay = RaceMech::stepWrongWay(c.wrongWayTimer, c.heading, segPt.tx, segPt.tz, c.speed, dt);
    } else {
        c.wrongWay = false;
        c.wrongWayTimer = 0.f;
    }
    const RaceMech::WallCollisionResult wall = RaceMech::resolveWallCollision(
            c.x, c.z, c.vx, c.vz, c.speed, c.heading, c.yawRate, c.lat,
            wallLimit, segPt.nx, segPt.nz, segPt.tx, segPt.tz, dt, handling);
    if (wall.hit) {
        c.x = wall.x; c.z = wall.z;
        c.vx = wall.vx; c.vz = wall.vz;
        c.speed = wall.speed;
        c.heading = wall.heading;
        c.yawRate = wall.yawRate;
        c.lat = wall.lat;
        if (wall.hardHit && c.drift.drifting) {
            c.drift.drifting = false;
            c.drift.dir = 0;
            c.drift.duration = 0.f;
        }
        const float sign = c.lat > 0.f ? 1.f : -1.f;
        if (!attract && wall.impactSpeed > 1.8f) {
            float sx = c.x + segPt.nx * sign * 0.95f;
            float sz = c.z + segPt.nz * sign * 0.95f;
            int sparkCount = !c.ai ? (wall.impactSpeed > 6.f ? 18 : 10) : 5;
            spawnWallSparks(sx, 0.45f, sz, segPt.nx * sign, segPt.nz * sign, c.vx, c.vz, sparkCount);
        }
        if (wall.impactSpeed > 2.8f && !c.ai && c.crashCooldown <= 0.f) {
            c.crashCooldown = 0.22f;
            if (wall.hardHit) events |= EV_HARD_HIT;
            c.crashFlash = clampf(wall.impactSpeed * 0.09f, 0.25f, 0.95f);
            events |= EV_CRASH;
        }
    }

    if (wall.hit) c.launchArc.eligible = false;
    const bool landed = c.launchArc.step(dt, c.brake > 0.1f || wall.hit);
    if (landed && !c.ai) {
        c.drift.miniBoostTimer = std::max(c.drift.miniBoostTimer, 0.58f);
        c.boostSurgeTimer = std::max(c.boostSurgeTimer, 0.16f);
        events |= EV_LANDING;
    }

    // --- car-to-car collisions ---
    if (!attract) {
        for (int j = 0; j < NUM_CARS; j++) {
            if (j == (&c - &cars[0]) || cars[j].out) continue;
            Car& o = cars[j];
            float dx = o.x - c.x, dz = o.z - c.z;
            float d2 = dx * dx + dz * dz;
            float minD = 2.35f;
            if (d2 < minD * minD && d2 > 1e-4f) {
                float d = sqrtf(d2);
                float nx = dx / d, nz = dz / d;
                float overlap = minD - d;
                c.x -= nx * overlap * 0.5f; c.z -= nz * overlap * 0.5f;
                o.x += nx * overlap * 0.5f; o.z += nz * overlap * 0.5f;
                float rel = (o.vx - c.vx) * nx + (o.vz - c.vz) * nz;
                if (rel < 0.f) {
                    c.vx += nx * rel * 0.42f; c.vz += nz * rel * 0.42f;
                    o.vx -= nx * rel * 0.42f; o.vz -= nz * rel * 0.42f;
                    c.speed *= 0.98f; o.speed *= 0.98f;
                    if ((&c == &cars[playerIdx] || j == playerIdx) && fabsf(rel) > 2.2f) {
                        spawnWallSparks((c.x + o.x) * 0.5f, 0.5f, (c.z + o.z) * 0.5f, nx, nz, c.vx, c.vz, 9);
                        chaseCam.shake = std::max(chaseCam.shake, clampf(fabsf(rel) * 0.018f, 0.06f, 0.18f));
                        if (!c.ai) events |= EV_CRASH;
                    }
                }
            }
        }
    }

    // Recompute signed forward speed consistently after car-to-car collisions (preserve wall tangent speed)
    if (!wall.hit) {
        const float nfx = sinf(c.heading), nfz = cosf(c.heading);
        const float projSpeed = c.vx * nfx + c.vz * nfz;
        if (c.speed >= -0.05f && projSpeed < 0.f) {
            c.speed = 0.f;
        } else {
            c.speed = clampf(projSpeed, -handling.maxReverseSpeed, sp.topSpeed * c.pace * handling.maxSpeedMulCap);
        }
    }

    // --- visual chassis suspension sync (smooth curb settle, outward body roll, pitch dive/squat) ---
    const float curbSink = (fabsf(c.lat) > halfW - 0.15f)
            ? -0.015f * clampf((fabsf(c.lat) - (halfW - 0.15f)) / 1.0f, 0.f, 1.f)
            : 0.f;
    // Terrain sits 6 cm below the road. Follow the actual rendered plane.
    const float targetVisY = curbSink + smoothstepf(halfW + 1.f, halfW + 6.f, fabsf(c.lat))
                                       * groundY(c.x, c.z);
    c.visY = lerpf(c.visY, targetVisY, 1.f - expf(-dt * 16.f));

    // Outward roll: +rotZ leans roof toward -X (right) when turning left (+yaw / +steer / +drift.angle)
    const float speedWeight = clampf(fabsf(c.speed) / 16.f, 0.f, 1.f);
    const float targetRoll = clampf(
            (c.yawRate * 0.042f + c.steer * 0.028f + c.drift.angle * 0.16f) * speedWeight,
            -0.16f, 0.16f);
    c.bodyRoll = lerpf(c.bodyRoll, targetRoll, 1.f - expf(-dt * 12.5f));

    const float longAccel = (c.speed - c.prevSpeed) / std::max(dt, 1e-4f);
    const float targetPitch = clampf(-longAccel * 0.0014f - (c.dynamics.absActive ? 0.006f : 0.f), -0.034f, 0.036f);
    c.bodyPitch = lerpf(c.bodyPitch, targetPitch, 1.f - expf(-dt * 10.f));

    // --- gear / rpm for HUD and audio (supports reverse gear 0 = "倒挡") ---
    const CarSpec& gsp = CAR_SPECS[c.spec];
    const float kmh = fabsf(c.speed) * 3.6f;
    const float topKmh = gsp.topSpeed * 3.6f;
    if (c.speed < -0.5f) {
        c.gear = 0;
        c.rpm = clampf(0.18f + 0.65f * (fabsf(c.speed) / handling.maxReverseSpeed), 0.15f, 0.85f);
    } else if (gsp.drive == DRV_EV) {
        c.gear = 1;
        c.rpm = clampf(0.08f + 0.88f * (kmh / topKmh), 0.05f, 0.99f);
    } else {
        int gears = (gsp.drive == DRV_PETROL) ? 6 : 5;
        float band = topKmh / float(gears);
        const int wantedGear = clampf(int(kmh / band) + 1, 1, gears);
        if (wantedGear != c.gear) { c.gear = wantedGear; c.dynamics.shift = 0.13f; }
        float gearMin = (c.gear - 1) * band, gearMax = c.gear * band;
        c.rpm = clampf(0.20f + 0.75f * (kmh - gearMin) / (gearMax - gearMin + 1e-3f), 0.15f, 0.99f);
    }
}

void Game::driveAI(Car& c, float dt, bool attract) {
    const float halfW = track.def->halfWidth;
    const float absSpeed = fabsf(c.speed);
    const float steerLook = 7.5f + absSpeed * 0.36f;
    const float brakeLook = 14.f + absSpeed * 0.62f;
    const SplinePt ahead = track.sample(c.s + steerLook);
    const SplinePt farAhead = track.sample(c.s + brakeLook);
    const SplinePt midAhead = track.sample(c.s + (steerLook + brakeLook) * 0.5f);
    const SplinePt behind = track.sample(c.s - 28.f);

    // Peak upcoming curvature across entry & apex so AI slows/drifts BEFORE the hairpin
    const float curvNear = ahead.curvature;
    const float peakCurv = std::max({ fabsf(curvNear), fabsf(midAhead.curvature), fabsf(farAhead.curvature) });
    const float signedPeakCurv = (fabsf(farAhead.curvature) > fabsf(curvNear)) ? farAhead.curvature : curvNear;

    // Racing line: bias toward the inside of upcoming corner (extra inside margin when drifting)
    const float insideBias = c.aiDrifting ? 0.85f : 0.68f;
    const float inside = clampf(-signedPeakCurv * 58.f, -1.f, 1.f) * std::max(1.2f, halfW - 1.8f);
    float targetLat = inside * insideBias + c.lineOffset * (c.aiDrifting ? 0.35f : 0.85f);

    // Avoid cars directly ahead
    bool crowdedAhead = false;
    for (int j = 0; j < NUM_CARS; j++) {
        if (j == (&c - &cars[0]) || cars[j].out) continue;
        Car& o = cars[j];
        float ds = track.sDelta(c.s, o.s);
        if (ds > 0.5f && ds < 15.f && fabsf(o.lat - c.lat) < 2.35f) {
            float side = (c.lat > o.lat) ? 1.f : -1.f;
            if (fabsf(c.lat) > halfW - 2.2f) side = -side;
            targetLat = o.lat + side * 2.5f;
            if (ds < 6.5f) crowdedAhead = true;
        }
    }
    targetLat = clampf(targetLat, -(halfW - 1.3f), halfW - 1.3f);
    c.aiTargetLat = lerpf(c.aiTargetLat, targetLat, 1.f - expf(-dt * 3.8f));

    // Pure pursuit aim at look-ahead point + edge repulsion keep-out
    float tx = ahead.x + ahead.nx * c.aiTargetLat;
    float tz = ahead.z + ahead.nz * c.aiTargetLat;
    float desired = atan2f(tx - c.x, tz - c.z);
    float diff = RaceMech::wrapPi(desired - c.heading);
    float edgePush = 0.f;
    const float edgeSafe = halfW - 1.25f;
    if (fabsf(c.lat) > edgeSafe) {
        const float exc = fabsf(c.lat) - edgeSafe;
        // (nx, nz) = (-tz, tx) is the right normal: lat > 0 is right edge -> push left (+yaw steer)
        edgePush = (c.lat > 0.f ? 1.f : -1.f) * clampf(exc * 0.45f, 0.f, 0.70f);
    }
    c.steerInput = clampf(diff * 2.25f + edgePush, -1.f, 1.f);

    // Corner speed target matched to new high-grip & drift physics
    const float maxLatAccel = ((c.aiDrifting || peakCurv > 0.0125f) ? 38.f : 26.f) * c.skill;
    const float kAbs = peakCurv + 1e-5f;
    const float grip = track.def->gripMul * (weather == 2 ? 0.94f : 1.f);
    float cornerSpeed = sqrtf(maxLatAccel * grip / kAbs);
    cornerSpeed = std::min(cornerSpeed, CAR_SPECS[c.spec].topSpeed * c.pace * 1.04f);
    if (attract) cornerSpeed = 22.f;

    c.throttle = crowdedAhead ? 0.72f : 1.f;
    c.brake = 0.f;
    // Never brake into reverse gear; only brake smoothly when arriving too hot for a hairpin
    if (c.speed > std::max(16.f, cornerSpeed * 1.12f)) {
        c.brake = clampf((c.speed - cornerSpeed) * 0.14f, 0.f, 0.85f);
        c.throttle = 0.f;
    }
    // Recovery safety if AI ever gets bumped near standstill
    if (c.speed < 6.f) {
        c.brake = 0.f;
        c.throttle = 1.f;
    }

    // Hysteretic AI drift: enter on corners, release cleanly on exit to bank mini-boost!
    const bool roomOutside = fabsf(c.lat) < halfW - 0.65f;
    if (attract || c.brake > 0.12f || c.speed < 16.f) {
        c.aiDrifting = false;
    } else if (c.aiDrifting) {
        if (peakCurv < 0.0075f || c.drift.duration > 1.8f || !roomOutside) {
            c.aiDrifting = false;
        }
    } else {
        if (peakCurv > 0.0125f && fabsf(c.steerInput) > 0.18f && c.speed > 20.f && roomOutside) {
            c.aiDrifting = true;
        }
    }
    c.driftInput = c.aiDrifting;

    // AI nitro: probabilistic trigger on corner-exit straights
    if (!attract) {
        if (!c.boosting && RaceMech::shouldAiTriggerBoost(
                fabsf(behind.curvature), peakCurv, c.speed, c.boostCharge, rng.f01(), dt)) {
            c.boosting = true;
            c.bigNitro = (c.boostCharge >= 0.85f);
            c.nitroLatchTimer = c.bigNitro ? 2.1f : 1.35f;
            c.boostSurgeTimer = c.bigNitro ? 0.36f : 0.22f;
        }
        if (c.boosting) {
            c.nitroLatchTimer = std::max(0.f, c.nitroLatchTimer - dt);
            if (peakCurv > 0.015f || c.boostCharge <= 0.02f || c.nitroLatchTimer <= 0.f) {
                c.boosting = false;
                c.bigNitro = false;
                c.nitroLatchTimer = 0.f;
            }
        }
    }
}
