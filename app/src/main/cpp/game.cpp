#include "game.h"

void Game::init() {
    r.init();
    showroomBuiltQuality = -1;
    popups.reserve(16);
    buildTrack(0);
    setupGrid();
    state = ST_MENU;
    ready.store(true); // safe for the UI poll thread now
    LOGI("engine init, track length %.0f m, boostPads=%zu", track.length, boostPads.size());
}

void Game::buildTrack(int idx) {
    idx = CarCustom::clampInt(idx, 0, TRACK_COUNT - 1);
    trackIdx = idx;
    track.build(TRACK_DEFS[idx]);
    // Build deterministic boost pads on straight exits after corners (6 pads on Arena track)
    std::vector<RaceMech::TrackSample> samples;
    samples.reserve(track.pts.size());
    for (const auto& p : track.pts) {
        samples.push_back({ p.x, p.z, p.tx, p.tz, p.nx, p.nz, p.dist, p.curvature });
    }
    boostPads = RaceMech::placeBoostPads(samples, track.length, track.def->halfWidth, track.def->boostPadCount);
    envTime = track.def->environmentTime;
    r.fogColor = col(track.def->fogRgb);
    r.fogStart = track.def->fogStart;
    r.fogEnd = track.def->fogEnd;
    clearPools();
    buildStaticWorld();
}

void Game::start(int m, int t, int difficultyLevel, int weatherChoice) { raceStep.reset();
    renderQuality.reset(qualityTier);
    events.store(0);
    mode = std::clamp(m, 0, Challenge::SPRINT);
    difficulty = std::clamp(difficultyLevel, 0, 2);
    finalRanks.fill(0);
    t = CarCustom::clampInt(t, 0, TRACK_COUNT - 1);
    if (t != trackIdx || staticMesh.empty()) buildTrack(t);
    controls.store(0);
    menuLaunching = false;
    menuLaunchT = 0.f;
    weather = weatherChoice < 0 ? 1 : std::clamp(weatherChoice, 0, 2);
    challenge = Challenge::Run(mode, trackIdx);
    totalLaps = mode >= Challenge::DRIFT || mode == MODE_ELIM ? 99 : 3;
    raceTime = 0; countdown = 3.0f; lastCountdownInt = 4; elimTimer = 15.f;
    finishTimer = 0; playerFinished = false; raceBestLap = 0;
    playerSplits.resetAll();
    playerMaxSpeedKmh = 0.f;
    playerDriftCount = 0;
    playerDriftCounted = false;
    playerMiniBoostCount = 0;
    playerLaunchGrade = 0;
    playerLapTimesMs.clear();
    popups.clear();
    clearPools();
    setupGrid();
    state = ST_PLAYING;
    camOrbit = 0;
    RaceMech::resetChaseCamera(chaseCam, cars[playerIdx].heading);
    updateCamera(0.f, true);
    LOGI("start mode=%d track=%d len=%.0f pads=%zu", m, t, track.length, boostPads.size());
}

void Game::pause() { raceStep.reset(); controls.store(0); if (state == ST_PLAYING) state = ST_PAUSED; }

void Game::resume() { raceStep.reset(); controls.store(0); if (state == ST_PAUSED) state = ST_PLAYING; }

void Game::toMenu() { raceStep.reset();
    controls.store(0);
    menuLaunching = false;
    menuLaunchT = 0.f;
    wsFov = 42.f;
    wsYaw = Workshop::MENU_YAW;
    wsPitch = Workshop::MENU_PITCH;
    wsDist = Workshop::MENU_DIST;
    wsTgtX = 0.f; wsTgtY = Workshop::MENU_TARGET_Y; wsTgtZ = 0.f;
    wsProjShiftX = Workshop::MENU_PROJ_SHIFT_X;
    wsUseTargetCam = false;
    wsInteract = {};
    state = ST_MENU;
    setupGrid();
}

void Game::beginRaceTransition() {
    if (state != ST_MENU) return;
    menuLaunching = true;
    menuLaunchT = 0.f;
}

void Game::menuCameraNudge(int trackIndex) {
    if (state != ST_MENU || menuLaunching) return;
    // Subtle hero angle nudge when user picks different tracks on the live 3D menu
        wsTargetYaw = TRACK_DEFS[CarCustom::clampInt(trackIndex, 0, TRACK_COUNT - 1)].menuYaw;
    wsTargetPitch = Workshop::MENU_PITCH;
    wsTargetDist = Workshop::MENU_DIST;
    wsTargetX = 0.f; wsTargetY = Workshop::MENU_TARGET_Y; wsTargetZ = 0.f;
    wsUseTargetCam = true;
    wsAutoDelay = 2.6f;
}

