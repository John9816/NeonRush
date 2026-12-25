package com.neonrush.game;

import android.content.SharedPreferences;

/**
 * 产品级全局设置持久化（画质分级、音效/BGM 音量、操作布局、帧率显示、首次引导标记）。
 * 使用独立 cfg_* 键保存，并保持与旧版 sound 键完全兼容，不触碰 bestLap / mode / car / track / ws_* 键。
 */
public final class GameSettings {

    public static final int QUALITY_LOW = 0;    // 流畅
    public static final int QUALITY_MEDIUM = 1; // 均衡
    public static final int QUALITY_HIGH = 2;   // 高清

    public static final String[] QUALITY_LABELS = {"流畅", "均衡", "高清"};
    public static final String[] QUALITY_DESCS = {
            "关闭抗锯齿与阴影 · 静态主菜单 · 适合入门机型",
            "开启边缘抗锯齿、实景主菜单与地面倒影 · 帧率画质均衡",
            "高清抗锯齿与微锐化 · 完整霓虹反射、全量改装店与双层清漆"
    };

    public static final int CTRL_SIZE_NORMAL = 0;
    public static final int CTRL_SIZE_LARGE = 1;
    public static final int CTRL_SIZE_XLARGE = 2;
    public static final String[] CTRL_SIZE_LABELS = {"标准", "偏大", "特大"};

    public static final float STEER_SENS_MIN = 0.60f;
    public static final float STEER_SENS_MAX = 1.50f;
    public static final float STEER_SENS_DEFAULT = 1.00f;

    public static final int STEER_MODE_BUTTONS = GyroSteeringMath.MODE_BUTTONS;
    public static final int STEER_MODE_GYRO = GyroSteeringMath.MODE_GYRO;
    public static final int STEER_MODE_HYBRID = GyroSteeringMath.MODE_HYBRID;
    public static final int STEER_MODE_SLIDE = 3;
    public static boolean usesGyro(int mode) {
        return mode == STEER_MODE_GYRO || mode == STEER_MODE_HYBRID;
    }
    public static final String[] STEER_MODE_LABELS = {"按键", "陀螺仪", "按键+陀螺仪", "滑动"};

    public static final float GYRO_SENS_MIN = GyroSteeringMath.SENS_MIN;
    public static final float GYRO_SENS_MAX = GyroSteeringMath.SENS_MAX;
    public static final float GYRO_SENS_DEFAULT = GyroSteeringMath.SENS_DEFAULT;

    public static final float GYRO_DEADZONE_MIN = GyroSteeringMath.DEADZONE_MIN_DEG;
    public static final float GYRO_DEADZONE_MAX = GyroSteeringMath.DEADZONE_MAX_DEG;
    public static final float GYRO_DEADZONE_DEFAULT = GyroSteeringMath.DEADZONE_DEFAULT_DEG;

    public static final float GYRO_NEUTRAL_CLAMP = GyroSteeringMath.NEUTRAL_CLAMP_DEG;

    private static final String KEY_LEGACY_SOUND = "sound";
    private static final String KEY_QUALITY = "cfg_quality";
    private static final String KEY_SFX_VOL = "cfg_sfx_vol";
    private static final String KEY_BGM_ON = "cfg_bgm_on";
    private static final String KEY_BGM_VOL = "cfg_bgm_vol";
    private static final String KEY_CTRL_SIZE = "cfg_ctrl_size";
    private static final String KEY_LEFT_HAND = "cfg_left_hand";
    private static final String KEY_SHOW_FPS = "cfg_show_fps";
    private static final String KEY_TUTORIAL_SEEN = "cfg_tutorial_seen";
    private static final String KEY_STEER_SENS = "cfg_steer_sens";
    private static final String KEY_STEER_MODE = "cfg_steer_mode";
    private static final String KEY_GYRO_SENS = "cfg_gyro_sens";
    private static final String KEY_GYRO_DEADZONE = "cfg_gyro_deadzone";
    private static final String KEY_GYRO_NEUTRAL = "cfg_gyro_neutral";
    private static final String KEY_HAPTICS = "cfg_haptics";

    public int qualityTier = QUALITY_HIGH;
    public boolean sfxEnabled = true;
    public float sfxVolume = 0.85f;
    public boolean bgmEnabled = true;
    public float bgmVolume = 0.45f;
    public int controlSize = CTRL_SIZE_NORMAL;
    public boolean leftHandMode = false;
    public boolean showFps = false;
    public boolean tutorialSeen = false;
    public float steerSensitivity = STEER_SENS_DEFAULT;
    public int steerMode = STEER_MODE_BUTTONS;
    public float gyroSensitivity = GYRO_SENS_DEFAULT;
    public float gyroDeadzoneDeg = GYRO_DEADZONE_DEFAULT;
    public float gyroNeutralDeg = 0.0f;
    public boolean hapticsEnabled = true;

