package com.neonrush.game;

import android.view.View;
import android.widget.FrameLayout;

import static com.neonrush.game.MainActivity.*;

final class HudController {
    private final MainActivity host;
    private final RaceSnapshot snapshot = new RaceSnapshot();

    HudController(MainActivity host) {
        this.host = host;
    }

    HudView hudView;
    // scratch buffers for the minimap (reallocated only when the count grows)
    private float[] minimapBuf = new float[0];
    private float[] carBuf = new float[0];

    private boolean wasDriftingHaptic;
    private int lowFpsStreak;
    private boolean lowFpsWarned;
    void pollOnce() {
        try {
            if (!host.initialLoadDismissed) {
                if (nativeReady() && nativeFirstFrameReady()) {
                    host.initialLoadDismissed = true;
                    host.loadingProgress = 100;
                    if (host.loadingBar != null) host.loadingBar.setProgress(100);
                    host.hideLoadingOverlayDelayed(120L);
                } else {
                    host.loadingProgress = Math.min(94, host.loadingProgress + (nativeReady() ? 6 : 3));
                    if (host.loadingBar != null) host.loadingBar.setProgress(host.loadingProgress);
                }
            }

            snapshot.refresh();
            final int state = snapshot.state();
            if (state != host.gameState) host.setGameState(state);

            if (!host.nativeCarApplied && nativeReady()) host.applyCarToNative();
            if (!host.workshop.nativeWorkshopApplied && nativeReady()) host.workshop.applyWorkshopToNative(true);
            host.pushCarInfo();

            final float kmh = snapshot.speedKmh();
            final int gear = snapshot.gear();
            final float rpm = snapshot.rpm();
            final float boost = snapshot.boost();
            final float countdown = snapshot.countdown();
            final float driftIntensity = snapshot.driftIntensity();
            final int boostState = snapshot.boostState();
            final float fps = snapshot.fps();
            final float playerSteer = snapshot.playerSteer();
            final int lapDeltaMs = snapshot.lapDeltaMs();

            hudView.setFps(fps);
            hudView.setRaceData(snapshot.mode(), snapshot.position(), snapshot.totalCars(),
                    snapshot.lap(), snapshot.totalLaps(), snapshot.lapTimeMs(), snapshot.bestLapMs(),
                    snapshot.lastLapMs(), snapshot.raceTimeMs(), host.bestLap, kmh, gear, rpm, boost,
                    countdown, driftIntensity, boostState);
            hudView.setLapDeltaMs(lapDeltaMs);
            hudView.setSteeringTelemetry(
                    host.gameSettings != null ? host.gameSettings.steerMode : GameSettings.STEER_MODE_BUTTONS,
                    playerSteer,
                    host.gyroController != null ? host.gyroController.getRelativeTiltDeg() : 0f,
                    host.gameSettings != null ? host.gameSettings.gyroDeadzoneDeg : GameSettings.GYRO_DEADZONE_DEFAULT);
            host.raceControls.setCharge(boost);
            if (host.gameState == STATE_PLAYING) {
                if (host.gyroController != null && host.gyroController.isActive()) {
                    host.gyroController.updateSurfaceRotation(host.getDisplaySurfaceRotation());
                }
                pushMinimap();
                // Graded haptic drift feedback (entry bite + soft periodic scrub during deep drifts)
                final boolean driftingNow = (boostState & HudView.BOOST_DRIFTING) != 0;
                if (host.haptics != null) {
                    if (driftingNow && !wasDriftingHaptic) {
                        host.haptics.onDriftEnter();
                    } else if (driftingNow) {
                        host.haptics.onDriftTick(driftIntensity);
                    }
                }
                wasDriftingHaptic = driftingNow;

                if (!lowFpsWarned && host.gameSettings != null
                        && host.gameSettings.qualityTier > GameSettings.QUALITY_LOW
                        && countdown <= 0f && fps > 1f && fps < 24f) {
                    lowFpsStreak++;
                    if (lowFpsStreak >= 80) {
                        lowFpsWarned = true;
                        host.showLowFpsBanner();
                    }
                } else {
                    lowFpsStreak = 0;
                }
            } else {
                wasDriftingHaptic = false;
                lowFpsStreak = 0;
            }

            final int events = nativeConsumeEvents();
            if (events != 0) {
                if ((events & EVENT_CRASH) != 0) {
                    hudView.flashCrash();
                    if (host.haptics != null) host.haptics.onCrash();
                }
                if ((events & EVENT_LAP) != 0) hudView.flashLap();
                if ((events & EVENT_OFF_TRACK) != 0) hudView.flashOffTrack();
                if ((events & EVENT_FINISH) != 0) {
                    if (host.haptics != null) host.haptics.onFinish();
                }
                if ((events & EVENT_LAUNCH_PERFECT) != 0) {
                    hudView.showBoostCallout("完美弹射起步！", DesignTheme.CYAN);
                    if (host.haptics != null) host.haptics.onLaunchBoost(true);
                } else if ((events & EVENT_LAUNCH_GOOD) != 0) {
                    hudView.showBoostCallout("良好起步！", DesignTheme.CYAN);
                    if (host.haptics != null) host.haptics.onLaunchBoost(false);
                } else if ((events & EVENT_BOOST) != 0) {
                    final boolean big = (boostState & HudView.BOOST_BIG_NITRO) != 0;
                    hudView.showBoostCallout(big ? "超级大喷！" : "氮气喷射！", big ? DesignTheme.CYAN : DesignTheme.CYAN);
                    if (host.haptics != null) host.haptics.onNitroBoost(big);
                } else if ((events & EVENT_PAD_BOOST) != 0) {
                    hudView.showBoostCallout("加速带冲刺！", DesignTheme.CYAN);
                    if (host.haptics != null) host.haptics.onPadBoost();
                } else if ((events & EVENT_MINI_BOOST) != 0) {
                    hudView.showBoostCallout("漂移小喷！", DesignTheme.AMBER);
                    if (host.haptics != null) host.haptics.onMiniBoost();
                }
                if (host.audio != null) host.audio.trigger(events);
            }

            if (host.audio != null) {
                host.audio.setRpm(rpm);
                host.audio.setSpeed(kmh);
                host.audio.setGear(gear);
                host.audio.setDriftIntensity(driftIntensity);
                host.audio.setBoostActive((boostState & (HudView.BOOST_MINI | HudView.BOOST_BIG_NITRO
                        | HudView.BOOST_NITRO | HudView.BOOST_PAD | HudView.BOOST_LAUNCH)) != 0);
                host.audio.setCountdown(countdown);
                host.audio.setState(state);
            }

            host.pushControlsIfChanged(false);
        } catch (Throwable ignored) {
        }
    }

    /** Copies the minimap centreline and car dots into the HUD. */
    private void pushMinimap() {
        final int points = nativeMinimapCount();
        if (points > 0) {
            if (minimapBuf.length < points * 2) minimapBuf = new float[points * 2];
            nativeGetMinimap(minimapBuf);
            hudView.setMinimap(minimapBuf, points);
        }
        final int cars = Math.min(MAX_CARS, Math.max(0, nativeCarCount()));
        if (cars > 0) {
            if (carBuf.length < cars * 8) carBuf = new float[cars * 8];
            nativeGetCars(carBuf);
            hudView.setCars(carBuf, cars);
        }
        final float[] ghost = nativeGhostPos();
        if (ghost != null && ghost.length >= 2) {
            hudView.setGhostPos(ghost[0], ghost[1]);
        } else {
            hudView.setGhostPos(-1f, -1f);
        }
        final float[] pads = nativeBoostPadMinimap();
        if (pads != null) {
            hudView.setBoostPads(pads);
        }
    }

    void build() {
        // HUD is created first so the renderer can invalidate it immediately.
        hudView = new HudView(host);
        hudView.setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        hudView.setVisibility(View.GONE);

    }
}
