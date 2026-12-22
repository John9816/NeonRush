package com.neonrush.game;

import android.app.Activity;
import android.annotation.SuppressLint;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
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
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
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
    /** mode: 0 TIME TRIAL, 1 GRAND PRIX, 2 ELIMINATION. track: 0 SUNSET VALLEY, 1 MOUNTAIN PASS. */
    public static native void nativeStart(int mode, int track);
    public static native void nativePause();
    public static native void nativeResume();
    public static native void nativeToMenu();
    /** Steering: left=-1/right=+1; throttle=0..1; brake takes priority. */
    public static native void nativeSetControls(float steer, float throttle, boolean brake, boolean boost);
    static native float[] nativeControlTelemetry(); // atomic input + observed steering, for device regression tests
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
    // ---- workshop customization & 3D showcase ----
    public static native void nativeEnterWorkshop();
    public static native void nativeExitWorkshop();
    public static native void nativeWorkshopDrag(float dxRad, float dyRad);
    public static native void nativeWorkshopFocus(int tabIndex);
    public static native void nativeWorkshopShowExhaust(boolean show);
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

    private static final String PREFS_NAME = "apex";
    private static final String KEY_BEST = "bestLap";
    private static final String KEY_SOUND = "sound";
    private static final String KEY_MODE = "mode";
    private static final String KEY_CAR = "car";
    private static final String KEY_TRACK = "track";

    private static final long POLL_MS = 100L;
    private static final float MAX_FRAME_DT = 0.05f;
    private static final int MAX_CARS = 16;
    private static final int REQUEST_INSTALL_PERMISSION = 1001;

    // palette
    private static final int COLOR_CARBON = 0xFF080D15;
    private static final int COLOR_PANEL = 0xEE101923;
    private static final int COLOR_ROW_SELECTED = 0xFF152C40;
    private static final int COLOR_BORDER = 0xFF344B60;
    private static final int COLOR_WHITE = 0xFFF2F4F7;
    private static final int COLOR_GREY = 0xFF9AA3AD;
    private static final int COLOR_RED = 0xFF208EF5; // primary racing accent
    private static final int COLOR_AMBER = 0xFFFFB000;
    private static final int COLOR_GREEN = 0xFF22C55E;
    private static final int COLOR_SCRIM = 0xCC0B0C0E;
    private static final int COLOR_SCRIM_MENU = 0xDA080D15;

    private static final String KEY_AUTO_THROTTLE = "autoThrottle";

    private static final String[] MODE_TITLES = {"计时挑战", "街头竞速", "淘汰挑战"};
    private static final String[] MODE_SUBS = {
            "独自计时 · 3 圈 · 挑战最快圈速",
            "6 辆车 · 3 圈 · 争夺冠军",
            "每 15 秒淘汰最后一名"
    };
    private static final String[] TRACK_TITLES = {"落日山谷", "盘山公路"};
    private static final String ASSET_MENU_BG = "images/menu-bg.jpg";
    private static final String[] TRACK_CARD_ASSETS = {
            "images/track-sunset.jpg",
            "images/track-mountain.jpg"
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
    private FrameLayout updateOverlay;

    private ImageView menuBgView;
    private Bitmap menuBgBitmap;
    private TextView carNameView;
    private TextView carDetailView;
    private Button carPrevButton;
    private Button carNextButton;
    private final RowView[] modeRows = new RowView[3];
    private final TrackCardView[] trackCards = new TrackCardView[2];
    private final Bitmap[] trackCardBitmaps = new Bitmap[2];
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

    private final Handler handler = new Handler(Looper.getMainLooper());
    private volatile long frameTimeNanos;

    // scratch buffers for the minimap (reallocated only when the count grows)
    private float[] minimapBuf = new float[0];
    private float[] carBuf = new float[0];

    // ------------------------------------------------------------ input state
    private boolean keyLeft, keyRight, keyGas, keyBoost, keyBrake;
    private boolean clearingControls;

    // Last values pushed to native (NaN forces a send after any state change).
    private float sentSteer = Float.NaN, sentThrottle = Float.NaN;
    private boolean sentBrake, sentBoost;

    // ------------------------------------------------------------ lifecycle
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
        }

        prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        bestLap = prefs.getInt(KEY_BEST, 0);
        soundEnabled = prefs.getBoolean(KEY_SOUND, true);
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
        applyStateUi(STATE_MENU);

        audio = new AudioEngine();
        audio.setDriveType(carDisplayDrive);   // apply the persisted car's voice
        if (soundEnabled) audio.start();

        // Push the stored best into native for the in-world display; repeated
        // after nativeInit() in case the native side resets its state there.
        nativeSetBest(bestLap);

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
        frameTimeNanos = 0L;          // restart the dt clock
        glView.onResume();
        setImmersive();
        if (awaitingInstallPermission) {
            handleReturnFromInstallPermission();
        }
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
        // Pause the simulation before the GL thread stops so the state sticks.
        if (gameState == STATE_PLAYING) {
            nativePause();
            refreshState();
        }
        glView.onPause();
        clearControls();
    }

    @Override
    protected void onDestroy() {
        handler.removeCallbacks(pollRunnable);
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
            nativeInit(getAssets());
            nativeSetBest(bestLap);   // in case nativeInit() reset the stored best
            // nativeInit() resets the native side; re-apply the persisted car & workshop config.
            nativeCarApplied = false;
            nativeWorkshopApplied = false;
            pushedPlateText = null;
            applyCarToNative();
            applyWorkshopToNative(true);
        }

        @Override
        public void onSurfaceChanged(GL10 gl, int width, int height) {
            nativeResize(width, height);
        }

        @Override
        public void onDrawFrame(GL10 gl) {
            final long now = System.nanoTime();
            float dt = frameTimeNanos == 0L ? 0.016f : (now - frameTimeNanos) * 1e-9f;
            frameTimeNanos = now;
            if (dt < 0f) dt = 0f;
            if (dt > MAX_FRAME_DT) dt = MAX_FRAME_DT;

            nativeFrame(dt);
            if (hudView != null) hudView.postInvalidateOnAnimation();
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
        final int state = nativeState();
        if (state != gameState) setGameState(state);

        // Native init happens on the GL thread; apply the persisted car as soon
        // as the engine reports ready (also covers onCreate before the surface).
        if (!nativeCarApplied && nativeReady()) applyCarToNative();
        if (!nativeWorkshopApplied && nativeReady()) applyWorkshopToNative(true);
        pushCarInfo();

        final float kmh = nativeSpeedKmh();
        final int gear = nativeGear();
        final float rpm = nativeRpm();
        final float boost = nativeBoost();
        final float countdown = nativeCountdown();

        hudView.setRaceData(nativeMode(), nativePosition(), nativeTotalCars(),
                nativeLap(), nativeTotalLaps(), nativeLapTimeMs(), nativeBestLapMs(),
                nativeLastLapMs(), nativeRaceTimeMs(), bestLap, kmh, gear, rpm, boost,
                countdown);
        raceControls.setCharge(boost);
        if (gameState == STATE_PLAYING) pushMinimap();

        final int events = nativeConsumeEvents();
        if (events != 0) {
            if ((events & EVENT_CRASH) != 0) hudView.flashCrash();
            if ((events & EVENT_LAP) != 0) hudView.flashLap();
            if ((events & EVENT_OFF_TRACK) != 0) hudView.flashOffTrack();
            audio.trigger(events);
        }

        audio.setRpm(rpm);
        audio.setSpeed(kmh);
        audio.setCountdown(countdown);
        audio.setState(state);

        pushControlsIfChanged(false);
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
        pushControlsIfChanged(true);
    }

    private void applyStateUi(int state) {
        menuOverlay.setVisibility(state == STATE_MENU ? View.VISIBLE : View.GONE);
        if (workshopOverlay != null) {
            workshopOverlay.setVisibility(state == STATE_WORKSHOP ? View.VISIBLE : View.GONE);
        }
        pauseOverlay.setVisibility(state == STATE_PAUSED ? View.VISIBLE : View.GONE);
        resultOverlay.setVisibility(state == STATE_RESULT ? View.VISIBLE : View.GONE);
        hudView.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
        raceControls.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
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
        nativeStart(selectedMode, selectedTrack);
        refreshState();
    }

    /** Restart / retry the current mode on the selected circuit. */
    private void restartRace() {
        if (forceUpdateRequired && latestAvailableManifest != null) {
            showUpdateAvailableDialog(latestAvailableManifest);
            return;
        }
        nativeStart(nativeMode(), selectedTrack);
        refreshState();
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
        resultSubtitle.setText(position == 1 ? "冠军" : "已完赛");
        resultPos.setVisibility(raceMode ? View.VISIBLE : View.GONE);
        resultPos.setText("第 " + position + " 名");

        resultTotal.setText("总用时  " + HudView.formatTime(total));
        resultBest.setText("最佳圈速  " + HudView.formatTime(best));
        resultLast.setText("上一圈  " + HudView.formatTime(last));
        resultNewBest.setVisibility(newBest ? View.VISIBLE : View.GONE);
    }

    private void updateMenuBest() {
        menuBestView.setText("最佳圈速  " + HudView.formatTime(bestLap));
    }

    private void selectMode(int index) {
        selectedMode = clamp(index, 0, modeRows.length - 1);
        for (int i = 0; i < modeRows.length; i++) {
            modeRows[i].setRowSelected(i == selectedMode);
        }
    }

    private void selectTrack(int index) {
        selectedTrack = clamp(index, 0, trackCards.length - 1);
        for (int i = 0; i < trackCards.length; i++) {
            trackCards[i].setCardSelected(i == selectedTrack);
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
        if (workshopOverlay == null) return;
        pushWorkshopToNative(savedWorkshop, pushedPlateText == null);
        nativeEnterWorkshop();
        workshopOverlay.open(savedWorkshop);
        refreshState();
    }

    private void saveWorkshop(WorkshopConfig draft) {
        savedWorkshop = draft.copy();
        savedWorkshop.save(prefs);
        pushWorkshopToNative(savedWorkshop, true);
        if (workshopOverlay != null) workshopOverlay.close();
        nativeExitWorkshop();
        refreshState();
        Toast.makeText(this, "改装方案已保存", Toast.LENGTH_SHORT).show();
    }

    private void cancelWorkshop() {
        pushWorkshopToNative(savedWorkshop, true);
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
                    + "\n最高速度 " + topKmh + " 公里/时";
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
        prefs.edit().putBoolean(KEY_SOUND, soundEnabled).apply();
        soundButton.setText(soundEnabled ? "声音：开启" : "声音：关闭");
        audio.setEnabled(soundEnabled);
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
            }
        });
        raceControls.setAutoThrottle(prefs.getBoolean(KEY_AUTO_THROTTLE, false));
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
            public void onOrbitDrag(float dxRad, float dyRad) {
                nativeWorkshopDrag(dxRad, dyRad);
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
        rootLayout.addView(buildUpdateOverlay());

        setContentView(rootLayout);
    }

    // ---- menu -------------------------------------------------------------
    private FrameLayout buildMenuOverlay() {
        final DisplayMetrics dm = getResources().getDisplayMetrics();
        final int landPxW = Math.max(dm.widthPixels, dm.heightPixels);
        final int landPxH = Math.min(dm.widthPixels, dm.heightPixels);
        final float density = Math.max(0.5f, dm.density);
        final int screenWDp = Math.round(landPxW / density);
        final int screenHDp = Math.round(landPxH / density);
        final boolean compact = screenWDp <= 700 || screenHDp <= 380;

        menuBgBitmap = decodeSampledAssetBitmap(
                ASSET_MENU_BG,
                Math.min(landPxW, 1280),
                Math.min(landPxH, 853));

        menuOverlay = createOverlay(menuBgBitmap != null ? COLOR_CARBON : COLOR_SCRIM_MENU);

        if (menuBgBitmap != null) {
            menuBgView = new ImageView(this);
            menuBgView.setScaleType(ImageView.ScaleType.CENTER_CROP);
            menuBgView.setImageBitmap(menuBgBitmap);
            menuOverlay.addView(menuBgView, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

            final View scrimView = new View(this);
            final GradientDrawable scrimGrad = new GradientDrawable(
                    GradientDrawable.Orientation.TOP_BOTTOM,
                    new int[]{0xC8080D15, 0x9E0B1320, 0xDE080D15});
            scrimView.setBackground(scrimGrad);
            menuOverlay.addView(scrimView, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        }

        final LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(
                dpi(compact ? 18 : 26),
                dpi(compact ? 12 : 18),
                dpi(compact ? 18 : 26),
                dpi(compact ? 10 : 14));
        root.setGravity(Gravity.CENTER_VERTICAL);

        final int colGap = dpi(compact ? 12 : 18);

        // --- four columns: title | race mode | circuit | car ---
        final LinearLayout columns = new LinearLayout(this);
        columns.setOrientation(LinearLayout.HORIZONTAL);
        columns.setGravity(Gravity.CENTER_VERTICAL);

        // left: title
        final LinearLayout leftCol = new LinearLayout(this);
        leftCol.setOrientation(LinearLayout.VERTICAL);
        final TextView title = makeText("极夜狂飙", 22f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        title.setSingleLine(true);
        leftCol.addView(title, wrapLp(0));

        final View underline = new View(this);
        final GradientDrawable bar = new GradientDrawable();
        bar.setColor(COLOR_RED);
        bar.setCornerRadius(dp(1.5f));
        underline.setBackground(bar);
        final LinearLayout.LayoutParams ulLp = new LinearLayout.LayoutParams(dpi(84), dpi(3));
        ulLp.topMargin = dpi(8);
        leftCol.addView(underline, ulLp);

        final TextView subtitle = makeText("街头竞速 · 突破极限", 9f, COLOR_GREY,
                Typeface.DEFAULT_BOLD);
        subtitle.setSingleLine(true);
        final LinearLayout.LayoutParams subLp = wrapLp(10);
        leftCol.addView(subtitle, subLp);

        menuVersionView = makeText("当前版本 " + updateManager.getCurrentVersionName(),
                10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        menuVersionView.setSingleLine(true);
        leftCol.addView(menuVersionView, wrapLp(8));
        columns.addView(leftCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.95f));

        // centre: race modes
        final LinearLayout midCol = new LinearLayout(this);
        midCol.setOrientation(LinearLayout.VERTICAL);
        midCol.addView(makeSectionLabel("比赛模式"), wrapLp(0));
        for (int i = 0; i < MODE_TITLES.length; i++) {
            final int index = i;
            final RowView row = new RowView(this, MODE_TITLES[i], MODE_SUBS[i]);
            row.setOnClickListener(v -> selectMode(index));
            modeRows[i] = row;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.topMargin = dpi(i == 0 ? 8 : (compact ? 6 : 8));
            midCol.addView(row, lp);
        }
        final LinearLayout.LayoutParams midLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.30f);
        midLp.leftMargin = colGap;
        columns.addView(midCol, midLp);

        // right: circuit cards + best lap
        final LinearLayout rightCol = new LinearLayout(this);
        rightCol.setOrientation(LinearLayout.VERTICAL);
        rightCol.addView(makeSectionLabel("选择赛道"), wrapLp(0));
        final int cardHeightDp = clamp(Math.round(screenHDp * 0.205f), 70, 92);
        final int cardHeightPx = dpi(cardHeightDp);
        final int cardTargetW = Math.max(dpi(180), Math.round(landPxW * 0.30f));
        for (int i = 0; i < TRACK_TITLES.length; i++) {
            final int index = i;
            trackCardBitmaps[i] = decodeSampledAssetBitmap(
                    TRACK_CARD_ASSETS[i],
                    Math.min(cardTargetW, 768),
                    Math.min(Math.max(cardHeightPx, 128), 512));
            final TrackCardView card = new TrackCardView(this, TRACK_TITLES[i], trackCardBitmaps[i]);
            card.setContentDescription(TRACK_TITLES[i]);
            card.setOnClickListener(v -> selectTrack(index));
            trackCards[i] = card;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, cardHeightPx);
            lp.topMargin = dpi(i == 0 ? 8 : (compact ? 7 : 8));
            rightCol.addView(card, lp);
        }
        menuBestView = makeText("最佳圈速  --:--.---", compact ? 12f : 14f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        menuBestView.setSingleLine(true);
        menuBestView.setEllipsize(TextUtils.TruncateAt.END);
        rightCol.addView(menuBestView, wrapLp(compact ? 10 : 14));
        final LinearLayout.LayoutParams rightLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.45f);
        rightLp.leftMargin = colGap;
        columns.addView(rightCol, rightLp);

        // car: compact "< NAME >" selector with a drivetrain / price / top-speed line
        final LinearLayout carCol = new LinearLayout(this);
        carCol.setOrientation(LinearLayout.VERTICAL);
        carCol.addView(makeSectionLabel("选择座驾"), wrapLp(0));

        final LinearLayout selector = new LinearLayout(this);
        selector.setOrientation(LinearLayout.HORIZONTAL);
        selector.setGravity(Gravity.CENTER_VERTICAL);
        final GradientDrawable carPanelBg = new GradientDrawable();
        carPanelBg.setColor(COLOR_PANEL);
        carPanelBg.setCornerRadius(dp(6f));
        carPanelBg.setStroke(Math.max(1, dpi(1)), COLOR_BORDER);
        selector.setBackground(carPanelBg);
        selector.setPadding(dpi(6), dpi(8), dpi(6), dpi(8));

        final int arrowBtnW = dpi(compact ? 42 : 48);

        carPrevButton = makeButton("\u25C0", false, v -> selectCar(selectedCar - 1));
        carPrevButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f);
        carPrevButton.setPadding(0, 0, 0, 0);
        selector.addView(carPrevButton, new LinearLayout.LayoutParams(arrowBtnW, dpi(48)));

        carNameView = makeText(CAR_NAMES[0], compact ? 14f : 15f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        carNameView.setSingleLine(true);
        carNameView.setEllipsize(TextUtils.TruncateAt.END);
        carNameView.setGravity(Gravity.CENTER);
        final LinearLayout.LayoutParams nameLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        nameLp.gravity = Gravity.CENTER;
        selector.addView(carNameView, nameLp);

        carNextButton = makeButton("\u25B6", false, v -> selectCar(selectedCar + 1));
        carNextButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f);
        carNextButton.setPadding(0, 0, 0, 0);
        selector.addView(carNextButton, new LinearLayout.LayoutParams(arrowBtnW, dpi(48)));

        final LinearLayout.LayoutParams selectorLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        selectorLp.topMargin = dpi(8);
        carCol.addView(selector, selectorLp);
        carDetailView = makeText("", 10f, COLOR_GREEN, Typeface.DEFAULT_BOLD);
        carDetailView.setSingleLine(false);
        carDetailView.setMaxLines(2);
        carDetailView.setEllipsize(TextUtils.TruncateAt.END);
        final LinearLayout.LayoutParams detailLp = wrapLp(8);
        detailLp.gravity = Gravity.CENTER_HORIZONTAL;
        carCol.addView(carDetailView, detailLp);

        final LinearLayout.LayoutParams carLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.25f);
        carLp.leftMargin = colGap;
        columns.addView(carCol, carLp);

        root.addView(columns, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // --- bottom bar: start / workshop / sound / update ---
        final LinearLayout bottomBar = new LinearLayout(this);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER_VERTICAL);

        final int bottomBtnH = dpi(compact ? 48 : 54);
        final int btnGap = dpi(compact ? 8 : 12);

        final Button start = makeButton("开始比赛", true, v -> startRace());
        start.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 16f : 18f);
        start.setSingleLine(true);
        start.setEllipsize(TextUtils.TruncateAt.END);
        start.setPadding(dpi(10), dpi(6), dpi(10), dpi(6));
        bottomBar.addView(start, new LinearLayout.LayoutParams(0, bottomBtnH, 1.25f));

        final Button workshopBtn = makeButton("汽车工坊", false, v -> openWorkshop());
        workshopBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 14f : 15f);
        workshopBtn.setSingleLine(true);
        workshopBtn.setEllipsize(TextUtils.TruncateAt.END);
        workshopBtn.setPadding(dpi(8), dpi(6), dpi(8), dpi(6));
        final LinearLayout.LayoutParams wsLp = new LinearLayout.LayoutParams(0, bottomBtnH, 1.05f);
        wsLp.leftMargin = btnGap;
        bottomBar.addView(workshopBtn, wsLp);

        soundButton = makeButton(soundEnabled ? "声音：开启" : "声音：关闭", false, v -> toggleSound());
        soundButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 13.5f : 15f);
        soundButton.setSingleLine(true);
        soundButton.setEllipsize(TextUtils.TruncateAt.END);
        soundButton.setPadding(dpi(8), dpi(6), dpi(8), dpi(6));
        final LinearLayout.LayoutParams soundLp = new LinearLayout.LayoutParams(0, bottomBtnH, 1.05f);
        soundLp.leftMargin = btnGap;
        bottomBar.addView(soundButton, soundLp);

        updateButton = makeButton("检查更新", false, v -> onManualCheckUpdateClicked());
        updateButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 13.5f : 15f);
        updateButton.setSingleLine(true);
        updateButton.setEllipsize(TextUtils.TruncateAt.END);
        updateButton.setPadding(dpi(8), dpi(6), dpi(8), dpi(6));
        final LinearLayout.LayoutParams updateLp = new LinearLayout.LayoutParams(0, bottomBtnH, 1.0f);
        updateLp.leftMargin = btnGap;
        bottomBar.addView(updateButton, updateLp);

        final LinearLayout.LayoutParams bottomBarLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        bottomBarLp.topMargin = dpi(compact ? 8 : 14);
        root.addView(bottomBar, bottomBarLp);

        final TextView hint = makeText(
                "按住方向键转向 · 油门前进 · 刹车减速 · 可开启自动油门",
                10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        hint.setSingleLine(true);
        hint.setEllipsize(TextUtils.TruncateAt.END);
        root.addView(hint, centerLp(compact ? 8 : 12));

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

        final TextView title = makeText("比赛已暂停", 34f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        panel.addView(title, centerLp(0));

        panel.addView(makeButton("继续比赛", false, v -> {
            nativeResume();
            refreshState();
        }), buttonLp(22));

        panel.addView(makeButton("重新开始", false, v -> restartRace()), buttonLp(10));

        panel.addView(makeButton("返回车库", false, v -> {
            nativeToMenu();
            refreshState();
        }), buttonLp(10));

        pauseOverlay.addView(panel, panelLp());
        return pauseOverlay;
    }

    // ---- result -----------------------------------------------------------
    private FrameLayout buildResultOverlay() {
        resultOverlay = createOverlay(COLOR_SCRIM);
        final LinearLayout panel = createPanel();

        resultTitle = makeText("比赛完成", 28f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        panel.addView(resultTitle, centerLp(0));

        resultSubtitle = makeText("已完赛", 12f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        panel.addView(resultSubtitle, centerLp(8));

        resultPos = makeText("第 1 名", 44f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        panel.addView(resultPos, centerLp(6));

        resultTotal = makeText("总用时  --:--.---", 18f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        panel.addView(resultTotal, centerLp(14));

        resultBest = makeText("最佳圈速  --:--.---", 14f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        panel.addView(resultBest, centerLp(8));

        resultLast = makeText("上一圈  --:--.---", 13f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        panel.addView(resultLast, centerLp(6));

        resultNewBest = makeText("刷新最佳圈速", 14f, COLOR_GREEN, Typeface.DEFAULT_BOLD);
        resultNewBest.setVisibility(View.GONE);
        panel.addView(resultNewBest, centerLp(10));

        final LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        buttons.setGravity(Gravity.CENTER_HORIZONTAL);

        final Button retry = makeButton("再战一场", true, v -> restartRace());
        buttons.addView(retry, new LinearLayout.LayoutParams(dpi(170), dpi(50)));

        final Button menu = makeButton("返回车库", false, v -> {
            nativeToMenu();
            refreshState();
        });
        final LinearLayout.LayoutParams menuLp = new LinearLayout.LayoutParams(dpi(170), dpi(50));
        menuLp.leftMargin = dpi(14);
        buttons.addView(menu, menuLp);

        final LinearLayout.LayoutParams buttonsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        buttonsLp.topMargin = dpi(20);
        panel.addView(buttons, buttonsLp);

        resultOverlay.addView(panel, panelLp());
        return resultOverlay;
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
        bg.setCornerRadius(dp(14f));
        bg.setStroke(Math.max(1, dpi(1)), COLOR_BORDER);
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

    /** primary = red fill, white text; otherwise dark panel with a thin border. */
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
        b.setOnClickListener(listener);
        return b;
    }

    /** Normal / pressed background for the two button styles. */
    private Drawable buttonBackground(boolean primary) {
        final int normalFill = primary ? COLOR_RED : COLOR_ROW_SELECTED;
        final int pressedFill = primary ? 0xFFFF2A22 : 0xFF2A2E35;

        final GradientDrawable normal = new GradientDrawable();
        normal.setColor(normalFill);
        normal.setCornerRadius(dp(6f));
        normal.setStroke(Math.max(1, dpi(1)), primary ? COLOR_RED : COLOR_BORDER);

        final GradientDrawable pressed = new GradientDrawable();
        pressed.setColor(pressedFill);
        pressed.setCornerRadius(dp(6f));
        pressed.setStroke(Math.max(1, dpi(1)), primary ? COLOR_WHITE : COLOR_RED);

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
            setPadding(dpi(18), dpi(9), dpi(14), dpi(9));

            fillPaint.setStyle(Paint.Style.FILL);
            borderPaint.setStyle(Paint.Style.STROKE);
            borderPaint.setStrokeWidth(Math.max(1f, dp(1f)));
            barPaint.setStyle(Paint.Style.FILL);

            titleView = makeText(title, 15f, COLOR_GREY, Typeface.DEFAULT_BOLD);
            addView(titleView, wrapLp(0));

            if (subtitle != null) {
                subView = makeText(subtitle, 10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
                subView.setLetterSpacing(0.05f);
                addView(subView, wrapLp(4));
            } else {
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

            badgeView = makeText("已选", 9f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
            badgeView.setSingleLine(true);
            badgeView.setPadding(dpi(7), dpi(2), dpi(7), dpi(2));
            final GradientDrawable badgeBg = new GradientDrawable();
            badgeBg.setColor(COLOR_RED);
            badgeBg.setCornerRadius(dp(4f));
            badgeView.setBackground(badgeBg);
            badgeView.setVisibility(View.GONE);
            final FrameLayout.LayoutParams badgeLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.TOP | Gravity.END);
            badgeLp.topMargin = dpi(6);
            badgeLp.rightMargin = dpi(6);
            addView(badgeView, badgeLp);

            titleView = makeText(title, 14f, 0xFFD2DAE3, Typeface.DEFAULT_BOLD);
            titleView.setSingleLine(true);
            titleView.setEllipsize(TextUtils.TruncateAt.END);
            titleView.setShadowLayer(dp(3f), 0f, dp(1f), 0xEE000000);
            final FrameLayout.LayoutParams titleLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.BOTTOM | Gravity.START);
            titleLp.leftMargin = dpi(10);
            titleLp.rightMargin = dpi(10);
            titleLp.bottomMargin = dpi(7);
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
        keyLeft = keyRight = keyGas = keyBoost = keyBrake = false;
        sentSteer = sentThrottle = Float.NaN;
        sentBrake = sentBoost = false;
        nativeSetControls(0f, 0f, false, false); // release immediately, including pause/cancel/focus loss
        clearingControls = false;
    }

    private void pushControlsIfChanged(boolean force) {
        if (clearingControls || gameState != STATE_PLAYING || raceControls == null) return;
        final float steer = Math.max(-1f, Math.min(1f, raceControls.steering()
                + (keyRight ? 1f : 0f) - (keyLeft ? 1f : 0f)));
        final boolean brake = raceControls.braking() || keyBrake;
        final boolean boost = !brake && (raceControls.boosting() || keyBoost);
        final float throttle = brake ? 0f : (keyGas || boost ? 1f : raceControls.throttle());
        if (!force && steer == sentSteer && throttle == sentThrottle
                && brake == sentBrake && boost == sentBoost) return;
        sentSteer = steer; sentThrottle = throttle; sentBrake = brake; sentBoost = boost;
        nativeSetControls(steer, throttle, brake, boost);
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
                keyBoost = true;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_SHIFT_LEFT:
            case KeyEvent.KEYCODE_SHIFT_RIGHT:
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
                keyBoost = false;
                pushControlsIfChanged(false);
                return true;
            case KeyEvent.KEYCODE_SHIFT_LEFT:
            case KeyEvent.KEYCODE_SHIFT_RIGHT:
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
