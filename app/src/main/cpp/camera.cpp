#include "game.h"

void Game::updateShowroomCamera(float dt, bool inWorkshop) {
    const float k = 1.f - expf(-dt * 6.0f);
    if (wsSwapBounce > 0.f) {
        wsSwapBounce = std::max(0.f, wsSwapBounce - dt * 2.9f);
    }
    if (wsSwapFlash > 0.f) {
        wsSwapFlash += dt * 2.15f;
        if (wsSwapFlash >= 1.f) wsSwapFlash = 0.f;
    }
    wsSpoilerPop += (1.f - wsSpoilerPop) * (1.f - expf(-dt * 12.f));
    wsWheelPop += (1.f - wsWheelPop) * (1.f - expf(-dt * 12.f));

    if (!inWorkshop && menuLaunching) {
        // Dramatic push-in launch transition toward vehicle nose before entering race grid
        menuLaunchT = std::min(1.f, menuLaunchT + dt * 2.35f);
        const float e = menuLaunchT * menuLaunchT * (3.f - 2.f * menuLaunchT);
        float diff = 0.28f - wsYaw;
        while (diff > PI) diff -= 2.f * PI;
        while (diff < -PI) diff += 2.f * PI;
        wsYaw += diff * (1.f - expf(-dt * 7.5f));
        wsPitch = lerpf(wsPitch, 0.085f, k * 1.4f);
        wsDist = lerpf(wsDist, 2.35f, e * 0.45f + k * 0.6f);
        wsTgtX = lerpf(wsTgtX, 0.f, k);
        wsTgtY = lerpf(wsTgtY, 0.56f, k);
        wsTgtZ = lerpf(wsTgtZ, 1.05f, k);
        wsFov = lerpf(wsFov, 57.f, e * 0.55f + k * 0.35f);
        wsProjShiftX = lerpf(wsProjShiftX, 0.f, k * 1.6f);
        return;
    }

    const float targetShiftX = inWorkshop ? 0.f : Workshop::MENU_PROJ_SHIFT_X;
    wsProjShiftX = lerpf(wsProjShiftX, targetShiftX, k);
    wsFov = lerpf(wsFov, inWorkshop ? 42.f : 40.f, k);
    if (wsUseTargetCam) {
        float diff = wsTargetYaw - wsYaw;
        while (diff > PI) diff -= 2.f * PI;
        while (diff < -PI) diff += 2.f * PI;
        wsYaw += diff * k;
        wsPitch = lerpf(wsPitch, wsTargetPitch, k);
        wsDist = lerpf(wsDist, wsTargetDist, k);
        wsTgtX = lerpf(wsTgtX, wsTargetX, k);
        wsTgtY = lerpf(wsTgtY, wsTargetY, k);
        wsTgtZ = lerpf(wsTgtZ, wsTargetZ, k);
        if (fabsf(diff) < 0.015f && fabsf(wsPitch - wsTargetPitch) < 0.008f
            && fabsf(wsDist - wsTargetDist) < 0.03f
            && fabsf(wsTgtZ - wsTargetZ) < 0.02f) {
            wsUseTargetCam = false;
        }
    } else if (wsAutoDelay > 0.f) {
        wsAutoDelay = std::max(0.f, wsAutoDelay - dt);
    } else {
        wsYaw += dt * (inWorkshop ? Workshop::AUTO_ORBIT_SPEED : Workshop::MENU_ORBIT_SPEED);
        if (!inWorkshop) {
            // Keep menu showcase target gently centered while orbiting
            wsPitch = lerpf(wsPitch, Workshop::MENU_PITCH, dt * 1.5f);
            wsDist = lerpf(wsDist, Workshop::MENU_DIST, dt * 1.5f);
            wsTgtX = lerpf(wsTgtX, 0.f, dt * 2.0f);
            wsTgtY = lerpf(wsTgtY, Workshop::MENU_TARGET_Y, dt * 2.0f);
            wsTgtZ = lerpf(wsTgtZ, 0.f, dt * 2.0f);
        }
    }
    if (wsYaw > 2.f * PI) wsYaw -= 2.f * PI;
    if (wsYaw < -2.f * PI) wsYaw += 2.f * PI;
}

void Game::updateWorkshop(float dt) {
    wsInteract.doorAnim = CarCustom::stepInteractAnim(wsInteract.doorAnim, wsInteract.doorsOpen, dt);
    wsInteract.hoodAnim = CarCustom::stepInteractAnim(wsInteract.hoodAnim, wsInteract.hoodOpen, dt);
    wsInteract.trunkAnim = CarCustom::stepInteractAnim(wsInteract.trunkAnim, wsInteract.trunkOpen, dt);
    updateShowroomCamera(dt, true);
}

void Game::updateMenu(float dt) {
    wsInteract.doorsOpen = wsInteract.hoodOpen = wsInteract.trunkOpen = false;
    wsInteract.lightsOn = true;
    wsInteract.doorAnim = CarCustom::stepInteractAnim(wsInteract.doorAnim, false, dt);
    wsInteract.hoodAnim = CarCustom::stepInteractAnim(wsInteract.hoodAnim, false, dt);
    wsInteract.trunkAnim = CarCustom::stepInteractAnim(wsInteract.trunkAnim, false, dt);
    updateShowroomCamera(dt, false);
}

void Game::updateCamera(float dt, bool frozen) {
    Car& p = cars[playerIdx];
    float fx = sinf(p.heading), fz = cosf(p.heading);
    if (state == ST_MENU) {
        // attract-mode: slow cinematic chase
        float dist = 7.5f + 2.5f * sinf(time * 0.3f);
        float height = 2.6f + 0.5f * sinf(time * 0.23f + 1.f);
        camX = p.x - fx * dist + cosf(p.heading) * 2.2f * sinf(camOrbit * 0.6f);
        camZ = p.z - fz * dist;
        camY = 1.4f + height;
        camYaw = p.heading + 0.15f * sinf(camOrbit);
        camPitch = -0.13f;
        camFov = 52.f;
        return;
    }
    // Sample road curvature ahead for corner look-ahead framing
    const float upcomingCurv = track.pts.empty()
            ? 0.f
            : (track.sample(p.s + 22.f).curvature * 0.62f + track.sample(p.s + 42.f).curvature * 0.38f);
    const RaceMech::ChaseCameraPose pose = RaceMech::stepChaseCamera(
            chaseCam, p.x, p.visY, p.z, p.heading,
            p.speed, p.steer, p.brake,
            p.drift.angle, p.drift.drifting,
            p.boosting, p.bigNitro, p.boostSurgeTimer,
            p.drift.miniBoostTimer > 0.f, p.padBoostTimer > 0.f || p.launchBoostTimer > 0.f,
            upcomingCurv, dt, frozen);
    camX = pose.camX;
    camY = pose.camY;
    camZ = pose.camZ;
    camYaw = pose.camYaw;
    camPitch = pose.camPitch;
    camFov = pose.camFov;
    camShake = chaseCam.shake;
}
