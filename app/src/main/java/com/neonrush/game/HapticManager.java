package com.neonrush.game;

import android.content.Context;
import android.os.Build;
import android.os.SystemClock;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;

/**
 * Graded tactile vibration manager for NeonRush (极夜狂飙).
 * Distinct strength & duration envelopes for button tap, drift scrub, mini-boost,
 * boost pad, nitro surge, launch boost, wall crash, and finish line celebration.
 * Completely gated by GameSettings.hapticsEnabled and gracefully no-ops on devices
 * without vibration hardware.
 */
public final class HapticManager {

    private final Vibrator vibrator;
    private final boolean hasVibrator;
    private final boolean hasAmplitude;
    private volatile boolean enabled = true;

    private long lastCrashMs = 0L;
    private long lastDriftTickMs = 0L;
    private long lastButtonMs = 0L;

    public HapticManager(Context context) {
        Vibrator v = null;
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                final VibratorManager vm = (VibratorManager) context.getSystemService(Context.VIBRATOR_MANAGER_SERVICE);
                if (vm != null) v = vm.getDefaultVibrator();
            } else {
                @SuppressWarnings("deprecation")
                final Vibrator legacy = (Vibrator) context.getSystemService(Context.VIBRATOR_SERVICE);
                v = legacy;
            }
        } catch (Throwable ignored) {
        }
        this.vibrator = v;
        boolean hv = false;
        boolean ha = false;
        if (v != null) {
            try {
                hv = v.hasVibrator();
                ha = hv && v.hasAmplitudeControl();
            } catch (Throwable ignored) {
            }
        }
        this.hasVibrator = hv;
        this.hasAmplitude = ha;
    }

    public void setEnabled(boolean enabled) {
        this.enabled = enabled;
        if (!enabled) cancel();
    }

    public boolean isEnabled() {
        return enabled;
    }

    public void cancel() {
        if (!hasVibrator || vibrator == null) return;
        try {
            vibrator.cancel();
        } catch (Throwable ignored) {
        }
    }

    /** Crisp micro-tap for driving controls & slide-switching. */
    public void onButtonTap() {
        final long now = SystemClock.uptimeMillis();
        if (now - lastButtonMs < 35L) return;
        lastButtonMs = now;
        vibrateOneShot(11L, 48);
    }

    /** Subtle initial rubber bite when entering a drift. */
    public void onDriftEnter() {
        lastDriftTickMs = SystemClock.uptimeMillis();
        vibrateOneShot(22L, 76);
    }

    /** Gentle periodic tire-scrub pulse while sustaining a deep drift. */
    public void onDriftTick(float intensity) {
        if (intensity < 0.40f) return;
        final long now = SystemClock.uptimeMillis();
        if (now - lastDriftTickMs < 155L) return;
        lastDriftTickMs = now;
        final int amp = Math.max(32, Math.min(72, Math.round(30f + intensity * 42f)));
        vibrateOneShot(14L, amp);
    }

    /** Crisp light-medium kick for drift release mini-boost. */
    public void onMiniBoost() {
        vibrateOneShot(32L, 140);
    }

    /** Energetic medium-strong pulse for track boost pad. */
    public void onPadBoost() {
        vibrateOneShot(48L, 190);
    }

    /** Punchy turbine ignition surge for nitro / full-tank big nitro. */
    public void onNitroBoost(boolean bigNitro) {
        if (bigNitro) {
            vibrateWaveform(new long[]{0L, 42L, 28L, 54L}, new int[]{0, 200, 0, 235});
        } else {
            vibrateOneShot(36L, 160);
        }
    }

    /** Celebratory launch boost pulse on GO! */
    public void onLaunchBoost(boolean perfect) {
        if (perfect) {
            vibrateWaveform(new long[]{0L, 35L, 32L, 52L}, new int[]{0, 180, 0, 230});
        } else {
            vibrateOneShot(30L, 145);
        }
    }

    /** Heavy barrier/collision thud with cooldown to prevent continuous buzz on rail scrape. */
    public void onCrash() {
        final long now = SystemClock.uptimeMillis();
        if (now - lastCrashMs < 220L) return;
        lastCrashMs = now;
        vibrateOneShot(78L, 248);
    }

    /** Triumphant triple pulse when crossing the finish line. */
    public void onFinish() {
        vibrateWaveform(new long[]{0L, 45L, 50L, 45L, 50L, 90L}, new int[]{0, 165, 0, 195, 0, 240});
    }

    private void vibrateOneShot(long durationMs, int amplitude) {
        if (!enabled || !hasVibrator || vibrator == null) return;
        try {
            final int amp = hasAmplitude
                    ? Math.max(1, Math.min(255, amplitude))
                    : VibrationEffect.DEFAULT_AMPLITUDE;
            vibrator.vibrate(VibrationEffect.createOneShot(durationMs, amp));
        } catch (Throwable ignored) {
        }
    }

    private void vibrateWaveform(long[] timings, int[] amplitudes) {
        if (!enabled || !hasVibrator || vibrator == null) return;
        try {
            if (hasAmplitude) {
                vibrator.vibrate(VibrationEffect.createWaveform(timings, amplitudes, -1));
            } else {
                vibrator.vibrate(VibrationEffect.createWaveform(timings, -1));
            }
        } catch (Throwable ignored) {
        }
    }
}
