#include "game.h"

// GL-thread entry points. CPU race state survives EGL context replacement.
void Game::onSurfaceCreated() {
    firstFrameRendered.store(false);
    raceStep.reset();
    if (!ready.load()) {
        init();
    } else {
        r.init();
        staticMeshDirty = true;
        showroomBuiltQuality = -1;
        appliedAnisoTier = -1;
    }
    carAsset.load(assetMgr);
    if (!plateRgba.empty()) plateTexDirty = true;
}

void Game::frame(float dt) {
    if (dt > 0.0005f && dt < 0.25f) {
        float instFps = 1.f / dt;
        fpsSmooth = fpsSmooth * 0.90f + instFps * 0.10f;
    }
    if (!std::isfinite(dt) || dt < 0.f) dt = 0.f;
    renderQuality.update(qualityTier, state == ST_PLAYING || state == ST_PAUSED, state == ST_PAUSED ? 0.f : dt);
    if (dt > 0.05f) dt = 0.05f;
    update(dt);
    observedHeading.store(cars[playerIdx].heading);
    observedSteer.store(cars[playerIdx].steer);
    render();
}
