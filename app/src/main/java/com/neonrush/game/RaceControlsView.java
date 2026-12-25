package com.neonrush.game;

import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.TextView;

/**
 * Ergonomic QQ-Speed-style touch controls with reliable split multi-touch and
 * seamless horizontal thumb slide-switching between LEFT and RIGHT steering pads.
 */
public final class RaceControlsView extends FrameLayout {
    public interface Listener {
        void onControlsChanged();
        void onPauseRequested();
        void onAutoThrottleChanged(boolean enabled);
        default void onCancel() { onControlsChanged(); }
        default void onSoundToggleRequested() {}
        default void onCalibrateRequested() {}
        default void onButtonFeedback() {}
    }

    private static final float REST_ALPHA = 0.80f;
    private static final float HYBRID_STEER_ALPHA = 0.58f;
    private static final float GAS_AUTO_ALPHA = 0.52f;
    private static final float BOOST_EMPTY_ALPHA = 0.56f;

    private final Listener listener;
    private final HoldButton left, right, gas, brake, boost, drift;
    private final HoldButton[] driveButtons;
    private final Button pause, assist, mute, calibrate;
    private final Button[] utilButtons;
    private final TextView hint;
    private final TouchControlState touchState = new TouchControlState();

    // Independent pointer tracking for top utility buttons so tapping Pause/Auto/Mute/Calibrate
    // while holding Gas or Steering never drops either input.
    private final int[] utilPointer = { -1, -1, -1, -1 };

    private boolean autoThrottle;
    private boolean soundEnabled = true;
    private int steerMode = GameSettings.STEER_MODE_BUTTONS;
    private int controlSize = GameSettings.CTRL_SIZE_NORMAL;
    private boolean leftHandMode = false;
    private float charge = -1f;
    private final Runnable hideHint;

    public RaceControlsView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        setMotionEventSplittingEnabled(true);
        setClipChildren(false);
        setClickable(false);

        left = hold(TouchControlState.BTN_LEFT, "◀", "向左转向，按住或左右滑动切换", DesignTheme.TEXT_PRIMARY, 18f);
        right = hold(TouchControlState.BTN_RIGHT, "▶", "向右转向，按住或左右滑动切换", DesignTheme.TEXT_PRIMARY, 18f);
        gas = hold(TouchControlState.BTN_GAS, "油门", "油门，按住加速，松开滑行", DesignTheme.CYAN, 15f);
        brake = hold(TouchControlState.BTN_BRAKE, "刹车", "刹车，按住减速或倒车，优先于油门", DesignTheme.AMBER, 14f);
        drift = hold(TouchControlState.BTN_DRIFT, "漂移", "漂移，按住配合转向漂移攒氮气，松开触发小喷", DesignTheme.CYAN_MUTED, 15f);
        boost = hold(TouchControlState.BTN_BOOST, "氮气", "氮气，按住喷射加速，满槽点击释放超级大喷", DesignTheme.CYAN, 14f);
        driveButtons = new HoldButton[] { left, right, gas, brake, drift, boost };
        for (View button : driveButtons) button.setSoundEffectsEnabled(false);

        pause = button("Ⅱ 暂停", "暂停比赛", DesignTheme.TEXT_PRIMARY);
        pause.setOnClickListener(v -> { triggerButtonFeedback(); listener.onPauseRequested(); });
        assist = button("自动油门 关", "切换自动油门", DesignTheme.TEXT_PRIMARY);
        assist.setOnClickListener(v -> {
            triggerButtonFeedback();
            setAutoThrottle(!autoThrottle);
            listener.onAutoThrottleChanged(autoThrottle);
            listener.onControlsChanged();
        });
        mute = button("音效 开", "切换音效开关", DesignTheme.CYAN);
        mute.setOnClickListener(v -> { triggerButtonFeedback(); listener.onSoundToggleRequested(); });
        calibrate = button("校准", "以当前握持姿势校准陀螺仪中立", DesignTheme.CYAN);
        calibrate.setOnClickListener(v -> { triggerButtonFeedback(); listener.onCalibrateRequested(); });
        calibrate.setVisibility(INVISIBLE);
        utilButtons = new Button[] { pause, assist, mute, calibrate };
        for (View button : utilButtons) button.setSoundEffectsEnabled(false);

