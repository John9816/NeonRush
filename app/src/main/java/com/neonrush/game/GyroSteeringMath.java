package com.neonrush.game;

/**
 * Pure, zero-Android-dependency gyroscope & gravity tilt-steering math engine for NeonRush.
 *
 * Sign convention (matches RaceControlsView / TouchControlState / RaceInput):
 *   - Negative steering (-1.0) = turn LEFT  (tilting screen counter-clockwise, left edge down)
 *   - Positive steering (+1.0) = turn RIGHT (tilting screen clockwise, right edge down)
 *
 * Orientation convention (matches android.view.Surface.ROTATION_*):
 *   - ROTATION_0   (0): natural portrait
 *   - ROTATION_90  (1): standard landscape (top of phone on left, +Y = screen-left, +X = screen-up)
 *   - ROTATION_180 (2): reverse portrait
 *   - ROTATION_270 (3): reverse landscape (top of phone on right, +Y = screen-right, +X = screen-down)
 */
public final class GyroSteeringMath {

    public static final int ROTATION_0 = 0;
    public static final int ROTATION_90 = 1;
    public static final int ROTATION_180 = 2;
    public static final int ROTATION_270 = 3;

    public static final int MODE_BUTTONS = 0;
    public static final int MODE_GYRO = 1;
    public static final int MODE_HYBRID = 2;

    public static final float SENS_MIN = 0.50f;
    public static final float SENS_MAX = 2.00f;
    public static final float SENS_DEFAULT = 1.00f;

    public static final float DEADZONE_MIN_DEG = 1.0f;
    public static final float DEADZONE_MAX_DEG = 10.0f;
    public static final float DEADZONE_DEFAULT_DEG = 3.5f;

    public static final float NEUTRAL_CLAMP_DEG = 35.0f;
    public static final float BASE_FULL_ANGLE_DEG = 28.0f;
    public static final float COMPLEMENTARY_TAU_SEC = 0.35f;
    public static final float STEER_SMOOTH_RATE = 20.0f; // 1/s (~35ms settle, kills hand micro-tremor)

    private static final float RAD_TO_DEG = 57.2957795f;

    private GyroSteeringMath() {}

    public static float clamp(float v, float lo, float hi) {
        if (!Float.isFinite(v)) return lo;
        return v < lo ? lo : (v > hi ? hi : v);
    }

    /**
     * Extracts landscape/portrait steering tilt angle (degrees) from a unit rotation vector
     * quaternion (qx, qy, qz, qw) matching Android TYPE_GAME_ROTATION_VECTOR / TYPE_ROTATION_VECTOR.
     *
     * Row 2 of R(q) (world +Z expressed in device coordinates):
     *   R[6] = 2*(qx*qz - qy*qw)   (device +X dot world +Z)
     *   R[7] = 2*(qy*qz + qx*qw)   (device +Y dot world +Z)
     *   R[8] = 1 - 2*(qx^2 + qy^2) (device +Z dot world +Z)
     */
    public static float rotationVectorToTiltDeg(float qx, float qy, float qz, float qw, int surfaceRotation) {
        if (!Float.isFinite(qx) || !Float.isFinite(qy) || !Float.isFinite(qz) || !Float.isFinite(qw)) {
            return 0f;
        }
        final float norm2 = qx * qx + qy * qy + qz * qz + qw * qw;
        if (norm2 < 1e-6f) return 0f;
        final float invNorm = (float) (1.0 / Math.sqrt(norm2));
        final float x = qx * invNorm;
        final float y = qy * invNorm;
        final float z = qz * invNorm;
        final float w = qw * invNorm;

        final float r6 = 2f * (x * z - y * w);
        final float r7 = 2f * (y * z + x * w);
        final float sinTilt = projectUpToScreenTiltSin(r6, r7, surfaceRotation);
        return (float) (Math.asin(clamp(sinTilt, -1f, 1f)) * RAD_TO_DEG);
    }

    /** 3-component rotation vector overload (computes scalar qw >= 0 from unit-sphere constraint). */
    public static float rotationVectorToTiltDeg(float qx, float qy, float qz, int surfaceRotation) {
        if (!Float.isFinite(qx) || !Float.isFinite(qy) || !Float.isFinite(qz)) return 0f;
        final float mag2 = qx * qx + qy * qy + qz * qz;
        final float qw = mag2 < 1f ? (float) Math.sqrt(1f - mag2) : 0f;
        return rotationVectorToTiltDeg(qx, qy, qz, qw, surfaceRotation);
    }

