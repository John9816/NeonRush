package com.neonrush.game;

import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.view.Surface;

/**
 * Android SensorManager controller for low-latency landscape gyroscope / gravity steering.
 *
 * Sensor priority (best fusion first):
 *   1. TYPE_GAME_ROTATION_VECTOR (hardware gyro + accel fusion, zero magnetometer drift)
 *   2. TYPE_ACCELEROMETER + TYPE_GYROSCOPE (custom dt-adaptive complementary filter)
 *   3. TYPE_GRAVITY or TYPE_ACCELEROMETER (filtered gravity tilt fallback)
 *   4. None -> hasSensor() == false (caller auto-falls back to button steering)
 *
 * Call start(surfaceRotation) only while actively playing or calibrating in Settings,
 * and stop() immediately on pause/background/menu to save battery.
 */
public final class GyroSteeringController implements SensorEventListener {

    public interface Listener {
        void onGyroUpdated(float steer, float relativeTiltDeg);
    }

    private static final int SOURCE_NONE = 0;
    private static final int SOURCE_GAME_ROT_VEC = 1;
    private static final int SOURCE_GYRO_ACCEL = 2;
    private static final int SOURCE_GRAVITY_ONLY = 3;

    private final SensorManager sensorManager;
    private final Sensor gameRotSensor;
    private final Sensor gyroSensor;
    private final Sensor accelSensor;
    private final Sensor gravitySensor;
    private final int sourceMode;
    private final GyroSteeringMath.FilterState filter = new GyroSteeringMath.FilterState();
    private final Listener listener;

    private boolean active = false;
    private long lastRotNanos = 0L;
    private long lastGyroNanos = 0L;
    private long lastAccelNanos = 0L;

    public GyroSteeringController(Context context, Listener listener) {
        this.listener = listener;
        SensorManager sm = null;
        try {
            sm = (SensorManager) context.getSystemService(Context.SENSOR_SERVICE);
        } catch (Throwable ignored) {
        }
        this.sensorManager = sm;

        Sensor rot = null;
        Sensor gyro = null;
        Sensor acc = null;
        Sensor grav = null;
        if (sm != null) {
            rot = sm.getDefaultSensor(Sensor.TYPE_GAME_ROTATION_VECTOR);
            gyro = sm.getDefaultSensor(Sensor.TYPE_GYROSCOPE);
            acc = sm.getDefaultSensor(Sensor.TYPE_ACCELEROMETER);
            grav = sm.getDefaultSensor(Sensor.TYPE_GRAVITY);
        }
        this.gameRotSensor = rot;
        this.gyroSensor = gyro;
        this.accelSensor = acc;
        this.gravitySensor = grav;

        if (rot != null) {
            sourceMode = SOURCE_GAME_ROT_VEC;
        } else if (gyro != null && (acc != null || grav != null)) {
            sourceMode = SOURCE_GYRO_ACCEL;
        } else if (grav != null || acc != null) {
            sourceMode = SOURCE_GRAVITY_ONLY;
        } else {
            sourceMode = SOURCE_NONE;
        }
    }

    public boolean hasSensor() {
        return sensorManager != null && sourceMode != SOURCE_NONE;
    }

    public boolean isActive() {
        return active;
    }

    public String getSensorSourceLabel() {
        switch (sourceMode) {
            case SOURCE_GAME_ROT_VEC:
                return "旋转矢量硬件融合";
            case SOURCE_GYRO_ACCEL:
                return "陀螺仪+加速度互补融合";
            case SOURCE_GRAVITY_ONLY:
                return "重力加速度传感";
            default:
                return "未检测到陀螺仪/重力传感器";
        }
    }

    public void setParams(float sensitivity, float deadzoneDeg, float neutralDeg) {
        filter.setParams(sensitivity, deadzoneDeg, neutralDeg);
    }

    public void updateSurfaceRotation(int surfaceRotation) {
        filter.setSurfaceRotation(mapSurfaceRotation(surfaceRotation));
    }