        hint = new TextView(context);
        hint.setText("◀ ▶ 支持滑动切向 · 漂移+转向集气 · 倒计时绿区弹射起步");
        hint.setTextSize(12);
        hint.setTextColor(DesignTheme.TEXT_PRIMARY);
        hint.setGravity(Gravity.CENTER);
        hint.setBackground(panel(DesignTheme.SURFACE, DesignTheme.BORDER, 14));
        hint.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        hideHint = () -> hint.setVisibility(INVISIBLE);
        addView(hint);

        touchState.setSlops(dp(14), dp(18), dp(10), dp(18));
        syncButtonVisuals();
    }

    private int dp(float value) { return Math.round(value * getResources().getDisplayMetrics().density); }

    private GradientDrawable panel(int fill, int border, float radiusDp) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(fill);
        drawable.setCornerRadius(dp(radiusDp));
        drawable.setStroke(dp(2), border);
        return drawable;
    }

    private void styleDriveButton(Button button, int accent, float textSp) {
        StateListDrawable background = new StateListDrawable();
        int pressedFill = (0xE8 << 24) | ((accent & 0x00FFFFFF) == 0xF2F6FF ? 0x265278 : darkenRgb(accent, 0.34f));
        int restBorder = (0xA8 << 24) | (accent & 0x00FFFFFF);
        background.addState(new int[]{android.R.attr.state_pressed}, panel(pressedFill, accent, 18));
        background.addState(new int[]{android.R.attr.state_selected}, panel(0xD815423E, DesignTheme.CYAN, 18));
        background.addState(new int[]{android.R.attr.state_focused}, panel(0xD820344A, accent, 18));
        background.addState(new int[]{}, panel(DesignTheme.SURFACE, restBorder, 18));
        button.setBackground(background);
        button.setTextColor(accent);
        button.setTextSize(textSp);
        button.setTypeface(Typeface.DEFAULT_BOLD);
        button.setAllCaps(false);
        button.setPadding(0, 0, 0, 0);
        button.setMinWidth(0);
        button.setMinHeight(0);
        button.setMinimumWidth(0);
        button.setMinimumHeight(0);
        button.setElevation(dp(4));
        button.setAlpha(REST_ALPHA);
    }

    private void styleUtilButton(Button button, int accent) {
        StateListDrawable background = new StateListDrawable();
        background.addState(new int[]{android.R.attr.state_pressed}, panel(0xE8244362, accent, 14));
        background.addState(new int[]{android.R.attr.state_selected}, panel(0xDC16443C, DesignTheme.CYAN, 14));
        background.addState(new int[]{android.R.attr.state_focused}, panel(0xDC223448, accent, 14));
        background.addState(new int[]{}, panel(DesignTheme.SURFACE, DesignTheme.BORDER, 14));
        button.setBackground(background);
        button.setTextColor(accent);
        button.setTextSize(13.5f);
        button.setTypeface(Typeface.DEFAULT_BOLD);
        button.setAllCaps(false);
        button.setPadding(0, 0, 0, 0);
        button.setMinWidth(0);
        button.setMinHeight(0);
        button.setMinimumWidth(0);
        button.setMinimumHeight(0);
        button.setElevation(dp(3));
    }

    private static int darkenRgb(int color, float factor) {
        int r = Math.min(255, Math.round(((color >> 16) & 0xFF) * factor));
        int g = Math.min(255, Math.round(((color >> 8) & 0xFF) * factor));
        int b = Math.min(255, Math.round((color & 0xFF) * factor));
        return (r << 16) | (g << 8) | b;
    }

    private Button button(String label, String description, int accent) {
        Button button = new Button(getContext());
        styleUtilButton(button, accent);
        button.setText(label);
        button.setContentDescription(description);
        addView(button);
        return button;
    }

    private HoldButton hold(int btnId, String label, String description, int accent, float textSp) {
        HoldButton button = new HoldButton(getContext(), btnId);
        styleDriveButton(button, accent, textSp);
        button.setText(label);
        button.setContentDescription(description);
        addView(button);
        return button;
    }

    private void place(View view, int x, int y, int w, int h) {
        LayoutParams params = new LayoutParams(w, h);
        params.leftMargin = x;
        params.topMargin = y;
        view.setLayoutParams(params);
    }

    private int layoutWidth = -1, layoutHeight = -1;

    @Override
    protected void onMeasure(int widthSpec, int heightSpec) {
        int w = MeasureSpec.getSize(widthSpec), h = MeasureSpec.getSize(heightSpec);
        if (w != layoutWidth || h != layoutHeight) {
            layoutWidth = w;
            layoutHeight = h;
            configureLayout(w, h);
        }
        super.onMeasure(widthSpec, heightSpec);
    }

    @Override
    protected void onLayout(boolean changed, int left, int top, int right, int bottom) {
        super.onLayout(changed, left, top, right, bottom);
        syncTouchRects();
    }

    private void syncTouchRects() {
        for (int i = 0; i < driveButtons.length; i++) {
            HoldButton b = driveButtons[i];
            if (b.getVisibility() == VISIBLE) {
                touchState.setButtonRect(i, b.getLeft(), b.getTop(), b.getRight(), b.getBottom());
            } else {
                touchState.setButtonRect(i, 0f, 0f, 0f, 0f);
            }
        }
    }

    public void applyLayoutSettings(int sizeMode, boolean leftHand) {
        if (controlSize == sizeMode && leftHandMode == leftHand) return;
        controlSize = sizeMode;
        leftHandMode = leftHand;
        if (layoutWidth > 0 && layoutHeight > 0) {
            configureLayout(layoutWidth, layoutHeight);
            requestLayout();
        }
    }

    public void setSteerMode(int mode) {
        if (steerMode == mode) return;
        touchState.clearAll();
        steerMode = mode;
        boolean slide = mode == GameSettings.STEER_MODE_SLIDE;
        touchState.setAnalog(slide);
        left.setText(slide ? "◀ ─" : "◀");
        right.setText(slide ? "─ ▶" : "▶");
        final boolean showSteerPads = (mode != GameSettings.STEER_MODE_GYRO);
        final boolean showCalibrate = (GameSettings.usesGyro(mode));
        left.setVisibility(showSteerPads ? VISIBLE : INVISIBLE);
        right.setVisibility(showSteerPads ? VISIBLE : INVISIBLE);
        calibrate.setVisibility(showCalibrate ? VISIBLE : INVISIBLE);
        if (!showSteerPads) {
            touchState.clearAll();
        }
        updateHintText();
        syncTouchRects();
        syncButtonVisuals();
        listener.onControlsChanged();
    }

    private void updateHintText() {
        if (steerMode == GameSettings.STEER_MODE_SLIDE) {
            hint.setText("方向区中间回正 · 向两侧滑动控制转向幅度");
        } else if (steerMode == GameSettings.STEER_MODE_GYRO) {
            hint.setText("倾斜机身转向 · 点上方「校准」设为中立 · 倒计时绿区弹射起步");
        } else if (steerMode == GameSettings.STEER_MODE_HYBRID) {
            hint.setText("倾斜机身辅助转向 + 按键急弯控制 · 点上方「校准」重设中立");
        } else {
            hint.setText("◀ ▶ 支持滑动切向 · 漂移+转向集气 · 倒计时绿区弹射起步");
        }
    }

    private void configureLayout(int w, int h) {
        final float scale = GameSettings.controlScaleFactor(controlSize);
        int pad = Math.max(dp(12), Math.round(w * 0.024f));
        int gap = dp(8);
        int steerGap = dp(6); // tight gap between ◀ and ▶ for effortless thumb slide-switching

        // Thumb-zone sizing: generous steering & gas/drift pads while strictly >= 48dp and in-viewport
        int steerH = Math.max(dp(56), Math.min(Math.round(h * 0.25f), Math.round(h * 0.205f * scale)));
        int pedalH = Math.max(dp(54), Math.min(Math.round(h * 0.24f), Math.round(h * 0.195f * scale)));
        int upperH = Math.max(dp(48), Math.min(Math.round(h * 0.20f), Math.round(h * 0.160f * scale)));

        int maxWidthByScreen = (w - 2 * pad - 4 * gap) / 5;
        int colW = Math.min(maxWidthByScreen, Math.round(h * 0.235f * scale));
        colW = Math.max(dp(56), colW);

        int steerY = h - pad - steerH;
        int pedalY = h - pad - pedalH;
        int upperY = Math.max(dp(4), pedalY - upperH - gap);
        // Subtle thumb-arc stagger on inner column (drift sits slightly higher in natural thumb sweep)
        int driftY = Math.max(dp(4), upperY - dp(4));

        if (!leftHandMode) {
            // Default: bottom-left steering pair, bottom-right thumb-arc action cluster
            place(left, pad, steerY, colW, steerH);
            place(right, pad + colW + steerGap, steerY, colW, steerH);

            int gasX = w - pad - colW;
            int brakeX = w - pad - 2 * colW - gap;
            place(gas, gasX, pedalY, colW, pedalH);
            place(brake, brakeX, pedalY, colW, pedalH);
            place(boost, gasX, upperY, colW, upperH);
            place(drift, brakeX, driftY, colW, upperH);
        } else {
            // Left-hand mode: bottom-left pedals, bottom-right steering
            int gasX = pad;
            int brakeX = pad + colW + gap;
            place(gas, gasX, pedalY, colW, pedalH);
            place(brake, brakeX, pedalY, colW, pedalH);
            place(boost, gasX, upperY, colW, upperH);
            place(drift, brakeX, driftY, colW, upperH);

            int steerRightX = w - pad - colW;
            int steerLeftX = w - pad - 2 * colW - steerGap;
            place(left, steerLeftX, steerY, colW, steerH);
            place(right, steerRightX, steerY, colW, steerH);
        }

        // Top-center utility bar: pause | auto-throttle | sound | calibrate (gyro/hybrid)
        int top = Math.max(dp(10), Math.round(h * 0.035f));
        int utilGap = dp(6);
        int toolsX = Math.round(w * 0.24f);
        int availW = Math.max(dp(220), Math.round(w * 0.50f));
        int pauseW = dp(60);
        int muteW = dp(68);
        int calW = dp(58);
        int assistW = Math.min(dp(104), Math.max(dp(72), availW - pauseW - muteW - calW - 3 * utilGap));
        int xCur = toolsX;
        place(pause, xCur, top, pauseW, dp(48));
        xCur += pauseW + utilGap;
        place(assist, xCur, top, assistW, dp(48));
        xCur += assistW + utilGap;
        place(mute, xCur, top, muteW, dp(48));
        xCur += muteW + utilGap;
        int clampedCalW = Math.max(dp(48), Math.min(calW, Math.max(dp(48), w - pad - xCur)));
        place(calibrate, Math.min(xCur, w - pad - clampedCalW), top, clampedCalW, dp(48));

        int hintW = Math.min(Math.round(w * 0.54f), w - 2 * pad);
        place(hint, (w - hintW) / 2, Math.round(h * 0.20f), hintW, dp(34));
    }

    /** Right-side cluster left edge in pixels, so HudView can place the circular dial cleanly beside it. */
    public static float pedalClusterLeftPx(float w, float h, float density) {
        return rightClusterLeftPx(w, h, density, GameSettings.CTRL_SIZE_NORMAL);
    }

    public static float rightClusterLeftPx(float w, float h, float density, int sizeMode) {
        final float scale = GameSettings.controlScaleFactor(sizeMode);
        int pad = Math.max(Math.round(12f * density), Math.round(w * 0.024f));
        int gap = Math.round(8f * density);
        int maxW = (Math.round(w) - 2 * pad - 4 * gap) / 5;
        int width = Math.min(maxW, Math.round(h * 0.235f * scale));
        width = Math.max(Math.round(56f * density), width);
        return w - pad - 2f * width - gap;
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        if (getVisibility() != VISIBLE) return false;
        final int action = event.getActionMasked();
        boolean changed = false;

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                final int idx = event.getActionIndex();
                final int ptrId = event.getPointerId(idx);
                final float x = event.getX(idx);
                final float y = event.getY(idx);

                if (action == MotionEvent.ACTION_DOWN) requestUnbufferedDispatch(event);
                boolean edge = x < dp(5) || x > getWidth() - dp(5) || y > getHeight() - dp(5);
                if (edge && !touchState.visibleHit(x, y)) return true;

                // 1. Check top utility buttons (Pause / Auto-Throttle / Sound)
                int utilIdx = hitUtilButton(x, y);
                if (utilIdx >= 0) {
                    if (utilPointer[utilIdx] >= 0) return true;
                    utilPointer[utilIdx] = ptrId;
                    utilButtons[utilIdx].setPressed(true);
                    return true;
                }

                // 2. Check driving controls (steering slide-zone & right-side pedals)
                int claimed = touchState.onPointerDown(ptrId, x, y);
                if (claimed != TouchControlState.BTN_NONE) {
                    listener.onControlsChanged();
                    syncButtonVisuals();
                    if (claimed >= TouchControlState.BTN_GAS) triggerButtonFeedback();
                }
                return true;
            }

            case MotionEvent.ACTION_MOVE: {
                final int count = event.getPointerCount();
                for (int i = 0; i < count; i++) {
                    final int ptrId = event.getPointerId(i);
                    final float x = event.getX(i);
                    final float y = event.getY(i);

                    // Update utility pressed feedback if dragging off a utility button
                    for (int u = 0; u < utilButtons.length; u++) {
                        if (utilPointer[u] == ptrId) {
                            utilButtons[u].setPressed(isInsideView(utilButtons[u], x, y));
                        }
                    }

                    if (touchState.isTrackingPointer(ptrId)) {
                        changed |= touchState.onPointerMove(ptrId, x, y);
                    }
                }
                if (changed) {
                    listener.onControlsChanged();
                    syncButtonVisuals();
                }
                return true;
            }

            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_UP: {
                final int idx = event.getActionIndex();
                final int ptrId = event.getPointerId(idx);
                final float x = event.getX(idx);
                final float y = event.getY(idx);

                // Check utility button click release
                for (int u = 0; u < utilButtons.length; u++) {
                    if (utilPointer[u] == ptrId) {
                        utilPointer[u] = -1;
                        utilButtons[u].setPressed(false);
                        if ((event.getFlags() & MotionEvent.FLAG_CANCELED) == 0 && isInsideView(utilButtons[u], x, y)) {
                            utilButtons[u].performClick();
                        }
                    }
                }

                if (touchState.onPointerUp(ptrId)) {
                    changed = true;
                }
                if (action == MotionEvent.ACTION_UP) {
                    // Safety net: final finger lifted guarantees clean release
                    if (touchState.clearAll()) changed = true;
                    clearUtilPointers();
                }
                if (changed) {
                    listener.onControlsChanged();
                    syncButtonVisuals();
                }
                return true;
            }

            case MotionEvent.ACTION_CANCEL: {
                clearUtilPointers();
                if (touchState.clearAll()) {
                    changed = true;
                }
                syncButtonVisuals();
                listener.onCancel();
                return true;
            }

            default:
                return true;
        }
    }

    private int hitUtilButton(float x, float y) {
        for (int i = 0; i < utilButtons.length; i++) {
            if (isInsideView(utilButtons[i], x, y)) return i;
        }
        return -1;
    }

    private boolean isInsideView(View v, float x, float y) {
        return v.getVisibility() == VISIBLE
                && x >= v.getLeft() && x < v.getRight()
                && y >= v.getTop() && y < v.getBottom();
    }

    private void clearUtilPointers() {
        for (int i = 0; i < utilPointer.length; i++) {
            utilPointer[i] = -1;
            utilButtons[i].setPressed(false);
        }
    }

    private void triggerButtonFeedback() {
        listener.onButtonFeedback();
    }

    private void syncButtonVisuals() {
        for (int i = 0; i < driveButtons.length; i++) {
            final HoldButton b = driveButtons[i];
            final boolean held = touchState.isHeld(i);
            b.setPressed(held);
            b.setScaleX(held ? 0.92f : 1f);
            b.setScaleY(held ? 0.92f : 1f);
            float restAlpha = REST_ALPHA;
            if ((i == TouchControlState.BTN_LEFT || i == TouchControlState.BTN_RIGHT)
                    && steerMode == GameSettings.STEER_MODE_HYBRID) {
                restAlpha = HYBRID_STEER_ALPHA;
            } else if (i == TouchControlState.BTN_GAS && autoThrottle) {
                restAlpha = GAS_AUTO_ALPHA;
            } else if (i == TouchControlState.BTN_BOOST) {
                restAlpha = charge >= 0.94f ? 1.0f : (charge > 0.05f ? 0.88f : BOOST_EMPTY_ALPHA);
            }
            b.setAlpha(held ? 1.0f : restAlpha);
        }
    }

    public boolean steeringHeld() { return touchState.steeringHeld(); }
    public float steering() { return touchState.steering(); }
    public boolean gasHeld() { return touchState.isHeld(TouchControlState.BTN_GAS); }
    public boolean braking() { return touchState.braking(); }
    public boolean boosting() { return touchState.boosting(); }
    public boolean drifting() { return touchState.drifting(); }
    public float throttle() { return touchState.throttle(autoThrottle); }

    public void setAutoThrottle(boolean enabled) {
        autoThrottle = enabled;
        assist.setSelected(enabled);
        assist.setText(enabled ? "自动油门 开" : "自动油门 关");
        assist.setContentDescription(enabled ? "自动油门已开启，点击关闭" : "自动油门已关闭，点击开启");
        gas.setSelected(enabled);
        syncButtonVisuals();
    }

    public void setSoundEnabled(boolean enabled) {
        soundEnabled = enabled;
        mute.setText(enabled ? "音效：开" : "音效：关");
        mute.setTextColor(enabled ? DesignTheme.CYAN : 0xFF9AA3AD);
        mute.setContentDescription(enabled ? "音效已开启，点击静音" : "音效已关闭，点击开启");
    }

    public void setCharge(float value) {
        float next = Math.max(0f, Math.min(1f, value));
        int pct = Math.round(next * 100f);
        if (pct == Math.round(charge * 100f) && (next >= 0.94f) == (charge >= 0.94f)
                && (next > 0.05f) == (charge > 0.05f)) return;
        charge = next;
        if (next >= 0.94f) {
            boost.setText("大喷就绪");
            boost.setSelected(true);
        } else if (next > 0.05f) {
            boost.setText("氮气 " + pct + "%");
            boost.setSelected(false);
        } else {
            boost.setText("漂移集气");
            boost.setSelected(false);
        }
        boost.setContentDescription(next >= 0.94f ? "氮气，大喷就绪" : "氮气，" + pct + "%");
        syncButtonVisuals();
    }

    public void showGuidance() {
        removeCallbacks(hideHint);
        hint.setVisibility(VISIBLE);
        postDelayed(hideHint, 10000);
    }

    public void clear() {
        for (HoldButton b : driveButtons) b.cancelPulse();
        clearUtilPointers();
        boolean changed = touchState.clearAll();
        syncButtonVisuals();
        if (changed) listener.onControlsChanged();
    }

    private final class HoldButton extends Button {
        private final int btnId;
        private final Runnable endPulse;

        HoldButton(Context context, int btnId) {
            super(context);
            this.btnId = btnId;
            this.endPulse = () -> {
                touchState.setPulse(btnId, false);
                syncButtonVisuals();
                listener.onControlsChanged();
            };
        }

        void cancelPulse() {
            removeCallbacks(endPulse);
        }

        /** Accessibility / keyboard click produces a bounded pulse, never a stuck pedal. */
        @Override
        public boolean performClick() {
            triggerButtonFeedback();
            super.performClick();
            removeCallbacks(endPulse);
            touchState.setPulse(btnId, true);
            syncButtonVisuals();
            listener.onControlsChanged();
            postDelayed(endPulse, 220);
            return true;
        }
    }
}