    /**
     * Extracts steering tilt angle (degrees) from raw accelerometer / gravity vector (m/s^2).
     * Works consistently across all comfortable holding pitch angles (vertical to near-flat).
     */
    public static float accelToTiltDeg(float ax, float ay, float az, int surfaceRotation) {
        if (!Float.isFinite(ax) || !Float.isFinite(ay) || !Float.isFinite(az)) return 0f;
        final float mag = (float) Math.sqrt(ax * ax + ay * ay + az * az);
        if (mag < 0.5f) return 0f;
        final float ux = ax / mag;
        final float uy = ay / mag;
        final float sinTilt = projectUpToScreenTiltSin(ux, uy, surfaceRotation);
        return (float) (Math.asin(clamp(sinTilt, -1f, 1f)) * RAD_TO_DEG);
    }

    /**
     * Computes instantaneous steering tilt angular velocity (deg/s) from gyroscope reading
     * (gx, gy, gz in rad/s) given the current estimated unit gravity vector (ux, uy, uz).
     *
     * Because d(u)/dt = -omega x u in the rotating device frame:
     *   d(uy)/dt = gx * uz - gz * ux
     *   d(ux)/dt = gz * uy - gy * uz
     * Dividing by cos(tilt) yields exact d(tilt)/dt for any holding pitch angle!
     */
    public static float gyroTiltRateDegPerSec(float gx, float gy, float gz,
                                              float ux, float uy, float uz,
                                              int surfaceRotation) {
        if (!Float.isFinite(gx) || !Float.isFinite(gy) || !Float.isFinite(gz)
                || !Float.isFinite(ux) || !Float.isFinite(uy) || !Float.isFinite(uz)) {
            return 0f;
        }
        final float rateRad;
        if (surfaceRotation == ROTATION_90 || surfaceRotation == ROTATION_270) {
            final float duy = gx * uz - gz * ux;
            final float cosTilt = Math.max(0.25f, (float) Math.sqrt(ux * ux + uz * uz));
            final float sign = (surfaceRotation == ROTATION_270) ? -1f : 1f;
            rateRad = sign * duy / cosTilt;
        } else {
            final float dux = gz * uy - gy * uz;
            final float cosTilt = Math.max(0.25f, (float) Math.sqrt(uy * uy + uz * uz));
            final float sign = (surfaceRotation == ROTATION_0) ? -1f : 1f;
            rateRad = sign * dux / cosTilt;
        }
        return clamp(rateRad * RAD_TO_DEG, -720f, 720f);
    }

    /**
     * One step of a dt-adaptive complementary filter combining high-frequency gyroscope
     * integration with drift-free low-frequency accelerometer tilt angle.
     */
    public static float complementaryFilterStep(float prevAngleDeg,
                                                float accelAngleDeg,
                                                float gyroRateDegPerSec,
                                                float dtSec,
                                                float tauSec) {
        final float safeAccel = clamp(accelAngleDeg, -85f, 85f);
        if (!Float.isFinite(prevAngleDeg)) return safeAccel;
        final float dt = clamp(dtSec, 0f, 0.25f);
        if (dt <= 0f) return clamp(prevAngleDeg, -85f, 85f);
        final float safeTau = Math.max(0.02f, Float.isFinite(tauSec) ? tauSec : COMPLEMENTARY_TAU_SEC);
        final float alpha = safeTau / (safeTau + dt);
        final float rate = Float.isFinite(gyroRateDegPerSec) ? gyroRateDegPerSec : 0f;
        final float predicted = prevAngleDeg + rate * dt;
        final float fused = alpha * predicted + (1f - alpha) * safeAccel;
        return clamp(fused, -85f, 85f);
    }

    /**
     * Maps calibrated tilt angle (degrees) proportionally to steering output in [-1, +1].
     * Applies neutral offset, configurable deadzone (with zero jump at edge), sensitivity-scaled
     * full-lock angle, and a progressive curve for straight-line stability + crisp cornering.
     */
    public static float mapTiltToSteer(float rawTiltDeg,
                                       float neutralDeg,
                                       float deadzoneDeg,
                                       float sensitivity) {
        if (!Float.isFinite(rawTiltDeg)) return 0f;
        final float neutral = clamp(neutralDeg, -NEUTRAL_CLAMP_DEG, NEUTRAL_CLAMP_DEG);
        final float dz = clamp(deadzoneDeg, DEADZONE_MIN_DEG, DEADZONE_MAX_DEG);
        final float sens = clamp(sensitivity, SENS_MIN, SENS_MAX);

        final float rel = rawTiltDeg - neutral;
        final float absRel = Math.abs(rel);
        if (absRel <= dz) return 0f;

        final float fullAngle = Math.max(dz + 6.0f, BASE_FULL_ANGLE_DEG / sens);
        final float u = clamp((absRel - dz) / (fullAngle - dz), 0f, 1f);
        // Gentle progressive response: steady near center, decisive toward full tilt
        final float shaped = u * (0.72f + 0.28f * u);
        return rel >= 0f ? shaped : -shaped;
    }

