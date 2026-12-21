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
    }
    private final Listener listener;
    private final HoldButton left, right, gas, brake, boost;
    private final Button pause, assist;
    private final TextView hint;
    private boolean autoThrottle;
    private float charge;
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
        boost = hold("氮气", "氮气，按住加速，消耗能量", 0xFF79BFFF);
        pause = button("Ⅱ 暂停", "暂停比赛", 0xFFF2F4F7);
        pause.setOnClickListener(v -> listener.onPauseRequested());
        assist = button("自动油门 关", "切换自动油门", 0xFFF2F4F7);
        assist.setOnClickListener(v -> {
            setAutoThrottle(!autoThrottle);
            listener.onAutoThrottleChanged(autoThrottle);
            listener.onControlsChanged();
        });
        hint = new TextView(context);
        hint.setText("按住 ◀ ▶ 转向  ·  油门前进  ·  刹车减速");
        hint.setTextSize(12); hint.setTextColor(0xFFF2F4F7);
        hint.setGravity(Gravity.CENTER);
        hint.setBackground(panel(0xD00B111C, 0x66485970));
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
        background.addState(new int[]{android.R.attr.state_pressed}, panel(0xEE284660, accent));
        background.addState(new int[]{android.R.attr.state_selected}, panel(0xEE163F31, 0xFF46E5A0));
        background.addState(new int[]{android.R.attr.state_focused}, panel(0xEE24374C, accent));
        background.addState(new int[]{}, panel(0xDD101923, 0xCC526074));
        button.setBackground(background); button.setTextColor(accent);
        button.setTextSize(15); button.setTypeface(Typeface.DEFAULT_BOLD);
        button.setAllCaps(false); button.setPadding(0,0,0,0);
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
        params.leftMargin=x; params.topMargin=y; view.setLayoutParams(params);
    }
    private int layoutWidth=-1, layoutHeight=-1;
    @Override protected void onMeasure(int widthSpec,int heightSpec) {
        int w=MeasureSpec.getSize(widthSpec),h=MeasureSpec.getSize(heightSpec);
        if(w!=layoutWidth || h!=layoutHeight) {
            layoutWidth=w;layoutHeight=h;
            configureLayout(w,h);
        }
        super.onMeasure(widthSpec,heightSpec);
    }
    private void configureLayout(int w,int h) {
        int pad = Math.max(dp(12), Math.round(w * 0.025f));
        int gap = dp(10);
        int height = Math.max(dp(52), Math.round(h * 0.19f));
        int width = Math.min(Math.round(h * 0.24f), (w - 2*pad - 4*gap)/5);
        width = Math.max(dp(52), width);
        int y = h-pad-height;
        place(left,pad,y,width,height); place(right,pad+width+gap,y,width,height);
        place(gas,w-pad-width,y,width,height);
        place(brake,w-pad-2*width-gap,y,width,height);
        place(boost,w-pad-width,y-dp(52)-gap,width,dp(52));
        int top = Math.max(dp(12), Math.round(h*0.045f));
        int toolsX = Math.round(w*0.25f);
        place(pause,toolsX,top,dp(64),dp(48));
        int assistWidth = Math.min(dp(112), Math.max(dp(72), Math.round(w*0.28f)-dp(64)-gap));
        place(assist,toolsX+dp(64)+gap,top,assistWidth,dp(48));
        place(hint,Math.round(w*0.27f),Math.round(h*0.25f),Math.round(w*0.43f),dp(36));
    }

    public float steering() { return (right.held?1f:0f)-(left.held?1f:0f); }
    public boolean braking() { return brake.held; }
    public boolean boosting() { return boost.held; }
    public float throttle() { return braking()?0f:(autoThrottle || gas.held || boost.held?1f:0f); }
    public void setAutoThrottle(boolean enabled) {
        autoThrottle=enabled; assist.setSelected(enabled);
        assist.setText(enabled?"自动油门 开":"自动油门 关");
        assist.setContentDescription(enabled?"自动油门已开启，点击关闭":"自动油门已关闭，点击开启");
        gas.setSelected(enabled);
    }
    public void setCharge(float value) {
        float next=Math.max(0,Math.min(1,value));
        if(Math.round(next*100)==Math.round(charge*100))return;
        charge=next;
        boost.setText(next>0.05f?"氮气 "+Math.round(next*100)+"%":"氮气恢复中");
        boost.setAlpha(next>0.05f?1f:0.55f);
    }
    public void showGuidance() {
        removeCallbacks(hideHint); hint.setVisibility(VISIBLE); postDelayed(hideHint,10000);
    }
    public void clear() {
        left.release(); right.release(); gas.release(); brake.release(); boost.release();
    }

    private final class HoldButton extends Button {
        private int pointer=-1;
        private boolean held;
        private final Runnable endPulse=() -> setHeld(false);
        HoldButton(Context context) { super(context); }
        private void setHeld(boolean value) {
            if(held==value)return;
            held=value; setPressed(value);
            if(value)performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
            listener.onControlsChanged();
        }
        void release() { removeCallbacks(endPulse); pointer=-1; setHeld(false); }
        @Override public boolean onTouchEvent(MotionEvent event) {
            switch(event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    removeCallbacks(endPulse); pointer=event.getPointerId(0);setHeld(true);return true;
                case MotionEvent.ACTION_MOVE:
                    int index=event.findPointerIndex(pointer);
                    setHeld(index>=0 && event.getX(index)>=0 && event.getX(index)<getWidth()
                            && event.getY(index)>=0 && event.getY(index)<getHeight());
                    return true;
                case MotionEvent.ACTION_POINTER_UP:
                    if(event.getPointerId(event.getActionIndex())==pointer)release();
                    return true;
                case MotionEvent.ACTION_UP:
                    release(); super.performClick(); return true;
                case MotionEvent.ACTION_CANCEL:
                    release(); return true;
                default:return true;
            }
        }
        /** Accessibility/keyboard click produces a bounded pulse, never a stuck pedal. */
        @Override public boolean performClick() {
            super.performClick();removeCallbacks(endPulse);setHeld(true);postDelayed(endPulse,220);return true;
        }
    }
}
