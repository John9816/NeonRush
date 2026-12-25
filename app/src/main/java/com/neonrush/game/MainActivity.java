package com.neonrush.game;

import android.app.Activity;
import android.annotation.SuppressLint;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.text.TextUtils;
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
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;
import java.io.InputStream;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * Single activity that hosts the native GL renderer, the in-race HUD, the
 * menus and the touch / keyboard input for APEX CIRCUIT.
 * No XML layouts: everything is built in code.
 */
public class MainActivity extends Activity {

    // ------------------------------------------------------------ native contract
    static {
        System.loadLibrary("neonrush");
    }

    public static native void nativeInit(AssetManager assets);
    public static native void nativeResize(int w, int h);
    public static native void nativeFrame(float dt);
    /** mode: 0 TIME TRIAL, 1 GRAND PRIX, 2 ELIMINATION. track: 0 SUNSET VALLEY, 1 MOUNTAIN PASS, 2 NEON ARENA. */
    public static native void nativeStart(int mode, int track);
    public static native void nativePause();
    public static native void nativeResume();
    public static native void nativeToMenu();
    /** Steering: left=-1/right=+1; throttle=0..1; brake takes priority. */
    public static native void nativeSetControls(float steer, float throttle, boolean brake, boolean boost, boolean drift);
    /** Steering sensitivity multiplier in [0.60, 1.50], default 1.0. */
    public static native void nativeSetSteerSensitivity(float sensitivity);
    static native float[] nativeControlTelemetry(); // atomic input + observed steering, for device regression tests
    public static native float nativeDriftIntensity();
    public static native int nativeBoostState();
    public static native float nativePlayerSteer();
    public static native int nativeLapDeltaMs();
    public static native float[] nativeGhostPos();
    public static native float[] nativeBoostPadMinimap();
    public static native int[] nativeRaceStats();
    /** 0 MENU, 1 PLAYING, 2 PAUSED, 3 RESULT. */
    public static native int nativeState();
    public static native float nativeSpeedKmh();
    public static native int nativeGear();
    public static native float nativeRpm();
    public static native int nativePosition();
    public static native int nativeTotalCars();
    public static native int nativeLap();
    public static native int nativeTotalLaps();
    public static native int nativeLapTimeMs();
    public static native int nativeBestLapMs();
    public static native int nativeLastLapMs();
    public static native int nativeRaceTimeMs();
    /** 3.0 -> 0.0 while counting down; negative once racing. */
    public static native float nativeCountdown();
    public static native float nativeBoost();
    public static native int nativeFinalPosition();
    public static native int nativeMode();
    /** bitmask: 1 crash, 2 boost, 4 lap, 8 race finished, 16 countdown tick, 32 off track. */
    public static native int nativeConsumeEvents();
    public static native void nativeSetBest(int ms);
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
    public static native void nativeSelectCar(int idx);
    public static native int nativeSelectedCar();
    public static native String nativeCarName();
    public static native int nativeCarDriveType();
    public static native boolean nativeReady();
    public static native boolean nativeFirstFrameReady();
    public static native void nativeBeginRaceTransition();
    public static native void nativeMenuCameraNudge(int trackIdx);
    public static native void nativeWorkshopPartFeedback(int category);
    // ---- workshop customization & 3D showcase ----
    public static native void nativeEnterWorkshop();
    public static native void nativeExitWorkshop();
    public static native void nativeWorkshopDrag(float dxRad, float dyRad);
    public static native void nativeWorkshopZoom(float deltaDist);
    public static native void nativeWorkshopInteract(
            boolean doorsOpen, boolean hoodOpen, boolean trunkOpen, boolean lightsOn);
    public static native void nativeWorkshopFocus(int tabIndex);
    public static native void nativeWorkshopShowExhaust(boolean show);
    public static native void nativeSetQuality(int tier);
    public static native float nativeFps();
    public static native void nativeSetWorkshopConfig(
            int bodyModel, int paintRgb, int wrapStyle, int spoilerStyle,
            int wheelStyle, int wheelColor, int underglowColor, int exhaustColor);
    public static native void nativeSetPlateTexture(int[] argbPixels, int w, int h);

    // ------------------------------------------------------------ constants
    private static final int STATE_MENU = 0;
    private static final int STATE_PLAYING = 1;
    private static final int STATE_PAUSED = 2;
    private static final int STATE_RESULT = 3;
    private static final int STATE_WORKSHOP = 4;

    private static final int MODE_TIME_TRIAL = 0;
    private static final int MODE_GRAND_PRIX = 1;
    private static final int MODE_ELIMINATION = 2;

    /** Event bitmask returned by nativeConsumeEvents(). */
    private static final int EVENT_CRASH = 1;
    private static final int EVENT_BOOST = 2;
    private static final int EVENT_LAP = 4;
    private static final int EVENT_FINISH = 8;
    private static final int EVENT_TICK = 16;
    private static final int EVENT_OFF_TRACK = 32;
    private static final int EVENT_MINI_BOOST = 64;
    private static final int EVENT_PAD_BOOST = 128;
    private static final int EVENT_GO = 256;
    private static final int EVENT_LAUNCH_GOOD = 512;
    private static final int EVENT_LAUNCH_PERFECT = 1024;

    private static final String PREFS_NAME = "apex";
    private static final String KEY_BEST = "bestLap";
    private static final String KEY_SOUND = "sound";
    private static final String KEY_MODE = "mode";
    private static final String KEY_CAR = "car";
    private static final String KEY_TRACK = "track";

    private static final long POLL_MS = 50L;
    private static final float MAX_FRAME_DT = 0.05f;
    private static final int MAX_CARS = 16;
    private static final int REQUEST_INSTALL_PERMISSION = 1001;

    // unified vibrant neon-arcade palette
    private static final int COLOR_CARBON = 0xFF0A1022;
    private static final int COLOR_PANEL = 0xEE101C36;
    private static final int COLOR_ROW_SELECTED = 0xFF1A375E;
    private static final int COLOR_BORDER = 0xFF3A5C88;
    private static final int COLOR_WHITE = 0xFFF5F8FF;
    private static final int COLOR_GREY = 0xFFA4B4CC;
    private static final int COLOR_RED = 0xFF1A96FF;     // primary electric blue-cyan accent
    private static final int COLOR_CYAN = 0xFF00EAFF;    // neon highlight
    private static final int COLOR_MAGENTA = 0xFFFF38C4; // secondary neon highlight
    private static final int COLOR_AMBER = 0xFFFFC82E;
    private static final int COLOR_GREEN = 0xFF28FF8A;
    private static final int COLOR_SCRIM = 0xCC070C18;
    private static final int COLOR_SCRIM_MENU = 0xD80A1022;

    private static final String KEY_AUTO_THROTTLE = "autoThrottle";

    private static final String[] MODE_TITLES = {"计时挑战", "街头竞速", "淘汰挑战"};
    private static final String[] MODE_SUBS = {
            "独自计时 · 3 圈 · 挑战最快圈速",
            "6 辆车 · 3 圈 · 争夺冠军",
            "每 15 秒淘汰最后一名"
    };
    private static final String[] TRACK_TITLES = {"落日山谷", "盘山公路", "霓虹竞技场"};
    private static final String ASSET_MENU_BG = "images/menu-bg.jpg";
    private static final String[] TRACK_CARD_ASSETS = {
            "images/track-sunset.jpg",
            "images/track-mountain.jpg",
            "images/track-circuit.jpg"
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
    private static final String[] CAR_NAMES = {
            "雷霆·新锐", "雷霆·疾电", "凌风·先锋", "凌风·破晓", "烈焰·追影", "烈焰·极夜"
    };
    private static final int[] CAR_DRIVES = {
            DRIVE_ELECTRIC, DRIVE_ELECTRIC, DRIVE_HYBRID, DRIVE_HYBRID, DRIVE_PETROL, DRIVE_PETROL
    };
    private static final String[] CAR_PRICES = {"129", "359", "189", "429", "249", "1299"};
    private static final String[] CAR_TOPS = {"223", "266", "238", "291", "255", "330"};
    private static final int CAR_MODEL_COUNT = 6;

    // ------------------------------------------------------------ views
    private FrameLayout rootLayout;
    private GLSurfaceView glView;
    private RaceControlsView raceControls;
    private HudView hudView;

    private FrameLayout menuOverlay;
    private WorkshopOverlay workshopOverlay;
    private FrameLayout pauseOverlay;
    private FrameLayout resultOverlay;
    private FrameLayout settingsOverlay;
    private FrameLayout tutorialOverlay;
    private FrameLayout loadingOverlay;
    private LinearLayout lowFpsBanner;
    private FrameLayout updateOverlay;

    private ProgressBarView loadingBar;
    private TextView loadingTipView;
    private TextView loadingTitleView;
    private TextView resultStars;

    // Settings UI widgets
    private final Button[] qualityButtons = new Button[3];
    private TextView qualityDescView;
    private Button settingsSfxToggle;
    private SeekBar settingsSfxSeek;
    private TextView settingsSfxVal;
    private Button settingsBgmToggle;
    private SeekBar settingsBgmSeek;
    private TextView settingsBgmVal;
    private final Button[] ctrlSizeButtons = new Button[3];
    private final Button[] steerModeButtons = new Button[3];
    private LinearLayout settingsGyroPanel;
    private TextView settingsGyroStatusView;
    private SeekBar settingsGyroSensSeek;
    private TextView settingsGyroSensVal;
    private SeekBar settingsGyroDeadzoneSeek;
    private TextView settingsGyroDeadzoneVal;
    private Button settingsGyroCalibrateBtn;
    private Button settingsGyroResetBtn;
    private SeekBar settingsSteerSensSeek;
    private TextView settingsSteerSensVal;
    private Button settingsAutoThrottleToggle;
    private Button settingsHandToggle;
    private Button settingsFpsToggle;
    private Button settingsHapticsToggle;

    private TextView pauseInfoView;
    private Button pauseCalibrateBtn;

    private ImageView menuBgView;
    private View menuScrimView;
    private Bitmap menuBgBitmap;
    private boolean raceTransitionPending;
    private float menuDragLastX;
    private float menuDragLastY;
    private boolean menuDragging;
    private TextView carNameView;
    private TextView carDetailView;
    private Button carPrevButton;
    private Button carNextButton;
    private final RowView[] modeRows = new RowView[3];
    private TextView modeSubView;
    private TextView menuVehicleBadge;
    private final TrackCardView[] trackCards = new TrackCardView[TRACK_TITLES.length];
    private final Bitmap[] trackCardBitmaps = new Bitmap[TRACK_TITLES.length];
    private TextView menuBestView;
    private TextView menuVersionView;
    private Button soundButton;
    private Button updateButton;

    private TextView updateTitleView;
    private TextView updateMetaView;
    private ScrollView updateMessageScroll;
    private TextView updateMessageView;
    private LinearLayout updateProgressContainer;
    private ProgressBarView updateProgressBar;
    private TextView updateProgressText;
    private TextView updateNoticeView;
    private Button updatePrimaryButton;
    private Button updateSecondaryButton;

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
    private UpdateManager updateManager;
    private UpdateManifest latestAvailableManifest;
    private UpdateManifest pendingInstallManifest;
    private boolean forceUpdateRequired;
    private boolean pendingAutoUpdatePrompt;
    private boolean awaitingInstallPermission;
    private boolean updateDialogLocked;

    // ------------------------------------------------------------ state
    private SharedPreferences prefs;
    private GameSettings gameSettings;
    private int bestLap;              // stored best lap in ms (0 = none yet)
    private boolean soundEnabled;
    private int selectedMode = MODE_GRAND_PRIX;
    private int selectedTrack = 0;
    private int selectedCar;
    private boolean nativeCarApplied;   // nativeSelectCar() has been pushed for selectedCar
    private WorkshopConfig savedWorkshop;
    private WorkshopConfig activePreviewWorkshop;
    private boolean nativeWorkshopApplied;
    private String pushedPlateText;
    private String carDisplayName = CAR_NAMES[0];
    private int carDisplayDrive = DRIVE_ELECTRIC;
    private String hudCarName = "";      // last name pushed to HUD / audio
    private int carInfoDrive = -1;      // last drive type pushed to HUD / audio (-1 = none)
    private int gameState = STATE_MENU;
    private AudioEngine audio;
    private GyroSteeringController gyroController;
    private HapticManager haptics;
    private boolean activityResumed;
    private boolean wasDriftingHaptic;
    private boolean initialLoadDismissed;
    private int loadingProgress = 18;
    private int lowFpsStreak;
    private boolean lowFpsWarned;
    private boolean tutorialPendingStart;
    private Runnable pendingHideLoading;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private volatile long frameTimeNanos;

    // scratch buffers for the minimap (reallocated only when the count grows)
    private float[] minimapBuf = new float[0];
    private float[] carBuf = new float[0];

    // ------------------------------------------------------------ input state
    private boolean keyLeft, keyRight, keyGas, keyBoost, keyBrake, keyDrift;
    private boolean clearingControls;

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
        gameSettings = GameSettings.load(prefs);
        bestLap = prefs.getInt(KEY_BEST, 0);
        soundEnabled = gameSettings.sfxEnabled;
        selectedMode = clamp(prefs.getInt(KEY_MODE, MODE_GRAND_PRIX), 0, MODE_TITLES.length - 1);
        selectedTrack = clamp(prefs.getInt(KEY_TRACK, 0), 0, TRACK_TITLES.length - 1);
        selectedCar = clamp(prefs.getInt(KEY_CAR, 0), 0, CAR_MODEL_COUNT - 1);
        savedWorkshop = WorkshopConfig.load(prefs);
        activePreviewWorkshop = savedWorkshop.copy();

        UpdateApkProvider.cleanupFiles(this);
        updateManager = new UpdateManager(this, updateListener);

        buildUi();
        selectMode(selectedMode);
        selectCar(selectedCar);
        selectTrack(selectedTrack);
        updateMenuBest();
        refreshMenuVehicleBadge();
        applyStateUi(STATE_MENU);
        showLoadingOverlay("正在加载极夜引擎与车模…", 22);

        audio = new AudioEngine();
        audio.setDriveType(carDisplayDrive);   // apply the persisted car's voice
        haptics = new HapticManager(this);
        gyroController = new GyroSteeringController(this, (gyroSteer, relTiltDeg) -> {
            if (gameState == STATE_PLAYING) {
                pushControlsIfChanged(false);
            }
            if (isSettingsOpen()) {
                updateGyroSettingsLiveLabel();
            }
        });
        if (gameSettings.steerMode != GameSettings.STEER_MODE_BUTTONS && !gyroController.hasSensor()) {
            gameSettings.steerMode = GameSettings.STEER_MODE_BUTTONS;
            gameSettings.save(prefs);
        }
        applySettingsEverywhere(false);

        // Push the stored best into native for the in-world display; repeated
        // after nativeInit() in case the native side resets its state there.
        nativeSetBest(bestLap);
        nativeSetQuality(gameSettings.qualityTier);

        handler.postDelayed(pollRunnable, POLL_MS);

        // 启动后异步静默检查一次更新（不阻塞菜单与渲染循环）
        updateManager.checkForUpdate(false);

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
        frameTimeNanos = 0L;          // restart the dt clock
        if (glView != null) glView.onResume();
        if (audio != null) audio.setLifecyclePaused(false);
        syncGyroSensorState();
        setImmersive();
        if (awaitingInstallPermission) {
            handleReturnFromInstallPermission();
        }
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        if (gyroController != null) {
            gyroController.updateSurfaceRotation(getDisplaySurfaceRotation());
        }
        setImmersive();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQUEST_INSTALL_PERMISSION && awaitingInstallPermission) {
            handleReturnFromInstallPermission();
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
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
        clearControls();
    }

