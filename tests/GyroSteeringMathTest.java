import com.neonrush.game.GyroSteeringMath;

/**
 * Pure JVM offline unit tests for NeonRush 1.2.5 gyroscope / gravity steering math:
 *  - Rotation vector (quaternion) -> landscape/reverse-landscape tilt projection
 *  - Accelerometer gravity -> tilt angle across vertical & angled holding postures
 *  - Gyro angular-rate projection -> exact tilt rate across holding pitches & orientations
 *  - Complementary fusion filter (fast gyro tracking, bias correction, vibration rejection)
 *  - Calibration (neutral posture capture, symmetry, extreme clamp)
 *  - Deadzone & sensitivity proportional mapping curve (no jump, smooth monotonic)
 *  - Steering smoothing & Buttons/Gyro/Hybrid/Keyboard mode combination
 */
public final class GyroSteeringMathTest {
    private static int assertions = 0;

    private static void check(boolean cond, String msg) {
        assertions++;
        if (!cond) throw new AssertionError("FAIL: " + msg);
    }

    private static void checkClose(float actual, float expected, float eps, String msg) {
        check(Math.abs(actual - expected) <= eps,
                msg + " (expected=" + expected + ", actual=" + actual + ", eps=" + eps + ")");
    }

    private static float[] axisAngleQuat(float ax, float ay, float az, float angleDeg) {
        float norm = (float) Math.sqrt(ax * ax + ay * ay + az * az);
        float half = (float) Math.toRadians(angleDeg * 0.5);
        float s = (float) Math.sin(half) / norm;
        float c = (float) Math.cos(half);
        return new float[]{ ax * s, ay * s, az * s, c };
    }

    private static void testRotationVectorTiltProjection() {
        // Identity quaternion: device +X -> world +X, +Y -> world +Y, +Z -> world +Z (flat face-up)
        float level90 = GyroSteeringMath.rotationVectorToTiltDeg(0f, 0f, 0f, 1f, GyroSteeringMath.ROTATION_90);
        float level270 = GyroSteeringMath.rotationVectorToTiltDeg(0f, 0f, 0f, 1f, GyroSteeringMath.ROTATION_270);
        checkClose(level90, 0f, 1e-3f, "flat level in ROTATION_90 is 0 deg");
        checkClose(level270, 0f, 1e-3f, "flat level in ROTATION_270 is 0 deg");

        // Rotate +20 deg around +X -> device +Y lifts toward world +Z by sin(20 deg)
        // In ROTATION_90 (+Y = screen-left), lifting screen-left = steering RIGHT (+20 deg)
        // In ROTATION_270 (+Y = screen-right), lifting screen-right = steering LEFT (-20 deg)
        float[] qRight20 = axisAngleQuat(1f, 0f, 0f, 20f);
        float t90 = GyroSteeringMath.rotationVectorToTiltDeg(
                qRight20[0], qRight20[1], qRight20[2], qRight20[3], GyroSteeringMath.ROTATION_90);
        float t270 = GyroSteeringMath.rotationVectorToTiltDeg(
                qRight20[0], qRight20[1], qRight20[2], qRight20[3], GyroSteeringMath.ROTATION_270);
        checkClose(t90, 20f, 0.05f, "ROTATION_90 +20 deg tilt");
        checkClose(t270, -20f, 0.05f, "ROTATION_270 flips sign to -20 deg");

        // 3-component overload (computes qw automatically) matches 4-component overload
        float t90Three = GyroSteeringMath.rotationVectorToTiltDeg(
                qRight20[0], qRight20[1], qRight20[2], GyroSteeringMath.ROTATION_90);
        checkClose(t90Three, 20f, 0.05f, "3-component rotation vector matches 4-component");

        // Rotate -15 deg around +X -> steering LEFT (-15 deg in ROTATION_90)
        float[] qLeft15 = axisAngleQuat(1f, 0f, 0f, -15f);
        float tLeft = GyroSteeringMath.rotationVectorToTiltDeg(
                qLeft15[0], qLeft15[1], qLeft15[2], qLeft15[3], GyroSteeringMath.ROTATION_90);
        checkClose(tLeft, -15f, 0.05f, "ROTATION_90 -15 deg left tilt");

        // NaN / zero quaternion safety
        checkClose(GyroSteeringMath.rotationVectorToTiltDeg(Float.NaN, 0f, 0f, 1f, GyroSteeringMath.ROTATION_90),
                0f, 1e-4f, "NaN quaternion returns 0");
        checkClose(GyroSteeringMath.rotationVectorToTiltDeg(0f, 0f, 0f, 0f, GyroSteeringMath.ROTATION_90),
                0f, 1e-4f, "zero quaternion returns 0");
    }

