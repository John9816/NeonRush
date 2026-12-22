package com.neonrush.game;

import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.TextView;

/** Real, accessible controls with independent pointer ownership (split multi-touch). */
public final class RaceControlsView extends FrameLayout {
    public interface Listener {
        void onControlsChanged();
        void onPauseRequested();
        void onAutoThrottleChanged(boolean enabled);
        default void onSoundToggleRequested() {}
    }
    private final Listener listener;
    private final HoldButton left, right, gas, brake, boost, drift;
    private final Button pause, assist, mute;
    private final TextView hint;
    private boolean autoThrottle;
    private boolean soundEnabled = true;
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
        left = hold("◀", "向左转向，按住", 0xFFF2F4F7);
        right = hold("▶", "向右转向，按住", 0xFFF2F4F7);
        gas = hold("油门", "油门，按住加速，松开滑行", 0xFF46E5A0);
        brake = hold("刹车", "刹车，按住减速，优先于油门", 0xFFFFB340);
        drift = hold("漂移", "漂移，按住配合转向漂移攒氮气", 0xFFFF66CC);
        boost = hold("氮气", "氮气，按住加速，消耗能量", 0xFF5AE8FF);
        pause = button("Ⅱ 暂停", "暂停比赛", 0xFFF2F4F7);
        pause.setOnClickListener(v -> listener.onPauseRequested());
        assist = button("自动油门 关", "切换自动油门", 0xFFF2F4F7);
        assist.setOnClickListener(v -> {
            setAutoThrottle(!autoThrottle);
            listener.onAutoThrottleChanged(autoThrottle);
            listener.onControlsChanged();
        });
        mute = button("声音 开", "切换音效开关", 0xFF79D8FF);
        mute.setOnClickListener(v -> listener.onSoundToggleRequested());
        hint = new TextView(context);
        hint.setText("◀ ▶ 转向 · 漂移+转向集气 · 松漂小喷 · 满槽大喷");
        hint.setTextSize(12); hint.setTextColor(0xFFF2F4F7);
        hint.setGravity(Gravity.CENTER);
        hint.setBackground(panel(0xD80B1324, 0x9938D8FF));
        hint.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        hideHint = () -> hint.setVisibility(INVISIBLE);
        addView(hint);
    }

    private int dp(float value) { return Math.round(value * getResources().getDisplayMetrics().density); }
    private GradientDrawable panel(int fill, int border) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(fill); drawable.setCornerRadius(dp(16));
        drawable.setStroke(dp(2), border); return drawable;
    }
    private void style(Button button, int accent) {
        StateListDrawable background = new StateListDrawable();
        background.addState(new int[]{android.R.attr.state_pressed}, panel(0xEE2B4D70, accent));
        background.addState(new int[]{android.R.attr.state_selected}, panel(0xEE184840, 0xFF46E5A0));
        background.addState(new int[]{android.R.attr.state_focused}, panel(0xEE24374C, accent));
        background.addState(new int[]{}, panel(0xDD101B2B, 0xCC587494));
        button.setBackground(background); button.setTextColor(accent);
        button.setTextSize(14); button.setTypeface(Typeface.DEFAULT_BOLD);
        button.setAllCaps(false); button.setPadding(0, 0, 0, 0);
        button.setMinWidth(0); button.setMinHeight(0);
        button.setMinimumWidth(0); button.setMinimumHeight(0);
        button.setElevation(dp(4));
    }
    private Button button(String label, String description, int accent) {
        Button button = new Button(getContext()); style(button, accent);
        button.setText(label); button.setContentDescription(description);
        addView(button); return button;
    }
    private HoldButton hold(String label, String description, int accent) {
        HoldButton button = new HoldButton(getContext()); style(button, accent);
        button.setText(label); button.setContentDescription(description);
        addView(button); return button;
    }
    private void place(View view, int x, int y, int w, int h) {
        LayoutParams params = new LayoutParams(w, h);
        params.leftMargin = x; params.topMargin = y; view.setLayoutParams(params);
    }
    private int layoutWidth = -1, layoutHeight = -1;
    @Override protected void onMeasure(int widthSpec, int heightSpec) {
        int w = MeasureSpec.getSize(widthSpec), h = MeasureSpec.getSize(heightSpec);
        if (w != layoutWidth || h != layoutHeight) {
            layoutWidth = w; layoutHeight = h;
            configureLayout(w, h);
        }
        super.onMeasure(widthSpec, heightSpec);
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

    private void configureLayout(int w, int h) {
        final float scale = GameSettings.controlScaleFactor(controlSize);
        int pad = Math.max(dp(12), Math.round(w * 0.024f));
        int gap = dp(8);
        int height = Math.max(dp(52), Math.min(Math.round(h * 0.24f), Math.round(h * 0.185f * scale)));
        int maxWidthByScreen = (w - 2 * pad - 4 * gap) / 5;
        int width = Math.min(maxWidthByScreen, Math.round(h * 0.23f * scale));
        width = Math.max(dp(54), width);
        int topBtnH = Math.max(dp(48), Math.min(Math.round(h * 0.19f), Math.round(h * 0.145f * scale)));
        int y = h - pad - height;
        int upperY = Math.max(dp(4), y - topBtnH - gap);

        if (!leftHandMode) {
            // Default: bottom-left steering, bottom-right pedals
            place(left, pad, y, width, height);
            place(right, pad + width + gap, y, width, height);

            int gasX = w - pad - width;
            int brakeX = w - pad - 2 * width - gap;
            place(gas, gasX, y, width, height);
            place(brake, brakeX, y, width, height);
            place(boost, gasX, upperY, width, topBtnH);
            place(drift, brakeX, upperY, width, topBtnH);
        } else {
            // Left-hand mode: bottom-left pedals, bottom-right steering
            int gasX = pad;
            int brakeX = pad + width + gap;
            place(gas, gasX, y, width, height);
            place(brake, brakeX, y, width, height);
            place(boost, gasX, upperY, width, topBtnH);
            place(drift, brakeX, upperY, width, topBtnH);

            int steerRightX = w - pad - width;
            int steerLeftX = w - pad - 2 * width - gap;
            place(left, steerLeftX, y, width, height);
            place(right, steerRightX, y, width, height);
        }

        // Top-center utility bar: pause | auto-throttle | sound
        int top = Math.max(dp(10), Math.round(h * 0.035f));
        int toolsX = Math.round(w * 0.25f);
        int availW = Math.max(dp(220), Math.round(w * 0.47f));
        int pauseW = dp(64);
        int muteW = dp(74);
        int assistW = Math.min(dp(108), Math.max(dp(72), availW - pauseW - muteW - 2 * gap));
        place(pause, toolsX, top, pauseW, dp(48));
        place(assist, toolsX + pauseW + gap, top, assistW, dp(48));
        place(mute, toolsX + pauseW + gap + assistW + gap, top, muteW, dp(48));

        int hintW = Math.min(Math.round(w * 0.48f), w - 2 * pad);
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
        int width = Math.min(maxW, Math.round(h * 0.23f * scale));
        width = Math.max(Math.round(54f * density), width);
        return w - pad - 2f * width - gap;
    }

    public float steering() { return (right.held ? 1f : 0f) - (left.held ? 1f : 0f); }
    public boolean braking() { return brake.held; }
    public boolean boosting() { return boost.held; }
    public boolean drifting() { return drift.held; }
    public float throttle() { return braking() ? 0f : (autoThrottle || gas.held || boost.held ? 1f : 0f); }
    public void setAutoThrottle(boolean enabled) {
        autoThrottle = enabled; assist.setSelected(enabled);
        assist.setText(enabled ? "自动油门 开" : "自动油门 关");
        assist.setContentDescription(enabled ? "自动油门已开启，点击关闭" : "自动油门已关闭，点击开启");
        gas.setSelected(enabled);
    }
    public void setSoundEnabled(boolean enabled) {
        soundEnabled = enabled;
        mute.setText(enabled ? "声音 开" : "声音 关");
        mute.setTextColor(enabled ? 0xFF79D8FF : 0xFF9AA3AD);
        mute.setContentDescription(enabled ? "声音已开启，点击静音" : "声音已关闭，点击开启");
    }
    public void setCharge(float value) {
        float next = Math.max(0f, Math.min(1f, value));
        int pct = Math.round(next * 100f);
        if (pct == Math.round(charge * 100f)) return;
        charge = next;
        if (next >= 0.94f) {
            boost.setText("满槽大喷");
            boost.setSelected(true);
            boost.setAlpha(1f);
        } else if (next > 0.05f) {
            boost.setText("氮气 " + pct + "%");
            boost.setSelected(false);
            boost.setAlpha(1f);
        } else {
            boost.setText("漂移集气");
            boost.setSelected(false);
            boost.setAlpha(0.62f);
        }
    }
    public void showGuidance() {
        removeCallbacks(hideHint); hint.setVisibility(VISIBLE); postDelayed(hideHint, 10000);
    }
    public void clear() {
        left.release(); right.release(); gas.release(); brake.release(); boost.release(); drift.release();
    }

    private final class HoldButton extends Button {
        private int pointer = -1;
        private boolean held;
        private final Runnable endPulse = () -> setHeld(false);
        HoldButton(Context context) { super(context); }
        private void setHeld(boolean value) {
            if (held == value) return;
            held = value; setPressed(value);
            setScaleX(value ? 0.94f : 1f);
            setScaleY(value ? 0.94f : 1f);
            if (value) performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
            listener.onControlsChanged();
        }
        void release() { removeCallbacks(endPulse); pointer = -1; setHeld(false); }
        @Override public boolean onTouchEvent(MotionEvent event) {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    removeCallbacks(endPulse); pointer = event.getPointerId(0); setHeld(true); return true;
                case MotionEvent.ACTION_MOVE:
                    int index = event.findPointerIndex(pointer);
                    setHeld(index >= 0 && event.getX(index) >= 0 && event.getX(index) < getWidth()
                            && event.getY(index) >= 0 && event.getY(index) < getHeight());
                    return true;
                case MotionEvent.ACTION_POINTER_UP:
                    if (event.getPointerId(event.getActionIndex()) == pointer) release();
                    return true;
                case MotionEvent.ACTION_UP:
                    release(); super.performClick(); return true;
                case MotionEvent.ACTION_CANCEL:
                    release(); return true;
                default: return true;
            }
        }
        /** Accessibility/keyboard click produces a bounded pulse, never a stuck pedal. */
        @Override public boolean performClick() {
            super.performClick(); removeCallbacks(endPulse); setHeld(true); postDelayed(endPulse, 220); return true;
        }
    }
}