    /**
     * Exponential low-pass filter on mapped steering output to suppress hand micro-jitter
     * while preserving sub-40ms responsiveness.
     */
    public static float smoothSteer(float prevSteer, float targetSteer, float dtSec) {
        final float target = clamp(targetSteer, -1f, 1f);
        if (!Float.isFinite(prevSteer)) return target;
        final float dt = clamp(dtSec, 0f, 0.25f);
        if (dt <= 0f) return clamp(prevSteer, -1f, 1f);
        final float k = 1f - (float) Math.exp(-dt * STEER_SMOOTH_RATE);
        float next = prevSteer + (target - prevSteer) * k;
        if (Math.abs(target) < 1e-4f && Math.abs(next) < 0.004f) {
            next = 0f;
        }
        return clamp(next, -1f, 1f);
    }

    /**
     * Combines touch buttons, keyboard override, and gyroscope steering according to steerMode.
     *   - Keyboard always overrides when pressed (desktop/controller/instrumentation compatibility).
     *   - MODE_BUTTONS: touch buttons only.
     *   - MODE_GYRO: gyroscope steering only.
     *   - MODE_HYBRID: touch buttons take instant priority when held; gyroscope steers smoothly otherwise.
     */
    public static float combineSteering(int steerMode, float touchSteer, float keySteer, float gyroSteer) {
        final float key = clamp(keySteer, -1f, 1f);
        if (Math.abs(key) > 0.01f) return key;
        final float touch = clamp(touchSteer, -1f, 1f);
        final float gyro = clamp(gyroSteer, -1f, 1f);
        switch (steerMode) {
            case MODE_GYRO:
                return gyro;
            case MODE_HYBRID:
                return Math.abs(touch) > 0.01f ? touch : gyro;
            case MODE_BUTTONS:
            default:
                return touch;
        }
    }

    private static float projectUpToScreenTiltSin(float upX, float upY, int surfaceRotation) {
        switch (surfaceRotation) {
            case ROTATION_90:
                return upY;
            case ROTATION_270:
                return -upY;
            case ROTATION_180:
                return upX;
            case ROTATION_0:
            default:
                return -upX;
        }
    }

    /**
     * Stateful pure-Java fusion & calibration pipeline used by GyroSteeringController and unit tests.
     */
    public static final class FilterState {
        private boolean initialized = false;
        private float filteredTiltDeg = 0f;
        private float accelTiltDeg = 0f;
        private float smoothedSteer = 0f;
        private float neutralDeg = 0f;
        private float sensitivity = SENS_DEFAULT;
        private float deadzoneDeg = DEADZONE_DEFAULT_DEG;
        private int surfaceRotation = ROTATION_90;

        // Smoothed unit gravity vector for accurate gyro-rate projection at any holding pitch
        private float gravUx = 1f;
        private float gravUy = 0f;
        private float gravUz = 0f;
        private boolean hasGravity = false;

        public void setParams(float sensitivity, float deadzoneDeg, float neutralDeg) {
            this.sensitivity = clamp(sensitivity, SENS_MIN, SENS_MAX);
            this.deadzoneDeg = clamp(deadzoneDeg, DEADZONE_MIN_DEG, DEADZONE_MAX_DEG);
            this.neutralDeg = clamp(neutralDeg, -NEUTRAL_CLAMP_DEG, NEUTRAL_CLAMP_DEG);
        }

        public void setSurfaceRotation(int rotation) {
            if (this.surfaceRotation != rotation) {
                this.surfaceRotation = rotation;
                // Re-anchor filter smoothly on orientation flip (ROTATION_90 <-> ROTATION_270)
                this.initialized = false;
                this.smoothedSteer = 0f;
            }
        }

        public void reset() {
            initialized = false;
            filteredTiltDeg = 0f;
            accelTiltDeg = 0f;
            smoothedSteer = 0f;
            hasGravity = false;
        }