    private static void testAccelTiltAndGyroRateProjection() {
        // Upright phone in ROTATION_90 leaning back 45 deg comfortably:
        // Level: g = (9.81*cos45, 0, 9.81*sin45) -> tilt == 0
        float g = 9.81f;
        float c45 = (float) Math.cos(Math.toRadians(45));
        float s45 = (float) Math.sin(Math.toRadians(45));
        checkClose(GyroSteeringMath.accelToTiltDeg(g * c45, 0f, g * s45, GyroSteeringMath.ROTATION_90),
                0f, 1e-3f, "45-deg angled level posture reads 0 deg");

        // Tilted 30 deg right (screen-left +Y up -> gy = +g * sin(30))
        float sin30 = 0.5f;
        float cos30 = (float) Math.sqrt(1.0 - 0.25);
        float degRight = GyroSteeringMath.accelToTiltDeg(g * cos30, g * sin30, 0f, GyroSteeringMath.ROTATION_90);
        checkClose(degRight, 30f, 0.05f, "accel 30 deg right in ROTATION_90");
        float degRev = GyroSteeringMath.accelToTiltDeg(g * cos30, g * sin30, 0f, GyroSteeringMath.ROTATION_270);
        checkClose(degRev, -30f, 0.05f, "accel 30 deg flips sign in ROTATION_270");

        // Gyro rate projection:
        // Case 1: Upright phone (u = (1, 0, 0) in ROTATION_90), steering right clockwise -> gz = -1 rad/s
        float rateUpright = GyroSteeringMath.gyroTiltRateDegPerSec(
                0f, 0f, -1f, 1f, 0f, 0f, GyroSteeringMath.ROTATION_90);
        checkClose(rateUpright, 57.2958f, 0.05f, "upright clockwise gyro produces positive right tilt rate");

        // Case 2: Flat screen-up phone (u = (0, 0, 1) in ROTATION_90), lifting left edge -> gx = +1 rad/s
        float rateFlat = GyroSteeringMath.gyroTiltRateDegPerSec(
                1f, 0f, 0f, 0f, 0f, 1f, GyroSteeringMath.ROTATION_90);
        checkClose(rateFlat, 57.2958f, 0.05f, "flat screen-up gyro produces positive right tilt rate");

        // Case 3: Reverse landscape ROTATION_270 upright (u = (-1, 0, 0)), clockwise -> gz = -1 rad/s
        float rateRev270 = GyroSteeringMath.gyroTiltRateDegPerSec(
                0f, 0f, -1f, -1f, 0f, 0f, GyroSteeringMath.ROTATION_270);
        checkClose(rateRev270, 57.2958f, 0.05f, "ROTATION_270 upright clockwise gyro produces positive right tilt rate");

        // Near-zero accel (freefall) safety
        checkClose(GyroSteeringMath.accelToTiltDeg(0f, 0f, 0f, GyroSteeringMath.ROTATION_90),
                0f, 1e-4f, "zero accel returns 0");
    }

    private static void testComplementaryFusionAndVibrationRejection() {
        // 1. Sudden linear turn at 40 deg/s for 0.5s (0 -> 20 deg) with noisy accel jitter (+/- 6 deg)
        float angle = 0f;
        float dt = 0.01f;
        float maxErr = 0f;
        for (int i = 0; i < 50; i++) {
            float trueDeg = (i + 1) * dt * 40f;
            float noisyAccel = trueDeg + ((i % 2 == 0) ? 6f : -6f);
            angle = GyroSteeringMath.complementaryFilterStep(angle, noisyAccel, 40f, dt, 0.35f);
            float err = Math.abs(angle - trueDeg);
            if (err > maxErr) maxErr = err;
        }
        check(maxErr < 0.8f, "complementary filter rejects +/-6 deg accel vibration (maxErr=" + maxErr + ")");
        checkClose(angle, 20f, 0.6f, "tracks 20 deg turn accurately");

        // 2. Drift correction: hold stationary at true 10 deg with +2 deg/s gyro bias for 3 seconds
        float biased = 10f;
        for (int i = 0; i < 300; i++) {
            biased = GyroSteeringMath.complementaryFilterStep(biased, 10f, 2f, dt, 0.35f);
        }
        // Steady-state bias error is bias * tau = 2 * 0.35 = 0.70 deg (bounded, never drifts away!)
        checkClose(biased, 10.70f, 0.15f, "complementary filter bounds gyro bias drift cleanly");
    }