    @Override
    protected void onDestroy() {
        activityResumed = false;
        if (gyroController != null) gyroController.stop();
        if (haptics != null) haptics.cancel();
        handler.removeCallbacks(pollRunnable);
        if (pendingHideLoading != null) {
            handler.removeCallbacks(pendingHideLoading);
            pendingHideLoading = null;
        }
        if (updateManager != null) {
            updateManager.destroy();
        }
        pendingInstallManifest = null;
        awaitingInstallPermission = false;
        if (audio != null) audio.stop();
        releaseMenuBitmaps();
        super.onDestroy();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) setImmersive();
        if (!hasFocus && raceControls != null) {
            clearControls();
            if (gameState == STATE_PLAYING) { nativePause(); refreshState(); }
        }
    }

    /** Sticky immersive fullscreen: hides status and navigation bars. */
    private void setImmersive() {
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
                nativeInit(getAssets());
                nativeSetBest(bestLap);   // in case nativeInit() reset the stored best
                if (gameSettings != null) {
                    nativeSetQuality(gameSettings.qualityTier);
                    nativeSetSteerSensitivity(gameSettings.steerSensitivity);
                }
                // nativeInit() resets the native side; re-apply the persisted car & workshop config.
                nativeCarApplied = false;
                nativeWorkshopApplied = false;
                pushedPlateText = null;
                applyCarToNative();
                applyWorkshopToNative(true);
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
                if (hudView != null) hudView.postInvalidateOnAnimation();
            } catch (Throwable ignored) {
            }
        }
    };

    // ------------------------------------------------------------ state polling
    private final Runnable pollRunnable = new Runnable() {
        @Override
        public void run() {
            pollOnce();
            handler.postDelayed(this, POLL_MS);
        }
    };

    private void pollOnce() {
        try {
            if (!initialLoadDismissed) {
                if (nativeReady() && nativeFirstFrameReady()) {
                    initialLoadDismissed = true;
                    loadingProgress = 100;
                    if (loadingBar != null) loadingBar.setProgress(100);
                    hideLoadingOverlayDelayed(120L);
                } else {
                    loadingProgress = Math.min(94, loadingProgress + (nativeReady() ? 6 : 3));
                    if (loadingBar != null) loadingBar.setProgress(loadingProgress);
                }
            }

            final int state = nativeState();
            if (state != gameState) setGameState(state);

            if (!nativeCarApplied && nativeReady()) applyCarToNative();
            if (!nativeWorkshopApplied && nativeReady()) applyWorkshopToNative(true);
            pushCarInfo();

            final float kmh = nativeSpeedKmh();
            final int gear = nativeGear();
            final float rpm = nativeRpm();
            final float boost = nativeBoost();
            final float countdown = nativeCountdown();
            final float driftIntensity = nativeDriftIntensity();
            final int boostState = nativeBoostState();
            final float fps = nativeFps();
            final float playerSteer = nativePlayerSteer();
            final int lapDeltaMs = nativeLapDeltaMs();

            hudView.setFps(fps);
            hudView.setRaceData(nativeMode(), nativePosition(), nativeTotalCars(),
                    nativeLap(), nativeTotalLaps(), nativeLapTimeMs(), nativeBestLapMs(),
                    nativeLastLapMs(), nativeRaceTimeMs(), bestLap, kmh, gear, rpm, boost,
                    countdown, driftIntensity, boostState);
            hudView.setLapDeltaMs(lapDeltaMs);
            hudView.setSteeringTelemetry(
                    gameSettings != null ? gameSettings.steerMode : GameSettings.STEER_MODE_BUTTONS,
                    playerSteer,
                    gyroController != null ? gyroController.getRelativeTiltDeg() : 0f,
                    gameSettings != null ? gameSettings.gyroDeadzoneDeg : GameSettings.GYRO_DEADZONE_DEFAULT);
            raceControls.setCharge(boost);
            if (gameState == STATE_PLAYING) {
                if (gyroController != null && gyroController.isActive()) {
                    gyroController.updateSurfaceRotation(getDisplaySurfaceRotation());
                }
                pushMinimap();
                // Graded haptic drift feedback (entry bite + soft periodic scrub during deep drifts)
                final boolean driftingNow = (boostState & HudView.BOOST_DRIFTING) != 0;
                if (haptics != null) {
                    if (driftingNow && !wasDriftingHaptic) {
                        haptics.onDriftEnter();
                    } else if (driftingNow) {
                        haptics.onDriftTick(driftIntensity);
                    }
                }
                wasDriftingHaptic = driftingNow;

                if (!lowFpsWarned && gameSettings != null
                        && gameSettings.qualityTier > GameSettings.QUALITY_LOW
                        && countdown <= 0f && fps > 1f && fps < 24f) {
                    lowFpsStreak++;
                    if (lowFpsStreak >= 80) {
                        lowFpsWarned = true;
                        showLowFpsBanner();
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
                    if (haptics != null) haptics.onCrash();
                }
                if ((events & EVENT_LAP) != 0) hudView.flashLap();
                if ((events & EVENT_OFF_TRACK) != 0) hudView.flashOffTrack();
                if ((events & EVENT_FINISH) != 0) {
                    if (haptics != null) haptics.onFinish();
                }
                if ((events & EVENT_LAUNCH_PERFECT) != 0) {
                    hudView.showBoostCallout("完美弹射起步！", 0xFF28FF8A);
                    if (haptics != null) haptics.onLaunchBoost(true);
                } else if ((events & EVENT_LAUNCH_GOOD) != 0) {
                    hudView.showBoostCallout("良好起步！", 0xFF00F0FF);
                    if (haptics != null) haptics.onLaunchBoost(false);
                } else if ((events & EVENT_BOOST) != 0) {
                    final boolean big = (boostState & HudView.BOOST_BIG_NITRO) != 0;
                    hudView.showBoostCallout(big ? "超级大喷！" : "氮气喷射！", big ? 0xFF00F5FF : 0xFF66EEFF);
                    if (haptics != null) haptics.onNitroBoost(big);
                } else if ((events & EVENT_PAD_BOOST) != 0) {
                    hudView.showBoostCallout("加速带冲刺！", 0xFF28FF9C);
                    if (haptics != null) haptics.onPadBoost();
                } else if ((events & EVENT_MINI_BOOST) != 0) {
                    hudView.showBoostCallout("漂移小喷！", 0xFFFFD84D);
                    if (haptics != null) haptics.onMiniBoost();
                }
                if (audio != null) audio.trigger(events);
            }

            if (audio != null) {
                audio.setRpm(rpm);
                audio.setSpeed(kmh);
                audio.setGear(gear);
                audio.setDriftIntensity(driftIntensity);
                audio.setBoostActive((boostState & (HudView.BOOST_MINI | HudView.BOOST_BIG_NITRO
                        | HudView.BOOST_NITRO | HudView.BOOST_PAD | HudView.BOOST_LAUNCH)) != 0);
                audio.setCountdown(countdown);
                audio.setState(state);
            }

            pushControlsIfChanged(false);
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

    /** Re-reads the native state immediately so button presses feel instant. */
    private void refreshState() {
        final int state = nativeState();
        if (state != gameState) setGameState(state);
    }

    private void setGameState(int state) {
        if (state == gameState) return;
        final int previous = gameState;
        gameState = state;
        clearControls();
        switch (state) {
            case STATE_RESULT -> captureResult();
            case STATE_PAUSED -> updatePauseOverlayInfo();
            case STATE_MENU -> {
                updateMenuBest();
                if (pendingAutoUpdatePrompt && latestAvailableManifest != null) {
                    pendingAutoUpdatePrompt = false;
                    showUpdateAvailableDialog(latestAvailableManifest);
                }
            }
            case STATE_PLAYING -> {
                // A fresh race (not a resume) starts with a clean HUD.
                if (previous == STATE_MENU || previous == STATE_RESULT) {
                    hudView.resetTransient();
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
        setOverlayVisibleAnimated(menuOverlay, state == STATE_MENU);
        if (workshopOverlay != null) {
            workshopOverlay.setVisibility(state == STATE_WORKSHOP ? View.VISIBLE : View.GONE);
        }
        setOverlayVisibleAnimated(pauseOverlay, state == STATE_PAUSED);
        setOverlayVisibleAnimated(resultOverlay, state == STATE_RESULT);
        hudView.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
        raceControls.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
        if (state != STATE_PLAYING && lowFpsBanner != null) {
            lowFpsBanner.setVisibility(View.GONE);
        }
    }

    private void setOverlayVisibleAnimated(View view, boolean visible) {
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
    private void startRace() {
        if (forceUpdateRequired && latestAvailableManifest != null) {
            showUpdateAvailableDialog(latestAvailableManifest);
            return;
        }
        prefs.edit()
                .putInt(KEY_MODE, selectedMode)
                .putInt(KEY_TRACK, selectedTrack)
                .apply();
        // First-time onboarding tutorial (shown once, skippable)
        if (gameSettings != null && !gameSettings.tutorialSeen && tutorialOverlay != null) {
            tutorialPendingStart = true;
            setOverlayVisibleAnimated(tutorialOverlay, true);
            return;
        }
        launchRaceWithLoading(selectedMode, selectedTrack);
    }

    private void launchRaceWithLoading(int mode, int track) {
        if (raceTransitionPending) return;
        raceTransitionPending = true;
        final boolean liveFromMenu = (gameState == STATE_MENU);
        if (audio != null) audio.playCameraWhoosh();
        if (liveFromMenu) {
            try {
                nativeBeginRaceTransition();
            } catch (Throwable ignored) {
            }
            if (menuOverlay != null && menuOverlay.getVisibility() == View.VISIBLE) {
                menuOverlay.animate().alpha(0f).setDuration(220L).start();
            }
        }
        final long pushInMs = liveFromMenu ? 290L : 40L;
        handler.postDelayed(() -> {
            if (!isActivityAlive()) {
                raceTransitionPending = false;
                return;
            }
            showLoadingOverlay("正在前往赛道 · " + TRACK_TITLES[clamp(track, 0, TRACK_TITLES.length - 1)], 65);
            handler.postDelayed(() -> {
                raceTransitionPending = false;
                if (!isActivityAlive()) return;
                try {
                    nativeStart(mode, track);
                    refreshState();
                } catch (Throwable ignored) {
                }
                if (loadingBar != null) loadingBar.setProgress(100);
                hideLoadingOverlayDelayed(150L);
            }, 110L);
        }, pushInMs);
    }

    /** Restart / retry the current mode on the selected circuit. */
    private void restartRace() {
        if (forceUpdateRequired && latestAvailableManifest != null) {
            showUpdateAvailableDialog(latestAvailableManifest);
            return;
        }
        launchRaceWithLoading(nativeMode(), selectedTrack);
    }

    private void captureResult() {
        final int mode = nativeMode();
        final int position = nativeFinalPosition();
        final int best = nativeBestLapMs();
        final int last = nativeLastLapMs();
        final int total = nativeRaceTimeMs();

        final boolean newBest = best > 0 && (bestLap <= 0 || best < bestLap);
        if (newBest) {
            bestLap = best;
            prefs.edit().putInt(KEY_BEST, bestLap).apply();
        }
        nativeSetBest(bestLap);

        final boolean raceMode = mode != MODE_TIME_TRIAL;
        resultTitle.setText(raceMode ? "比赛完成" : "计时挑战完成");
        resultSubtitle.setVisibility(raceMode ? View.VISIBLE : View.GONE);
        resultSubtitle.setText(position == 1 ? "冠军荣耀" : (position <= 3 ? "登上领奖台" : "已完赛"));
        resultPos.setVisibility(raceMode ? View.VISIBLE : View.GONE);
        resultPos.setText("第 " + position + " 名");

        // Star rating + staggered rank/star pop-in animation
        final int stars = GameSettings.computeResultStars(mode, position, newBest, best);
        if (resultStars != null) {
            final String starStr = (stars >= 3) ? "★ ★ ★" : (stars == 2 ? "★ ★ ☆" : "★ ☆ ☆");
            resultStars.setText(starStr);
            resultStars.setTextColor(stars >= 3 ? 0xFFFFDF40 : (stars == 2 ? COLOR_CYAN : COLOR_GREY));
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

        resultTotal.setText("总用时  " + HudView.formatTime(total));
        resultBest.setText("最佳圈速  " + HudView.formatTime(best));
        resultLast.setText("上一圈  " + HudView.formatTime(last));
        resultNewBest.setVisibility(newBest ? View.VISIBLE : View.GONE);

        // Per-lap split breakdown & race telemetry stats (100% Chinese text)
        int[] stats = null;
        try {
            stats = nativeRaceStats();
        } catch (Throwable ignored) {
        }
        if (resultLapsView != null) {
            if (stats != null && stats.length >= 5 && stats[4] > 0) {
                final int lapCnt = Math.min(stats[4], stats.length - 5);
                final StringBuilder sb = new StringBuilder();
                int fastestLapMs = Integer.MAX_VALUE;
                for (int i = 0; i < lapCnt; i++) {
                    if (stats[5 + i] > 0 && stats[5 + i] < fastestLapMs) {
                        fastestLapMs = stats[5 + i];
                    }
                }
                for (int i = 0; i < lapCnt; i++) {
                    if (i > 0) sb.append("   ");
                    final int tMs = stats[5 + i];
                    sb.append("第").append(i + 1).append("圈 ").append(HudView.formatTime(tMs));
                    if (lapCnt > 1 && tMs == fastestLapMs) sb.append("★");
                }
                resultLapsView.setText(sb.toString());
                resultLapsView.setVisibility(View.VISIBLE);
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

    private void updateMenuBest() {
        menuBestView.setText("最佳圈速  " + HudView.formatTime(bestLap));
    }

    private void refreshMenuVehicleBadge() {
        if (menuVehicleBadge == null || savedWorkshop == null) return;
        final boolean live3d = (gameSettings == null || gameSettings.qualityTier > GameSettings.QUALITY_LOW);
        final String hint = live3d ? "  ·  拖动 360° 观赏" : "";
        menuVehicleBadge.setText("当前展车 · " + savedWorkshop.summaryLine() + hint);
    }

    private void selectMode(int index) {
        selectedMode = clamp(index, 0, modeRows.length - 1);
        for (int i = 0; i < modeRows.length; i++) {
            modeRows[i].setRowSelected(i == selectedMode);
        }
        if (modeSubView != null) {
            modeSubView.setText(MODE_SUBS[selectedMode]);
        }
    }

    private void selectTrack(int index) {
        selectedTrack = clamp(index, 0, trackCards.length - 1);
        for (int i = 0; i < trackCards.length; i++) {
            trackCards[i].setCardSelected(i == selectedTrack);
        }
        if (gameState == STATE_MENU && nativeReady()) {
            try {
                nativeMenuCameraNudge(selectedTrack);
            } catch (Throwable ignored) {
            }
        }
    }

    // ------------------------------------------------------------ car selection
    /** Cycles the player's car and persists the choice under "apex"/"car". */
    private void selectCar(int index) {
        final int clamped = clamp(index, 0, CAR_MODEL_COUNT - 1);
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
    private void applyCarToNative() {
        if (nativeCarApplied || !nativeReady()) return;
        nativeSelectCar(selectedCar);
        nativeCarApplied = true;
    }

    // ------------------------------------------------------------ workshop flow
    private void applyWorkshopToNative(boolean forcePlate) {
        if (!nativeReady()) return;
        final WorkshopConfig cfg = activePreviewWorkshop != null ? activePreviewWorkshop : savedWorkshop;
        if (cfg == null) return;
        pushWorkshopToNative(cfg, forcePlate);
        nativeWorkshopApplied = true;
    }

    private void pushWorkshopToNative(WorkshopConfig cfg, boolean forcePlate) {
        if (cfg == null) return;
        cfg.sanitize();
        activePreviewWorkshop = cfg.copy();
        nativeSetWorkshopConfig(
                cfg.bodyModel,
                cfg.paintRgb(),
                cfg.wrapStyle,
                cfg.spoilerStyle,
                cfg.wheelStyle,
                cfg.wheelColor,
                cfg.underglowColor,
                cfg.exhaustColor);
        if (forcePlate || !cfg.plateText.equals(pushedPlateText)) {
            pushedPlateText = cfg.plateText;
            final int[] pixels = WorkshopConfig.renderPlatePixels(cfg.plateText);
            nativeSetPlateTexture(pixels, WorkshopConfig.PLATE_TEX_W, WorkshopConfig.PLATE_TEX_H);
        }
    }

    private void openWorkshop() {
        if (forceUpdateRequired && latestAvailableManifest != null) {
            showUpdateAvailableDialog(latestAvailableManifest);
            return;
        }
        if (workshopOverlay == null || raceTransitionPending) return;
        pushWorkshopToNative(savedWorkshop, pushedPlateText == null);
        if (audio != null) audio.playCameraWhoosh();
        nativeEnterWorkshop();
        workshopOverlay.open(savedWorkshop);
        refreshState();
    }

    private void saveWorkshop(WorkshopConfig draft) {
        savedWorkshop = draft.copy();
        savedWorkshop.save(prefs);
        pushWorkshopToNative(savedWorkshop, true);
        refreshMenuVehicleBadge();
        if (audio != null) audio.playModSave();
        if (workshopOverlay != null) workshopOverlay.close();
        nativeExitWorkshop();
        refreshState();
        Toast.makeText(this, "改装方案已保存", Toast.LENGTH_SHORT).show();
    }

    private void cancelWorkshop() {
        pushWorkshopToNative(savedWorkshop, true);
        refreshMenuVehicleBadge();
        if (audio != null) audio.playCameraWhoosh();
        if (workshopOverlay != null) workshopOverlay.close();
        nativeExitWorkshop();
        refreshState();
    }

    /** Reads the model info (or fallback data) and refreshes the menu labels. */
    private void refreshCarDisplay() {
        final String name;
        final int drive;
        final String priceK;
        final String topKmh;
        String info = nativeReady() ? nativeCarModelInfo(selectedCar) : null;
        if (info == null || info.isEmpty()) {
            name = CAR_NAMES[selectedCar];
            drive = CAR_DRIVES[selectedCar];
            priceK = CAR_PRICES[selectedCar];
            topKmh = CAR_TOPS[selectedCar];
        } else {
            final String[] parts = info.split("\\|", -1);
            name = parts.length > 0 && !parts[0].isEmpty() ? parts[0] : CAR_NAMES[selectedCar];
            drive = nativeCarDrive(selectedCar);
            priceK = parts.length > 3 ? parts[3] : CAR_PRICES[selectedCar];
            topKmh = parts.length > 4 ? parts[4] : CAR_TOPS[selectedCar];
        }
        carDisplayName = name;
        carDisplayDrive = drive;
        if (carNameView != null) carNameView.setText(name);
        if (carDetailView != null) {
            final String detail = driveLabel(drive) + " · " + String.format(java.util.Locale.CHINA, "%.1f 万元", parseInt(priceK, 0) / 10f)
                    + " · " + topKmh + " 公里/时";
            carDetailView.setText(detail);
            carDetailView.setTextColor(driveColor(drive));
        }
    }

    /** Feeds the selected car to the HUD label and the engine audio. */
    private void pushCarInfo() {
        final boolean ready = nativeReady();
        final String nativeName = ready ? nativeCarName() : null;
        final String name = nativeName != null && !nativeName.isEmpty() ? nativeName : carDisplayName;
        final int drive = ready ? nativeCarDriveType() : carDisplayDrive;

        // Native becomes authoritative once ready; reflect its name in the menu.
        if (ready && !name.equals(carDisplayName)) {
            carDisplayName = name;
            if (carNameView != null) carNameView.setText(name);
        }
        if (drive == carInfoDrive && name.equals(hudCarName)) return;
        carInfoDrive = drive;
        hudCarName = name;
        hudView.setCarInfo(name, drive);
        if (audio != null) audio.setDriveType(drive);
    }

    private static int parseInt(String value, int fallback) {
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

    private void toggleSound() {
        soundEnabled = !soundEnabled;
        if (gameSettings != null) {
            gameSettings.sfxEnabled = soundEnabled;
            gameSettings.save(prefs);
        } else {
            prefs.edit().putBoolean(KEY_SOUND, soundEnabled).apply();
        }
        applySettingsEverywhere(false);
    }

    private void applySettingsEverywhere(boolean persist) {
        if (gameSettings == null) return;
        gameSettings.sanitize();
        if (gameSettings.steerMode != GameSettings.STEER_MODE_BUTTONS
                && gyroController != null && !gyroController.hasSensor()) {
            gameSettings.steerMode = GameSettings.STEER_MODE_BUTTONS;
            persist = true;
            Toast.makeText(this, "当前设备无陀螺仪/重力传感器，已自动回退为按键操控", Toast.LENGTH_SHORT).show();
        }
        soundEnabled = gameSettings.sfxEnabled;
        if (persist) {
            gameSettings.save(prefs);
        }
        if (soundButton != null) soundButton.setText(soundEnabled ? "声音：开启" : "声音：关闭");
        if (raceControls != null) {
            raceControls.setSoundEnabled(soundEnabled);
            raceControls.applyLayoutSettings(gameSettings.controlSize, gameSettings.leftHandMode);
            raceControls.setSteerMode(gameSettings.steerMode);
            raceControls.setHapticsEnabled(gameSettings.hapticsEnabled);
        }
        if (hudView != null) {
            hudView.setShowFps(gameSettings.showFps);
            hudView.setControlSize(gameSettings.controlSize);
            hudView.setLeftHandMode(gameSettings.leftHandMode);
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
            nativeSetQuality(gameSettings.qualityTier);
            nativeSetSteerSensitivity(gameSettings.steerSensitivity);
        } catch (Throwable ignored) {
        }
        syncGyroSensorState();
        updatePauseOverlayInfo();
        updateMenuBackdropForQuality();
        refreshSettingsOverlayUi();
    }

    private boolean isSettingsOpen() {
        return settingsOverlay != null && settingsOverlay.getVisibility() == View.VISIBLE;
    }

    @SuppressWarnings("deprecation")
    private int getDisplaySurfaceRotation() {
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

    private void syncGyroSensorState() {
        if (gyroController == null || gameSettings == null) return;
        final boolean needSensor = activityResumed
                && gyroController.hasSensor()
                && gameSettings.steerMode != GameSettings.STEER_MODE_BUTTONS
                && (gameState == STATE_PLAYING || isSettingsOpen());
        if (needSensor) {
            gyroController.start(getDisplaySurfaceRotation());
        } else {
            gyroController.stop();
        }
    }

    private void calibrateGyroNeutral(boolean showToast) {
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
        if (haptics != null) haptics.onButtonTap();
        updateGyroSettingsLiveLabel();
        if (showToast) {
            Toast.makeText(this, "已将当前握持姿势设为中立", Toast.LENGTH_SHORT).show();
        }
        if (gameState == STATE_PLAYING) {
            pushControlsIfChanged(true);
        } else if (!wasActive && !isSettingsOpen()) {
            gyroController.stop();
        }
    }

    private void updatePauseOverlayInfo() {
        if (pauseInfoView != null) {
            try {
                final int m = clamp(nativeMode(), 0, MODE_TITLES.length - 1);
                final int t = clamp(selectedTrack, 0, TRACK_TITLES.length - 1);
                final int lap = nativeLap();
                final int totalLaps = nativeTotalLaps();
                final int pos = nativePosition();
                final int totalCars = nativeTotalCars();
                final int timeMs = nativeRaceTimeMs();
                final String posPart = (m == MODE_TIME_TRIAL)
                        ? ("第 " + lap + "/" + totalLaps + " 圈")
                        : ("第 " + pos + "/" + totalCars + " 名 · 第 " + lap + "/" + totalLaps + " 圈");
                pauseInfoView.setText(TRACK_TITLES[t] + " · " + MODE_TITLES[m] + " · "
                        + posPart + " · " + HudView.formatTime(timeMs));
            } catch (Throwable ignored) {
            }
        }
        if (pauseCalibrateBtn != null && gameSettings != null) {
            final boolean showCal = gameSettings.steerMode != GameSettings.STEER_MODE_BUTTONS
                    && gyroController != null && gyroController.hasSensor();
            pauseCalibrateBtn.setVisibility(showCal ? View.VISIBLE : View.GONE);
        }
    }

    /** Switches main menu between live 3D left-showcase (均衡/高清) and static image (流畅). */
    private void updateMenuBackdropForQuality() {
        if (menuOverlay == null || gameSettings == null) return;
        final boolean live3d = gameSettings.qualityTier > GameSettings.QUALITY_LOW;
        if (menuBgView != null) {
            menuBgView.setVisibility(live3d ? View.GONE : View.VISIBLE);
        }
        if (live3d) {
            menuOverlay.setBackgroundColor(Color.TRANSPARENT);
            if (menuScrimView != null) {
                // Keep left ~60% close-up vehicle crystal clear; subtly darken right ~40% behind vertical menu
                final GradientDrawable liveSplitScrim = new GradientDrawable(
                        GradientDrawable.Orientation.LEFT_RIGHT,
                        new int[]{0x00060B14, 0x00060B14, 0x18060B14, 0x8C060C18, 0xCC070D1B});
                menuScrimView.setBackground(liveSplitScrim);
            }
        } else {
            menuOverlay.setBackgroundColor(menuBgBitmap != null ? COLOR_CARBON : COLOR_SCRIM_MENU);
            if (menuScrimView != null) {
                final GradientDrawable staticScrim = new GradientDrawable(
                        GradientDrawable.Orientation.LEFT_RIGHT,
                        new int[]{0x7A080D15, 0x9C0B1320, 0xDC080D15});
                menuScrimView.setBackground(staticScrim);
            }
        }
        refreshMenuVehicleBadge();
    }

    // ------------------------------------------------------------ UI construction
    private void buildUi() {
        rootLayout = new FrameLayout(this);
        rootLayout.setLayoutParams(new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        rootLayout.setBackgroundColor(COLOR_CARBON);

        // HUD is created first so the renderer can invalidate it immediately.
        hudView = new HudView(this);
        hudView.setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        hudView.setVisibility(View.GONE);

        glView = new GLSurfaceView(this);
        glView.setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        glView.setEGLContextClientVersion(2);
        glView.setEGLConfigChooser(8, 8, 8, 8, 16, 0);
        glView.setPreserveEGLContextOnPause(true);
        glView.setRenderer(renderer);
        glView.setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);

        rootLayout.addView(glView);
        rootLayout.addView(hudView);
        raceControls = new RaceControlsView(this, new RaceControlsView.Listener() {
            @Override public void onControlsChanged() { pushControlsIfChanged(false); }
            @Override public void onPauseRequested() { togglePause(); }
            @Override public void onAutoThrottleChanged(boolean enabled) {
                prefs.edit().putBoolean(KEY_AUTO_THROTTLE, enabled).apply();
                refreshSettingsOverlayUi();
            }
            @Override public void onSoundToggleRequested() { toggleSound(); }
            @Override public void onCalibrateRequested() { calibrateGyroNeutral(true); }
            @Override public void onButtonTactile() {
                if (haptics != null) haptics.onButtonTap();
            }
        });
        raceControls.setAutoThrottle(prefs.getBoolean(KEY_AUTO_THROTTLE, false));
        raceControls.setSoundEnabled(soundEnabled);
        raceControls.setVisibility(View.GONE);
        rootLayout.addView(raceControls, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        rootLayout.addView(buildMenuOverlay());
        workshopOverlay = new WorkshopOverlay(this, new WorkshopOverlay.Listener() {
            @Override
            public void onPreviewChanged(WorkshopConfig draft, boolean plateChanged) {
                pushWorkshopToNative(draft, plateChanged);
            }

            @Override
            public void onPartModified(int tabCategory) {
                try {
                    nativeWorkshopPartFeedback(tabCategory);
                } catch (Throwable ignored) {
                }
                if (audio != null) {
                    if (tabCategory == 0 || tabCategory == 3 || tabCategory == 4) {
                        audio.playModEquip();
                    } else {
                        audio.playModPaint();
                    }
                }
            }

            @Override
            public void onOrbitDrag(float dxRad, float dyRad) {
                nativeWorkshopDrag(dxRad, dyRad);
            }

            @Override
            public void onZoom(float deltaDist) {
                nativeWorkshopZoom(deltaDist);
            }

            @Override
            public void onInteractChanged(boolean doorsOpen, boolean hoodOpen, boolean trunkOpen, boolean lightsOn) {
                nativeWorkshopInteract(doorsOpen, hoodOpen, trunkOpen, lightsOn);
            }

            @Override
            public void onTabFocused(int tabIndex, boolean showExhaust) {
                nativeWorkshopFocus(tabIndex);
                nativeWorkshopShowExhaust(showExhaust);
            }

            @Override
            public void onSave(WorkshopConfig draft) {
                saveWorkshop(draft);
            }

            @Override
            public void onCancel() {
                cancelWorkshop();
            }

            @Override
            public void onImmersiveRestoreRequested() {
                setImmersive();
            }
        });
        rootLayout.addView(workshopOverlay);
        rootLayout.addView(buildPauseOverlay());
        rootLayout.addView(buildResultOverlay());
        rootLayout.addView(buildSettingsOverlay());
        rootLayout.addView(buildTutorialOverlay());
        rootLayout.addView(buildLowFpsBanner());
        rootLayout.addView(buildLoadingOverlay());
        rootLayout.addView(buildUpdateOverlay());

        setContentView(rootLayout);
    }

    // ---- immersive live 3D split menu (Left ~60% Live Car | Right ~40% Vertical Menu) ----
    private FrameLayout buildMenuOverlay() {
        final DisplayMetrics dm = getResources().getDisplayMetrics();
        final int landPxW = Math.max(dm.widthPixels, dm.heightPixels);
        final int landPxH = Math.min(dm.widthPixels, dm.heightPixels);
        final float density = Math.max(0.5f, dm.density);
        final int screenWDp = Math.round(landPxW / density);
        final int screenHDp = Math.round(landPxH / density);
        final boolean compact = screenWDp <= 740 || screenHDp <= 390;

        menuBgBitmap = decodeSampledAssetBitmap(
                ASSET_MENU_BG,
                Math.min(landPxW, 1280),
                Math.min(landPxH, 853));

        menuOverlay = createOverlay(Color.TRANSPARENT);

        if (menuBgBitmap != null) {
            menuBgView = new ImageView(this);
            menuBgView.setScaleType(ImageView.ScaleType.CENTER_CROP);
            menuBgView.setImageBitmap(menuBgBitmap);
            menuOverlay.addView(menuBgView, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        }

        menuScrimView = new View(this);
        menuOverlay.addView(menuScrimView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        updateMenuBackdropForQuality();

        final LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(
                dpi(compact ? 10 : 16),
                dpi(compact ? 6 : 10),
                dpi(compact ? 10 : 16),
                dpi(compact ? 6 : 10));

        // ---- 1. Top title bar: Brand + Version | Best Lap + Sound / Settings / Update (>=48dp) ----
        final LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        final GradientDrawable topBarBg = new GradientDrawable();
        topBarBg.setColor(0x9E070D19);
        topBarBg.setCornerRadius(dp(12f));
        topBarBg.setStroke(Math.max(1, dpi(1)), 0x44365C88);
        topBar.setBackground(topBarBg);
        topBar.setPadding(dpi(compact ? 10 : 14), dpi(compact ? 3 : 4), dpi(compact ? 8 : 10), dpi(compact ? 3 : 4));

        final LinearLayout brandCol = new LinearLayout(this);
        brandCol.setOrientation(LinearLayout.VERTICAL);
        final LinearLayout brandRow = new LinearLayout(this);
        brandRow.setOrientation(LinearLayout.HORIZONTAL);
        brandRow.setGravity(Gravity.CENTER_VERTICAL);

        final TextView title = makeText("极夜狂飙", compact ? 19f : 23f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        title.setSingleLine(true);
        title.setShadowLayer(dp(4f), 0f, dp(1f), 0xAA00EAFF);
        brandRow.addView(title);

        final View accentPill = new View(this);
        final GradientDrawable pillBg = new GradientDrawable();
        pillBg.setColor(COLOR_CYAN);
        pillBg.setCornerRadius(dp(2f));
        accentPill.setBackground(pillBg);
        final LinearLayout.LayoutParams apLp = new LinearLayout.LayoutParams(dpi(3.5f), dpi(16));
        apLp.leftMargin = dpi(8);
        apLp.rightMargin = dpi(7);
        brandRow.addView(accentPill, apLp);

        final TextView subtitle = makeText("实景展厅 · 极夜改装", compact ? 10f : 11.5f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        subtitle.setSingleLine(true);
        subtitle.setEllipsize(TextUtils.TruncateAt.END);
        brandRow.addView(subtitle);
        brandCol.addView(brandRow);

        menuVersionView = makeText("当前版本 " + updateManager.getCurrentVersionName(),
                9.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        menuVersionView.setSingleLine(true);
        brandCol.addView(menuVersionView, wrapLp(1));

        topBar.addView(brandCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        menuBestView = makeText("最佳圈速  --:--.---", compact ? 10.5f : 12f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        menuBestView.setSingleLine(true);
        menuBestView.setEllipsize(TextUtils.TruncateAt.END);
        menuBestView.setPadding(dpi(8), dpi(5), dpi(8), dpi(5));
        final GradientDrawable bestBg = new GradientDrawable();
        bestBg.setColor(0xA80A1220);
        bestBg.setCornerRadius(dp(8f));
        bestBg.setStroke(Math.max(1, dpi(1)), 0x66FFC82E);
        menuBestView.setBackground(bestBg);
        topBar.addView(menuBestView, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        final int utilH = dpi(48);
        final int utilGap = dpi(5);

        soundButton = makeButton(soundEnabled ? "声音：开启" : "声音：关闭", false, v -> toggleSound());
        soundButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 11f : 12f);
        soundButton.setSingleLine(true);
        soundButton.setMinHeight(utilH);
        soundButton.setMinimumHeight(utilH);
        soundButton.setPadding(dpi(compact ? 8 : 10), dpi(4), dpi(compact ? 8 : 10), dpi(4));
        final LinearLayout.LayoutParams soundLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, utilH);
        soundLp.leftMargin = dpi(6);
        topBar.addView(soundButton, soundLp);

        final Button settingsBtn = makeButton("设置", false, v -> openSettingsOverlay());
        settingsBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 11.5f : 12.5f);
        settingsBtn.setSingleLine(true);
        settingsBtn.setMinHeight(utilH);
        settingsBtn.setMinimumHeight(utilH);
        settingsBtn.setPadding(dpi(compact ? 10 : 12), dpi(4), dpi(compact ? 10 : 12), dpi(4));
        final LinearLayout.LayoutParams setLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, utilH);
        setLp.leftMargin = utilGap;
        topBar.addView(settingsBtn, setLp);

        updateButton = makeButton("检查更新", false, v -> onManualCheckUpdateClicked());
        updateButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 11f : 12f);
        updateButton.setSingleLine(true);
        updateButton.setMinHeight(utilH);
        updateButton.setMinimumHeight(utilH);
        updateButton.setPadding(dpi(compact ? 8 : 10), dpi(4), dpi(compact ? 8 : 10), dpi(4));
        final LinearLayout.LayoutParams updateLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, utilH);
        updateLp.leftMargin = utilGap;
        topBar.addView(updateButton, updateLp);

        root.addView(topBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // ---- 2. Left (~60%) Live 3D Car Close-Up Showcase + Right (~40%) Vertical Menu ----
        final LinearLayout splitRow = new LinearLayout(this);
        splitRow.setOrientation(LinearLayout.HORIZONTAL);
        splitRow.setGravity(Gravity.CENTER_VERTICAL);
        final LinearLayout.LayoutParams splitLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        splitLp.topMargin = dpi(compact ? 6 : 8);

        // 2a. Left ~60% open live 3D showcase viewport (drag-orbit + minimal bottom-left vehicle pill)
        final FrameLayout leftShowcase = new FrameLayout(this);
        final View showcaseWindow = new View(this);
        showcaseWindow.setClickable(true);
        showcaseWindow.setContentDescription("拖动环绕观赏实景展厅车辆");
        showcaseWindow.setOnTouchListener((v, ev) -> {
            if (gameSettings != null && gameSettings.qualityTier == GameSettings.QUALITY_LOW) return false;
            final int act = ev.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN) {
                menuDragLastX = ev.getX();
                menuDragLastY = ev.getY();
                menuDragging = true;
                return true;
            } else if (act == MotionEvent.ACTION_MOVE && menuDragging) {
                final float dx = ev.getX() - menuDragLastX;
                final float dy = ev.getY() - menuDragLastY;
                menuDragLastX = ev.getX();
                menuDragLastY = ev.getY();
                final float w = Math.max(1f, v.getWidth());
                final float h = Math.max(1f, v.getHeight());
                try {
                    nativeWorkshopDrag(-dx / w * 3.8f, dy / h * 1.4f);
                } catch (Throwable ignored) {
                }
                return true;
            } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                menuDragging = false;
                return true;
            }
            return false;
        });
        leftShowcase.addView(showcaseWindow, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        menuVehicleBadge = makeText("当前展车", compact ? 10.5f : 11.5f, 0xFFE6F3FF, Typeface.DEFAULT_BOLD);
        menuVehicleBadge.setSingleLine(true);
        menuVehicleBadge.setEllipsize(TextUtils.TruncateAt.END);
        menuVehicleBadge.setPadding(dpi(10), dpi(5), dpi(10), dpi(5));
        final GradientDrawable badgeBg = new GradientDrawable();
        badgeBg.setColor(0x9A070F1E);
        badgeBg.setCornerRadius(dp(10f));
        badgeBg.setStroke(Math.max(1, dpi(1)), 0x5500EAFF);
        menuVehicleBadge.setBackground(badgeBg);
        final FrameLayout.LayoutParams vBadgeLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.START);
        vBadgeLp.leftMargin = dpi(2);
        vBadgeLp.bottomMargin = dpi(4);
        leftShowcase.addView(menuVehicleBadge, vBadgeLp);

        splitRow.addView(leftShowcase, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 0.60f));

        // 2b. Right ~40% vertical glass menu panel (ScrollView safe for compact landscape heights)
        final FrameLayout rightCard = new FrameLayout(this);
        final GradientDrawable rightBg = new GradientDrawable();
        rightBg.setColor(0xC808101E);
        rightBg.setCornerRadius(dp(14f));
        rightBg.setStroke(Math.max(1, dpi(1.2f)), 0x6636648E);
        rightCard.setBackground(rightBg);

        final ScrollView rightScroll = new ScrollView(this);
        rightScroll.setFillViewport(true);
        rightScroll.setVerticalScrollBarEnabled(false);

        final LinearLayout rightMenu = new LinearLayout(this);
        rightMenu.setOrientation(LinearLayout.VERTICAL);
        rightMenu.setGravity(Gravity.CENTER_VERTICAL);
        rightMenu.setPadding(
                dpi(compact ? 10 : 12),
                dpi(compact ? 8 : 10),
                dpi(compact ? 10 : 12),
                dpi(compact ? 8 : 10));

        final int secGap = dpi(compact ? 5 : 7);

        // (1) Race Mode vertical block: 3 horizontal >=48dp tabs + compact active description
        rightMenu.addView(makeSectionLabel("比赛模式"), wrapLp(0));
        final LinearLayout modeStrip = new LinearLayout(this);
        modeStrip.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < MODE_TITLES.length; i++) {
            final int index = i;
            final RowView row = new RowView(this, MODE_TITLES[i], null);
            row.setOnClickListener(v -> selectMode(index));
            modeRows[i] = row;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
            if (i > 0) lp.leftMargin = dpi(4);
            modeStrip.addView(row, lp);
        }
        final LinearLayout.LayoutParams msLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        msLp.topMargin = dpi(3);
        rightMenu.addView(modeStrip, msLp);

        modeSubView = makeText(MODE_SUBS[0], 10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        modeSubView.setSingleLine(true);
        modeSubView.setEllipsize(TextUtils.TruncateAt.END);
        rightMenu.addView(modeSubView, wrapLp(2));

        // (2) Track Selector vertical block: 3 horizontal visual cards (>=48dp)
        final TextView trackLbl = makeSectionLabel("选择赛道");
        final LinearLayout.LayoutParams tlLp = wrapLp(0);
        tlLp.topMargin = secGap;
        rightMenu.addView(trackLbl, tlLp);

        final LinearLayout trackStrip = new LinearLayout(this);
        trackStrip.setOrientation(LinearLayout.HORIZONTAL);
        final int cardHeightPx = dpi(compact ? 48 : 52);
        final int cardTargetW = Math.max(dpi(100), Math.round(landPxW * 0.14f));
        for (int i = 0; i < TRACK_TITLES.length; i++) {
            final int index = i;
            trackCardBitmaps[i] = decodeSampledAssetBitmap(
                    TRACK_CARD_ASSETS[i],
                    Math.min(cardTargetW, 512),
                    Math.min(Math.max(cardHeightPx, 96), 256));
            final TrackCardView card = new TrackCardView(this, TRACK_TITLES[i], trackCardBitmaps[i]);
            card.setContentDescription(TRACK_TITLES[i]);
            card.setOnClickListener(v -> selectTrack(index));
            trackCards[i] = card;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, cardHeightPx, 1f);
            if (i > 0) lp.leftMargin = dpi(4);
            trackStrip.addView(card, lp);
        }
        final LinearLayout.LayoutParams tsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tsLp.topMargin = dpi(3);
        rightMenu.addView(trackStrip, tsLp);

        // (3) Performance Car Spec Selector (>=48dp arrows)
        final TextView carLbl = makeSectionLabel("性能座驾");
        final LinearLayout.LayoutParams clLp = wrapLp(0);
        clLp.topMargin = secGap;
        rightMenu.addView(carLbl, clLp);

        final LinearLayout selector = new LinearLayout(this);
        selector.setOrientation(LinearLayout.HORIZONTAL);
        selector.setGravity(Gravity.CENTER_VERTICAL);
        final GradientDrawable carPanelBg = new GradientDrawable();
        carPanelBg.setColor(0xC8101A2C);
        carPanelBg.setCornerRadius(dp(9f));
        carPanelBg.setStroke(Math.max(1, dpi(1)), COLOR_BORDER);
        selector.setBackground(carPanelBg);
        selector.setPadding(dpi(3), dpi(2), dpi(3), dpi(2));

        final int arrowBtnW = dpi(48);

        carPrevButton = makeButton("\u25C0", false, v -> selectCar(selectedCar - 1));
        carPrevButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17f);
        carPrevButton.setPadding(0, 0, 0, 0);
        carPrevButton.setMinWidth(arrowBtnW);
        carPrevButton.setMinimumWidth(arrowBtnW);
        carPrevButton.setMinHeight(arrowBtnW);
        carPrevButton.setMinimumHeight(arrowBtnW);
        selector.addView(carPrevButton, new LinearLayout.LayoutParams(arrowBtnW, arrowBtnW));

        final LinearLayout carMid = new LinearLayout(this);
        carMid.setOrientation(LinearLayout.VERTICAL);
        carMid.setGravity(Gravity.CENTER);
        carNameView = makeText(CAR_NAMES[0], compact ? 12.5f : 13.5f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        carNameView.setSingleLine(true);
        carNameView.setEllipsize(TextUtils.TruncateAt.END);
        carNameView.setGravity(Gravity.CENTER);
        carMid.addView(carNameView);

        carDetailView = makeText("", 9.5f, COLOR_GREEN, Typeface.DEFAULT_BOLD);
        carDetailView.setSingleLine(true);
        carDetailView.setEllipsize(TextUtils.TruncateAt.END);
        carDetailView.setGravity(Gravity.CENTER);
        carMid.addView(carDetailView, wrapLp(1));
        selector.addView(carMid, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        carNextButton = makeButton("\u25B6", false, v -> selectCar(selectedCar + 1));
        carNextButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17f);
        carNextButton.setPadding(0, 0, 0, 0);
        carNextButton.setMinWidth(arrowBtnW);
        carNextButton.setMinimumWidth(arrowBtnW);
        carNextButton.setMinHeight(arrowBtnW);
        carNextButton.setMinimumHeight(arrowBtnW);
        selector.addView(carNextButton, new LinearLayout.LayoutParams(arrowBtnW, arrowBtnW));

        final LinearLayout.LayoutParams selectorLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        selectorLp.topMargin = dpi(3);
        rightMenu.addView(selector, selectorLp);

        // (4) Primary Vertical Action Stack: 开始比赛 + 汽车工坊 (>=48dp)
        final int startBtnH = dpi(compact ? 48 : 52);
        final Button start = makeButton("开始比赛", true, v -> startRace());
        start.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 15.5f : 17f);
        start.setSingleLine(true);
        start.setMinHeight(startBtnH);
        start.setMinimumHeight(startBtnH);
        start.setPadding(dpi(12), dpi(4), dpi(12), dpi(4));
        final LinearLayout.LayoutParams startLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, startBtnH);
        startLp.topMargin = dpi(compact ? 7 : 10);
        rightMenu.addView(start, startLp);

        final int wsBtnH = dpi(48);
        final Button workshopBtn = makeButton("汽车工坊 · 五车改装", false, v -> openWorkshop());
        workshopBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 13.5f : 14.5f);
        workshopBtn.setSingleLine(true);
        workshopBtn.setMinHeight(wsBtnH);
        workshopBtn.setMinimumHeight(wsBtnH);
        workshopBtn.setPadding(dpi(12), dpi(4), dpi(12), dpi(4));
        final LinearLayout.LayoutParams wsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, wsBtnH);
        wsLp.topMargin = dpi(compact ? 5 : 7);
        rightMenu.addView(workshopBtn, wsLp);

        final TextView hint = makeText(
                "漂移+转向集气 · 松漂小喷 · 满槽超级大喷",
                9.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        hint.setSingleLine(true);
        hint.setEllipsize(TextUtils.TruncateAt.END);
        hint.setGravity(Gravity.CENTER);
        final LinearLayout.LayoutParams hintLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        hintLp.topMargin = dpi(compact ? 4 : 6);
        rightMenu.addView(hint, hintLp);

        rightScroll.addView(rightMenu, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        rightCard.addView(rightScroll, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        final LinearLayout.LayoutParams rightLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 0.40f);
        rightLp.leftMargin = dpi(compact ? 8 : 12);
        splitRow.addView(rightCard, rightLp);

        root.addView(splitRow, splitLp);

        menuOverlay.addView(root, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        return menuOverlay;
    }

    private Bitmap decodeSampledAssetBitmap(String assetPath, int reqWidth, int reqHeight) {
        if (assetPath == null || assetPath.isEmpty()) return null;
        final int targetW = Math.max(1, reqWidth);
        final int targetH = Math.max(1, reqHeight);
        final BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        try (InputStream probe = getAssets().open(assetPath)) {
            BitmapFactory.decodeStream(probe, null, bounds);
        } catch (IOException | RuntimeException e) {
            return null;
        }
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) {
            return null;
        }
        final BitmapFactory.Options decodeOpts = new BitmapFactory.Options();
        decodeOpts.inSampleSize = calculateInSampleSize(bounds.outWidth, bounds.outHeight, targetW, targetH);
        decodeOpts.inPreferredConfig = Bitmap.Config.RGB_565;
        try (InputStream stream = getAssets().open(assetPath)) {
            return BitmapFactory.decodeStream(stream, null, decodeOpts);
        } catch (IOException | OutOfMemoryError | RuntimeException e) {
            return null;
        }
    }

    private static int calculateInSampleSize(int rawWidth, int rawHeight, int reqWidth, int reqHeight) {
        int inSampleSize = 1;
        if (rawHeight > reqHeight || rawWidth > reqWidth) {
            final int halfHeight = rawHeight / 2;
            final int halfWidth = rawWidth / 2;
            while ((halfHeight / inSampleSize) >= reqHeight
                    && (halfWidth / inSampleSize) >= reqWidth) {
                inSampleSize *= 2;
            }
        }
        return Math.max(1, inSampleSize);
    }

    private void releaseMenuBitmaps() {
        if (menuBgView != null) {
            menuBgView.setImageDrawable(null);
            menuBgView = null;
        }
        if (menuBgBitmap != null) {
            if (!menuBgBitmap.isRecycled()) {
                menuBgBitmap.recycle();
            }
            menuBgBitmap = null;
        }
        for (int i = 0; i < trackCardBitmaps.length; i++) {
            if (trackCards[i] != null) {
                trackCards[i].clearBitmap();
            }
            if (trackCardBitmaps[i] != null) {
                if (!trackCardBitmaps[i].isRecycled()) {
                    trackCardBitmaps[i].recycle();
                }
                trackCardBitmaps[i] = null;
            }
        }
    }

    private TextView makeSectionLabel(String label) {
        return makeText(label, 11f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
    }

    // ---- pause ------------------------------------------------------------
    private FrameLayout buildPauseOverlay() {
        pauseOverlay = createOverlay(COLOR_SCRIM);
        final LinearLayout panel = createPanel();
        panel.setPadding(dpi(30), dpi(18), dpi(30), dpi(18));

        final TextView title = makeText("比赛已暂停", 28f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        panel.addView(title, centerLp(0));

        pauseInfoView = makeText("", 11.5f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        pauseInfoView.setGravity(Gravity.CENTER);
        panel.addView(pauseInfoView, centerLp(6));

        panel.addView(makeButton("继续比赛", true, v -> {
            nativeResume();
            refreshState();
        }), buttonLp(14));

        panel.addView(makeButton("重新开始", false, v -> restartRace()), buttonLp(8));

        pauseCalibrateBtn = makeButton("校准陀螺仪中立", false, v -> calibrateGyroNeutral(true));
        pauseCalibrateBtn.setVisibility(View.GONE);
        panel.addView(pauseCalibrateBtn, buttonLp(8));

        panel.addView(makeButton("游戏设置", false, v -> openSettingsOverlay()), buttonLp(8));

        panel.addView(makeButton("返回车库", false, v -> {
            nativeToMenu();
            refreshState();
        }), buttonLp(8));

        pauseOverlay.addView(panel, panelLp());
        return pauseOverlay;
    }

    // ---- result -----------------------------------------------------------
    private FrameLayout buildResultOverlay() {
        resultOverlay = createOverlay(COLOR_SCRIM);
        final DisplayMetrics dm = getResources().getDisplayMetrics();
        final int maxPanelH = Math.max(dpi(260), dm.heightPixels - dpi(24));
        final int panelW = Math.min(dpi(470), Math.max(dpi(320), dm.widthPixels - dpi(40)));

        final LinearLayout panel = createPanel();
        panel.setPadding(dpi(24), dpi(16), dpi(24), dpi(16));

        final ScrollView scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);
        final LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setGravity(Gravity.CENTER_HORIZONTAL);

        resultTitle = makeText("比赛完成", 24f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        content.addView(resultTitle, centerLp(0));

        resultSubtitle = makeText("已完赛", 11.5f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        content.addView(resultSubtitle, centerLp(4));

        resultStars = makeText("★ ★ ★", 22f, 0xFFFFDF40, Typeface.DEFAULT_BOLD);
        content.addView(resultStars, centerLp(3));

        resultPos = makeText("第 1 名", 36f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        content.addView(resultPos, centerLp(2));

        resultTotal = makeText("总用时  --:--.---", 16f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        content.addView(resultTotal, centerLp(10));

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
        lapCardBg.setColor(0x990A1426);
        lapCardBg.setCornerRadius(dp(8f));
        lapCardBg.setStroke(Math.max(1, dpi(1)), 0x5538B8E8);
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

        final Button retry = makeButton("再战一场", true, v -> restartRace());
        buttons.addView(retry, new LinearLayout.LayoutParams(dpi(164), dpi(48)));

        final Button menu = makeButton("返回车库", false, v -> {
            nativeToMenu();
            refreshState();
        });
        final LinearLayout.LayoutParams menuLp = new LinearLayout.LayoutParams(dpi(164), dpi(48));
        menuLp.leftMargin = dpi(14);
        buttons.addView(menu, menuLp);

        final LinearLayout.LayoutParams buttonsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        buttonsLp.topMargin = dpi(14);
        panel.addView(buttons, buttonsLp);

        final FrameLayout.LayoutParams resPanelLp = new FrameLayout.LayoutParams(
                panelW, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        panel.setMinimumWidth(panelW);
        scroll.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.min(maxPanelH - dpi(96), dpi(265))));
        resultOverlay.addView(panel, resPanelLp);
        return resultOverlay;
    }

    // ---- settings overlay (画质分级 / 音效与BGM / 操作布局 / 帧率显示) ----
    private FrameLayout buildSettingsOverlay() {
        settingsOverlay = createOverlay(COLOR_SCRIM);
        final DisplayMetrics dm = getResources().getDisplayMetrics();
        final int panelW = Math.min(dpi(520), Math.max(dpi(340), dm.widthPixels - dpi(40)));
        final int maxPanelH = Math.max(dpi(260), dm.heightPixels - dpi(32));

        final LinearLayout panel = createPanel();
        panel.setPadding(dpi(22), dpi(16), dpi(22), dpi(16));

        final LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        final TextView title = makeText("游戏设置", 20f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        header.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        final Button closeBtn = makeButton("完成", true, v -> closeSettingsOverlay());
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        closeBtn.setPadding(dpi(14), dpi(4), dpi(14), dpi(4));
        header.addView(closeBtn, new LinearLayout.LayoutParams(dpi(84), dpi(48)));
        panel.addView(header, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        final ScrollView scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(true);
        final LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding(0, dpi(10), 0, dpi(6));

        // 1. 画质分级
        body.addView(makeSectionLabel("画质分级（影响反射、阴影与粒子上限）"), wrapLp(0));
        final LinearLayout qRow = new LinearLayout(this);
        qRow.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < GameSettings.QUALITY_LABELS.length; i++) {
            final int tier = i;
            final Button b = makeButton(GameSettings.QUALITY_LABELS[i], false, v -> {
                gameSettings.qualityTier = tier;
                applySettingsEverywhere(true);
            });
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
            b.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
            qualityButtons[i] = b;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
            if (i > 0) lp.leftMargin = dpi(8);
            qRow.addView(b, lp);
        }
        final LinearLayout.LayoutParams qRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        qRowLp.topMargin = dpi(6);
        body.addView(qRow, qRowLp);

        qualityDescView = makeText("", 11f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        body.addView(qualityDescView, wrapLp(5));

        // 2. 音效与 BGM 音量
        body.addView(makeSectionLabel("音效与背景音乐"), wrapLp(12));
        final LinearLayout sfxRow = new LinearLayout(this);
        sfxRow.setOrientation(LinearLayout.HORIZONTAL);
        sfxRow.setGravity(Gravity.CENTER_VERTICAL);
        settingsSfxToggle = makeButton("音效 开", false, v -> {
            gameSettings.sfxEnabled = !gameSettings.sfxEnabled;
            applySettingsEverywhere(true);
        });
        settingsSfxToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsSfxToggle.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
        sfxRow.addView(settingsSfxToggle, new LinearLayout.LayoutParams(dpi(92), dpi(48)));

        settingsSfxSeek = new SeekBar(this);
        settingsSfxSeek.setMax(100);
        settingsSfxSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && gameSettings != null) {
                    gameSettings.sfxVolume = progress / 100f;
                    applySettingsEverywhere(false);
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {}
            @Override public void onStopTrackingTouch(SeekBar sb) {
                if (gameSettings != null) gameSettings.save(prefs);
            }
        });
        final LinearLayout.LayoutParams sfxSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        sfxSeekLp.leftMargin = dpi(10);
        sfxRow.addView(settingsSfxSeek, sfxSeekLp);

        settingsSfxVal = makeText("85%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsSfxVal.setGravity(Gravity.END);
        sfxRow.addView(settingsSfxVal, new LinearLayout.LayoutParams(dpi(44), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams sfxRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sfxRowLp.topMargin = dpi(6);
        body.addView(sfxRow, sfxRowLp);

        final LinearLayout bgmRow = new LinearLayout(this);
        bgmRow.setOrientation(LinearLayout.HORIZONTAL);
        bgmRow.setGravity(Gravity.CENTER_VERTICAL);
        settingsBgmToggle = makeButton("音乐 开", false, v -> {
            gameSettings.bgmEnabled = !gameSettings.bgmEnabled;
            applySettingsEverywhere(true);
        });
        settingsBgmToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsBgmToggle.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
        bgmRow.addView(settingsBgmToggle, new LinearLayout.LayoutParams(dpi(92), dpi(48)));

        settingsBgmSeek = new SeekBar(this);
        settingsBgmSeek.setMax(100);
        settingsBgmSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && gameSettings != null) {
                    gameSettings.bgmVolume = progress / 100f;
                    applySettingsEverywhere(false);
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {}
            @Override public void onStopTrackingTouch(SeekBar sb) {
                if (gameSettings != null) gameSettings.save(prefs);
            }
        });
        final LinearLayout.LayoutParams bgmSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        bgmSeekLp.leftMargin = dpi(10);
        bgmRow.addView(settingsBgmSeek, bgmSeekLp);

        settingsBgmVal = makeText("45%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsBgmVal.setGravity(Gravity.END);
        bgmRow.addView(settingsBgmVal, new LinearLayout.LayoutParams(dpi(44), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams bgmRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        bgmRowLp.topMargin = dpi(6);
        body.addView(bgmRow, bgmRowLp);

        // 3. 操控方式（按键 / 陀螺仪 / 按键+陀螺仪）与陀螺仪设置
        body.addView(makeSectionLabel("转向操控方式"), wrapLp(12));
        final LinearLayout modeRow = new LinearLayout(this);
        modeRow.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < GameSettings.STEER_MODE_LABELS.length; i++) {
            final int modeIdx = i;
            final Button b = makeButton(GameSettings.STEER_MODE_LABELS[i], false, v -> {
                if (modeIdx != GameSettings.STEER_MODE_BUTTONS
                        && gyroController != null && !gyroController.hasSensor()) {
                    Toast.makeText(this, "当前设备未检测到陀螺仪/重力传感器，已保持按键操控", Toast.LENGTH_SHORT).show();
                    gameSettings.steerMode = GameSettings.STEER_MODE_BUTTONS;
                } else {
                    gameSettings.steerMode = modeIdx;
                }
                applySettingsEverywhere(true);
            });
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
            b.setPadding(dpi(6), dpi(4), dpi(6), dpi(4));
            steerModeButtons[i] = b;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
            if (i > 0) lp.leftMargin = dpi(8);
            modeRow.addView(b, lp);
        }
        final LinearLayout.LayoutParams modeRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        modeRowLp.topMargin = dpi(6);
        body.addView(modeRow, modeRowLp);

        settingsGyroPanel = new LinearLayout(this);
        settingsGyroPanel.setOrientation(LinearLayout.VERTICAL);
        settingsGyroPanel.setPadding(dpi(10), dpi(8), dpi(10), dpi(8));
        final GradientDrawable gyroPanelBg = new GradientDrawable();
        gyroPanelBg.setColor(0x99091326);
        gyroPanelBg.setCornerRadius(dp(10f));
        gyroPanelBg.setStroke(Math.max(1, dpi(1)), 0x6638B8E8);
        settingsGyroPanel.setBackground(gyroPanelBg);

        settingsGyroStatusView = makeText("传感器：等待检测", 11f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        settingsGyroPanel.addView(settingsGyroStatusView, wrapLp(0));

        // 陀螺仪灵敏度滑杆（50% ~ 200%）
        final LinearLayout gSensRow = new LinearLayout(this);
        gSensRow.setOrientation(LinearLayout.HORIZONTAL);
        gSensRow.setGravity(Gravity.CENTER_VERTICAL);
        gSensRow.addView(makeText("陀螺仪灵敏度", 12f, COLOR_WHITE, Typeface.DEFAULT_BOLD),
                new LinearLayout.LayoutParams(dpi(96), ViewGroup.LayoutParams.WRAP_CONTENT));
        settingsGyroSensSeek = new SeekBar(this);
        settingsGyroSensSeek.setMax(150); // 0..150 -> 50%..200%
        settingsGyroSensSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && gameSettings != null) {
                    gameSettings.gyroSensitivity = (50 + progress) / 100f;
                    applySettingsEverywhere(false);
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {}
            @Override public void onStopTrackingTouch(SeekBar sb) {
                if (gameSettings != null) gameSettings.save(prefs);
            }
        });
        final LinearLayout.LayoutParams gSensSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        gSensSeekLp.leftMargin = dpi(8);
        gSensRow.addView(settingsGyroSensSeek, gSensSeekLp);
        settingsGyroSensVal = makeText("100%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsGyroSensVal.setGravity(Gravity.END);
        gSensRow.addView(settingsGyroSensVal, new LinearLayout.LayoutParams(dpi(48), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams gSensRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gSensRowLp.topMargin = dpi(6);
        settingsGyroPanel.addView(gSensRow, gSensRowLp);

        // 陀螺仪死区滑杆（1.0° ~ 10.0°，步进 0.5°）
        final LinearLayout gDzRow = new LinearLayout(this);
        gDzRow.setOrientation(LinearLayout.HORIZONTAL);
        gDzRow.setGravity(Gravity.CENTER_VERTICAL);
        gDzRow.addView(makeText("陀螺仪死区", 12f, COLOR_WHITE, Typeface.DEFAULT_BOLD),
                new LinearLayout.LayoutParams(dpi(96), ViewGroup.LayoutParams.WRAP_CONTENT));
        settingsGyroDeadzoneSeek = new SeekBar(this);
        settingsGyroDeadzoneSeek.setMax(18); // 0..18 -> 1.0°..10.0° (0.5° step)
        settingsGyroDeadzoneSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && gameSettings != null) {
                    gameSettings.gyroDeadzoneDeg = 1.0f + progress * 0.5f;
                    applySettingsEverywhere(false);
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {}
            @Override public void onStopTrackingTouch(SeekBar sb) {
                if (gameSettings != null) gameSettings.save(prefs);
            }
        });
        final LinearLayout.LayoutParams gDzSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        gDzSeekLp.leftMargin = dpi(8);
        gDzRow.addView(settingsGyroDeadzoneSeek, gDzSeekLp);
        settingsGyroDeadzoneVal = makeText("3.5°", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsGyroDeadzoneVal.setGravity(Gravity.END);
        gDzRow.addView(settingsGyroDeadzoneVal, new LinearLayout.LayoutParams(dpi(48), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams gDzRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gDzRowLp.topMargin = dpi(6);
        settingsGyroPanel.addView(gDzRow, gDzRowLp);

        // 校准按钮行
        final LinearLayout gCalRow = new LinearLayout(this);
        gCalRow.setOrientation(LinearLayout.HORIZONTAL);
        settingsGyroCalibrateBtn = makeButton("校准当前握持姿势为中立", true, v -> calibrateGyroNeutral(true));
        settingsGyroCalibrateBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsGyroCalibrateBtn.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
        gCalRow.addView(settingsGyroCalibrateBtn, new LinearLayout.LayoutParams(0, dpi(48), 1.6f));

        settingsGyroResetBtn = makeButton("重置水平", false, v -> {
            if (gameSettings != null) {
                gameSettings.gyroNeutralDeg = 0f;
                applySettingsEverywhere(true);
                Toast.makeText(this, "已重置为标准水平中立", Toast.LENGTH_SHORT).show();
            }
        });
        settingsGyroResetBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsGyroResetBtn.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
        final LinearLayout.LayoutParams gResetLp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
        gResetLp.leftMargin = dpi(8);
        gCalRow.addView(settingsGyroResetBtn, gResetLp);
        final LinearLayout.LayoutParams gCalRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gCalRowLp.topMargin = dpi(8);
        settingsGyroPanel.addView(gCalRow, gCalRowLp);

        final LinearLayout.LayoutParams gyroPanelLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gyroPanelLp.topMargin = dpi(8);
        body.addView(settingsGyroPanel, gyroPanelLp);

        // 4. 操作按键大小、转向灵敏度与震动反馈
        body.addView(makeSectionLabel("操作按键大小与手感"), wrapLp(12));
        final LinearLayout szRow = new LinearLayout(this);
        szRow.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < GameSettings.CTRL_SIZE_LABELS.length; i++) {
            final int sz = i;
            final Button b = makeButton(GameSettings.CTRL_SIZE_LABELS[i], false, v -> {
                gameSettings.controlSize = sz;
                applySettingsEverywhere(true);
            });
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
            b.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
            ctrlSizeButtons[i] = b;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
            if (i > 0) lp.leftMargin = dpi(8);
            szRow.addView(b, lp);
        }
        final LinearLayout.LayoutParams szRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        szRowLp.topMargin = dpi(6);
        body.addView(szRow, szRowLp);

        // 转向灵敏度滑杆（60% ~ 150%，持久化）
        final LinearLayout sensRow = new LinearLayout(this);
        sensRow.setOrientation(LinearLayout.HORIZONTAL);
        sensRow.setGravity(Gravity.CENTER_VERTICAL);
        final TextView sensLabel = makeText("转向灵敏度", 12.5f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        sensRow.addView(sensLabel, new LinearLayout.LayoutParams(dpi(92), ViewGroup.LayoutParams.WRAP_CONTENT));

        settingsSteerSensSeek = new SeekBar(this);
        settingsSteerSensSeek.setMax(90); // 0..90 -> 60%..150%
        settingsSteerSensSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && gameSettings != null) {
                    gameSettings.steerSensitivity = (60 + progress) / 100f;
                    applySettingsEverywhere(false);
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {}
            @Override public void onStopTrackingTouch(SeekBar sb) {
                if (gameSettings != null) gameSettings.save(prefs);
            }
        });
        final LinearLayout.LayoutParams sensSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        sensSeekLp.leftMargin = dpi(10);
        sensRow.addView(settingsSteerSensSeek, sensSeekLp);

        settingsSteerSensVal = makeText("100%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsSteerSensVal.setGravity(Gravity.END);
        sensRow.addView(settingsSteerSensVal, new LinearLayout.LayoutParams(dpi(48), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams sensRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sensRowLp.topMargin = dpi(8);
        body.addView(sensRow, sensRowLp);

        final LinearLayout extraRow = new LinearLayout(this);
        extraRow.setOrientation(LinearLayout.HORIZONTAL);
        settingsAutoThrottleToggle = makeButton("自动油门：关", false, v -> {
            final boolean next = !prefs.getBoolean(KEY_AUTO_THROTTLE, false);
            prefs.edit().putBoolean(KEY_AUTO_THROTTLE, next).apply();
            if (raceControls != null) raceControls.setAutoThrottle(next);
            pushControlsIfChanged(false);
            refreshSettingsOverlayUi();
        });
        settingsAutoThrottleToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsAutoThrottleToggle.setPadding(dpi(6), dpi(4), dpi(6), dpi(4));
        extraRow.addView(settingsAutoThrottleToggle, new LinearLayout.LayoutParams(0, dpi(48), 1f));

        settingsHandToggle = makeButton("右手油门", false, v -> {
            gameSettings.leftHandMode = !gameSettings.leftHandMode;
            applySettingsEverywhere(true);
        });
        settingsHandToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsHandToggle.setPadding(dpi(6), dpi(4), dpi(6), dpi(4));
        final LinearLayout.LayoutParams handLp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
        handLp.leftMargin = dpi(8);
        extraRow.addView(settingsHandToggle, handLp);

        settingsFpsToggle = makeButton("帧率：关", false, v -> {
            gameSettings.showFps = !gameSettings.showFps;
            applySettingsEverywhere(true);
        });
        settingsFpsToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsFpsToggle.setPadding(dpi(6), dpi(4), dpi(6), dpi(4));
        final LinearLayout.LayoutParams fpsLp = new LinearLayout.LayoutParams(0, dpi(48), 1f);
        fpsLp.leftMargin = dpi(8);
        extraRow.addView(settingsFpsToggle, fpsLp);
        final LinearLayout.LayoutParams extraRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        extraRowLp.topMargin = dpi(8);
        body.addView(extraRow, extraRowLp);

        settingsHapticsToggle = makeButton("震动反馈：开", false, v -> {
            gameSettings.hapticsEnabled = !gameSettings.hapticsEnabled;
            applySettingsEverywhere(true);
            if (gameSettings.hapticsEnabled && haptics != null) {
                haptics.onMiniBoost();
            }
        });
        settingsHapticsToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsHapticsToggle.setPadding(dpi(8), dpi(4), dpi(8), dpi(4));
        final LinearLayout.LayoutParams hapLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dpi(48));
        hapLp.topMargin = dpi(8);
        body.addView(settingsHapticsToggle, hapLp);

        scroll.addView(body, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams scrollLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.min(maxPanelH - dpi(96), dpi(320)));
        scrollLp.topMargin = dpi(4);
        panel.addView(scroll, scrollLp);

        settingsOverlay.addView(panel, new FrameLayout.LayoutParams(
                panelW, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
        refreshSettingsOverlayUi();
        return settingsOverlay;
    }

    private void openSettingsOverlay() {
        refreshSettingsOverlayUi();
        setOverlayVisibleAnimated(settingsOverlay, true);
        syncGyroSensorState();
    }

    private void closeSettingsOverlay() {
        setOverlayVisibleAnimated(settingsOverlay, false);
        syncGyroSensorState();
        setImmersive();
    }

    private void updateGyroSettingsLiveLabel() {
        if (settingsGyroStatusView == null || gameSettings == null) return;
        final boolean hasSensor = gyroController != null && gyroController.hasSensor();
        if (!hasSensor) {
            settingsGyroStatusView.setText("未检测到陀螺仪/重力传感器 · 仅可使用按键操控");
            settingsGyroStatusView.setTextColor(COLOR_AMBER);
            return;
        }
        final String src = gyroController.getSensorSourceLabel();
        final float relDeg = gyroController.isActive() ? gyroController.getRelativeTiltDeg() : 0f;
        final String neutralTxt = String.format(java.util.Locale.CHINA, "%.1f°", gameSettings.gyroNeutralDeg);
        final String relTxt = String.format(java.util.Locale.CHINA, "%+.1f°", relDeg);
        settingsGyroStatusView.setText("传感：" + src + " · 当前倾角 " + relTxt + " · 中立偏移 " + neutralTxt);
        settingsGyroStatusView.setTextColor(COLOR_CYAN);
    }

    private void refreshSettingsOverlayUi() {
        if (gameSettings == null || qualityButtons[0] == null) return;
        for (int i = 0; i < qualityButtons.length; i++) {
            final boolean sel = (i == gameSettings.qualityTier);
            qualityButtons[i].setBackground(buttonBackground(sel));
            qualityButtons[i].setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
        }
        if (qualityDescView != null) {
            qualityDescView.setText(GameSettings.QUALITY_DESCS[gameSettings.qualityTier]);
        }
        if (settingsSfxToggle != null) {
            settingsSfxToggle.setText(gameSettings.sfxEnabled ? "音效 开" : "音效 关");
            settingsSfxToggle.setBackground(buttonBackground(gameSettings.sfxEnabled));
        }
        if (settingsSfxSeek != null) {
            final int p = Math.round(gameSettings.sfxVolume * 100f);
            if (settingsSfxSeek.getProgress() != p) settingsSfxSeek.setProgress(p);
            if (settingsSfxVal != null) settingsSfxVal.setText(p + "%");
        }
        if (settingsBgmToggle != null) {
            settingsBgmToggle.setText(gameSettings.bgmEnabled ? "音乐 开" : "音乐 关");
            settingsBgmToggle.setBackground(buttonBackground(gameSettings.bgmEnabled));
        }
        if (settingsBgmSeek != null) {
            final int p = Math.round(gameSettings.bgmVolume * 100f);
            if (settingsBgmSeek.getProgress() != p) settingsBgmSeek.setProgress(p);
            if (settingsBgmVal != null) settingsBgmVal.setText(p + "%");
        }
        final boolean hasSensor = gyroController != null && gyroController.hasSensor();
        for (int i = 0; i < steerModeButtons.length; i++) {
            if (steerModeButtons[i] == null) continue;
            final boolean sel = (i == gameSettings.steerMode);
            steerModeButtons[i].setBackground(buttonBackground(sel));
            steerModeButtons[i].setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
            steerModeButtons[i].setAlpha((i != GameSettings.STEER_MODE_BUTTONS && !hasSensor) ? 0.45f : 1f);
        }
        if (settingsGyroPanel != null) {
            final boolean gyroSelected = gameSettings.steerMode != GameSettings.STEER_MODE_BUTTONS;
            settingsGyroPanel.setVisibility(gyroSelected ? View.VISIBLE : View.GONE);
        }
        updateGyroSettingsLiveLabel();
        if (settingsGyroSensSeek != null) {
            final int pct = Math.round(gameSettings.gyroSensitivity * 100f);
            final int p = Math.max(0, Math.min(150, pct - 50));
            if (settingsGyroSensSeek.getProgress() != p) settingsGyroSensSeek.setProgress(p);
            if (settingsGyroSensVal != null) settingsGyroSensVal.setText((50 + p) + "%");
        }
        if (settingsGyroDeadzoneSeek != null) {
            final int p = Math.max(0, Math.min(18, Math.round((gameSettings.gyroDeadzoneDeg - 1.0f) * 2.0f)));
            if (settingsGyroDeadzoneSeek.getProgress() != p) settingsGyroDeadzoneSeek.setProgress(p);
            if (settingsGyroDeadzoneVal != null) {
                settingsGyroDeadzoneVal.setText(String.format(java.util.Locale.CHINA, "%.1f°", 1.0f + p * 0.5f));
            }
        }
        for (int i = 0; i < ctrlSizeButtons.length; i++) {
            final boolean sel = (i == gameSettings.controlSize);
            ctrlSizeButtons[i].setBackground(buttonBackground(sel));
            ctrlSizeButtons[i].setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
        }
        if (settingsSteerSensSeek != null) {
            final int pct = Math.round(gameSettings.steerSensitivity * 100f);
            final int p = Math.max(0, Math.min(90, pct - 60));
            if (settingsSteerSensSeek.getProgress() != p) settingsSteerSensSeek.setProgress(p);
            if (settingsSteerSensVal != null) settingsSteerSensVal.setText((60 + p) + "%");
        }
        if (settingsAutoThrottleToggle != null && prefs != null) {
            final boolean autoOn = prefs.getBoolean(KEY_AUTO_THROTTLE, false);
            settingsAutoThrottleToggle.setText(autoOn ? "自动油门：开" : "自动油门：关");
            settingsAutoThrottleToggle.setBackground(buttonBackground(autoOn));
        }
        if (settingsHandToggle != null) {
            settingsHandToggle.setText(gameSettings.leftHandMode ? "左手油门" : "右手油门");
            settingsHandToggle.setBackground(buttonBackground(gameSettings.leftHandMode));
        }
        if (settingsFpsToggle != null) {
            settingsFpsToggle.setText(gameSettings.showFps ? "帧率：开" : "帧率：关");
            settingsFpsToggle.setBackground(buttonBackground(gameSettings.showFps));
        }
        if (settingsHapticsToggle != null) {
            settingsHapticsToggle.setText(gameSettings.hapticsEnabled ? "震动反馈：开（漂移/撞墙/小喷/加速带分级震动）" : "震动反馈：关");
            settingsHapticsToggle.setBackground(buttonBackground(gameSettings.hapticsEnabled));
        }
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
            bg.setColor(0xDD132240);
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

        final Button goBtn = makeButton("我知道了，开始狂飙", true, v -> dismissTutorialAndStart());
        btnRow.addView(goBtn, new LinearLayout.LayoutParams(dpi(196), dpi(48)));

        final Button skipBtn = makeButton("跳过引导", false, v -> dismissTutorialAndStart());
        final LinearLayout.LayoutParams skLp = new LinearLayout.LayoutParams(dpi(110), dpi(48));
        skLp.leftMargin = dpi(12);
        btnRow.addView(skipBtn, skLp);

        final LinearLayout.LayoutParams btnRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        btnRowLp.gravity = Gravity.CENTER_HORIZONTAL;
        btnRowLp.topMargin = dpi(16);
        panel.addView(btnRow, btnRowLp);

        tutorialOverlay.addView(panel, new FrameLayout.LayoutParams(
                w, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
        return tutorialOverlay;
    }

    private void dismissTutorialAndStart() {
        if (gameSettings != null) {
            gameSettings.tutorialSeen = true;
            gameSettings.save(prefs);
        }
        setOverlayVisibleAnimated(tutorialOverlay, false);
        if (tutorialPendingStart) {
            tutorialPendingStart = false;
            launchRaceWithLoading(selectedMode, selectedTrack);
        }
    }

    // ---- loading screen overlay (带进度与中文提示) ----
    private FrameLayout buildLoadingOverlay() {
        loadingOverlay = createOverlay(0xF2081022);
        final LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER_HORIZONTAL);
        box.setPadding(dpi(28), dpi(22), dpi(28), dpi(22));
        final GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xEE101C36);
        bg.setCornerRadius(dp(14f));
        bg.setStroke(Math.max(1, dpi(1.5f)), COLOR_CYAN);
        box.setBackground(bg);

        final TextView brand = makeText("极夜狂飙", 22f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        box.addView(brand, centerLp(0));

        loadingTitleView = makeText("正在加载极夜引擎与车模…", 13f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        box.addView(loadingTitleView, centerLp(8));

        loadingBar = new ProgressBarView(this);
        final LinearLayout.LayoutParams barLp = new LinearLayout.LayoutParams(dpi(300), dpi(12));
        barLp.gravity = Gravity.CENTER_HORIZONTAL;
        barLp.topMargin = dpi(14);
        box.addView(loadingBar, barLp);

        loadingTipView = makeText(LOADING_TIPS[0], 11.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        loadingTipView.setGravity(Gravity.CENTER);
        box.addView(loadingTipView, centerLp(12));

        loadingOverlay.addView(box, panelLp());
        return loadingOverlay;
    }

    private void showLoadingOverlay(String statusText, int initialPercent) {
        if (loadingOverlay == null) return;
        if (pendingHideLoading != null) {
            handler.removeCallbacks(pendingHideLoading);
            pendingHideLoading = null;
        }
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

    private void hideLoadingOverlayDelayed(long delayMs) {
        if (loadingOverlay == null) return;
        if (pendingHideLoading != null) {
            handler.removeCallbacks(pendingHideLoading);
        }
        pendingHideLoading = () -> {
            pendingHideLoading = null;
            if (!isActivityAlive() || loadingOverlay == null) return;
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
        bg.setColor(0xE8121E38);
        bg.setCornerRadius(dp(12f));
        bg.setStroke(Math.max(1, dpi(1.5f)), COLOR_AMBER);
        lowFpsBanner.setBackground(bg);
        lowFpsBanner.setVisibility(View.GONE);

        final TextView msg = makeText("检测到帧率偏低，可切换「流畅」画质", 12f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        lowFpsBanner.addView(msg, wrapLp(0));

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

    private void showLowFpsBanner() {
        if (lowFpsBanner == null || gameState != STATE_PLAYING) return;
        setOverlayVisibleAnimated(lowFpsBanner, true);
    }

    // ---- online update overlay & flow -------------------------------------
    private FrameLayout buildUpdateOverlay() {
        updateOverlay = createOverlay(COLOR_SCRIM);

        final LinearLayout panel = createPanel();
        final int maxPanelWidth = Math.min(dpi(440),
                Math.max(dpi(320), getResources().getDisplayMetrics().widthPixels - dpi(48)));
        panel.setMinimumWidth(maxPanelWidth);
        panel.setPadding(dpi(26), dpi(20), dpi(26), dpi(20));

        updateTitleView = makeText("检查更新", 20f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        panel.addView(updateTitleView, centerLp(0));

        updateMetaView = makeText("", 12f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        updateMetaView.setGravity(Gravity.CENTER_HORIZONTAL);
        panel.addView(updateMetaView, centerLp(8));

        updateMessageScroll = new ScrollView(this);
        updateMessageScroll.setVerticalScrollBarEnabled(true);
        updateMessageView = makeText("", 13f, COLOR_WHITE, Typeface.DEFAULT);
        updateMessageView.setTypeface(Typeface.DEFAULT);
        updateMessageView.setLineSpacing(dp(3f), 1.15f);
        updateMessageView.setGravity(Gravity.START);
        updateMessageScroll.addView(updateMessageView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams scrollLp = new LinearLayout.LayoutParams(
                maxPanelWidth - dpi(52), ViewGroup.LayoutParams.WRAP_CONTENT);
        scrollLp.topMargin = dpi(10);
        panel.addView(updateMessageScroll, scrollLp);

        updateProgressContainer = new LinearLayout(this);
        updateProgressContainer.setOrientation(LinearLayout.VERTICAL);
        updateProgressContainer.setGravity(Gravity.CENTER_HORIZONTAL);
        updateProgressContainer.setVisibility(View.GONE);

        updateProgressBar = new ProgressBarView(this);
        updateProgressContainer.addView(updateProgressBar,
                new LinearLayout.LayoutParams(maxPanelWidth - dpi(52), dpi(12)));

        updateProgressText = makeText("准备下载…", 12f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        updateProgressContainer.addView(updateProgressText, centerLp(8));

        final LinearLayout.LayoutParams progLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        progLp.gravity = Gravity.CENTER_HORIZONTAL;
        progLp.topMargin = dpi(12);
        panel.addView(updateProgressContainer, progLp);

        updateNoticeView = makeText("", 11f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        updateNoticeView.setGravity(Gravity.CENTER_HORIZONTAL);
        updateNoticeView.setVisibility(View.GONE);
        panel.addView(updateNoticeView, centerLp(8));

        final LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        buttons.setGravity(Gravity.CENTER_HORIZONTAL);

        updatePrimaryButton = makeButton("确定", true, null);
        buttons.addView(updatePrimaryButton, new LinearLayout.LayoutParams(dpi(156), dpi(48)));

        updateSecondaryButton = makeButton("稍后", false, null);
        final LinearLayout.LayoutParams secLp = new LinearLayout.LayoutParams(dpi(156), dpi(48));
        secLp.leftMargin = dpi(14);
        buttons.addView(updateSecondaryButton, secLp);

        final LinearLayout.LayoutParams btnRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        btnRowLp.gravity = Gravity.CENTER_HORIZONTAL;
        btnRowLp.topMargin = dpi(16);
        panel.addView(buttons, btnRowLp);

        updateOverlay.addView(panel, new FrameLayout.LayoutParams(
                maxPanelWidth, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
        return updateOverlay;
    }

    private boolean isActivityAlive() {
        return !isFinishing() && !isDestroyed();
    }

    private void onManualCheckUpdateClicked() {
        if (updateManager == null || !isActivityAlive()) return;
        updateManager.checkForUpdate(true);
    }

    private void hideUpdateOverlay() {
        if (updateOverlay != null) {
            updateOverlay.setVisibility(View.GONE);
        }
        updateDialogLocked = false;
    }

    private void configureUpdateScrollHeight(boolean tall) {
        final ViewGroup.LayoutParams rawLp = updateMessageScroll.getLayoutParams();
        if (rawLp instanceof LinearLayout.LayoutParams) {
            final LinearLayout.LayoutParams lp = (LinearLayout.LayoutParams) rawLp;
            lp.height = tall ? Math.min(dpi(96), Math.max(dpi(64),
                    getResources().getDisplayMetrics().heightPixels / 4)) : ViewGroup.LayoutParams.WRAP_CONTENT;
            updateMessageScroll.setLayoutParams(lp);
            updateMessageScroll.scrollTo(0, 0);
        }
    }

    private void showUpdateInfoDialog(
            String title,
            String meta,
            String message,
            String notice,
            boolean locked,
            boolean scrollable,
            String primaryLabel,
            View.OnClickListener primaryAction,
            String secondaryLabel,
            View.OnClickListener secondaryAction) {
        if (!isActivityAlive() || updateOverlay == null) return;
        updateDialogLocked = locked;
        updateTitleView.setText(title);

        if (meta != null && !meta.isEmpty()) {
            updateMetaView.setText(meta);
            updateMetaView.setVisibility(View.VISIBLE);
        } else {
            updateMetaView.setVisibility(View.GONE);
        }

        if (message != null && !message.isEmpty()) {
            updateMessageView.setText(message);
            updateMessageView.setGravity(scrollable ? Gravity.START : Gravity.CENTER_HORIZONTAL);
            updateMessageScroll.setVisibility(View.VISIBLE);
            configureUpdateScrollHeight(scrollable);
        } else {
            updateMessageScroll.setVisibility(View.GONE);
        }

        updateProgressContainer.setVisibility(View.GONE);

        if (notice != null && !notice.isEmpty()) {
            updateNoticeView.setText(notice);
            updateNoticeView.setVisibility(View.VISIBLE);
        } else {
            updateNoticeView.setVisibility(View.GONE);
        }

        if (primaryLabel != null) {
            updatePrimaryButton.setText(primaryLabel);
            updatePrimaryButton.setOnClickListener(primaryAction);
            updatePrimaryButton.setVisibility(View.VISIBLE);
        } else {
            updatePrimaryButton.setVisibility(View.GONE);
        }

        if (secondaryLabel != null) {
            updateSecondaryButton.setText(secondaryLabel);
            updateSecondaryButton.setOnClickListener(secondaryAction);
            updateSecondaryButton.setVisibility(View.VISIBLE);
            final LinearLayout.LayoutParams secLp =
                    (LinearLayout.LayoutParams) updateSecondaryButton.getLayoutParams();
            secLp.leftMargin = primaryLabel != null ? dpi(14) : 0;
            updateSecondaryButton.setLayoutParams(secLp);
        } else {
            updateSecondaryButton.setVisibility(View.GONE);
        }

        updateOverlay.setVisibility(View.VISIBLE);
    }

    private void showCheckingDialog() {
        showUpdateInfoDialog(
                "检查更新",
                "当前版本 " + updateManager.getCurrentVersionName(),
                "正在获取最新版本信息，请稍候…",
                null,
                false,
                false,
                null, null,
                "取消", v -> {
                    updateManager.cancelCurrentTask();
                    hideUpdateOverlay();
                });
    }

    private void showUpdateAvailableDialog(UpdateManifest manifest) {
        final String title = manifest.forceUpdate ? "需要更新版本" : "发现新版本";
        final String meta = "新版本 " + manifest.version
                + "  ·  大小 " + UpdateManifest.formatSizeMb(manifest.sizeBytes)
                + "（当前 " + updateManager.getCurrentVersionName() + "）";
        final String desc = (manifest.description == null || manifest.description.trim().isEmpty())
                ? "优化游戏体验并修复已知问题。"
                : manifest.description.trim();
        final String notice = manifest.forceUpdate ? "此版本为强制更新，需完成更新后方可继续游戏。" : null;

        showUpdateInfoDialog(
                title,
                meta,
                desc,
                notice,
                manifest.forceUpdate,
                true,
                "立即更新", v -> {
                    if (!updateManager.isBusy()) {
                        updateManager.startDownload(manifest);
                    }
                },
                manifest.forceUpdate ? null : "稍后",
                manifest.forceUpdate ? null : v -> hideUpdateOverlay());
    }

    private void showDownloadProgressDialog(UpdateManifest manifest) {
        if (!isActivityAlive() || updateOverlay == null) return;
        updateDialogLocked = true;
        updateTitleView.setText("正在下载更新");
        updateMetaView.setText("目标版本 " + manifest.version
                + "  ·  " + UpdateManifest.formatSizeMb(manifest.sizeBytes));
        updateMetaView.setVisibility(View.VISIBLE);
        updateMessageScroll.setVisibility(View.GONE);
        updateNoticeView.setVisibility(View.GONE);

        updateProgressBar.setProgress(0);
        updateProgressText.setText("正在连接服务器…（0%）");
        updateProgressContainer.setVisibility(View.VISIBLE);

        updatePrimaryButton.setVisibility(View.GONE);
        updateSecondaryButton.setText("取消下载");
        updateSecondaryButton.setOnClickListener(v -> updateManager.cancelCurrentTask());
        final LinearLayout.LayoutParams secLp =
                (LinearLayout.LayoutParams) updateSecondaryButton.getLayoutParams();
        secLp.leftMargin = 0;
        updateSecondaryButton.setLayoutParams(secLp);
        updateSecondaryButton.setVisibility(View.VISIBLE);

        updateOverlay.setVisibility(View.VISIBLE);
    }

    private void showVerifyingDialog(UpdateManifest manifest) {
        showUpdateInfoDialog(
                "正在校验安装包",
                "版本 " + manifest.version,
                "下载已完成，正在核验文件完整性，请稍候…",
                null,
                true,
                false,
                null, null,
                null, null);
    }

    private void showInstallPermissionDialog(UpdateManifest manifest, boolean deniedAfterReturn) {
        final String title = deniedAfterReturn ? "未获得安装权限" : "需要安装权限";
        final String msg = deniedAfterReturn
                ? "尚未开启「安装未知应用」权限，无法拉起系统安装器。请在系统设置中允许后重试。"
                : "安装包已通过完整性校验。请先在系统设置中允许「极夜狂飙」安装未知应用，返回后将自动继续安装。";
        showUpdateInfoDialog(
                title,
                "版本 " + manifest.version,
                msg,
                manifest.forceUpdate ? "此版本为强制更新，需授予安装权限后完成升级。" : null,
                manifest.forceUpdate,
                false,
                "前往设置", v -> openUnknownAppSourcesSettings(manifest),
                manifest.forceUpdate ? null : "稍后",
                manifest.forceUpdate ? null : v -> {
                    pendingInstallManifest = null;
                    awaitingInstallPermission = false;
                    hideUpdateOverlay();
                });
    }

    private void beginInstallFlow(UpdateManifest manifest) {
        if (!isActivityAlive() || manifest == null) return;
        pendingInstallManifest = manifest;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                && !getPackageManager().canRequestPackageInstalls()) {
            showInstallPermissionDialog(manifest, false);
            return;
        }
        launchApkInstaller(manifest);
    }

    @SuppressWarnings("deprecation")
    private void openUnknownAppSourcesSettings(UpdateManifest manifest) {
        if (!isActivityAlive()) return;
        pendingInstallManifest = manifest;
        awaitingInstallPermission = true;
        try {
            final Intent intent = new Intent(
                    Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + getPackageName()));
            startActivityForResult(intent, REQUEST_INSTALL_PERMISSION);
        } catch (ActivityNotFoundException e) {
            try {
                startActivityForResult(new Intent(Settings.ACTION_SECURITY_SETTINGS),
                        REQUEST_INSTALL_PERMISSION);
            } catch (ActivityNotFoundException ignored) {
                awaitingInstallPermission = false;
                showUpdateInfoDialog(
                        "无法打开设置",
                        null,
                        "未能自动跳转到系统授权页，请手动在系统设置中允许本应用安装未知应用后重试。",
                        null,
                        manifest.forceUpdate,
                        false,
                        "重试安装", v -> beginInstallFlow(manifest),
                        manifest.forceUpdate ? null : "关闭",
                        manifest.forceUpdate ? null : v -> hideUpdateOverlay());
            }
        }
    }

    private void handleReturnFromInstallPermission() {
        awaitingInstallPermission = false;
        final UpdateManifest manifest = pendingInstallManifest;
        if (!isActivityAlive() || manifest == null) {
            return;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                && !getPackageManager().canRequestPackageInstalls()) {
            showInstallPermissionDialog(manifest, true);
            return;
        }
        final boolean started = updateManager.verifyDownloadedApk(manifest, new UpdateManager.VerifyCallback() {
            @Override
            public void onVerified(UpdateManifest verifiedManifest) {
                if (!isActivityAlive()) return;
                launchApkInstaller(verifiedManifest);
            }

            @Override
            public void onVerifyFailed(UpdateManifest failedManifest, String chineseMessage) {
                if (!isActivityAlive()) return;
                showUpdateInfoDialog(
                        "安装校验失败",
                        "版本 " + failedManifest.version,
                        chineseMessage,
                        null,
                        failedManifest.forceUpdate,
                        false,
                        "重新下载", v -> updateManager.startDownload(failedManifest),
                        failedManifest.forceUpdate ? null : "关闭",
                        failedManifest.forceUpdate ? null : v -> hideUpdateOverlay());
            }
        });
        if (started) {
            showVerifyingDialog(manifest);
        } else {
            showUpdateInfoDialog(
                    "无法校验安装包",
                    "版本 " + manifest.version,
                    "当前更新任务仍在处理中，请稍后重试安装。",
                    null,
                    manifest.forceUpdate,
                    false,
                    "重试安装", v -> beginInstallFlow(manifest),
                    manifest.forceUpdate ? null : "关闭",
                    manifest.forceUpdate ? null : v -> hideUpdateOverlay());
        }
    }

    private void launchApkInstaller(UpdateManifest manifest) {
        if (!isActivityAlive() || manifest == null) return;
        if (!UpdateApkProvider.getApkFile(this).isFile()) {
            showUpdateInfoDialog(
                    "安装包不存在",
                    null,
                    "已下载的安装包已被系统清理，请重新下载更新。",
                    null,
                    manifest.forceUpdate,
                    false,
                    "重新下载", v -> updateManager.startDownload(manifest),
                    manifest.forceUpdate ? null : "关闭",
                    manifest.forceUpdate ? null : v -> hideUpdateOverlay());
            return;
        }
        try {
            final Uri apkUri = UpdateApkProvider.getApkUri(this);
            final Intent installIntent = new Intent(Intent.ACTION_VIEW);
            installIntent.setDataAndType(apkUri, UpdateApkProvider.APK_MIME_TYPE);
            installIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            installIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            installIntent.setClipData(ClipData.newRawUri("update_apk", apkUri));
            startActivity(installIntent);

            if (manifest.forceUpdate) {
                // 强制更新时底层保持更新对话框，防止从系统安装页取消后绕过
                showUpdateAvailableDialog(manifest);
            } else {
                hideUpdateOverlay();
            }
        } catch (ActivityNotFoundException | SecurityException e) {
            showUpdateInfoDialog(
                    "无法启动安装程序",
                    null,
                    "系统未能拉起安装包安装界面，请稍后重试或检查系统安装权限设置。",
                    null,
                    manifest.forceUpdate,
                    false,
                    "重试安装", v -> beginInstallFlow(manifest),
                    manifest.forceUpdate ? null : "关闭",
                    manifest.forceUpdate ? null : v -> hideUpdateOverlay());
        }
    }

    private final UpdateManager.Listener updateListener = new UpdateManager.Listener() {
        @Override
        public void onCheckStarted(boolean manual) {
            if (!isActivityAlive()) return;
            if (manual) {
                showCheckingDialog();
            }
        }

        @Override
        public void onUpToDate(boolean manual, String currentVersion) {
            if (!isActivityAlive()) return;
            forceUpdateRequired = false;
            latestAvailableManifest = null;
            pendingAutoUpdatePrompt = false;
            if (updateButton != null) {
                updateButton.setText("检查更新");
            }
            if (manual) {
                showUpdateInfoDialog(
                        "已是最新版本",
                        "当前版本 " + currentVersion,
                        "当前已安装最新版本，无需更新。",
                        null,
                        false,
                        false,
                        "确定", v -> hideUpdateOverlay(),
                        null, null);
            }
        }

        @Override
        public void onUpdateAvailable(boolean manual, UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            latestAvailableManifest = manifest;
            forceUpdateRequired = manifest.forceUpdate;
            if (updateButton != null) {
                updateButton.setText("发现新版本");
            }
            if (!manual && gameState != STATE_MENU) {
                if (manifest.forceUpdate) {
                    nativeToMenu();
                    refreshState();
                    showUpdateAvailableDialog(manifest);
                } else {
                    pendingAutoUpdatePrompt = true;
                }
                return;
            }
            showUpdateAvailableDialog(manifest);
        }

        @Override
        public void onCheckFailed(boolean manual, String chineseMessage) {
            if (!isActivityAlive()) return;
            if (!manual) {
                // 自动检查失败静默处理，不打扰玩家进入游戏
                return;
            }
            showUpdateInfoDialog(
                    "检查更新失败",
                    null,
                    chineseMessage,
                    null,
                    false,
                    false,
                    "重试", v -> onManualCheckUpdateClicked(),
                    "关闭", v -> hideUpdateOverlay());
        }

        @Override
        public void onDownloadStarted(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            showDownloadProgressDialog(manifest);
        }

        @Override
        public void onDownloadProgress(long downloadedBytes, long totalBytes, int percent) {
            if (!isActivityAlive() || updateOverlay == null
                    || updateOverlay.getVisibility() != View.VISIBLE) {
                return;
            }
            updateProgressBar.setProgress(percent);
            updateProgressText.setText("已下载 " + percent + "%（"
                    + UpdateManifest.formatSizeMb(downloadedBytes) + " / "
                    + UpdateManifest.formatSizeMb(totalBytes) + "）");
        }

        @Override
        public void onVerifying(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            showVerifyingDialog(manifest);
        }

        @Override
        public void onDownloadVerified(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            beginInstallFlow(manifest);
        }

        @Override
        public void onDownloadCancelled(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            if (manifest != null && manifest.forceUpdate) {
                showUpdateAvailableDialog(manifest);
            } else {
                hideUpdateOverlay();
            }
        }

        @Override
        public void onDownloadFailed(UpdateManifest manifest, String chineseMessage) {
            if (!isActivityAlive()) return;
            final boolean forced = manifest != null && manifest.forceUpdate;
            showUpdateInfoDialog(
                    "更新失败",
                    manifest != null ? ("版本 " + manifest.version) : null,
                    chineseMessage,
                    forced ? "此版本为强制更新，请重新下载完成升级。" : null,
                    forced,
                    false,
                    "重新下载", v -> {
                        if (manifest != null) {
                            updateManager.startDownload(manifest);
                        }
                    },
                    forced ? null : "关闭",
                    forced ? null : v -> hideUpdateOverlay());
        }
    };

    /** 主题一致的水平进度条（碳黑轨道 + 冷蓝进度）。 */
    private final class ProgressBarView extends View {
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
    private FrameLayout createOverlay(int scrimColor) {
        final FrameLayout overlay = new FrameLayout(this);
        overlay.setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        overlay.setBackgroundColor(scrimColor);
        overlay.setClickable(true);      // swallow taps that miss a button
        overlay.setVisibility(View.GONE);
        return overlay;
    }

    private LinearLayout createPanel() {
        final LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setGravity(Gravity.CENTER_HORIZONTAL);
        panel.setMinimumWidth(dpi(320));
        panel.setPadding(dpi(34), dpi(24), dpi(34), dpi(24));

        final GradientDrawable bg = new GradientDrawable();
        bg.setColor(COLOR_PANEL);
        bg.setCornerRadius(dp(16f));
        bg.setStroke(Math.max(1, dpi(1.5f)), COLOR_CYAN);
        panel.setBackground(bg);
        return panel;
    }

    private FrameLayout.LayoutParams panelLp() {
        return new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER);
    }

    private LinearLayout.LayoutParams wrapLp(int topMarginDp) {
        final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dpi(topMarginDp);
        return lp;
    }

    private LinearLayout.LayoutParams centerLp(int topMarginDp) {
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

    private TextView makeText(String text, float sizeSp, int color, Typeface base) {
        final TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp);
        tv.setTextColor(color);
        tv.setTypeface(Typeface.create(base, Typeface.BOLD));
        tv.setLetterSpacing(0.02f);
        tv.setAllCaps(false);
        tv.setIncludeFontPadding(false);
        return tv;
    }

    /** primary = vibrant electric neon fill; otherwise midnight panel with neon border + tactile press scale. */
    private Button makeButton(String label, boolean primary, View.OnClickListener listener) {
        final Button b = new Button(this);
        b.setText(label);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f);
        b.setTextColor(COLOR_WHITE);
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
    private Drawable buttonBackground(boolean primary) {
        final int normalFill = primary ? COLOR_RED : COLOR_ROW_SELECTED;
        final int pressedFill = primary ? 0xFF0E7AE0 : 0xFF244978;

        final GradientDrawable normal = new GradientDrawable();
        normal.setColor(normalFill);
        normal.setCornerRadius(dp(10f));
        normal.setStroke(Math.max(1, dpi(1.5f)), primary ? COLOR_CYAN : COLOR_BORDER);

        final GradientDrawable pressed = new GradientDrawable();
        pressed.setColor(pressedFill);
        pressed.setCornerRadius(dp(10f));
        pressed.setStroke(Math.max(1, dpi(1.8f)), primary ? COLOR_WHITE : COLOR_MAGENTA);

        final StateListDrawable states = new StateListDrawable();
        states.addState(new int[]{android.R.attr.state_pressed}, pressed);
        states.addState(new int[]{}, normal);
        return states;
    }

    private float dp(float value) {
        return value * getResources().getDisplayMetrics().density;
    }

    private int dpi(float value) {
        return Math.round(dp(value));
    }

    private static int clamp(int v, int min, int max) {
        return v < min ? min : (v > max ? max : v);
    }

    /**
     * Selectable menu row: a left accent bar plus a title (and optional subtitle).
     * Selected = red bar + #1E2126 background + white text; unselected = plain grey.
     */
    private final class RowView extends LinearLayout {
        private final Paint fillPaint = new Paint();
        private final Paint borderPaint = new Paint();
        private final Paint barPaint = new Paint();
        private final TextView titleView;
        private final TextView subView;
        private boolean selected;

        RowView(Context context, String title, String subtitle) {
            super(context);
            setOrientation(LinearLayout.VERTICAL);
            setWillNotDraw(false);
            setClickable(true);
            setFocusable(true);
            setMinimumHeight(dpi(48));

            fillPaint.setStyle(Paint.Style.FILL);
            borderPaint.setStyle(Paint.Style.STROKE);
            borderPaint.setStrokeWidth(Math.max(1f, dp(1f)));
            barPaint.setStyle(Paint.Style.FILL);

            if (subtitle != null) {
                setPadding(dpi(18), dpi(9), dpi(14), dpi(9));
                titleView = makeText(title, 15f, COLOR_GREY, Typeface.DEFAULT_BOLD);
                addView(titleView, wrapLp(0));

                subView = makeText(subtitle, 10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
                subView.setLetterSpacing(0.05f);
                addView(subView, wrapLp(4));
            } else {
                setGravity(Gravity.CENTER);
                setPadding(dpi(6), dpi(6), dpi(6), dpi(6));
                titleView = makeText(title, 12.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
                titleView.setSingleLine(true);
                titleView.setEllipsize(TextUtils.TruncateAt.END);
                titleView.setGravity(Gravity.CENTER);
                addView(titleView, wrapLp(0));
                subView = null;
            }
        }

        void setRowSelected(boolean value) {
            if (selected == value) return;
            selected = value;
            titleView.setTextColor(selected ? COLOR_WHITE : COLOR_GREY);
            if (subView != null) {
                subView.setTextColor(selected ? 0xFFB9C0C8 : COLOR_GREY);
            }
            invalidate();
        }

        @Override
        public void draw(Canvas canvas) {
            final float w = getWidth();
            final float h = getHeight();
            final float radius = dp(6f);

            fillPaint.setColor(selected ? 0xEE152C40 : 0x99101923);
            canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);

            borderPaint.setColor(selected ? COLOR_RED : 0x44FFFFFF);
            canvas.drawRoundRect(1f, 1f, w - 1f, h - 1f, radius, radius, borderPaint);

            if (selected) {
                barPaint.setColor(COLOR_RED);
                canvas.drawRect(0f, 0f, dp(4f), h, barPaint);
            }
            super.draw(canvas);
        }
    }

    /**
     * 赛道卡片视图：展示赛道预览图（CENTER_CROP + 圆角裁剪 + 深色渐变遮罩），
     * 选中态带冷蓝高亮边框、左侧色条与「已选」标记；图片缺失时回退为碳黑纯色样式。
     */
    private final class TrackCardView extends FrameLayout {
        private final Paint bitmapPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private final Paint scrimPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fallbackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint borderPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint barPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path clipPath = new Path();
        private final Rect srcRect = new Rect();
        private final RectF dstRect = new RectF();
        private final RectF borderRect = new RectF();
        private final TextView titleView;
        private final TextView badgeView;
        private Bitmap bitmap;
        private boolean selected;

        TrackCardView(Context context, String title, Bitmap cardBitmap) {
            super(context);
            this.bitmap = cardBitmap;
            setWillNotDraw(false);
            setClickable(true);
            setFocusable(true);

            fallbackPaint.setStyle(Paint.Style.FILL);
            borderPaint.setStyle(Paint.Style.STROKE);
            barPaint.setStyle(Paint.Style.FILL);

            badgeView = makeText("已选", 8.5f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
            badgeView.setSingleLine(true);
            badgeView.setPadding(dpi(5), dpi(1.5f), dpi(5), dpi(1.5f));
            final GradientDrawable badgeBg = new GradientDrawable();
            badgeBg.setColor(COLOR_RED);
            badgeBg.setCornerRadius(dp(4f));
            badgeView.setBackground(badgeBg);
            badgeView.setVisibility(View.GONE);
            final FrameLayout.LayoutParams badgeLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.TOP | Gravity.END);
            badgeLp.topMargin = dpi(4);
            badgeLp.rightMargin = dpi(4);
            addView(badgeView, badgeLp);

            titleView = makeText(title, 11.5f, 0xFFD2DAE3, Typeface.DEFAULT_BOLD);
            titleView.setSingleLine(true);
            titleView.setEllipsize(TextUtils.TruncateAt.END);
            titleView.setShadowLayer(dp(3f), 0f, dp(1f), 0xEE000000);
            final FrameLayout.LayoutParams titleLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.BOTTOM | Gravity.START);
            titleLp.leftMargin = dpi(6);
            titleLp.rightMargin = dpi(6);
            titleLp.bottomMargin = dpi(5);
            addView(titleView, titleLp);
        }

        void setCardSelected(boolean value) {
            if (selected == value) return;
            selected = value;
            titleView.setTextColor(selected ? COLOR_WHITE : 0xFFD2DAE3);
            badgeView.setVisibility(selected ? View.VISIBLE : View.GONE);
            rebuildScrimShader(getHeight());
            invalidate();
        }

        void clearBitmap() {
            bitmap = null;
            invalidate();
        }

        private void rebuildScrimShader(int h) {
            if (h <= 0) return;
            final int topColor = selected ? 0x26080D15 : 0x62080D15;
            final int midColor = selected ? 0x48080D15 : 0x80080D15;
            final int botColor = selected ? 0xD6080D15 : 0xDE080D15;
            scrimPaint.setShader(new LinearGradient(
                    0f, 0f, 0f, h,
                    new int[]{topColor, midColor, botColor},
                    new float[]{0f, 0.52f, 1f},
                    Shader.TileMode.CLAMP));
        }

        private void updateCenterCropRect(int w, int h) {
            if (bitmap == null || bitmap.isRecycled() || w <= 0 || h <= 0) return;
            final int bw = bitmap.getWidth();
            final int bh = bitmap.getHeight();
            if (bw <= 0 || bh <= 0) return;
            final float viewAspect = (float) w / (float) h;
            final float bmpAspect = (float) bw / (float) bh;
            if (bmpAspect > viewAspect) {
                final int cropW = clamp(Math.round(bh * viewAspect), 1, bw);
                final int left = (bw - cropW) / 2;
                srcRect.set(left, 0, left + cropW, bh);
            } else {
                final int cropH = clamp(Math.round(bw / viewAspect), 1, bh);
                final int top = (bh - cropH) / 2;
                srcRect.set(0, top, bw, top + cropH);
            }
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldw, int oldh) {
            super.onSizeChanged(w, h, oldw, oldh);
            final float radius = dp(8f);
            dstRect.set(0f, 0f, w, h);
            clipPath.reset();
            clipPath.addRoundRect(dstRect, radius, radius, Path.Direction.CW);
            updateCenterCropRect(w, h);
            rebuildScrimShader(h);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            final int w = getWidth();
            final int h = getHeight();
            if (w <= 0 || h <= 0) return;

            canvas.save();
            canvas.clipPath(clipPath);
            if (bitmap != null && !bitmap.isRecycled()) {
                canvas.drawBitmap(bitmap, srcRect, dstRect, bitmapPaint);
                canvas.drawRect(dstRect, scrimPaint);
            } else {
                fallbackPaint.setColor(selected ? COLOR_ROW_SELECTED : 0xCC101923);
                canvas.drawRect(dstRect, fallbackPaint);
            }
            if (selected) {
                barPaint.setColor(COLOR_RED);
                canvas.drawRect(0f, 0f, dp(4f), h, barPaint);
            }
            canvas.restore();
        }

        @Override
        protected void dispatchDraw(Canvas canvas) {
            super.dispatchDraw(canvas);
            final int w = getWidth();
            final int h = getHeight();
            if (w <= 0 || h <= 0) return;
            final float strokeW = selected ? Math.max(2f, dp(2.2f)) : Math.max(1f, dp(1f));
            final float inset = strokeW * 0.5f;
            final float radius = Math.max(1f, dp(8f) - inset);
            borderPaint.setStrokeWidth(strokeW);
            borderPaint.setColor(selected ? COLOR_RED : 0x669AAEC4);
            borderRect.set(inset, inset, w - inset, h - inset);
            canvas.drawRoundRect(borderRect, radius, radius, borderPaint);
        }
    }

    // ------------------------------------------------------------ control state
    private void clearControls() {
        clearingControls = true;
        if (raceControls != null) raceControls.clear();
        keyLeft = keyRight = keyGas = keyBoost = keyBrake = keyDrift = false;
        sentSteer = sentThrottle = Float.NaN;
        sentBrake = sentBoost = sentDrift = false;
        nativeSetControls(0f, 0f, false, false, false); // release immediately, including pause/cancel/focus loss
        clearingControls = false;
    }

    private void pushControlsIfChanged(boolean force) {
        if (clearingControls || gameState != STATE_PLAYING || raceControls == null) return;
        final float touchSteer = raceControls.steering();
        final float keySteer = (keyRight ? 1f : 0f) - (keyLeft ? 1f : 0f);
        final float gyroSteer = (gyroController != null && gyroController.isActive())
                ? gyroController.getSteering()
                : 0f;
        final int steerMode = gameSettings != null ? gameSettings.steerMode : GameSettings.STEER_MODE_BUTTONS;
        final float steer = GyroSteeringMath.combineSteering(steerMode, touchSteer, keySteer, gyroSteer);
        final boolean brake = raceControls.braking() || keyBrake;
        final boolean boost = !brake && (raceControls.boosting() || keyBoost);
        final boolean drift = !brake && (raceControls.drifting() || keyDrift);
        final float throttle = brake ? 0f : (keyGas || boost ? 1f : raceControls.throttle());
        if (!force && steer == sentSteer && throttle == sentThrottle
                && brake == sentBrake && boost == sentBoost && drift == sentDrift) return;
        sentSteer = steer; sentThrottle = throttle; sentBrake = brake; sentBoost = boost; sentDrift = drift;
        nativeSetControls(steer, throttle, brake, boost, drift);
    }

    @SuppressLint("GestureBackNavigation") // API 26-32 compatibility; API 33+ uses registered callback
    @Override public void onBackPressed() { handleBack(); }

    // ------------------------------------------------------------ keyboard input
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (gameState == STATE_PLAYING) {
            switch (event.getKeyCode()) {
                case KeyEvent.KEYCODE_A: case KeyEvent.KEYCODE_D:
                case KeyEvent.KEYCODE_W: case KeyEvent.KEYCODE_S:
                case KeyEvent.KEYCODE_DPAD_LEFT: case KeyEvent.KEYCODE_DPAD_RIGHT:
                case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_DOWN:
                case KeyEvent.KEYCODE_SPACE: case KeyEvent.KEYCODE_SHIFT_LEFT:
                case KeyEvent.KEYCODE_SHIFT_RIGHT:
                case KeyEvent.KEYCODE_E: case KeyEvent.KEYCODE_N: case KeyEvent.KEYCODE_X:
                case KeyEvent.KEYCODE_CTRL_LEFT: case KeyEvent.KEYCODE_CTRL_RIGHT:
                    return event.getAction() == KeyEvent.ACTION_DOWN
                            ? onKeyDown(event.getKeyCode(), event) : onKeyUp(event.getKeyCode(), event);
                default: break;
            }
        }
        return super.dispatchKeyEvent(event);
    }
    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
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
                togglePause();
                return true;
            default:
                return super.onKeyDown(keyCode, event);
        }
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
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
        if (updateOverlay != null && updateOverlay.getVisibility() == View.VISIBLE) {
            if (!updateDialogLocked) {
                if (updateManager != null && !updateManager.isDownloadingOrVerifying()) {
                    updateManager.cancelCurrentTask();
                }
                hideUpdateOverlay();
            }
            return;
        }
        if (settingsOverlay != null && settingsOverlay.getVisibility() == View.VISIBLE) {
            closeSettingsOverlay();
            return;
        }
        if (tutorialOverlay != null && tutorialOverlay.getVisibility() == View.VISIBLE) {
            dismissTutorialAndStart();
            return;
        }
        if (gameState == STATE_WORKSHOP || (workshopOverlay != null && workshopOverlay.isOpen())) {
            cancelWorkshop();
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
            default:
                finish();
                break;
        }
    }

    private void togglePause() {
        if (gameState == STATE_PLAYING) {
            nativePause();
            refreshState();
        } else if (gameState == STATE_PAUSED) {
            nativeResume();
            refreshState();
        }
    }
}