        /** Sets the current holding tilt angle as the new neutral (0°) baseline and returns it. */
        public float calibrateNeutral() {
            if (initialized) {
                neutralDeg = clamp(filteredTiltDeg, -NEUTRAL_CLAMP_DEG, NEUTRAL_CLAMP_DEG);
                smoothedSteer = 0f;
            } else {
                neutralDeg = 0f;
                smoothedSteer = 0f;
            }
            return neutralDeg;
        }

        /** Updates from GAME_ROTATION_VECTOR / ROTATION_VECTOR (hardware fused, highest priority). */
        public float onRotationVector(float qx, float qy, float qz, float qw, float dtSec) {
            final float rawDeg = rotationVectorToTiltDeg(qx, qy, qz, qw, surfaceRotation);
            if (!initialized) {
                filteredTiltDeg = rawDeg;
                initialized = true;
            } else {
                // Light noise rejection on rotation vector (~26 Hz cutoff, near-zero lag)
                final float dt = clamp(dtSec, 0.001f, 0.25f);
                final float k = 1f - (float) Math.exp(-dt * 28.0f);
                filteredTiltDeg += (rawDeg - filteredTiltDeg) * k;
            }
            return updateSteer(dtSec);
        }

        /** Updates gravity estimate and accel tilt angle (used for complementary or accel-only path). */
        public float onAccelerometer(float ax, float ay, float az, float dtSec, boolean accelOnly) {
            final float mag = (float) Math.sqrt(ax * ax + ay * ay + az * az);
            if (mag >= 0.5f) {
                final float ux = ax / mag;
                final float uy = ay / mag;
                final float uz = az / mag;
                if (!hasGravity) {
                    gravUx = ux;
                    gravUy = uy;
                    gravUz = uz;
                    hasGravity = true;
                } else {
                    final float dt = clamp(dtSec, 0.001f, 0.25f);
                    final float k = 1f - (float) Math.exp(-dt * 12.0f);
                    gravUx += (ux - gravUx) * k;
                    gravUy += (uy - gravUy) * k;
                    gravUz += (uz - gravUz) * k;
                    final float gn = (float) Math.sqrt(gravUx * gravUx + gravUy * gravUy + gravUz * gravUz);
                    if (gn > 1e-4f) {
                        gravUx /= gn;
                        gravUy /= gn;
                        gravUz /= gn;
                    }
                }
                accelTiltDeg = accelToTiltDeg(ax, ay, az, surfaceRotation);
                if (!initialized) {
                    filteredTiltDeg = accelTiltDeg;
                    initialized = true;
                } else if (accelOnly) {
                    // Accel-only fallback: adaptive low-pass (rejects vibration, still responsive)
                    final float dt = clamp(dtSec, 0.001f, 0.25f);
                    final float k = 1f - (float) Math.exp(-dt * 9.5f);
                    filteredTiltDeg += (accelTiltDeg - filteredTiltDeg) * k;
                }
            }
            return updateSteer(dtSec);
        }

        /** Integrates gyroscope angular velocity into complementary filter with latest accel angle. */
        public float onGyroscope(float gx, float gy, float gz, float dtSec) {
            final float ux = hasGravity ? gravUx : (surfaceRotation == ROTATION_270 ? -1f : 1f);
            final float uy = hasGravity ? gravUy : 0f;
            final float uz = hasGravity ? gravUz : 0f;
            final float rateDeg = gyroTiltRateDegPerSec(gx, gy, gz, ux, uy, uz, surfaceRotation);
            if (!initialized) {
                filteredTiltDeg = hasGravity ? accelTiltDeg : 0f;
                initialized = true;
            } else {
                filteredTiltDeg = complementaryFilterStep(
                        filteredTiltDeg,
                        hasGravity ? accelTiltDeg : filteredTiltDeg,
                        rateDeg,
                        dtSec,
                        COMPLEMENTARY_TAU_SEC);
            }
            return updateSteer(dtSec);
        }

        private float updateSteer(float dtSec) {
            final float target = mapTiltToSteer(filteredTiltDeg, neutralDeg, deadzoneDeg, sensitivity);
            smoothedSteer = smoothSteer(smoothedSteer, target, dtSec);
            return smoothedSteer;
        }

        public boolean isInitialized() { return initialized; }
        public float getRawTiltDeg() { return filteredTiltDeg; }
        public float getRelativeTiltDeg() { return filteredTiltDeg - neutralDeg; }
        public float getNeutralDeg() { return neutralDeg; }
        public float getSteering() { return smoothedSteer; }
    }
}
