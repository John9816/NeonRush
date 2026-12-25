package com.neonrush.game;import android.app.Activity;import android.annotation.SuppressLint;import android.content.ActivityNotFoundException;import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Display;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * Single activity that hosts the native GL renderer, the in-race HUD, the
 * menus and the touch / keyboard input for APEX CIRCUIT.
 * No XML layouts: everything is built in code.
 */
public class MainActivity extends Activity {
    final UpdateController update = new UpdateController(this);
    final SettingsController settings = new SettingsController(this);
    final MenuController menu = new MenuController(this);
    final WorkshopController workshop = new WorkshopController(this);
    final HudController hud = new HudController(this);

    private static final int CMD_START = 0;
    private static final int CMD_PAUSE = 1;
    private static final int CMD_RESUME = 2;
    private static final int CMD_TO_MENU = 3;
    private static final int CMD_BEGIN_RACE_TRANSITION = 4;
    private static final int CMD_MENU_CAMERA_NUDGE = 5;
    private static final int CMD_SET_BEST = 6;
    private static final int CMD_SET_QUALITY = 7;
    private static final int CMD_SELECT_CAR = 8;
    private static native void nativeGameCommand(int command, int a, int b);

    private static final int CMD_ENTER_WORKSHOP = 0;
    private static final int CMD_EXIT_WORKSHOP = 1;
    private static final int CMD_WORKSHOP_DRAG = 2;
    private static final int CMD_WORKSHOP_ZOOM = 3;
    private static final int CMD_WORKSHOP_INTERACT = 4;
    private static final int CMD_WORKSHOP_FOCUS = 5;
    private static final int CMD_WORKSHOP_SHOW_EXHAUST = 6;
    private static final int CMD_WORKSHOP_PART_FEEDBACK = 7;
    private static native void nativeWorkshopCommand(int command, int a, float x, float y);

    // ------------------------------------------------------------ native contract
    static {
        System.loadLibrary("neonrush");
    }

    public static native void nativeInit(AssetManager assets);
    public static native void nativeResize(int w, int h);
    public static native void nativeFrame(float dt);
    /** Mode and track IDs follow MODE_TITLES and TRACK_TITLES. */
    public static void nativeStart(int mode, int track) { nativeGameCommand(CMD_START, mode, track); }
    private static native void nativeStartConfigured(int mode, int track, int difficulty, int weather);
    private static native int[] nativeFinalRanks();
    public static void nativePause() { nativeGameCommand(CMD_PAUSE, 0, 0); }
    public static void nativeResume() { nativeGameCommand(CMD_RESUME, 0, 0); }
    public static void nativeToMenu() { nativeGameCommand(CMD_TO_MENU, 0, 0); }
    /** Steering: left=-1/right=+1; throttle=0..1; brake takes priority. */
    public static native void nativeSetControls(float steer, float throttle, boolean brake, boolean boost, boolean drift, boolean automatic, boolean reset);
    /** Steering sensitivity multiplier in [0.60, 1.50], default 1.0. */
    public static native void nativeSetSteerSensitivity(float sensitivity);
    static native float[] nativeControlTelemetry(); // atomic input + observed steering, for device regression tests
    public static float nativeDriftIntensity() { return RaceSnapshot.readCurrent().driftIntensity(); }
    public static int nativeBoostState() { return RaceSnapshot.readCurrent().boostState(); }
    public static float nativePlayerSteer() { return RaceSnapshot.readCurrent().playerSteer(); }
    public static int nativeLapDeltaMs() { return RaceSnapshot.readCurrent().lapDeltaMs(); }
    public static native float[] nativeGhostPos();
    public static native float[] nativeBoostPadMinimap();
    public static native int[] nativeRaceStats();
    /** 0 MENU, 1 PLAYING, 2 PAUSED, 3 RESULT. */
    public static native int nativeState();
    public static float nativeSpeedKmh() { return RaceSnapshot.readCurrent().speedKmh(); }
    public static int nativeGear() { return RaceSnapshot.readCurrent().gear(); }
    public static float nativeRpm() { return RaceSnapshot.readCurrent().rpm(); }
    public static int nativePosition() { return RaceSnapshot.readCurrent().position(); }
    public static int nativeTotalCars() { return RaceSnapshot.readCurrent().totalCars(); }
    public static int nativeLap() { return RaceSnapshot.readCurrent().lap(); }
    public static int nativeTotalLaps() { return RaceSnapshot.readCurrent().totalLaps(); }
    public static int nativeLapTimeMs() { return RaceSnapshot.readCurrent().lapTimeMs(); }
    public static int nativeBestLapMs() { return RaceSnapshot.readCurrent().bestLapMs(); }
    public static int nativeLastLapMs() { return RaceSnapshot.readCurrent().lastLapMs(); }
    public static int nativeRaceTimeMs() { return RaceSnapshot.readCurrent().raceTimeMs(); }
    /** 3.0 -> 0.0 while counting down; negative once racing. */
    public static float nativeCountdown() { return RaceSnapshot.readCurrent().countdown(); }
    public static float nativeBoost() { return RaceSnapshot.readCurrent().boost(); }
    public static int nativeFinalPosition() { return nativePosition(); }
    public static int nativeMode() { return RaceSnapshot.readCurrent().mode(); }
    /** bitmask: 1 crash, 2 boost, 4 lap, 8 race finished, 16 countdown tick, 32 off track. */
    public static native int nativeConsumeEvents();
    public static void nativeSetBest(int ms) { nativeGameCommand(CMD_SET_BEST, ms, 0); }
    public static native int nativeBest();
    public static native int nativeMinimapCount();
    public static native void nativeGetMinimap(float[] out);
    public static native int nativeCarCount();
    public static native void nativeGetCars(float[] out);
    // ---- vehicle selection (native engine models) ----
    public static native int nativeCarModelCount();
    /** "NAME|TAGLINE|DRIVE|PRICE_K|TOP_KMH|GRIP". */
    public static native String nativeCarModelInfo(int idx);
    public static native int nativeCarDrive(int idx);
    public static void nativeSelectCar(int car) { nativeGameCommand(CMD_SELECT_CAR, car, 0); }
    public static native int nativeSelectedCar();
    public static native String nativeCarName();
    public static native int nativeCarDriveType();
    public static native boolean nativeReady();
    public static native boolean nativeFirstFrameReady();
    public static void nativeBeginRaceTransition() { nativeGameCommand(CMD_BEGIN_RACE_TRANSITION, 0, 0); }
    public static void nativeMenuCameraNudge(int track) { nativeGameCommand(CMD_MENU_CAMERA_NUDGE, track, 0); }
    public static void nativeWorkshopPartFeedback(int category) { nativeWorkshopCommand(CMD_WORKSHOP_PART_FEEDBACK, category, 0, 0); }
    // ---- workshop customization & 3D showcase ----
    public static void nativeEnterWorkshop() { nativeWorkshopCommand(CMD_ENTER_WORKSHOP, 0, 0, 0); }
    public static void nativeExitWorkshop() { nativeWorkshopCommand(CMD_EXIT_WORKSHOP, 0, 0, 0); }
    public static void nativeWorkshopDrag(float dx, float dy) { nativeWorkshopCommand(CMD_WORKSHOP_DRAG, 0, dx, dy); }
    public static void nativeWorkshopZoom(float delta) { nativeWorkshopCommand(CMD_WORKSHOP_ZOOM, 0, delta, 0); }
    public static void nativeWorkshopInteract(boolean doors, boolean hood, boolean trunk, boolean lights) { nativeWorkshopCommand(CMD_WORKSHOP_INTERACT, (doors ? 1 : 0) | (hood ? 2 : 0) | (trunk ? 4 : 0) | (lights ? 8 : 0), 0, 0); }
    public static void nativeWorkshopFocus(int tab) { nativeWorkshopCommand(CMD_WORKSHOP_FOCUS, tab, 0, 0); }
    public static void nativeWorkshopShowExhaust(boolean show) { nativeWorkshopCommand(CMD_WORKSHOP_SHOW_EXHAUST, show ? 1 : 0, 0, 0); }
    public static void nativeSetQuality(int tier) { nativeGameCommand(CMD_SET_QUALITY, tier, 0); }
    public static float nativeFps() { return RaceSnapshot.readCurrent().fps(); }
    public static native void nativeSetWorkshopConfig(
            int bodyModel, int paintRgb, int wrapStyle, int spoilerStyle,
            int wheelStyle, int wheelColor, int underglowColor, int exhaustColor);
    public static native void nativeSetPlateTexture(int[] argbPixels, int w, int h);

    // ------------------------------------------------------------ constants
    static final int STATE_MENU = 0;
    static final int STATE_PLAYING = 1;
    private static final int STATE_PAUSED = 2;
    static final int STATE_RESULT = 3;
    private static final int STATE_WORKSHOP = 4;

    private static final int MODE_TIME_TRIAL = 0;
    private static final int MODE_GRAND_PRIX = 1;
    private static final int MODE_ELIMINATION = 2;

    /** Event bitmask returned by nativeConsumeEvents(). */
    static final int EVENT_CRASH = 1, EVENT_HARD_HIT = 2048;
    static final int EVENT_BOOST = 2;
    static final int EVENT_LAP = 4;
    static final int EVENT_FINISH = 8;
    private static final int EVENT_TICK = 16;
    static final int EVENT_OFF_TRACK = 32;
    static final int EVENT_CHECKPOINT = 4096;
    static final int EVENT_LANDING = 8192;
    static final int EVENT_MINI_BOOST = 64;
    static final int EVENT_PAD_BOOST = 128;
    private static final int EVENT_GO = 256;
    static final int EVENT_LAUNCH_GOOD = 512;
    static final int EVENT_LAUNCH_PERFECT = 1024;

    private static final String PREFS_NAME = "apex";
    private static final String KEY_BEST = "bestLap";
    private static final String KEY_SOUND = "sound";
    private static final String KEY_MODE = "mode";
    private static final String KEY_CAR = "car";
    private static final String KEY_TRACK = "track";

    private static final long POLL_MS = 50L;
    private static final float MAX_FRAME_DT = 0.05f;
    static final int MAX_CARS = 16;
    static final int REQUEST_INSTALL_PERMISSION = 1001;

    // Shared Muse night showroom palette. Keep these aliases for existing controllers.
    static final int COLOR_CARBON = DesignTheme.BACKGROUND;
    private static final int COLOR_PANEL = DesignTheme.SURFACE_RAISED;
    static final int COLOR_ROW_SELECTED = DesignTheme.SURFACE_PRESSED;
    static final int COLOR_BORDER = DesignTheme.BORDER;
    static final int COLOR_WHITE = DesignTheme.TEXT_PRIMARY;
    static final int COLOR_GREY = DesignTheme.TEXT_SECONDARY;
    static final int COLOR_RED = DesignTheme.CYAN_MUTED;
    static final int COLOR_CYAN = DesignTheme.CYAN;
    private static final int COLOR_MAGENTA = DesignTheme.DANGER;
    static final int COLOR_AMBER = DesignTheme.AMBER;
    static final int COLOR_GREEN = DesignTheme.CYAN;
    static final int COLOR_SCRIM = DesignTheme.SCRIM;
    static final int COLOR_SCRIM_MENU = 0xE605080C;