    public void sanitize() {
        qualityTier = clampInt(qualityTier, QUALITY_LOW, QUALITY_HIGH);
        sfxVolume = clampFloat(sfxVolume, 0f, 1f);
        bgmVolume = clampFloat(bgmVolume, 0f, 1f);
        controlSize = clampInt(controlSize, CTRL_SIZE_NORMAL, CTRL_SIZE_XLARGE);
        steerSensitivity = clampFloat(steerSensitivity, STEER_SENS_MIN, STEER_SENS_MAX);
        steerMode = clampInt(steerMode, STEER_MODE_BUTTONS, STEER_MODE_SLIDE);
        gyroSensitivity = clampFloat(gyroSensitivity, GYRO_SENS_MIN, GYRO_SENS_MAX);
        gyroDeadzoneDeg = clampFloat(gyroDeadzoneDeg, GYRO_DEADZONE_MIN, GYRO_DEADZONE_MAX);
        gyroNeutralDeg = clampFloat(gyroNeutralDeg, -GYRO_NEUTRAL_CLAMP, GYRO_NEUTRAL_CLAMP);
    }

    public boolean anyAudioActive() {
        return (sfxEnabled && sfxVolume > 0.01f) || (bgmEnabled && bgmVolume > 0.01f);
    }

    public static float controlScaleFactor(int controlSize) {
        switch (clampInt(controlSize, CTRL_SIZE_NORMAL, CTRL_SIZE_XLARGE)) {
            case CTRL_SIZE_LARGE:
                return 1.13f;
            case CTRL_SIZE_XLARGE:
                return 1.25f;
            default:
                return 1.0f;
        }
    }

    public static int computeResultStars(int mode, int position, boolean newBest, int bestLapMs) {
        // 0: Time Trial, 1: Street GP, 2: Elimination
        if (mode == 0) {
            if (newBest || (bestLapMs > 0 && bestLapMs <= 48000)) return 3;
            if (bestLapMs > 0 && bestLapMs <= 62000) return 2;
            return 1;
        }
        if (position <= 1) return 3;
        if (position <= 3) return 2;
        return 1;
    }

    public static GameSettings load(SharedPreferences prefs) {
        final GameSettings s = new GameSettings();
        if (prefs == null) {
            s.sanitize();
            return s;
        }
        s.qualityTier = prefs.getInt(KEY_QUALITY, QUALITY_HIGH);
        s.sfxEnabled = prefs.getBoolean(KEY_LEGACY_SOUND, true);
        s.sfxVolume = prefs.getFloat(KEY_SFX_VOL, 0.85f);
        s.bgmEnabled = prefs.getBoolean(KEY_BGM_ON, true);
        s.bgmVolume = prefs.getFloat(KEY_BGM_VOL, 0.45f);
        s.controlSize = prefs.getInt(KEY_CTRL_SIZE, CTRL_SIZE_NORMAL);
        s.leftHandMode = prefs.getBoolean(KEY_LEFT_HAND, false);
        s.showFps = prefs.getBoolean(KEY_SHOW_FPS, false);
        s.tutorialSeen = prefs.getBoolean(KEY_TUTORIAL_SEEN, false);
        s.steerSensitivity = prefs.getFloat(KEY_STEER_SENS, STEER_SENS_DEFAULT);
        s.steerMode = prefs.getInt(KEY_STEER_MODE, STEER_MODE_BUTTONS);
        s.gyroSensitivity = prefs.getFloat(KEY_GYRO_SENS, GYRO_SENS_DEFAULT);
        s.gyroDeadzoneDeg = prefs.getFloat(KEY_GYRO_DEADZONE, GYRO_DEADZONE_DEFAULT);
        s.gyroNeutralDeg = prefs.getFloat(KEY_GYRO_NEUTRAL, 0.0f);
        s.hapticsEnabled = prefs.getBoolean(KEY_HAPTICS, true);
        s.sanitize();
        return s;
    }

    public void save(SharedPreferences prefs) {
        if (prefs == null) return;
        sanitize();
        prefs.edit()
                .putInt(KEY_QUALITY, qualityTier)
                .putBoolean(KEY_LEGACY_SOUND, sfxEnabled)
                .putFloat(KEY_SFX_VOL, sfxVolume)
                .putBoolean(KEY_BGM_ON, bgmEnabled)
                .putFloat(KEY_BGM_VOL, bgmVolume)
                .putInt(KEY_CTRL_SIZE, controlSize)
                .putBoolean(KEY_LEFT_HAND, leftHandMode)
                .putBoolean(KEY_SHOW_FPS, showFps)
                .putBoolean(KEY_TUTORIAL_SEEN, tutorialSeen)
                .putFloat(KEY_STEER_SENS, steerSensitivity)
                .putInt(KEY_STEER_MODE, steerMode)
                .putFloat(KEY_GYRO_SENS, gyroSensitivity)
                .putFloat(KEY_GYRO_DEADZONE, gyroDeadzoneDeg)
                .putFloat(KEY_GYRO_NEUTRAL, gyroNeutralDeg)
                .putBoolean(KEY_HAPTICS, hapticsEnabled)
                .apply();
    }

    private static int clampInt(int v, int lo, int hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    private static float clampFloat(float v, float lo, float hi) {
        if (Float.isNaN(v) || Float.isInfinite(v)) return lo;
        return v < lo ? lo : (v > hi ? hi : v);
    }
}