    private static void testDeadzoneSensitivityAndProportionalMapping() {
        float dz = 3.5f;
        float sens = 1.0f;

        // Inside deadzone -> exact 0
        checkClose(GyroSteeringMath.mapTiltToSteer(0f, 0f, dz, sens), 0f, 1e-5f, "0 deg is neutral");
        checkClose(GyroSteeringMath.mapTiltToSteer(3.49f, 0f, dz, sens), 0f, 1e-5f, "inside +deadzone is 0");
        checkClose(GyroSteeringMath.mapTiltToSteer(-3.50f, 0f, dz, sens), 0f, 1e-5f, "at -deadzone edge is 0");

        // Just outside deadzone -> tiny smooth start (zero jump!)
        float justOutside = GyroSteeringMath.mapTiltToSteer(3.75f, 0f, dz, sens);
        check(justOutside > 0f && justOutside < 0.03f, "no discontinuity at deadzone boundary: " + justOutside);

        // Strictly monotonic & proportional (NOT binary switch!)
        float prev = 0f;
        for (float deg = 4f; deg <= 28f; deg += 2f) {
            float cur = GyroSteeringMath.mapTiltToSteer(deg, 0f, dz, sens);
            check(cur > prev, "strictly monotonic increase at deg=" + deg);
            if (deg < 26f) {
                check(cur < 0.99f, "proportional intermediate value at deg=" + deg + " val=" + cur);
            }
            // Exact odd symmetry
            float neg = GyroSteeringMath.mapTiltToSteer(-deg, 0f, dz, sens);
            checkClose(neg, -cur, 1e-5f, "left/right exact symmetry at deg=" + deg);
            prev = cur;
        }
        checkClose(GyroSteeringMath.mapTiltToSteer(28f, 0f, dz, sens), 1f, 1e-4f, "full lock at 28 deg for sens=1.0");
        checkClose(GyroSteeringMath.mapTiltToSteer(60f, 0f, dz, sens), 1f, 1e-4f, "clamped at +1.0 beyond full lock");

        // Higher sensitivity reaches higher steering at same moderate tilt
        float lowSens = GyroSteeringMath.mapTiltToSteer(14f, 0f, dz, 0.6f);
        float midSens = GyroSteeringMath.mapTiltToSteer(14f, 0f, dz, 1.0f);
        float highSens = GyroSteeringMath.mapTiltToSteer(14f, 0f, dz, 1.6f);
        check(lowSens < midSens && midSens < highSens, "sensitivity monotonically increases response");

        // Neutral calibration offset shifts center cleanly
        checkClose(GyroSteeringMath.mapTiltToSteer(12f, 12f, dz, sens), 0f, 1e-5f, "calibrated +12 deg reads 0");
        float calRight = GyroSteeringMath.mapTiltToSteer(22f, 12f, dz, sens);
        float uncalRight = GyroSteeringMath.mapTiltToSteer(10f, 0f, dz, sens);
        checkClose(calRight, uncalRight, 1e-5f, "calibrated +22 from +12 matches uncalibrated +10");
    }