    public void start(int surfaceRotation) {
        if (!hasSensor()) return;
        filter.setSurfaceRotation(mapSurfaceRotation(surfaceRotation));
        if (active) return;

        lastRotNanos = 0L;
        lastGyroNanos = 0L;
        lastAccelNanos = 0L;
        filter.reset();

        boolean registered = false;
        try {
            switch (sourceMode) {
                case SOURCE_GAME_ROT_VEC:
                    registered = sensorManager.registerListener(
                            this, gameRotSensor, SensorManager.SENSOR_DELAY_GAME);
                    break;
                case SOURCE_GYRO_ACCEL: {
                    final Sensor baseAcc = gravitySensor != null ? gravitySensor : accelSensor;
                    final boolean r1 = sensorManager.registerListener(
                            this, gyroSensor, SensorManager.SENSOR_DELAY_GAME);
                    final boolean r2 = sensorManager.registerListener(
                            this, baseAcc, SensorManager.SENSOR_DELAY_GAME);
                    registered = r1 || r2;
                    break;
                }
                case SOURCE_GRAVITY_ONLY: {
                    final Sensor baseAcc = gravitySensor != null ? gravitySensor : accelSensor;
                    registered = sensorManager.registerListener(
                            this, baseAcc, SensorManager.SENSOR_DELAY_GAME);
                    break;
                }
                default:
                    break;
            }
        } catch (Throwable ignored) {
            registered = false;
        }
        active = registered;
    }

    public void stop() {
        if (!active) return;
        active = false;
        if (sensorManager != null) {
            try {
                sensorManager.unregisterListener(this);
            } catch (Throwable ignored) {
            }
        }
        lastRotNanos = 0L;
        lastGyroNanos = 0L;
        lastAccelNanos = 0L;
        filter.reset();
    }

    /** Captures current holding tilt as neutral 0° baseline and returns the offset in degrees. */
    public float calibrateNeutral() {
        final float neutral = filter.calibrateNeutral();
        if (listener != null && active) {
            listener.onGyroUpdated(filter.getSteering(), filter.getRelativeTiltDeg());
        }
        return neutral;
    }

    public float getSteering() {
        return active ? filter.getSteering() : 0f;
    }

    public float getRelativeTiltDeg() {
        return active ? filter.getRelativeTiltDeg() : 0f;
    }

    public float getRawTiltDeg() {
        return active ? filter.getRawTiltDeg() : 0f;
    }

    @Override
    public void onSensorChanged(SensorEvent event) {
        if (!active || event == null || event.values == null) return;
        final int type = event.sensor.getType();
        final long ts = event.timestamp;

        if (type == Sensor.TYPE_GAME_ROTATION_VECTOR && sourceMode == SOURCE_GAME_ROT_VEC) {
            if (event.values.length < 3) return;
            final float dt = computeDt(lastRotNanos, ts);
            lastRotNanos = ts;
            final float qx = event.values[0];
            final float qy = event.values[1];
            final float qz = event.values[2];
            final float qw;
            if (event.values.length >= 4 && Float.isFinite(event.values[3])) {
                qw = event.values[3];
            } else {
                final float m2 = qx * qx + qy * qy + qz * qz;
                qw = m2 < 1f ? (float) Math.sqrt(1f - m2) : 0f;
            }
            filter.onRotationVector(qx, qy, qz, qw, dt);
            notifyListener();
        } else if (type == Sensor.TYPE_GYROSCOPE && sourceMode == SOURCE_GYRO_ACCEL) {
            if (event.values.length < 3) return;
            final float dt = computeDt(lastGyroNanos, ts);
            lastGyroNanos = ts;
            filter.onGyroscope(event.values[0], event.values[1], event.values[2], dt);
            notifyListener();
        } else if (type == Sensor.TYPE_GRAVITY || type == Sensor.TYPE_ACCELEROMETER) {
            if (event.values.length < 3) return;
            final float dt = computeDt(lastAccelNanos, ts);
            lastAccelNanos = ts;
            final boolean accelOnly = (sourceMode == SOURCE_GRAVITY_ONLY);
            filter.onAccelerometer(event.values[0], event.values[1], event.values[2], dt, accelOnly);
            if (accelOnly) {
                notifyListener();
            }
        }
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int accuracy) {
        // No action required.
    }

    private void notifyListener() {
        if (listener != null) {
            listener.onGyroUpdated(filter.getSteering(), filter.getRelativeTiltDeg());
        }
    }

    private static float computeDt(long prevNanos, long nowNanos) {
        if (prevNanos <= 0L || nowNanos <= prevNanos) return 0.02f;
        final float dt = (nowNanos - prevNanos) * 1e-9f;
        return GyroSteeringMath.clamp(dt, 0.001f, 0.25f);
    }

    private static int mapSurfaceRotation(int surfaceRotation) {
        switch (surfaceRotation) {
            case Surface.ROTATION_0:
                return GyroSteeringMath.ROTATION_0;
            case Surface.ROTATION_180:
                return GyroSteeringMath.ROTATION_180;
            case Surface.ROTATION_270:
                return GyroSteeringMath.ROTATION_270;
            case Surface.ROTATION_90:
            default:
                return GyroSteeringMath.ROTATION_90;
        }
    }
}
