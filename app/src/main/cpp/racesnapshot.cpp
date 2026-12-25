#include "game.h"
#include "racesnapshot.h"

namespace {
float speedKmh(const Game& g) {
    return fabsf(g.cars[g.playerIdx].speed) * 3.6f;
}

int gear(const Game& g) {
    return g.cars[g.playerIdx].gear;
}

float rpm(const Game& g) {
    return g.cars[g.playerIdx].rpm;
}

int position(const Game& g) {
    return g.finalRanks[0] > 0 ? g.finalRanks[0] : g.cars[g.playerIdx].position;
}

int totalCars(const Game& g) {
    if (Challenge::solo(g.mode)) return 1;
    int n = 0; for (int i = 0; i < Game::NUM_CARS; i++) if (!g.cars[i].out) n++; return n;
}

int lap(const Game& g) {
    return std::min(g.cars[g.playerIdx].lap + 1, g.totalLaps);
}

int totalLaps(const Game& g) {
    return g.totalLaps;
}

int lapTimeMs(const Game& g) {
    const Car& player = g.cars[g.playerIdx];
    const float elapsed = player.finished ? player.finishTime : g.raceTime;
    const float t = g.countdown > 0.f ? 0.f : elapsed - player.lapStart;
    return int(std::lround(std::max(0.f, t) * 1000.f));
}

int bestLapMs(const Game& g) {
    float b = g.cars[g.playerIdx].bestLap; return int(std::lround(b * 1000.f));
}

int lastLapMs(const Game& g) {
    float b = g.cars[g.playerIdx].lastLap; return int(std::lround(b * 1000.f));
}

int raceTimeMs(const Game& g) {
    // The simulation keeps running during the finish celebration.
    const Car& player = g.cars[g.playerIdx];
    const float elapsed = player.finished ? player.finishTime : g.raceTime;
    return int(std::lround(std::max(0.f, elapsed) * 1000.f));
}

float countdown(const Game& g) {
    return g.countdown;
}

float boost(const Game& g) {
    return g.cars[g.playerIdx].boostCharge;
}

int mode(const Game& g) {
    return g.mode;
}

float driftIntensity(const Game& g) {
    const Car& pl = g.cars[g.playerIdx];
    return pl.drift.drifting ? pl.drift.intensity : 0.f;
}

int boostState(const Game& g) {
    const Car& pl = g.cars[g.playerIdx];
    int bits = 0;
    if (pl.drift.drifting) bits |= 1;
    if (pl.drift.miniBoostTimer > 0.f) bits |= 2;
    if (pl.boosting && pl.bigNitro) bits |= 4;
    else if (pl.boosting) bits |= 8;
    if (pl.padBoostTimer > 0.f) bits |= 16;
    if (pl.launchBoostTimer > 0.f) bits |= 32;
    if (pl.wrongWay) bits |= 64;
    if (g.playerFinished && g.state == ST_PLAYING) bits |= 128;
    return bits;
}

float playerSteer(const Game& g) {
    // Return UI sign convention: left = -1, right = +1 (negate car heading +left steer)
    return clampf(-g.observedSteer.load(), -1.f, 1.f);
}

int lapDeltaMs(const Game& g) {
    if (g.playerFinished || g.countdown > 0.f || g.track.length <= 1.f) return RaceMech::LapSplitTracker::NO_DELTA;
    const Car& pl = g.cars[g.playerIdx];
    if (pl.lapDist < 8.f) return RaceMech::LapSplitTracker::NO_DELTA;
    const float curLapSec = (pl.lapStart > 0.f) ? (g.raceTime - pl.lapStart) : g.raceTime;
    return g.playerSplits.computeDeltaMs(pl.s / g.track.length, curLapSec, g.storedBestLapMs);
}

float fps(const Game& g) {
    return g.fpsSmooth;
}
}

RaceSnapshot captureRaceSnapshot(const Game& g) {
    return {float(int(g.state)),
            float(speedKmh(g)),
            float(gear(g)),
            float(rpm(g)),
            float(position(g)),
            float(totalCars(g)),
            float(lap(g)),
            float(totalLaps(g)),
            float(lapTimeMs(g)),
            float(bestLapMs(g)),
            float(lastLapMs(g)),
            float(raceTimeMs(g)),
            float(countdown(g)),
            float(boost(g)),
            float(mode(g)),
            float(driftIntensity(g)),
            float(boostState(g)),
            float(playerSteer(g)),
            float(lapDeltaMs(g)),
            float(fps(g)), g.challenge.remaining, float(int(g.challenge.score)), float(g.challenge.gates)};
}