    private static void testFilterStateCalibrationAndOrientationSwitch() {
        GyroSteeringMath.FilterState fs = new GyroSteeringMath.FilterState();
        fs.setSurfaceRotation(GyroSteeringMath.ROTATION_90);
        fs.setParams(1.0f, 3.0f, 0f);

        // User holds device comfortably tilted +11 deg
        float[] qHold = axisAngleQuat(1f, 0f, 0f, 11f);
        for (int i = 0; i < 20; i++) {
            fs.onRotationVector(qHold[0], qHold[1], qHold[2], qHold[3], 0.02f);
        }
        check(fs.getSteering() > 0.2f, "before calibration, +11 deg steers right");

        // Press calibrate button -> neutral captures ~11 deg, steering immediately returns to 0
        float neutral = fs.calibrateNeutral();
        checkClose(neutral, 11f, 0.1f, "captured neutral matches holding tilt");
        checkClose(fs.getSteering(), 0f, 1e-4f, "calibrated posture outputs exact 0 steering");
        checkClose(fs.getRelativeTiltDeg(), 0f, 0.1f, "relative tilt is 0 right after calibration");

        // Tilt further right to +25 deg (+14 deg relative -> positive steer)
        float[] qTurnR = axisAngleQuat(1f, 0f, 0f, 25f);
        for (int i = 0; i < 25; i++) {
            fs.onRotationVector(qTurnR[0], qTurnR[1], qTurnR[2], qTurnR[3], 0.02f);
        }
        check(fs.getSteering() > 0.35f && fs.getSteering() < 0.85f, "tilting +14 deg past neutral gives proportional right steer");

        // Tilt left back to -3 deg (-14 deg relative -> negative steer)
        float[] qTurnL = axisAngleQuat(1f, 0f, 0f, -3f);
        for (int i = 0; i < 30; i++) {
            fs.onRotationVector(qTurnL[0], qTurnL[1], qTurnL[2], qTurnL[3], 0.02f);
        }
        check(fs.getSteering() < -0.35f && fs.getSteering() > -0.85f, "tilting -14 deg from neutral gives proportional left steer");

        // Orientation flip ROTATION_90 -> ROTATION_270 resets filter smoothly without stale spike
        fs.setSurfaceRotation(GyroSteeringMath.ROTATION_270);
        check(!fs.isInitialized(), "orientation flip re-anchors filter");
        checkClose(fs.getSteering(), 0f, 1e-4f, "orientation flip clears stale steering");

        // Test complementary gyro + accel pipeline on FilterState
        fs.setParams(1.0f, 2.5f, 0f);
        fs.setSurfaceRotation(GyroSteeringMath.ROTATION_90);
        float g = 9.81f;
        for (int i = 0; i < 30; i++) {
            // Upright + tilted 18 deg right
            float rad = (float) Math.toRadians(18.0);
            fs.onAccelerometer(g * (float) Math.cos(rad), g * (float) Math.sin(rad), 0f, 0.02f, false);
            fs.onGyroscope(0f, 0f, 0f, 0.02f);
        }
        check(fs.getSteering() > 0.45f, "complementary accel+gyro pipeline steers right on 18 deg tilt");
    }

    private static void testModeCombination() {
        // MODE_BUTTONS ignores gyro
        checkClose(GyroSteeringMath.combineSteering(GyroSteeringMath.MODE_BUTTONS, -1f, 0f, 0.8f),
                -1f, 1e-5f, "BUTTONS uses touch only");
        checkClose(GyroSteeringMath.combineSteering(GyroSteeringMath.MODE_BUTTONS, 0f, 0f, 0.8f),
                0f, 1e-5f, "BUTTONS ignores gyro when touch neutral");

        // MODE_GYRO ignores touch steer, uses gyro
        checkClose(GyroSteeringMath.combineSteering(GyroSteeringMath.MODE_GYRO, -1f, 0f, 0.45f),
                0.45f, 1e-5f, "GYRO uses gyro value");

        // MODE_HYBRID: touch takes priority when pressed, gyro takes over smoothly when released
        checkClose(GyroSteeringMath.combineSteering(GyroSteeringMath.MODE_HYBRID, -1f, 0f, 0.45f),
                -1f, 1e-5f, "HYBRID gives touch button instant priority");
        checkClose(GyroSteeringMath.combineSteering(GyroSteeringMath.MODE_HYBRID, 0f, 0f, 0.45f),
                0.45f, 1e-5f, "HYBRID uses gyro when touch steer is neutral");

        // Keyboard overrides all modes cleanly
        checkClose(GyroSteeringMath.combineSteering(GyroSteeringMath.MODE_GYRO, 0f, -1f, 0.7f),
                -1f, 1e-5f, "keyboard overrides GYRO");
        checkClose(GyroSteeringMath.combineSteering(GyroSteeringMath.MODE_HYBRID, 1f, -1f, 0.7f),
                -1f, 1e-5f, "keyboard overrides HYBRID");
    }

    public static void main(String[] args) {
        testRotationVectorTiltProjection();
        testAccelTiltAndGyroRateProjection();
        testComplementaryFusionAndVibrationRejection();
        testDeadzoneSensitivityAndProportionalMapping();
        testFilterStateCalibrationAndOrientationSwitch();
        testModeCombination();
        System.out.println("PASS: GyroSteeringMathTest (" + assertions + " assertions passed)");
    }
}