void Game::enterWorkshop() {
    controls.store(0);
    menuLaunching = false;
    menuLaunchT = 0.f;
    state = ST_WORKSHOP;
    // Smooth camera glide from current live menu pose into workshop hero pose (zero snap!)
    const Workshop::FocusPreset fp = Workshop::focusPreset(0);
    wsTargetYaw = fp.yaw;
    wsTargetPitch = fp.pitch;
    wsTargetDist = fp.dist;
    wsTargetX = fp.tgtX;
    wsTargetY = fp.tgtY;
    wsTargetZ = fp.tgtZ;
    wsUseTargetCam = true;
    wsAutoDelay = 3.5f;
    wsShowExhaust = false;
    wsInteract = {};
}

void Game::exitWorkshop() {
    wsShowExhaust = false;
    wsInteract = {};
    if (state == ST_WORKSHOP) {
        state = ST_MENU;
        // Smooth camera glide back out to menu showcase framing (zero snap!)
        wsTargetYaw = Workshop::MENU_YAW;
        wsTargetPitch = Workshop::MENU_PITCH;
        wsTargetDist = Workshop::MENU_DIST;
        wsTargetX = 0.f;
        wsTargetY = Workshop::MENU_TARGET_Y;
        wsTargetZ = 0.f;
        wsUseTargetCam = true;
        wsAutoDelay = 2.0f;
        setupGrid();
    }
}

void Game::workshopDrag(float dxRad, float dyRad) {
    if (!std::isfinite(dxRad) || !std::isfinite(dyRad)) return;
    wsYaw += dxRad;
    wsPitch = clampf(wsPitch + dyRad, Workshop::MIN_PITCH, Workshop::MAX_PITCH);
    wsUseTargetCam = false;
    wsAutoDelay = 4.0f;
}

void Game::workshopZoom(float delta) {
    if (!std::isfinite(delta)) return;
    wsDist = clampf(wsDist + delta, Workshop::MIN_DIST, Workshop::MAX_DIST);
    wsUseTargetCam = false;
    wsAutoDelay = std::max(wsAutoDelay, 2.0f);
}

void Game::workshopInteract(bool doors, bool hood, bool trunk, bool lights) {
    wsInteract.doorsOpen = doors;
    wsInteract.hoodOpen = hood;
    wsInteract.trunkOpen = trunk;
    wsInteract.lightsOn = lights;
    wsAutoDelay = std::max(wsAutoDelay, 3.0f);
}

void Game::setQualityTier(int tier) {
    qualityTier = CarCustom::clampInt(tier, 0, CarCustom::QUALITY_COUNT - 1);
    if (renderQuality.requested != qualityTier) renderQuality.reset(qualityTier);
}

void Game::workshopFocus(int tabIndex) {
    const Workshop::FocusPreset fp = Workshop::focusPreset(tabIndex);
    wsTargetYaw = fp.yaw;
    wsTargetPitch = fp.pitch;
    wsTargetDist = fp.dist;
    wsTargetX = fp.tgtX;
    wsTargetY = fp.tgtY;
    wsTargetZ = fp.tgtZ;
    wsUseTargetCam = true;
    wsAutoDelay = 3.5f;
}

void Game::workshopPartFeedback(int category) {
    wsSwapBounce = 1.0f;
    wsSwapFlash = 0.001f;
    wsSwapTab = category;
    if (category == 3) wsSpoilerPop = 0.78f;
    else if (category == 4) wsWheelPop = 0.80f;
    wsAutoDelay = std::max(wsAutoDelay, 2.5f);
}

void Game::setPlayerCustom(const CarCustom::Config& cfg) {
    playerCustom = CarCustom::sanitize(cfg);
    cars[playerIdx].paint = col(playerCustom.paintRgb);
}

void Game::setPlateTexture(const uint8_t* rgba, int w, int h) {
    if (!rgba || w <= 0 || h <= 0 || w > 1024 || h > 512) return;
    plateRgba.assign(rgba, rgba + size_t(w) * size_t(h) * 4);
    plateW = w;
    plateH = h;
    plateTexDirty = true;
}

int Game::consumeEvents() { return events.exchange(0); }

void Game::update(float dt) {
    time += dt;
    for (size_t i = 0; i < popups.size();) {
        popups[i].t += dt;
        if (popups[i].t >= popups[i].life) popups.erase(popups.begin() + i); else i++;
    }
    for (auto& c : cars) c.crashFlash = std::max(0.f, c.crashFlash - dt * 2.5f);
    camShake = std::max(0.f, camShake - dt * 3.f);

    if (state == ST_WORKSHOP) { updateWorkshop(dt); return; }
    if (state == ST_PAUSED || state == ST_RESULT) { updateCamera(dt, true); return; }
    updatePools(dt);
    if (state == ST_MENU) { updateMenu(dt); return; }
    raceStep.advance(dt, handling.fixedDt, handling.maxSubsteps, [this](float step) {
        if (state == ST_PLAYING) updateRace(step);
    });
    if (countdown <= 0.f) {
        for (int i = 0; i < NUM_CARS; i++) {
            if (!cars[i].out) emitCarParticles(cars[i], i == playerIdx, dt);
        }
    }
    updateCamera(dt, false);
}
