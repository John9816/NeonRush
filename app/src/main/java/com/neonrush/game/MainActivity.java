package com.neonrush.game;

import android.app.Activity;
import android.annotation.SuppressLint;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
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
import android.text.TextUtils;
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
import android.widget.LinearLayout;
import android.widget.TextView;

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

    // ------------------------------------------------------------ constants
    private static final int STATE_MENU = 0;
    private static final int STATE_PLAYING = 1;
    private static final int STATE_PAUSED = 2;
    private static final int STATE_RESULT = 3;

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
    private FrameLayout pauseOverlay;
    private FrameLayout resultOverlay;

    private TextView carNameView;
    private TextView carDetailView;
    private Button carPrevButton;
    private Button carNextButton;
    private final RowView[] modeRows = new RowView[3];
    private final RowView[] trackRows = new RowView[2];
    private TextView menuBestView;
    private Button soundButton;

    private TextView resultTitle;
    private TextView resultSubtitle;
    private TextView resultPos;
    private TextView resultTotal;
    private TextView resultBest;
    private TextView resultLast;
    private TextView resultNewBest;

    // ------------------------------------------------------------ state
    private SharedPreferences prefs;
    private int bestLap;              // stored best lap in ms (0 = none yet)
    private boolean soundEnabled;
    private int selectedMode = MODE_GRAND_PRIX;
    private int selectedTrack = 0;
    private int selectedCar;
    private boolean nativeCarApplied;   // nativeSelectCar() has been pushed for selectedCar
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
        if (audio != null) audio.stop();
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
            // nativeInit() resets the native side; re-apply the persisted car.
            nativeCarApplied = false;
            applyCarToNative();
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
            case STATE_MENU -> updateMenuBest();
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
        pauseOverlay.setVisibility(state == STATE_PAUSED ? View.VISIBLE : View.GONE);
        resultOverlay.setVisibility(state == STATE_RESULT ? View.VISIBLE : View.GONE);
        hudView.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
        raceControls.setVisibility(state == STATE_PLAYING ? View.VISIBLE : View.GONE);
    }

    // ------------------------------------------------------------ race actions
    private void startRace() {
        prefs.edit()
                .putInt(KEY_MODE, selectedMode)
                .putInt(KEY_TRACK, selectedTrack)
                .apply();
        nativeStart(selectedMode, selectedTrack);
        refreshState();
    }

    /** Restart / retry the current mode on the selected circuit. */
    private void restartRace() {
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
        selectedTrack = clamp(index, 0, trackRows.length - 1);
        for (int i = 0; i < trackRows.length; i++) {
            trackRows[i].setRowSelected(i == selectedTrack);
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
        rootLayout.addView(buildPauseOverlay());
        rootLayout.addView(buildResultOverlay());

        setContentView(rootLayout);
    }

    // ---- menu -------------------------------------------------------------
    private FrameLayout buildMenuOverlay() {
        menuOverlay = createOverlay(COLOR_SCRIM_MENU);

        final LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dpi(28), dpi(18), dpi(28), dpi(16));
        root.setGravity(Gravity.CENTER_VERTICAL);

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
        columns.addView(leftCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.2f));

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
            lp.topMargin = dpi(i == 0 ? 10 : 8);
            midCol.addView(row, lp);
        }
        final LinearLayout.LayoutParams midLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.25f);
        midLp.leftMargin = dpi(18);
        midLp.rightMargin = dpi(18);
        columns.addView(midCol, midLp);

        // right: circuit + best lap
        final LinearLayout rightCol = new LinearLayout(this);
        rightCol.setOrientation(LinearLayout.VERTICAL);
        rightCol.addView(makeSectionLabel("选择赛道"), wrapLp(0));
        for (int i = 0; i < TRACK_TITLES.length; i++) {
            final int index = i;
            final RowView row = new RowView(this, TRACK_TITLES[i], null);
            row.setOnClickListener(v -> selectTrack(index));
            trackRows[i] = row;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.topMargin = dpi(i == 0 ? 10 : 8);
            rightCol.addView(row, lp);
        }
        menuBestView = makeText("最佳圈速  --:--.---", 14f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        rightCol.addView(menuBestView, wrapLp(18));
        final LinearLayout.LayoutParams rightLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.05f);
        rightLp.leftMargin = dpi(18);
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

        carPrevButton = makeButton("\u25C0", false, v -> selectCar(selectedCar - 1));
        carPrevButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f);
        carPrevButton.setPadding(0, 0, 0, 0);
        selector.addView(carPrevButton, new LinearLayout.LayoutParams(dpi(48), dpi(48)));

        carNameView = makeText(CAR_NAMES[0], 15f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        carNameView.setSingleLine(true);
        carNameView.setEllipsize(TextUtils.TruncateAt.END);
        final LinearLayout.LayoutParams nameLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        nameLp.gravity = Gravity.CENTER;
        selector.addView(carNameView, nameLp);

        carNextButton = makeButton("\u25B6", false, v -> selectCar(selectedCar + 1));
        carNextButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18f);
        carNextButton.setPadding(0, 0, 0, 0);
        selector.addView(carNextButton, new LinearLayout.LayoutParams(dpi(48), dpi(48)));

        carCol.addView(selector, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        carDetailView = makeText("", 10f, COLOR_GREEN, Typeface.DEFAULT_BOLD);
        carDetailView.setSingleLine(false);
        carDetailView.setMaxLines(2);
        carDetailView.setEllipsize(TextUtils.TruncateAt.END);
        final LinearLayout.LayoutParams detailLp = wrapLp(8);
        detailLp.gravity = Gravity.CENTER_HORIZONTAL;
        carCol.addView(carDetailView, detailLp);

        final LinearLayout.LayoutParams carLp =
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.35f);
        carLp.leftMargin = dpi(18);
        columns.addView(carCol, carLp);

        root.addView(columns, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // --- bottom bar: start / sound ---
        final LinearLayout bottomBar = new LinearLayout(this);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER_VERTICAL);

        final Button start = makeButton("开始比赛", true, v -> startRace());
        start.setTextSize(TypedValue.COMPLEX_UNIT_SP, 19f);
        bottomBar.addView(start, new LinearLayout.LayoutParams(dpi(230), dpi(56)));

        soundButton = makeButton(soundEnabled ? "声音：开启" : "声音：关闭", false, v -> toggleSound());
        final LinearLayout.LayoutParams soundLp =
                new LinearLayout.LayoutParams(dpi(170), dpi(56));
        soundLp.leftMargin = dpi(14);
        bottomBar.addView(soundButton, soundLp);

        root.addView(bottomBar, centerLp(14));

        final TextView hint = makeText(
                "按住方向键转向 · 油门前进 · 刹车减速 · 可开启自动油门",
                10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        root.addView(hint, centerLp(12));

        menuOverlay.addView(root, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        return menuOverlay;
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

            fillPaint.setColor(selected ? COLOR_ROW_SELECTED : 0x00000000);
            canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);

            borderPaint.setColor(selected ? COLOR_BORDER : 0x33FFFFFF);
            canvas.drawRoundRect(1f, 1f, w - 1f, h - 1f, radius, radius, borderPaint);

            if (selected) {
                barPaint.setColor(COLOR_RED);
                canvas.drawRect(0f, 0f, dp(4f), h, barPaint);
            }
            super.draw(canvas);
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