    static final String KEY_AUTO_THROTTLE = "autoThrottle";

    static final int MODE_DRIFT = 3, MODE_CHECKPOINT = 4;
    static final String[] MODE_TITLES = {"计时挑战", "街头竞速", "淘汰挑战", "漂移挑战", "检查点冲刺"};
    static final String[] MODE_SHORT = {"计时", "竞速", "淘汰", "漂移", "冲刺"};
    static final String[] MODE_SUBS = {
            "独自计时 · 3 圈 · 挑战最快圈速",
            "6 辆车 · 3 圈 · 争夺冠军",
            "每 15 秒淘汰最后一名",
            "60 秒 · 持续漂移可提高倍率",
            "8 个检查点 · 前 7 个各加 5 秒"
    };
    static final String[] TRACK_TITLES = TrackCatalog.TITLES;
    static final String ASSET_MENU_BG = "images/menu-bg.jpg";
    static final String[] TRACK_CARD_ASSETS = {
            "images/track-sunset.jpg",
            "images/track-mountain.jpg",
            "images/track-circuit.jpg",
            "images/track-canyon.jpg",
            "images/track-pines.jpg"
    };
    private static final String[] LOADING_TIPS = {
            "提示：设置中可切换「按键 / 陀螺仪 / 按键+陀螺仪」三种操控方式，并一键校准中立握姿！",
            "提示：发车倒计时期间轻踩油门对准绿区转速，绿灯亮起即可触发「完美弹射起步」！",
            "提示：入弯按住「漂移」+ 转向快速集气，松开触发漂移小喷，满槽一键释放超级大喷！",
            "提示：小地图青绿圆点为加速带位置，蓝色光环为最佳圈幽灵进度，右上角实时显示圈速差值！",
            "提示：汽车工坊已收录五款实车模型，支持轮毂/尾翼/霓虹底盘灯改装及开关车门交互！"
    };

    // Drive types (mirror nativeCarDrive()).
    private static final int DRIVE_ELECTRIC = 0;
    private static final int DRIVE_HYBRID = 1;
    private static final int DRIVE_PETROL = 2;
    private static final String[] DRIVE_LABELS = {"纯电", "混动", "燃油"};

    // Fallback model data used when nativeCarModelInfo() is unavailable.
    static final String[] CAR_NAMES = {
            "雷霆·新锐", "雷霆·疾电", "凌风·先锋", "凌风·破晓", "烈焰·追影", "烈焰·极夜"
    };
    private static final int[] CAR_DRIVES = {
            DRIVE_ELECTRIC, DRIVE_ELECTRIC, DRIVE_HYBRID, DRIVE_HYBRID, DRIVE_PETROL, DRIVE_PETROL
    };
    private static final String[] CAR_TOPS = {"223", "266", "238", "291", "255", "330"};
    static final int CAR_MODEL_COUNT = 6;

    // ------------------------------------------------------------ views
    private final RecordsController records = new RecordsController(this);
    private FrameLayout rootLayout;
    private ScrollView resultScroll;
    private Button tutorialGo, tutorialSkip;

    void showRecords() {
        if (gameState == STATE_MENU && !raceTransitionPending) records.show(rootLayout);
    }
    private GLSurfaceView glView;
    RaceControlsView raceControls;

    private FrameLayout pauseOverlay;
    private FrameLayout resultOverlay;
    private FrameLayout tutorialOverlay;
    private FrameLayout loadingOverlay;
    private Button loadingRetry;
    private LinearLayout lowFpsBanner;
    private TextView performanceMessage;

    ProgressBarView loadingBar;
    private TextView loadingTipView;
    private TextView loadingTitleView;
    private TextView resultStars;

    private TextView pauseInfoView;
    private Button pauseCalibrateBtn;

    boolean raceTransitionPending;

    private TextView resultTitle;
    private TextView resultSubtitle;
    private TextView resultPos;
    private TextView resultTotal;
    private TextView resultBest;
    private TextView resultLast;
    private TextView resultNewBest;
    private TextView resultLapsView;
    private TextView resultStatsView;

    // ------------------------------------------------------------ update state

    // ------------------------------------------------------------ state
    final FeaturePages featurePages = new FeaturePages(this);
    static final String[] WEATHER = {"黄昏", "夜晚", "雨夜"};
    int weather;
    Career career;
    Progression progression;

    void saveProgression(SharedPreferences.Editor editor) {
        editor.putInt("feature_awards", progression.awards)
                .putInt("feature_raced_bodies", progression.racedBodies).apply();
    }

    void notifyAwards(java.util.List<String> awards) {
        if (!awards.isEmpty()) Toast.makeText(this, "成就解锁 · " + String.join("、", awards), Toast.LENGTH_LONG).show();
    }

    private static final String CAREER_KEY = "feature_career";
    private record RacePlan(int mode, int track, int difficulty, int weather, int station, DailyChallenge daily) {}
    private static volatile RacePlan activePlan;
    private static String resultProgress = "";
    private TextView resultProgressView;
    FrameLayout featureRoot() { return rootLayout; }

    void resetCareer() {
        career = new Career();
        prefs.edit().putString(CAREER_KEY, career.encode()).apply();
    }

    void startCareer() {
        if (gameState != STATE_MENU || career.complete()) return;
        Career.Stage stage = Career.STAGES[career.next];
        launchRace(new RacePlan(stage.mode(), stage.track(), stage.difficulty(), stage.weather(), career.next, null));
    }

    DailyChallenge.Streak dailyStreak() {
        return new DailyChallenge.Streak(prefs.getLong("feature_daily_day", Long.MIN_VALUE),
                prefs.getInt("feature_daily_streak", 0), prefs.getInt("feature_daily_best", 0));
    }

    void startDaily(DailyChallenge goal) {
        if (gameState != STATE_MENU) return;
        if (goal.day() != java.time.LocalDate.now().toEpochDay()) {
            featurePages.daily();
            Toast.makeText(this, "每日挑战已更新，请查看今天的目标", Toast.LENGTH_SHORT).show();
            return;
        }
        if (dailyStreak().claimed(goal.day())) { featurePages.daily(); return; }
        launchRace(new RacePlan(goal.mode(), goal.track(), 1, weather, -1, goal));
    }

    SharedPreferences prefs;
    GameSettings gameSettings;
    int bestLap;              // stored best lap in ms (0 = none yet)
    boolean soundEnabled;
    int selectedMode = MODE_GRAND_PRIX;
    int selectedTrack = 0;
    int selectedCar;
    boolean nativeCarApplied;   // nativeSelectCar() has been pushed for selectedCar
    private String carDisplayName = CAR_NAMES[0];
    private int carDisplayDrive = DRIVE_ELECTRIC;
    private String hudCarName = "";      // last name pushed to HUD / audio
    private int carInfoDrive = -1;      // last drive type pushed to HUD / audio (-1 = none)
    volatile int gameState = STATE_MENU;
    AudioEngine audio;
    GyroSteeringController gyroController;
    HapticManager haptics;
    private volatile boolean activityResumed;
    private volatile boolean windowFocused;
    private volatile boolean destroyed;
    private boolean freshRace;
    // The native session also survives Activity recreation, including its result screen.
    private static boolean resultRecorded;
    private static int bestBeforeResult;
    boolean initialLoadDismissed;
    int loadingProgress = 22;
    private boolean tutorialPendingStart;
    private Runnable pendingHideLoading;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private volatile long frameTimeNanos;

    // ------------------------------------------------------------ input state
    private boolean keyLeft, keyRight, keyGas, keyBoost, keyBrake, keyDrift;
    private boolean clearingControls, sentAutomatic;

    // Last values pushed to native (NaN forces a send after any state change).
    private float sentSteer = Float.NaN, sentThrottle = Float.NaN;
    private boolean sentBrake, sentBoost, sentDrift;

