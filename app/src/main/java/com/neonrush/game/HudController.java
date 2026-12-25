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
    private int lastRacePosition = -1;
    private int lowFpsStreak;
    private boolean performanceWarned;
    private int thermalPolls;
    private boolean mapReady;
    private int sessionBest;
    private int loadingPolls;

    void resetRace() {
        hudView.resetTransient();
        wasDriftingHaptic = false;
        hudView.setMinimap(minimapBuf, 0);
        hudView.setCars(carBuf, 0);
        hudView.setGhostPos(-1f, -1f);
        mapReady = false;
        lastRacePosition = -1;
        sessionBest = 0;
        lowFpsStreak = 0;
        performanceWarned = false;
        thermalPolls = 0;
    }

    void pollOnce() {
        try {
            if (!host.initialLoadDismissed) {
                if (nativeReady() && nativeFirstFrameReady()) {
                    nativeSetBest(host.bestLap);
                    nativeSetQuality(host.gameSettings.qualityTier);
                    host.initialLoadDismissed = true;
                    host.loadingProgress = 100;
                    if (host.loadingBar != null) host.loadingBar.setProgress(100);
                    host.hideLoadingOverlayDelayed(120L);
                } else {
                    if (++loadingPolls >= 300) host.showSlowLoad();
                    host.loadingProgress = Math.min(94, host.loadingProgress + (nativeReady() ? 6 : 3));
                    if (host.loadingBar != null) host.loadingBar.setProgress(host.loadingProgress);
                    return;
                }
            }

            snapshot.refresh();
            final int state = snapshot.state();
            final int personalBestBeforeStateChange = host.bestLap;
            if (state != host.gameState) host.setGameState(state);

            if (!host.nativeCarApplied && nativeReady()) {
                host.applyCarToNative();
                host.pushCarInfo();
            }
            if (!host.workshop.nativeWorkshopApplied && nativeReady()) host.workshop.applyWorkshopToNative(true);
            if (state != STATE_PLAYING && state != STATE_RESULT) {
                if (host.audio != null) host.audio.setState(state);
                lastRacePosition = -1;
                wasDriftingHaptic = false;
                lowFpsStreak = 0;
                return;
            }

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
            hudView.updateChallenge(snapshot);
            hudView.setRaceData(snapshot.mode(), snapshot.position(), snapshot.totalCars(),
                    snapshot.lap(), snapshot.totalLaps(), snapshot.lapTimeMs(), snapshot.bestLapMs(),
                    snapshot.lastLapMs(), snapshot.raceTimeMs(), kmh, gear, rpm, boost,
                    countdown, driftIntensity, boostState);
            hudView.setLapDeltaMs(lapDeltaMs);
            hudView.setSteeringTelemetry(
                    host.gameSettings != null ? host.gameSettings.steerMode : GameSettings.STEER_MODE_BUTTONS,
                    playerSteer,
                    host.gyroController != null ? host.gyroController.getRelativeTiltDeg() : 0f,
                    host.gameSettings != null ? host.gameSettings.gyroDeadzoneDeg : GameSettings.GYRO_DEADZONE_DEFAULT);
            host.raceControls.setCharge(boost);
            if (host.gameState == STATE_PLAYING) {
                final int position = countdown > 0 || (boostState & HudView.BOOST_FINISHING) != 0 ? -1 : snapshot.position();
                if (lastRacePosition > 0 && position > 0 && position != lastRacePosition
                        && RaceHistory.hasRaceRanking(snapshot.mode())) {
                    hudView.showBoostCallout(position < lastRacePosition ? "完成超车！" : "被对手超越",
                            position < lastRacePosition ? DesignTheme.CYAN : DesignTheme.AMBER);
                }
                lastRacePosition = position;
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

                if (!performanceWarned && host.gameSettings.qualityTier > GameSettings.QUALITY_LOW && countdown <= 0f) {
                    lowFpsStreak = fps > 1f && fps < 24f ? lowFpsStreak + 1 : 0;
                    boolean hot = false;
                    if (android.os.Build.VERSION.SDK_INT >= 29 && ++thermalPolls >= 100) {
                        thermalPolls = 0;
                        android.os.PowerManager power = host.getSystemService(android.os.PowerManager.class);
                        hot = power != null && power.getCurrentThermalStatus() >= android.os.PowerManager.THERMAL_STATUS_SEVERE;
                    }
                    if (hot || lowFpsStreak >= 80) {
                        performanceWarned = true;
                        host.showPerformanceBanner(hot);
                    }
                }
            } else {
                wasDriftingHaptic = false;
                lastRacePosition = -1;
                lowFpsStreak = 0;
            }

            final int events = nativeConsumeEvents();

            if (events != 0) {
                if ((events & EVENT_CRASH) != 0) {
                    hudView.flashCrash();
                    if (host.haptics != null) host.haptics.onCrash();
                }
                if ((events & EVENT_LAP) != 0) {
                    int last = snapshot.lastLapMs();
                    String message = RaceHistory.lapMessage(snapshot.mode(), snapshot.lap(), snapshot.totalLaps(),
                            (events & EVENT_FINISH) != 0, last, sessionBest,
                            personalBestBeforeStateChange);
                    hudView.flashLap(message);
                    sessionBest = snapshot.bestLapMs();
                }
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
                    hudView.showBoostCallout(big ? "超级大喷！" : "氮气喷射！", big ? DesignTheme.AMBER : DesignTheme.CYAN);
                    if (host.haptics != null) host.haptics.onNitroBoost(big);
                } else if ((events & EVENT_PAD_BOOST) != 0) {
                    hudView.showBoostCallout("加速带冲刺！", DesignTheme.CYAN);
                    if (host.haptics != null) host.haptics.onPadBoost();
                } else if ((events & EVENT_MINI_BOOST) != 0) {
                    hudView.showBoostCallout("漂移小喷！", DesignTheme.AMBER);
                    if (host.haptics != null) host.haptics.onMiniBoost();
                } else if ((events & EVENT_LANDING) != 0) {
                    hudView.showBoostCallout("落地喷射！", DesignTheme.AMBER);
                    if (host.haptics != null) host.haptics.onMiniBoost();
                }
                if ((events & EVENT_CHECKPOINT) != 0 && (events & EVENT_FINISH) == 0) {
                    hudView.showBoostCallout("检查点 " + snapshot.gates() + "/8 · +5 秒", DesignTheme.CYAN);
                }
                if (host.audio != null) host.audio.trigger((events & EVENT_LANDING) != 0 ? events | EVENT_MINI_BOOST : events);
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
        final int points = mapReady ? 0 : nativeMinimapCount();
        if (points > 0) {
            if (minimapBuf.length < points * 2) minimapBuf = new float[points * 2];
            nativeGetMinimap(minimapBuf);
            hudView.setMinimap(minimapBuf, points);
            hudView.setBoostPads(nativeBoostPadMinimap());
            mapReady = true;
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
    }

    void build() {
        // HUD is created first so the renderer can invalidate it immediately.
        hudView = new HudView(host);
        hudView.setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        hudView.setVisibility(View.GONE);

    }
}