    // ------------------------------------------------------------ lifecycle
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
        }

        prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        weather = clamp(prefs.getInt("feature_weather", 1), 0, WEATHER.length - 1);
        career = Career.read(prefs.getString(CAREER_KEY, ""));
        gameSettings = GameSettings.load(prefs);
        bestLap = Math.max(0, prefs.getInt(KEY_BEST, 0));
        soundEnabled = gameSettings.sfxEnabled;
        selectedMode = clamp(prefs.getInt(KEY_MODE, MODE_GRAND_PRIX), 0, MODE_TITLES.length - 1);
        selectedTrack = clamp(prefs.getInt(KEY_TRACK, 0), 0, TRACK_TITLES.length - 1);
        selectedCar = clamp(prefs.getInt(KEY_CAR, 0), 0, CAR_MODEL_COUNT - 1);
        workshop.savedWorkshop = WorkshopConfig.load(prefs);
        workshop.activePreviewWorkshop = workshop.savedWorkshop.copy();
        progression = new Progression(prefs.getInt("feature_awards", 0), prefs.getInt("feature_raced_bodies", 0));

        UpdateApkProvider.cleanupFiles(this);
        update.updateManager = new UpdateManager(this, update.updateListener);

        buildUi();
        menu.selectMode(selectedMode);
        selectCar(selectedCar);
        menu.selectTrack(selectedTrack);
        menu.updateMenuBest();
        menu.refreshMenuVehicleBadge();
        applyStateUi(STATE_MENU);
        showLoadingOverlay("正在加载游戏…", 22);

        audio = new AudioEngine();
        audio.setDriveType(carDisplayDrive);   // apply the persisted car's voice
        haptics = new HapticManager(this);
        gyroController = new GyroSteeringController(this, (gyroSteer, relTiltDeg) -> {
            if (gameState == STATE_PLAYING) {
                pushControlsIfChanged(false);
            }
            if (settings.isSettingsOpen()) {
                settings.updateGyroSettingsLiveLabel();
            }
        });
        if (GameSettings.usesGyro(gameSettings.steerMode) && !gyroController.hasSensor()) {
            gameSettings.steerMode = GameSettings.STEER_MODE_BUTTONS;
            gameSettings.save(prefs);
        }
        applySettingsEverywhere(false);

        // 启动后异步静默检查一次更新（不阻塞菜单与渲染循环）
        update.updateManager.checkForUpdate(false);

        // Android 13+ dispatches BACK through the predictive-back dispatcher,
        // which never reaches onKeyDown. Route it to handleBack() explicitly.
        if (Build.VERSION.SDK_INT >= 33) {
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::handleBack);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        activityResumed = true;
        handler.removeCallbacks(pollRunnable);
        handler.post(pollRunnable);
        frameTimeNanos = 0L;          // restart the dt clock
        if (glView != null) glView.onResume();
        if (audio != null) audio.setLifecyclePaused(false);
        syncGyroSensorState();
        setImmersive();
        if (update.awaitingInstallPermission) {
            update.handleReturnFromInstallPermission();
        }
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        rootLayout.requestApplyInsets();
        if (gyroController != null) {
            gyroController.updateSurfaceRotation(getDisplaySurfaceRotation());
        }
        setImmersive();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQUEST_INSTALL_PERMISSION && update.awaitingInstallPermission) {
            update.handleReturnFromInstallPermission();
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
        handler.removeCallbacks(pollRunnable);
        if (settings.isSettingsOpen()) gameSettings.save(prefs);
        activityResumed = false;
        if (gyroController != null) gyroController.stop();
        if (haptics != null) haptics.cancel();
        // Pause simulation & audio cleanly on background / incoming call / lock screen without losing progress.
        if (gameState == STATE_PLAYING) {
            try {
                nativePause();
                refreshState();
            } catch (Throwable ignored) {
            }
        }
        if (audio != null) audio.setLifecyclePaused(true);
        if (glView != null) glView.onPause();
        if (raceTransitionPending) nativePause();
        clearControls();
    }

    @Override
    protected void onDestroy() {
        activityResumed = false;
        if (gyroController != null) gyroController.stop();
        if (haptics != null) haptics.cancel();
        destroyed = true;
        handler.removeCallbacksAndMessages(null);
        pendingHideLoading = null;
        if (update.updateManager != null) {
            update.updateManager.destroy();
        }
        update.pendingInstallManifest = null;
        update.awaitingInstallPermission = false;
        if (audio != null) audio.stop();
        menu.releaseMenuBitmaps();
        super.onDestroy();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        windowFocused = hasFocus;
        if (hasFocus) setImmersive();
        if (!hasFocus && raceControls != null) {
            clearControls();
            if (gameState == STATE_PLAYING) { nativePause(); refreshState(); }
        }
    }

    /** Sticky immersive fullscreen: hides status and navigation bars. */
    void setImmersive() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(android.view.WindowInsets.Type.systemBars());
            }
        } else {
            @SuppressWarnings("deprecation")
            View decor = getWindow().getDecorView();
            decor.setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }

    // ------------------------------------------------------------ GL renderer
    private final GLSurfaceView.Renderer renderer = new GLSurfaceView.Renderer() {
        @Override
        public void onSurfaceCreated(GL10 gl, EGLConfig config) {
            try {
                frameTimeNanos = 0L;
                nativeInit(getAssets());
            } catch (Throwable ignored) {
                // Defensive guard: never crash or white-screen on GL context loss/driver quirk.
            }
        }

        @Override
        public void onSurfaceChanged(GL10 gl, int width, int height) {
            try {
                if (width > 0 && height > 0) nativeResize(width, height);
            } catch (Throwable ignored) {
            }
        }

        @Override
        public void onDrawFrame(GL10 gl) {
            try {
                final long now = System.nanoTime();
                float dt = frameTimeNanos == 0L ? 0.016f : (now - frameTimeNanos) * 1e-9f;
                frameTimeNanos = now;
                if (dt < 0f) dt = 0f;
                if (dt > MAX_FRAME_DT) dt = MAX_FRAME_DT;

                nativeFrame(dt);
                if (gameState == STATE_PLAYING && hud.hudView != null) hud.hudView.postInvalidateOnAnimation();
            } catch (Throwable ignored) {
            }
        }
    };

    // ------------------------------------------------------------ state polling
    private final Runnable pollRunnable = new Runnable() {
        @Override
        public void run() {
            if (!activityResumed) return;
            if (!raceTransitionPending) hud.pollOnce();
            handler.postDelayed(this, POLL_MS);
        }
    };

    /** Re-reads the native state immediately so button presses feel instant. */
    void refreshState() {
        final int state = nativeState();
        if (state != gameState) setGameState(state);
    }

    void setGameState(int state) {
        if (state == gameState) return;
        final int previous = gameState;
        gameState = state;
        clearControls();
        switch (state) {
            case STATE_RESULT -> captureResult();
            case STATE_PAUSED -> updatePauseOverlayInfo();
            case STATE_MENU -> {
                menu.updateMenuBest();
                if (update.pendingAutoUpdatePrompt && update.latestAvailableManifest != null) {
                    update.pendingAutoUpdatePrompt = false;
                    update.showUpdateAvailableDialog(update.latestAvailableManifest);
                }
            }
            case STATE_PLAYING -> {
                // A fresh race (not a resume) starts with a clean HUD.
                if (freshRace || previous == STATE_MENU || previous == STATE_RESULT) {
                    freshRace = false;
                    resultRecorded = false;
                    hud.resetRace();
                    raceControls.showGuidance();
                }
            }
            default -> { /* nothing extra */ }
        }
        applyStateUi(state);
        syncGyroSensorState();
        pushControlsIfChanged(true);
    }

    private void applyStateUi(int state) {
        setOverlayVisibleAnimated(menu.menuOverlay, state == STATE_MENU);
        if (workshop.workshopOverlay != null) {
            workshop.workshopOverlay.setVisibility(state == STATE_WORKSHOP ? View.VISIBLE : View.GONE);
        }
        setOverlayVisibleAnimated(pauseOverlay, state == STATE_PAUSED);
        setOverlayVisibleAnimated(resultOverlay, state == STATE_RESULT);
        hud.hudView.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
        raceControls.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
        if (state != STATE_PLAYING && lowFpsBanner != null) {
            lowFpsBanner.setVisibility(View.GONE);
        }
    }

    void setOverlayVisibleAnimated(View view, boolean visible) {
        if (view == null) return;
        if (visible) {
            if (view.getVisibility() != View.VISIBLE) {
                view.setAlpha(0f);
                view.setVisibility(View.VISIBLE);
                view.animate().alpha(1f).setDuration(190L).start();
            }
        } else if (view.getVisibility() == View.VISIBLE) {
            view.animate().cancel();
            view.setVisibility(View.GONE);
            view.setAlpha(1f);
        }
    }

    // ------------------------------------------------------------ race actions
    void startRace() {
        if (gameState != STATE_MENU || raceTransitionPending || !initialLoadDismissed) return;
        if (update.forceUpdateRequired && update.latestAvailableManifest != null) {
            update.showUpdateAvailableDialog(update.latestAvailableManifest);
            return;
        }
        prefs.edit()
                .putInt(KEY_MODE, selectedMode)
                .putInt(KEY_TRACK, selectedTrack)
                .apply();
        // First-time onboarding tutorial (shown once, skippable)
        if (gameSettings != null && !gameSettings.tutorialSeen && tutorialOverlay != null) {
            tutorialGo.setText("开始比赛");
            tutorialSkip.setVisibility(View.VISIBLE);
            tutorialPendingStart = true;
            setOverlayVisibleAnimated(tutorialOverlay, true);
            return;
        }
        launchRaceWithLoading(selectedMode, selectedTrack);
    }

    private void launchRaceWithLoading(int mode, int track) {
        launchRace(new RacePlan(mode, track, 1, weather, -1, null));
    }

    private void launchRace(RacePlan plan) {
        if (update.forceUpdateRequired && update.latestAvailableManifest != null) {
            update.showUpdateAvailableDialog(update.latestAvailableManifest);
            return;
        }
        int mode = plan.mode(), track = plan.track();
        if (raceTransitionPending || !initialLoadDismissed) return;
        raceTransitionPending = true;
        final boolean liveFromMenu = (gameState == STATE_MENU);
        if (audio != null) audio.playCameraWhoosh();
        if (liveFromMenu) {
            try {
                nativeBeginRaceTransition();
            } catch (Throwable ignored) {
            }
            if (menu.menuOverlay != null && menu.menuOverlay.getVisibility() == View.VISIBLE) {
                menu.menuOverlay.animate().alpha(0f).setDuration(220L).start();
            }
        }
        handler.postDelayed(() -> {
            if (!update.isActivityAlive()) return;
            if (update.forceUpdateRequired && update.latestAvailableManifest != null) {
                raceTransitionPending = false;
                if (liveFromMenu) nativeToMenu();
                menu.menuOverlay.animate().cancel();
                menu.menuOverlay.setAlpha(1f);
                update.showUpdateAvailableDialog(update.latestAvailableManifest);
                return;
            }
            showLoadingOverlay("正在前往赛道 · " + TRACK_TITLES[track] + " · " + WEATHER[plan.weather()], 65);
            glView.queueEvent(() -> {
                if (destroyed) return;
                boolean started = false;
                try {
                    nativeStartConfigured(mode, track, plan.difficulty(), plan.weather());
                    started = nativeState() == STATE_PLAYING;
                    if (started) {
                        activePlan = plan;
                        if (!activityResumed || !windowFocused) nativePause();
                    }
                } catch (RuntimeException | LinkageError error) {
                    android.util.Log.e("NeonRush", "Race start failed", error);
                }
                final boolean ok = started;
                handler.post(() -> {
                    if (!update.isActivityAlive()) return;
                    raceTransitionPending = false;
                    if (update.forceUpdateRequired && update.latestAvailableManifest != null) {
                        nativeToMenu();
                        refreshState();
                        menu.menuOverlay.animate().cancel();
                        menu.menuOverlay.setAlpha(1f);
                        loadingOverlay.setVisibility(View.GONE);
                        update.showUpdateAvailableDialog(update.latestAvailableManifest);
                        return;
                    }
                    if (!ok) {
                        if (liveFromMenu) nativeToMenu();
                        menu.menuOverlay.animate().cancel();
                        menu.menuOverlay.setAlpha(1f);
                        loadingOverlay.setVisibility(View.GONE);
                        Toast.makeText(this, "赛道加载失败，请重新开始比赛", Toast.LENGTH_LONG).show();
                        return;
                    }
                    freshRace = true;
                    resultRecorded = false;
                    if (!activityResumed || !windowFocused) nativePause();
                    refreshState();
                    loadingBar.setProgress(100);
                    hideLoadingOverlayDelayed(0L);
                });
            });
        }, liveFromMenu ? 220L : 0L);
    }

    /** Restart / retry the current mode on the selected circuit. */
    private void restartRace() {
        if (update.forceUpdateRequired && update.latestAvailableManifest != null) {
            update.showUpdateAvailableDialog(update.latestAvailableManifest);
            return;
        }
        if (activePlan != null) launchRace(activePlan);
        else launchRaceWithLoading(nativeMode(), selectedTrack);
    }

    private void captureResult() {
        final RaceSnapshot snapshot = RaceSnapshot.readCurrent();
        final int mode = clamp(snapshot.mode(), 0, MODE_TITLES.length - 1);
        final int position = snapshot.position();
        final int total = snapshot.raceTimeMs();
        final int best = snapshot.bestLapMs() <= total ? Math.max(0, snapshot.bestLapMs()) : 0;
        final int last = snapshot.lastLapMs() <= total ? Math.max(0, snapshot.lastLapMs()) : 0;

        if (!resultRecorded) {
            bestBeforeResult = bestLap;
            resultProgress = "";
        }
        final int previousBest = bestBeforeResult;
        final boolean newBest = total > 0 && position > 0 && best > 0 && best <= total && (previousBest <= 0 || best < previousBest);
        if (newBest && !resultRecorded) {
            bestLap = best;
        }
        nativeSetBest(bestLap);

        final boolean raceMode = RaceHistory.hasRaceRanking(mode);
        resultTitle.animate().cancel();
        resultTitle.setAlpha(1f);
        resultTitle.setText(newBest ? (previousBest > 0 ? "刷新个人纪录！" : "首个圈速纪录！")
                : (raceMode ? "比赛完成" : MODE_TITLES[mode] + "结束"));
        if (newBest) {
            resultNewBest.setText(previousBest > 0 ? "比原纪录快 " + HudView.formatTime(previousBest - best)
                    : "个人最佳圈速已记录");
            resultTitle.setAlpha(0.3f);
            resultTitle.animate().alpha(1f).setDuration(380).start();
        }
        resultSubtitle.setVisibility(raceMode ? View.VISIBLE : View.GONE);
        resultSubtitle.setText(mode == MODE_ELIMINATION && position > 1 ? "本轮已淘汰" : position == 1 ? "冠军荣耀" : (position <= 3 ? "登上领奖台" : "已完赛"));
        resultPos.setVisibility(raceMode && position > 0 ? View.VISIBLE : View.GONE);
        resultPos.setText("第 " + position + " 名");

        // Star rating + staggered rank/star pop-in animation
        final int metric = mode == MODE_DRIFT ? snapshot.driftScore() : mode == MODE_CHECKPOINT ? snapshot.gates() : 0;
        final int stars = mode == MODE_DRIFT ? (metric >= 2400 ? 3 : metric >= 1000 ? 2 : 1)
                : mode == MODE_CHECKPOINT ? (metric == 8 ? 3 : metric >= 5 ? 2 : 1)
                : GameSettings.computeResultStars(mode, position, newBest, best);
        if (!resultRecorded && total > 0 && position > 0) {
            resultRecorded = true;
            RacePlan plan = activePlan;
            resultProgress = "";
            SharedPreferences.Editor rewards = prefs.edit();
            if (newBest) rewards.putInt(KEY_BEST, bestLap);
            boolean champion = false;
            int streak = 0;
            if (plan != null && career.finish(plan.station(), nativeFinalRanks())) {
                rewards.putString(CAREER_KEY, career.encode());
                champion = career.complete() && career.standings()[0] == 0;
                resultProgress = "锦标赛 · 累计 " + career.score(0) + " 分 · " + (career.complete()
                        ? "总冠军 " + FeaturePages.driver(career.standings()[0]) : "已解锁下一站");
            }
            if (plan != null && plan.daily() != null) {
                DailyChallenge goal = plan.daily();
                DailyChallenge.Streak previous = dailyStreak();
                if (previous.claimed(goal.day())) resultProgress = "每日挑战 · 今日已完成";
                else if (goal.meets(plan.track(), mode, position, metric)) {
                    DailyChallenge.Streak next = previous.claim(goal.day());
                    rewards.putLong("feature_daily_day", next.lastDay())
                            .putInt("feature_daily_streak", next.count()).putInt("feature_daily_best", next.best());
                    streak = next.count();
                    resultProgress = "每日挑战已完成 · 连续 " + next.count() + " 天";
                } else resultProgress = "每日目标未达成 · " + goal.description();
            }
            var awards = progression.evaluate(raceMode && position == 1, newBest && previousBest > 0,
                    snapshot.driftScore(), snapshot.gates(), champion, streak,
                    workshop.savedWorkshop.bodyModel, WorkshopConfig.BODY_NAMES.length);
            saveProgression(rewards);
            if (!awards.isEmpty()) {
                if (!resultProgress.isEmpty()) resultProgress += "\n";
                resultProgress += "成就解锁 · " + String.join("、", awards);
            }
            notifyAwards(awards);
            records.record(new RaceHistory.Entry(System.currentTimeMillis(), mode, plan == null ? selectedTrack : plan.track(),
                    position, total, best, stars, metric));
        }
        resultScroll.post(() -> resultScroll.scrollTo(0, 0));
        if (resultStars != null) {
            resultStars.animate().cancel();
            final String starStr = (stars >= 3) ? "★ ★ ★" : (stars == 2 ? "★ ★ ☆" : "★ ☆ ☆");
            resultStars.setText(starStr);
            resultStars.setTextColor(stars >= 3 ? DesignTheme.AMBER : (stars == 2 ? COLOR_CYAN : COLOR_GREY));
            resultStars.setScaleX(0.45f);
            resultStars.setScaleY(0.45f);
            resultStars.setAlpha(0f);
            resultStars.animate().scaleX(1f).scaleY(1f).alpha(1f).setStartDelay(140L).setDuration(320L).start();
        }
        if (raceMode) {
            resultPos.setScaleX(0.55f);
            resultPos.setScaleY(0.55f);
            resultPos.animate().scaleX(1f).scaleY(1f).setDuration(280L).start();
        }

        resultProgressView.setText(resultProgress);
        resultProgressView.setVisibility(resultProgress.isEmpty() ? View.GONE : View.VISIBLE);
        resultTotal.setText((mode == MODE_DRIFT ? "漂移积分 " + metric + " · "
                : mode == MODE_CHECKPOINT ? "检查点 " + metric + "/8 · " : "") + "总用时  " + HudView.formatTime(total));
        resultBest.setText(best > 0 ? "最佳圈速  " + HudView.formatTime(best) : "未完成整圈 · 再来一局挑战圈速");
        resultLast.setVisibility(last > 0 ? View.VISIBLE : View.GONE);
        resultLast.setText("上一圈  " + HudView.formatTime(last));
        resultNewBest.setVisibility(newBest ? View.VISIBLE : View.GONE);

        // Per-lap split breakdown & race telemetry stats (100% Chinese text)
        int[] stats = null;
        try {
            stats = nativeRaceStats();
        } catch (Throwable ignored) {
        }
        if (resultLapsView != null) {
            if (stats != null && stats.length > 5 && stats[4] > 0) {
                final int lapCnt = Math.min(stats[4], stats.length - 5);
                final StringBuilder sb = new StringBuilder();
                int fastestLapMs = Integer.MAX_VALUE;
                for (int i = 0; i < lapCnt; i++) {
                    if (stats[5 + i] > 0 && stats[5 + i] < fastestLapMs) {
                        fastestLapMs = stats[5 + i];
                    }
                }
                for (int i = 0; i < lapCnt; i++) {
                    final int tMs = stats[5 + i];
                    if (tMs <= 0) continue;
                    if (sb.length() > 0) sb.append(" · ");
                    sb.append("第").append(i + 1).append("圈 ").append(HudView.formatTime(tMs));
                    if (lapCnt > 1 && tMs == fastestLapMs) sb.append("★");
                }
                resultLapsView.setText(sb.toString());
                resultLapsView.setVisibility(sb.length() > 0 ? View.VISIBLE : View.GONE);
            } else {
                resultLapsView.setVisibility(View.GONE);
            }
        }
        if (resultStatsView != null) {
            if (stats != null && stats.length >= 4) {
                final int maxKmh = Math.max(0, stats[0]);
                final int drifts = Math.max(0, stats[1]);
                final int minis = Math.max(0, stats[2]);
                final String launchStr = stats[3] == 2 ? "完美弹射" : (stats[3] == 1 ? "良好起步" : "常规起步");
                resultStatsView.setText("最高速 " + maxKmh + " 公里/时  ·  漂移 " + drifts
                        + " 次  ·  小喷 " + minis + " 次  ·  " + launchStr);
                resultStatsView.setVisibility(View.VISIBLE);
            } else {
                resultStatsView.setVisibility(View.GONE);
            }
        }
    }

    // ------------------------------------------------------------ car selection
    /** Cycles the player's car and persists the choice under "apex"/"car". */
    void selectCar(int index) {
        final int clamped = clamp(index, 0, CAR_MODEL_COUNT - 1);
        menu.updateCarArrows(clamped);
        if (clamped != selectedCar || !nativeCarApplied) {
            nativeCarApplied = false;          // re-push the new selection once native is ready
            selectedCar = clamped;
            prefs.edit().putInt(KEY_CAR, selectedCar).apply();
            refreshCarDisplay();
            applyCarToNative();
            pushCarInfo();
        }
    }

    /** Pushes the Java-side selection into native once the engine is ready. */
    void applyCarToNative() {
        if (nativeCarApplied || !initialLoadDismissed || !nativeReady()) return;
        nativeSelectCar(selectedCar);
        refreshCarDisplay();
        nativeCarApplied = true;
    }

    private void refreshCarDisplay() {
        final String name;
        final int drive;
        final String topKmh;
        String info = initialLoadDismissed && nativeReady() ? nativeCarModelInfo(selectedCar) : null;
        if (info == null || info.isEmpty()) {
            name = CAR_NAMES[selectedCar];
            drive = CAR_DRIVES[selectedCar];
            topKmh = CAR_TOPS[selectedCar];
        } else {
            final String[] parts = info.split("\\|", -1);
            name = parts.length > 0 && !parts[0].isEmpty() ? parts[0] : CAR_NAMES[selectedCar];
            drive = nativeCarDrive(selectedCar);
            topKmh = parts.length > 4 ? parts[4] : CAR_TOPS[selectedCar];
        }
        carDisplayName = name;
        carDisplayDrive = drive;
        if (menu.carNameView != null) menu.carNameView.setText(name);
        if (menu.carDetailView != null) {
            final String detail = driveLabel(drive) + " · " + topKmh + " 公里/时";
            menu.carDetailView.setText(detail);
            menu.carDetailView.setTextColor(driveColor(drive));
        }
    }

    /** Feeds the selected car to the HUD label and the engine audio. */
    void pushCarInfo() {
        final boolean ready = initialLoadDismissed && nativeReady();
        final String nativeName = ready ? nativeCarName() : null;
        final String name = nativeName != null && !nativeName.isEmpty() ? nativeName : carDisplayName;
        final int drive = ready ? nativeCarDriveType() : carDisplayDrive;

        // Native becomes authoritative once ready; reflect its name in the menu.
        if (ready && !name.equals(carDisplayName)) {
            carDisplayName = name;
            if (menu.carNameView != null) menu.carNameView.setText(name);
        }
        if (drive == carInfoDrive && name.equals(hudCarName)) return;
        carInfoDrive = drive;
        hudCarName = name;
        hud.hudView.setCarInfo(name, drive);
        if (audio != null) audio.setDriveType(drive);
    }

    static int parseInt(String value, int fallback) {
        if (value == null) return fallback;
        try {
            return Integer.parseInt(value.trim());
        } catch (NumberFormatException e) {
            return fallback;
        }
    }

    private static String driveLabel(int drive) {
        final int d = clamp(drive, 0, DRIVE_LABELS.length - 1);
        return DRIVE_LABELS[d];
    }

    private static int driveColor(int drive) {
        return switch (clamp(drive, 0, 2)) {
            case DRIVE_ELECTRIC -> COLOR_GREEN;
            case DRIVE_HYBRID -> COLOR_AMBER;
            default -> COLOR_RED;
        };
    }

    void toggleSound() {
        soundEnabled = !soundEnabled;
        if (gameSettings != null) {
            gameSettings.sfxEnabled = soundEnabled;
            gameSettings.save(prefs);
        } else {
            prefs.edit().putBoolean(KEY_SOUND, soundEnabled).apply();
        }
        applySettingsEverywhere(false);
        if (soundEnabled && audio != null) audio.playUiTap();
    }

    void applySettingsEverywhere(boolean persist) {
        if (gameSettings == null) return;
        gameSettings.sanitize();
        if (GameSettings.usesGyro(gameSettings.steerMode)
                && gyroController != null && !gyroController.hasSensor()) {
            gameSettings.steerMode = GameSettings.STEER_MODE_BUTTONS;
            persist = true;
            Toast.makeText(this, "当前设备无陀螺仪/重力传感器，已自动回退为按键操控", Toast.LENGTH_SHORT).show();
        }
        soundEnabled = gameSettings.sfxEnabled;
        if (persist) {
            gameSettings.save(prefs);
        }
        if (menu.soundButton != null) menu.soundButton.setText(soundEnabled ? "音效：开启" : "音效：关闭");
        if (raceControls != null) {
            raceControls.setSoundEnabled(soundEnabled);
            raceControls.applyLayoutSettings(gameSettings.controlSize, gameSettings.leftHandMode);
            raceControls.setSteerMode(gameSettings.steerMode);
        }
        if (hud.hudView != null) {
            hud.hudView.setShowFps(gameSettings.showFps);
            hud.hudView.setControlSize(gameSettings.controlSize);
            hud.hudView.setLeftHandMode(gameSettings.leftHandMode);
        }
        if (haptics != null) {
            haptics.setEnabled(gameSettings.hapticsEnabled);
        }
        if (gyroController != null) {
            gyroController.setParams(
                    gameSettings.gyroSensitivity,
                    gameSettings.gyroDeadzoneDeg,
                    gameSettings.gyroNeutralDeg);
        }
        if (audio != null) {
            audio.applySettings(gameSettings.sfxEnabled, gameSettings.sfxVolume,
                    gameSettings.bgmEnabled, gameSettings.bgmVolume);
        }
        try {
            if (initialLoadDismissed) nativeSetQuality(gameSettings.qualityTier);
            nativeSetSteerSensitivity(gameSettings.steerSensitivity);
        } catch (Throwable ignored) {
        }
        syncGyroSensorState();
        updatePauseOverlayInfo();
        menu.updateMenuBackdropForQuality();
        settings.refreshSettingsOverlayUi();
    }

    int getDisplaySurfaceRotation() {
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                final Display d = getDisplay();
                if (d != null) return d.getRotation();
            }
            final Display d = getWindowManager().getDefaultDisplay();
            if (d != null) return d.getRotation();
        } catch (Throwable ignored) {
        }
        return Surface.ROTATION_90;
    }

    void syncGyroSensorState() {
        if (gyroController == null || gameSettings == null) return;
        final boolean needSensor = activityResumed
                && gyroController.hasSensor()
                && GameSettings.usesGyro(gameSettings.steerMode)
                && (gameState == STATE_PLAYING || settings.isSettingsOpen());
        if (needSensor) {
            gyroController.start(getDisplaySurfaceRotation());
        } else {
            gyroController.stop();
        }
    }

    void calibrateGyroNeutral(boolean showToast) {
        if (gyroController == null || gameSettings == null) return;
        if (!gyroController.hasSensor()) {
            if (showToast) {
                Toast.makeText(this, "当前设备未检测到陀螺仪/重力传感器", Toast.LENGTH_SHORT).show();
            }
            return;
        }
        final boolean wasActive = gyroController.isActive();
        if (!wasActive) {
            gyroController.start(getDisplaySurfaceRotation());
        }
        final float neutral = gyroController.calibrateNeutral();
        gameSettings.gyroNeutralDeg = neutral;
        gameSettings.save(prefs);
        settings.updateGyroSettingsLiveLabel();
        if (showToast) {
            Toast.makeText(this, "已将当前握持姿势设为中立", Toast.LENGTH_SHORT).show();
        }
        if (gameState == STATE_PLAYING) {
            pushControlsIfChanged(true);
        } else if (!wasActive && !settings.isSettingsOpen()) {
            gyroController.stop();
        }
    }

    private void updatePauseOverlayInfo() {
        if (gameState != STATE_PAUSED) return;
        final RaceSnapshot snapshot = RaceSnapshot.readCurrent();
        if (pauseInfoView != null) {
            try {
                final int m = clamp(snapshot.mode(), 0, MODE_TITLES.length - 1);
                final int t = clamp(activePlan == null ? selectedTrack : activePlan.track(), 0, TRACK_TITLES.length - 1);
                final int lap = snapshot.lap();
                final int totalLaps = snapshot.totalLaps();
                final int pos = snapshot.position();
                final int totalCars = snapshot.totalCars();
                final int timeMs = snapshot.raceTimeMs();
                final String posPart = m >= MODE_DRIFT ? "剩余 " + Math.max(0, (int) Math.ceil(snapshot.remaining())) + " 秒" : m == MODE_ELIMINATION ? "第 " + pos + " 名 · 剩余 " + totalCars + " 辆"
                        : (m == MODE_TIME_TRIAL)
                        ? ("第 " + lap + "/" + totalLaps + " 圈")
                        : ("第 " + pos + "/" + totalCars + " 名 · 第 " + lap + "/" + totalLaps + " 圈");
                pauseInfoView.setText(TRACK_TITLES[t] + " · " + MODE_TITLES[m] + "\n"
                        + posPart + " · " + HudView.formatTime(timeMs));
            } catch (Throwable ignored) {
            }
        }
        if (pauseCalibrateBtn != null && gameSettings != null) {
            final boolean showCal = GameSettings.usesGyro(gameSettings.steerMode)
                    && gyroController != null && gyroController.hasSensor();
            pauseCalibrateBtn.setVisibility(showCal ? View.VISIBLE : View.GONE);
        }
    }

    // ------------------------------------------------------------ UI construction
    private void buildUi() {
        rootLayout = new FrameLayout(this);
        rootLayout.setLayoutParams(new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        hud.build();
        glView = new GLSurfaceView(this);
        glView.setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        glView.setEGLContextClientVersion(3);
        glView.setEGLConfigChooser(8, 8, 8, 8, 16, 0);
        glView.setPreserveEGLContextOnPause(true);
        glView.setRenderer(renderer);
        glView.setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);

        FrameLayout scene = new FrameLayout(this);
        scene.setBackgroundColor(COLOR_CARBON);
        scene.addView(glView);
        scene.addView(rootLayout);
        if (Build.VERSION.SDK_INT >= 28) {
            scene.setOnApplyWindowInsetsListener((view, insets) -> {
                android.view.DisplayCutout cutout = insets.getDisplayCutout();
                int left = cutout == null ? 0 : cutout.getSafeInsetLeft();
                int top = cutout == null ? 0 : cutout.getSafeInsetTop();
                int right = cutout == null ? 0 : cutout.getSafeInsetRight();
                int bottom = cutout == null ? 0 : cutout.getSafeInsetBottom();
                if (Build.VERSION.SDK_INT >= 29) {
                    android.graphics.Insets gestures = insets.getMandatorySystemGestureInsets();
                    bottom = Math.max(bottom, gestures.bottom);
                    left = Math.max(left, gestures.left);
                    right = Math.max(right, gestures.right);
                }
                FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) rootLayout.getLayoutParams();
                if (lp.leftMargin != left || lp.topMargin != top || lp.rightMargin != right || lp.bottomMargin != bottom) {
                    lp.setMargins(left, top, right, bottom);
                    rootLayout.setLayoutParams(lp);
                }
                return insets;
            });
        }
        rootLayout.addView(hud.hudView);
        raceControls = new RaceControlsView(this, new RaceControlsView.Listener() {
            @Override public void onCancel() { clearControls(); pushControlsIfChanged(true); }
            @Override public void onControlsChanged() { pushControlsIfChanged(false); }
            @Override public void onPauseRequested() { togglePause(); }
            @Override public void onAutoThrottleChanged(boolean enabled) {
                prefs.edit().putBoolean(KEY_AUTO_THROTTLE, enabled).apply();
                settings.refreshSettingsOverlayUi();
            }
            @Override public void onSoundToggleRequested() { toggleSound(); }
            @Override public void onCalibrateRequested() { calibrateGyroNeutral(true); }
            @Override public void onButtonFeedback() {
                playUiFeedback();
            }
        });
        raceControls.setAutoThrottle(prefs.getBoolean(KEY_AUTO_THROTTLE, false));
        raceControls.setSoundEnabled(soundEnabled);
        raceControls.setVisibility(View.GONE);
        rootLayout.addView(raceControls, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        rootLayout.addView(menu.buildMenuOverlay());
        workshop.build();
        rootLayout.addView(workshop.workshopOverlay);
        rootLayout.addView(buildPauseOverlay());
        rootLayout.addView(buildResultOverlay());
        rootLayout.addView(settings.buildSettingsOverlay());
        rootLayout.addView(buildTutorialOverlay());
        rootLayout.addView(buildLowFpsBanner());
        rootLayout.addView(buildLoadingOverlay());
        rootLayout.addView(update.buildUpdateOverlay());

        setContentView(scene);
    }

    // ---- pause ------------------------------------------------------------
    private FrameLayout buildPauseOverlay() {
        pauseOverlay = createOverlay(COLOR_SCRIM);
        final LinearLayout panel = createPanel();
        panel.setPadding(dpi(30), dpi(18), dpi(30), dpi(18));

        final TextView title = makeText("比赛已暂停", 28f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        panel.addView(title, centerLp(0));

        pauseInfoView = makeText("", 13f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        pauseInfoView.setGravity(Gravity.CENTER);
        panel.addView(pauseInfoView, centerLp(6));

        panel.addView(makeButton("继续比赛", true, v -> {
            nativeResume();
            refreshState();
        }), buttonLp(14));

        panel.addView(makeButton("重新开始", false, v -> confirmLeaveRace(true)), buttonLp(8));

        pauseCalibrateBtn = makeButton("校准陀螺仪", false, v -> calibrateGyroNeutral(true));
        pauseCalibrateBtn.setVisibility(View.GONE);
        panel.addView(pauseCalibrateBtn, buttonLp(8));

        panel.addView(makeButton("游戏设置", false, v -> settings.openSettingsOverlay()), buttonLp(8));

        panel.addView(makeButton("返回车库", false, v -> confirmLeaveRace(false)), buttonLp(8));

        ScrollView pauseScroll = new ScrollView(this);
        pauseScroll.addView(panel);
        pauseOverlay.addView(pauseScroll, panelLp());
        return pauseOverlay;
    }

    private void confirmLeaveRace(boolean restart) {
        android.app.AlertDialog dialog = new android.app.AlertDialog.Builder(this)
                .setTitle(restart ? "重新开始比赛？" : "返回车库？")
                .setMessage("本局进度将丢失，已有纪录会保留。")
                .setNegativeButton("取消", (d, which) -> playUiFeedback())
                .setPositiveButton(restart ? "重新开始" : "返回车库", (d, which) -> {
                    playUiFeedback();
                    if (gameState != STATE_PAUSED) return;
                    if (restart) restartRace();
                    else { nativeToMenu(); refreshState(); }
                }).show();
        dialog.getButton(android.app.AlertDialog.BUTTON_POSITIVE).setSoundEffectsEnabled(false);
        dialog.getButton(android.app.AlertDialog.BUTTON_NEGATIVE).setSoundEffectsEnabled(false);
    }

    // ---- result -----------------------------------------------------------
    private FrameLayout buildResultOverlay() {
        resultOverlay = createOverlay(COLOR_SCRIM);
        final DisplayMetrics dm = getResources().getDisplayMetrics();
        final int panelW = Math.min(dpi(470), Math.max(dpi(320), dm.widthPixels - dpi(40)));

        final LinearLayout panel = createPanel();
        panel.setPadding(dpi(24), dpi(16), dpi(24), dpi(16));

        final ScrollView scroll = resultScroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(true);
        final LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setGravity(Gravity.CENTER_HORIZONTAL);

        resultTitle = makeText("比赛完成", 24f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        content.addView(resultTitle, centerLp(0));

        resultSubtitle = makeText("已完赛", 11.5f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        content.addView(resultSubtitle, centerLp(4));

        resultStars = makeText("★ ★ ★", 22f, DesignTheme.AMBER, Typeface.DEFAULT_BOLD);
        content.addView(resultStars, centerLp(3));

        resultPos = makeText("第 1 名", 36f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        content.addView(resultPos, centerLp(2));

        resultTotal = makeText("总用时  --:--.---", 16f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        resultTotal.setGravity(Gravity.CENTER);
        content.addView(resultTotal, centerLp(10));

        resultProgressView = makeText("", 13f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        resultProgressView.setGravity(Gravity.CENTER);
        content.addView(resultProgressView, centerLp(6));

        resultBest = makeText("最佳圈速  --:--.---", 13.5f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        content.addView(resultBest, centerLp(5));

        resultLast = makeText("上一圈  --:--.---", 12.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        content.addView(resultLast, centerLp(4));

        resultNewBest = makeText("刷新最佳圈速", 13.5f, COLOR_GREEN, Typeface.DEFAULT_BOLD);
        resultNewBest.setVisibility(View.GONE);
        content.addView(resultNewBest, centerLp(5));

        // Per-lap breakdown & driving stats card (100% Chinese)
        resultLapsView = makeText("", 11.5f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        resultLapsView.setGravity(Gravity.CENTER);
        resultLapsView.setPadding(dpi(10), dpi(6), dpi(10), dpi(6));
        final GradientDrawable lapCardBg = new GradientDrawable();
        lapCardBg.setColor(DesignTheme.SURFACE);
        lapCardBg.setCornerRadius(dp(8f));
        lapCardBg.setStroke(Math.max(1, dpi(1)), DesignTheme.BORDER_SUBTLE);
        resultLapsView.setBackground(lapCardBg);
        resultLapsView.setVisibility(View.GONE);
        content.addView(resultLapsView, centerLp(8));

        resultStatsView = makeText("", 11.5f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        resultStatsView.setGravity(Gravity.CENTER);
        resultStatsView.setVisibility(View.GONE);
        content.addView(resultStatsView, centerLp(6));

        scroll.addView(content, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        panel.addView(scroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        final LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        buttons.setGravity(Gravity.CENTER_HORIZONTAL);

        final Button retry = makeButton("再来一局", true, v -> restartRace());
        buttons.addView(retry, new LinearLayout.LayoutParams(0, dpi(48), 1f));

        final Button menu = makeButton("返回车库", false, v -> {
            nativeToMenu();
            refreshState();
        });
        final LinearLayout.LayoutParams menuLp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
        menuLp.leftMargin = dpi(14);
        buttons.addView(menu, menuLp);

        final LinearLayout.LayoutParams buttonsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        buttonsLp.topMargin = dpi(14);
        panel.addView(buttons, buttonsLp);

        final FrameLayout.LayoutParams resPanelLp = new FrameLayout.LayoutParams(
                panelW, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        resPanelLp.height = Math.min(dm.heightPixels, dpi(361));
        resultOverlay.addOnLayoutChangeListener((v, l, t, right, bottom, ol, ot, or, ob) -> {
            int height = Math.min(dpi(361), Math.max(0, bottom - t - dpi(12)));
            int width = Math.min(dpi(470), Math.max(0, right - l - dpi(16)));
            if (height > 0 && width > 0 && (resPanelLp.height != height || resPanelLp.width != width)) {
                resPanelLp.height = height;
                resPanelLp.width = width;
                panel.setLayoutParams(resPanelLp);
            }
        });
        scroll.setLayoutParams(new LinearLayout.LayoutParams(-1, 0, 1f));
        resultOverlay.addView(panel, resPanelLp);
        return resultOverlay;
    }

    // ---- first-race onboarding tutorial (首次进比赛引导，可跳过，仅出现一次) ----
    private FrameLayout buildTutorialOverlay() {
        tutorialOverlay = createOverlay(COLOR_SCRIM);
        final LinearLayout panel = createPanel();
        final int w = Math.min(dpi(500), Math.max(dpi(340), getResources().getDisplayMetrics().widthPixels - dpi(40)));
        panel.setPadding(dpi(24), dpi(18), dpi(24), dpi(18));

        final TextView title = makeText("极夜狂飙 · 新手驾驶指南", 20f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        panel.addView(title, centerLp(0));

        final LinearLayout cards = new LinearLayout(this);
        cards.setOrientation(LinearLayout.HORIZONTAL);
        cards.setGravity(Gravity.CENTER);
        final String[][] tips = {
                {"◀ ▶ 转向", "按住方向键入弯\n松手自动平滑回正"},
                {"漂移 + 小喷", "入弯按住「漂移」+ 转向\n集满气松手触发漂移小喷"},
                {"超级大喷", "氮气满槽一键点击释放\n全速冲刺 + 压加速带更快"}
        };
        final int[] accents = {COLOR_CYAN, COLOR_MAGENTA, COLOR_AMBER};
        for (int i = 0; i < tips.length; i++) {
            final LinearLayout card = new LinearLayout(this);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setGravity(Gravity.CENTER);
            card.setPadding(dpi(10), dpi(12), dpi(10), dpi(12));
            final GradientDrawable bg = new GradientDrawable();
            bg.setColor(DesignTheme.SURFACE_RAISED);
            bg.setCornerRadius(dp(10f));
            bg.setStroke(Math.max(1, dpi(1.5f)), accents[i]);
            card.setBackground(bg);

            final TextView t = makeText(tips[i][0], 14f, accents[i], Typeface.DEFAULT_BOLD);
            t.setGravity(Gravity.CENTER);
            card.addView(t, centerLp(0));

            final TextView d = makeText(tips[i][1], 11f, COLOR_WHITE, Typeface.DEFAULT);
            d.setTypeface(Typeface.DEFAULT);
            d.setGravity(Gravity.CENTER);
            d.setLineSpacing(dp(2f), 1.15f);
            card.addView(d, centerLp(6));

            final LinearLayout.LayoutParams cLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f);
            if (i > 0) cLp.leftMargin = dpi(8);
            cards.addView(card, cLp);
        }
        final LinearLayout.LayoutParams cardsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        cardsLp.topMargin = dpi(14);
        panel.addView(cards, cardsLp);

        final LinearLayout btnRow = new LinearLayout(this);
        btnRow.setOrientation(LinearLayout.HORIZONTAL);
        btnRow.setGravity(Gravity.CENTER);

        final Button goBtn = tutorialGo = makeButton("开始比赛", true, v -> dismissTutorialAndStart());
        btnRow.addView(goBtn, new LinearLayout.LayoutParams(dpi(196), dpi(48)));

        final Button skipBtn = tutorialSkip = makeButton("跳过引导", false, v -> dismissTutorialAndStart());
        final LinearLayout.LayoutParams skLp = new LinearLayout.LayoutParams(dpi(110), dpi(48));
        skLp.leftMargin = dpi(12);
        btnRow.addView(skipBtn, skLp);

        final LinearLayout.LayoutParams btnRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        btnRowLp.gravity = Gravity.CENTER_HORIZONTAL;
        btnRowLp.topMargin = dpi(16);
        panel.addView(btnRow, btnRowLp);

        ScrollView guideScroll = new ScrollView(this);
        guideScroll.addView(panel);
        tutorialOverlay.addView(guideScroll, new FrameLayout.LayoutParams(
                w, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
        return tutorialOverlay;
    }

    private void dismissTutorialAndStart() {
        if (tutorialPendingStart && gameSettings != null) {
            gameSettings.tutorialSeen = true;
            gameSettings.save(prefs);
        }
        setOverlayVisibleAnimated(tutorialOverlay, false);
        if (tutorialPendingStart) {
            tutorialPendingStart = false;
            launchRaceWithLoading(selectedMode, selectedTrack);
        }
    }

    void showTutorialAgain() {
        if (tutorialOverlay == null) return;
        tutorialPendingStart = false;
        tutorialGo.setText("返回设置");
        tutorialSkip.setVisibility(View.GONE);
        setOverlayVisibleAnimated(tutorialOverlay, true);
    }

    // ---- loading screen overlay (带进度与中文提示) ----
    private FrameLayout buildLoadingOverlay() {
        loadingOverlay = createOverlay(DesignTheme.SCRIM);
        final LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER_HORIZONTAL);
        box.setPadding(dpi(28), dpi(22), dpi(28), dpi(22));
        final GradientDrawable bg = new GradientDrawable();
        bg.setColor(DesignTheme.SURFACE_RAISED);
        bg.setCornerRadius(dp(14f));
        bg.setStroke(Math.max(1, dpi(DesignTheme.BORDER_DP)), COLOR_BORDER);
        box.setBackground(bg);

        final TextView brand = makeText("极夜狂飙", 22f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        box.addView(brand, centerLp(0));

        loadingTitleView = makeText("正在加载游戏…", 14f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        loadingTitleView.setGravity(Gravity.CENTER);
        loadingTitleView.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        box.addView(loadingTitleView, centerLp(8));

        loadingBar = new ProgressBarView(this);
        final LinearLayout.LayoutParams barLp = new LinearLayout.LayoutParams(dpi(300), dpi(12));
        barLp.gravity = Gravity.CENTER_HORIZONTAL;
        barLp.topMargin = dpi(14);
        box.addView(loadingBar, barLp);

        loadingTipView = makeText(LOADING_TIPS[0], 11.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        loadingTipView.setGravity(Gravity.CENTER);
        box.addView(loadingTipView, centerLp(12));

        loadingRetry = makeButton("重新加载", true, v -> recreate());
        loadingRetry.setVisibility(View.GONE);
        box.addView(loadingRetry, centerLp(10));
        ScrollView loadingScroll = new ScrollView(this);
        loadingScroll.addView(box);
        loadingOverlay.addView(loadingScroll, panelLp());
        return loadingOverlay;
    }

    void showSlowLoad() {
        if (loadingRetry.getVisibility() == View.VISIBLE) return;
        loadingTitleView.setText("加载时间较长，仍在等待首帧");
        loadingTipView.setText("可以继续等待，或重新加载游戏界面。");
        loadingRetry.setVisibility(View.VISIBLE);
    }

    private void showLoadingOverlay(String statusText, int initialPercent) {
        if (loadingOverlay == null) return;
        if (pendingHideLoading != null) {
            handler.removeCallbacks(pendingHideLoading);
            pendingHideLoading = null;
        }
        loadingRetry.setVisibility(View.GONE);
        if (loadingTitleView != null) loadingTitleView.setText(statusText);
        if (loadingBar != null) loadingBar.setProgress(initialPercent);
        if (loadingTipView != null) {
            final int idx = (int) (Math.abs(System.nanoTime() / 1000000L) % LOADING_TIPS.length);
            loadingTipView.setText(LOADING_TIPS[idx]);
        }
        loadingOverlay.animate().cancel();
        if (loadingOverlay.getVisibility() != View.VISIBLE) {
            loadingOverlay.setAlpha(0f);
            loadingOverlay.setVisibility(View.VISIBLE);
            loadingOverlay.animate().alpha(1f).setDuration(150L).start();
        } else {
            loadingOverlay.setAlpha(1f);
        }
    }

    void hideLoadingOverlayDelayed(long delayMs) {
        loadingRetry.setVisibility(View.GONE);
        if (loadingOverlay == null) return;
        if (pendingHideLoading != null) {
            handler.removeCallbacks(pendingHideLoading);
        }
        pendingHideLoading = () -> {
            pendingHideLoading = null;
            if (!update.isActivityAlive() || loadingOverlay == null) return;
            loadingOverlay.animate().alpha(0f).setDuration(320L).withEndAction(() -> {
                if (loadingOverlay != null) {
                    loadingOverlay.setVisibility(View.GONE);
                    loadingOverlay.setAlpha(1f);
                }
            }).start();
        };
        handler.postDelayed(pendingHideLoading, delayMs);
    }

    // ---- low-FPS auto-downgrade suggestion banner (不打断操作) ----
    private LinearLayout buildLowFpsBanner() {
        lowFpsBanner = new LinearLayout(this);
        lowFpsBanner.setOrientation(LinearLayout.HORIZONTAL);
        lowFpsBanner.setGravity(Gravity.CENTER_VERTICAL);
        lowFpsBanner.setPadding(dpi(14), dpi(8), dpi(10), dpi(8));
        final GradientDrawable bg = new GradientDrawable();
        bg.setColor(DesignTheme.SURFACE_PRESSED);
        bg.setCornerRadius(dp(12f));
        bg.setStroke(Math.max(1, dpi(1.5f)), COLOR_AMBER);
        lowFpsBanner.setBackground(bg);
        lowFpsBanner.setVisibility(View.GONE);

        performanceMessage = makeText("", 12f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        lowFpsBanner.addView(performanceMessage, new LinearLayout.LayoutParams(-2, -2, 1f));

        final Button switchBtn = makeButton("切流畅", true, v -> {
            if (gameSettings != null) {
                gameSettings.qualityTier = GameSettings.QUALITY_LOW;
                applySettingsEverywhere(true);
            }
            lowFpsBanner.setVisibility(View.GONE);
        });
        switchBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        switchBtn.setPadding(dpi(10), dpi(4), dpi(10), dpi(4));
        final LinearLayout.LayoutParams sLp = new LinearLayout.LayoutParams(dpi(78), dpi(48));
        sLp.leftMargin = dpi(10);
        lowFpsBanner.addView(switchBtn, sLp);

        final Button ignoreBtn = makeButton("忽略", false, v -> lowFpsBanner.setVisibility(View.GONE));
        ignoreBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f);
        ignoreBtn.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
        final LinearLayout.LayoutParams iLp = new LinearLayout.LayoutParams(dpi(64), dpi(48));
        iLp.leftMargin = dpi(6);
        lowFpsBanner.addView(ignoreBtn, iLp);

        final FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        lp.topMargin = dpi(66);
        lowFpsBanner.setLayoutParams(lp);
        return lowFpsBanner;
    }

    void showPerformanceBanner(boolean hot) {
        if (lowFpsBanner == null || gameState != STATE_PLAYING) return;
        performanceMessage.setText(hot ? "设备发热较高，建议切换流畅画质" : "帧率偏低，可切换流畅画质");
        setOverlayVisibleAnimated(lowFpsBanner, true);
    }

    /** 主题一致的水平进度条（碳黑轨道 + 冷蓝进度）。 */
    final class ProgressBarView extends View {
        private final Paint trackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint borderPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private int progress;

        ProgressBarView(Context context) {
            super(context);
            trackPaint.setColor(COLOR_CARBON);
            fillPaint.setColor(COLOR_RED);
            borderPaint.setStyle(Paint.Style.STROKE);
            borderPaint.setStrokeWidth(Math.max(1f, dp(1f)));
            borderPaint.setColor(COLOR_BORDER);
        }

        void setProgress(int percent) {
            int clamped = clamp(percent, 0, 100);
            if (clamped != progress) {
                progress = clamped;
                invalidate();
            }
        }

        @Override
        protected void onDraw(Canvas canvas) {
            final float w = getWidth();
            final float h = getHeight();
            if (w <= 0f || h <= 0f) return;
            final float r = h * 0.5f;
            canvas.drawRoundRect(0f, 0f, w, h, r, r, trackPaint);
            if (progress > 0) {
                final float fillW = Math.max(h, w * (progress / 100f));
                canvas.drawRoundRect(0f, 0f, Math.min(w, fillW), h, r, r, fillPaint);
            }
            canvas.drawRoundRect(0.5f, 0.5f, w - 0.5f, h - 0.5f, r, r, borderPaint);
        }
    }

    // ---- shared widget helpers -------------------------------------------
    FrameLayout createOverlay(int scrimColor) {
        final FrameLayout overlay = new FrameLayout(this);
        overlay.setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        overlay.setBackgroundColor(scrimColor);
        overlay.setClickable(true);      // swallow taps that miss a button
        overlay.setVisibility(View.GONE);
        return overlay;
    }

    LinearLayout createPanel() {
        final LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setGravity(Gravity.CENTER_HORIZONTAL);
        panel.setMinimumWidth(dpi(320));
        panel.setPadding(dpi(34), dpi(24), dpi(34), dpi(24));

        final GradientDrawable bg = new GradientDrawable();
        bg.setColor(COLOR_PANEL);
        bg.setCornerRadius(dp(DesignTheme.RADIUS_LARGE_DP));
        bg.setStroke(Math.max(1, dpi(DesignTheme.BORDER_DP)), COLOR_BORDER);
        panel.setBackground(bg);
        return panel;
    }

    void addPagePanel(FrameLayout overlay, View panel, int maxWidthDp) {
        int available = overlay.getWidth() > 0 ? overlay.getWidth() : getResources().getDisplayMetrics().widthPixels;
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                Math.min(dpi(maxWidthDp), Math.max(1, available - dpi(16))), -1, Gravity.CENTER);
        lp.topMargin = lp.bottomMargin = dpi(6);
        View.OnLayoutChangeListener resize = (v, l, t, r, b, ol, ot, or, ob) -> {
            int width = Math.min(dpi(maxWidthDp), Math.max(1, r - l - dpi(16)));
            if (width != lp.width) {
                lp.width = width;
                panel.setLayoutParams(lp);
            }
        };
        panel.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override public void onViewAttachedToWindow(View v) { overlay.addOnLayoutChangeListener(resize); }
            @Override public void onViewDetachedFromWindow(View v) { overlay.removeOnLayoutChangeListener(resize); }
        });
        overlay.addView(panel, lp);
    }

    private FrameLayout.LayoutParams panelLp() {
        return new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER);
    }

    LinearLayout.LayoutParams wrapLp(int topMarginDp) {
        final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dpi(topMarginDp);
        return lp;
    }

    LinearLayout.LayoutParams centerLp(int topMarginDp) {
        final LinearLayout.LayoutParams lp = wrapLp(topMarginDp);
        lp.gravity = Gravity.CENTER_HORIZONTAL;
        return lp;
    }

    private LinearLayout.LayoutParams buttonLp(int topMarginDp) {
        final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                dpi(230), dpi(50));
        lp.gravity = Gravity.CENTER_HORIZONTAL;
        lp.topMargin = dpi(topMarginDp);
        return lp;
    }

    TextView makeText(String text, float sizeSp, int color, Typeface base) {
        final TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp);
        tv.setTextColor(color);
        tv.setTypeface(Typeface.create(base, Typeface.BOLD));
        tv.setLetterSpacing(0.02f);
        tv.setFontFeatureSettings("tnum");
        tv.setAllCaps(false);
        tv.setIncludeFontPadding(false);
        return tv;
    }

    void playUiFeedback() {
        if (audio != null) audio.playUiTap();
        if (haptics != null) haptics.onButtonTap();
    }

    void bindAction(View view, View.OnClickListener action) {
        view.setSoundEffectsEnabled(false);
        view.setOnClickListener(v -> {
            if (raceTransitionPending) return;
            playUiFeedback();
            action.onClick(v);
        });
    }

    Button makeButton(String label, boolean primary, View.OnClickListener listener) {
        final Button b = new Button(this) {
            private long lastClick = -1L;
            @Override public boolean performClick() {
                long now = android.os.SystemClock.uptimeMillis();
                if (!isEnabled() || raceTransitionPending || (lastClick >= 0L && now - lastClick < 180L)) return false;
                lastClick = now;
                playUiFeedback();
                return super.performClick();
            }
        };
        b.setSoundEffectsEnabled(false);
        b.setSingleLine(true);
        b.setMinHeight(dpi(48));
        b.setMinimumHeight(dpi(48));
        b.setEllipsize(android.text.TextUtils.TruncateAt.END);
        b.setText(label);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        b.setTextColor(new android.content.res.ColorStateList(
                new int[][]{{-android.R.attr.state_enabled}, {}}, new int[]{COLOR_GREY, COLOR_WHITE}));
        b.setTypeface(Typeface.create(Typeface.DEFAULT_BOLD, Typeface.BOLD));
        b.setLetterSpacing(0.02f);
        b.setAllCaps(false);
        b.setGravity(Gravity.CENTER);
        b.setPadding(dpi(18), dpi(10), dpi(18), dpi(10));
        b.setBackground(buttonBackground(primary));
        b.setOnTouchListener((view, ev) -> {
            final int act = ev.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN) {
                view.animate().scaleX(0.95f).scaleY(0.95f).setDuration(75L).start();
            } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                view.animate().scaleX(1f).scaleY(1f).setDuration(110L).start();
            }
            return false;
        });
        b.setOnClickListener(listener);
        return b;
    }

    /** Normal / pressed background for the two unified neon button styles. */
    Drawable buttonBackground(boolean primary) {
        final int normalFill = primary ? COLOR_RED : COLOR_ROW_SELECTED;
        final int pressedFill = primary ? DesignTheme.SURFACE_PRESSED : DesignTheme.SURFACE_RAISED;

        final GradientDrawable normal = new GradientDrawable();
        normal.setColor(normalFill);
        normal.setCornerRadius(dp(DesignTheme.RADIUS_MEDIUM_DP));
        normal.setStroke(Math.max(1, dpi(1.5f)), primary ? COLOR_CYAN : COLOR_BORDER);

        final GradientDrawable pressed = new GradientDrawable();
        pressed.setColor(pressedFill);
        pressed.setCornerRadius(dp(DesignTheme.RADIUS_MEDIUM_DP));
        pressed.setStroke(Math.max(1, dpi(1.8f)), primary ? COLOR_WHITE : COLOR_BORDER);

        final StateListDrawable states = new StateListDrawable();
        final GradientDrawable disabled = new GradientDrawable();
        disabled.setColor(DesignTheme.SURFACE);
        disabled.setCornerRadius(dp(DesignTheme.RADIUS_MEDIUM_DP));
        disabled.setStroke(Math.max(1, dpi(1)), DesignTheme.BORDER_SUBTLE);
        states.addState(new int[]{-android.R.attr.state_enabled}, disabled);
        states.addState(new int[]{android.R.attr.state_pressed}, pressed);
        states.addState(new int[]{android.R.attr.state_focused}, pressed);
        states.addState(new int[]{}, normal);
        return states;
    }

    float dp(float value) {
        return value * getResources().getDisplayMetrics().density;
    }

    int dpi(float value) {
        return Math.round(dp(value));
    }

    static int clamp(int v, int min, int max) {
        return v < min ? min : (v > max ? max : v);
    }

    // ------------------------------------------------------------ control state
    private void clearControls() {
        clearingControls = true;
        if (raceControls != null) raceControls.clear();
        keyLeft = keyRight = keyGas = keyBoost = keyBrake = keyDrift = false;
        sentSteer = sentThrottle = Float.NaN;
        sentBrake = sentBoost = sentDrift = false;
        nativeSetControls(0f, 0f, false, false, false, false, true); // release immediately, including pause/cancel/focus loss
        clearingControls = false;
    }

    void pushControlsIfChanged(boolean force) {
        if (clearingControls || gameState != STATE_PLAYING || raceControls == null) return;
        final float touchSteer = raceControls.steering();
        final float keySteer = (keyRight ? 1f : 0f) - (keyLeft ? 1f : 0f);
        final float gyroSteer = (gyroController != null && gyroController.isActive())
                ? gyroController.getSteering()
                : 0f;
        final int steerMode = gameSettings != null ? gameSettings.steerMode : GameSettings.STEER_MODE_BUTTONS;
        final float steer = keyLeft || keyRight ? keySteer : GyroSteeringMath.combineSteering(
                steerMode, touchSteer, 0f, raceControls.steeringHeld() ? 0f : gyroSteer);
        final boolean brake = raceControls.braking() || keyBrake;
        final boolean boost = !brake && (raceControls.boosting() || keyBoost);
        final boolean drift = !brake && (raceControls.drifting() || keyDrift);
        final float throttle = brake ? 0f : (keyGas || boost ? 1f : raceControls.throttle());
        boolean automatic = throttle > 0f && !keyGas && !boost && !raceControls.gasHeld();
        if (!force && sentAutomatic == automatic && steer == sentSteer && throttle == sentThrottle
                && brake == sentBrake && boost == sentBoost && drift == sentDrift) return;
        sentSteer = steer; sentThrottle = throttle; sentBrake = brake; sentBoost = boost; sentDrift = drift;
        sentAutomatic = automatic;
        nativeSetControls(steer, throttle, brake, boost, drift, automatic, false);
    }

    @SuppressLint("GestureBackNavigation") // API 26-32 compatibility; API 33+ uses registered callback
    @Override public void onBackPressed() { handleBack(); }

    // ------------------------------------------------------------ keyboard input
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (canDriveWithKeys()) {
            switch (event.getKeyCode()) {
                case KeyEvent.KEYCODE_A: case KeyEvent.KEYCODE_D:
                case KeyEvent.KEYCODE_W: case KeyEvent.KEYCODE_S:
                case KeyEvent.KEYCODE_DPAD_LEFT: case KeyEvent.KEYCODE_DPAD_RIGHT:
                case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_DOWN:
                case KeyEvent.KEYCODE_SPACE: case KeyEvent.KEYCODE_SHIFT_LEFT:
                case KeyEvent.KEYCODE_SHIFT_RIGHT:
                case KeyEvent.KEYCODE_E: case KeyEvent.KEYCODE_N: case KeyEvent.KEYCODE_X:
                case KeyEvent.KEYCODE_CTRL_LEFT: case KeyEvent.KEYCODE_CTRL_RIGHT:
                    if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) playUiFeedback();
                    return event.getAction() == KeyEvent.ACTION_DOWN
                            ? onKeyDown(event.getKeyCode(), event) : onKeyUp(event.getKeyCode(), event);
                default: break;
            }
        }
        return super.dispatchKeyEvent(event);
    }
    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (!canDriveWithKeys() && keyCode != KeyEvent.KEYCODE_P && keyCode != KeyEvent.KEYCODE_MENU) {
            return super.onKeyDown(keyCode, event);
        }
        switch (keyCode) {
            case KeyEvent.KEYCODE_DPAD_UP:
            case KeyEvent.KEYCODE_W:
                keyGas = true; pushControlsIfChanged(false); return true;
            case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_A:
                keyLeft = true;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
            case KeyEvent.KEYCODE_D:
                keyRight = true;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_SPACE:
            case KeyEvent.KEYCODE_SHIFT_LEFT:
            case KeyEvent.KEYCODE_SHIFT_RIGHT:
                keyDrift = true;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_E:
            case KeyEvent.KEYCODE_N:
            case KeyEvent.KEYCODE_X:
            case KeyEvent.KEYCODE_CTRL_LEFT:
            case KeyEvent.KEYCODE_CTRL_RIGHT:
                keyBoost = true;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
            case KeyEvent.KEYCODE_S:
                keyBrake = true;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_P:
            case KeyEvent.KEYCODE_MENU:
                if (gameState != STATE_PLAYING && gameState != STATE_PAUSED) return super.onKeyDown(keyCode, event);
                if (event.getRepeatCount() == 0 && canTogglePause()) {
                    playUiFeedback();
                    togglePause();
                }
                return true;
            default:
                return super.onKeyDown(keyCode, event);
        }
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (!canDriveWithKeys()) return super.onKeyUp(keyCode, event);
        switch (keyCode) {
            case KeyEvent.KEYCODE_DPAD_UP:
            case KeyEvent.KEYCODE_W:
                keyGas = false; pushControlsIfChanged(false); return true;
            case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_A:
                keyLeft = false;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
            case KeyEvent.KEYCODE_D:
                keyRight = false;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_SPACE:
            case KeyEvent.KEYCODE_SHIFT_LEFT:
            case KeyEvent.KEYCODE_SHIFT_RIGHT:
                keyDrift = false;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_E:
            case KeyEvent.KEYCODE_N:
            case KeyEvent.KEYCODE_X:
            case KeyEvent.KEYCODE_CTRL_LEFT:
            case KeyEvent.KEYCODE_CTRL_RIGHT:
                keyBoost = false;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
            case KeyEvent.KEYCODE_S:
                keyBrake = false;
                pushControlsIfChanged(false);
                return true;
            default:
                return super.onKeyUp(keyCode, event);
        }
    }

    private void handleBack() {
        if (update.updateOverlay != null && update.updateOverlay.getVisibility() == View.VISIBLE) {
            if (!update.updateDialogLocked) {
                if (update.updateManager != null && !update.updateManager.isDownloadingOrVerifying()) {
                    update.updateManager.cancelCurrentTask();
                }
                update.hideUpdateOverlay();
            }
            return;
        }
        if (raceTransitionPending || loadingOverlay.getVisibility() == View.VISIBLE
                || featurePages.close() || records.close()) return;
        if (tutorialOverlay.getVisibility() == View.VISIBLE) {
            tutorialPendingStart = false;
            setOverlayVisibleAnimated(tutorialOverlay, false);
            return;
        }
        if (settings.settingsOverlay != null && settings.settingsOverlay.getVisibility() == View.VISIBLE) {
            settings.closeSettingsOverlay();
            return;
        }
        if (gameState == STATE_WORKSHOP || (workshop.workshopOverlay != null && workshop.workshopOverlay.isOpen())) {
            workshop.cancelWorkshop();
            return;
        }
        switch (gameState) {
            case STATE_PLAYING:
                nativePause();
                refreshState();
                break;
            case STATE_PAUSED:
                nativeResume();
                refreshState();
                break;
            case STATE_RESULT:
                nativeToMenu();
                refreshState();
                break;
            default:
                finish();
                break;
        }
    }

    private boolean canDriveWithKeys() {
        return gameState == STATE_PLAYING && activityResumed && windowFocused
                && !raceTransitionPending && update.updateOverlay.getVisibility() != View.VISIBLE
                && loadingOverlay.getVisibility() != View.VISIBLE;
    }

    private boolean canTogglePause() {
        return !raceTransitionPending && !settings.isSettingsOpen()
                && update.updateOverlay.getVisibility() != View.VISIBLE
                && tutorialOverlay.getVisibility() != View.VISIBLE;
    }

    private void togglePause() {
        if (!canTogglePause()) return;
        if (gameState == STATE_PLAYING) {
            nativePause();
            refreshState();
        } else if (gameState == STATE_PAUSED) {
            nativeResume();
            refreshState();
        }
    }
}
