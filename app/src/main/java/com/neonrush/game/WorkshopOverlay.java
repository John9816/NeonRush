package com.neonrush.game;

import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.text.InputFilter;
import android.text.TextUtils;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * 汽车工坊全屏覆盖层（明亮高饱和霓虹风格，与主菜单/HUD 统一）：
 * 顶部栏（返回 / 标题与当前方案 / 保存改装）、中部 3D 触摸旋转+双指缩放预览区
 * （含右侧不挡底栏的车辆交互按钮：车门 / 引擎盖 / 后备箱 / 车灯 / 放大 / 缩小）、
 * 底部 7 分类页签与横向选项卡（所有按钮 ≥48dp，开合状态仅预览不存档）。
 */
final class WorkshopOverlay extends LinearLayout {

    interface Listener {
        void onFeedback();
        void onPreviewChanged(WorkshopConfig draft, boolean plateChanged);
        void onPartModified(int tabCategory);
        void onOrbitDrag(float dxRad, float dyRad);
        void onZoom(float deltaDist);
        void onInteractChanged(boolean doorsOpen, boolean hoodOpen, boolean trunkOpen, boolean lightsOn);
        void onTabFocused(int tabIndex, boolean showExhaust);
        void onSave(WorkshopConfig draft);
        void onCancel();
        void onImmersiveRestoreRequested();
    }

    private static final int COLOR_PANEL_TOP = DesignTheme.SURFACE;
    private static final int COLOR_PANEL_DOCK = DesignTheme.SCRIM;
    private static final int COLOR_CARD = DesignTheme.SURFACE_RAISED;
    private static final int COLOR_CARD_SELECTED = DesignTheme.SURFACE_PRESSED;
    private static final int COLOR_BORDER = DesignTheme.BORDER;
    private static final int COLOR_ACCENT = DesignTheme.CYAN_MUTED;
    private static final int COLOR_CYAN = DesignTheme.CYAN;
    private static final int COLOR_MAGENTA = DesignTheme.DANGER;
    private static final int COLOR_AMBER = DesignTheme.AMBER;
    private static final int COLOR_WHITE = DesignTheme.TEXT_PRIMARY;
    private static final int COLOR_GREY = DesignTheme.TEXT_SECONDARY;

    private static final String[] TAB_LABELS = {
            "车型", "车色", "车衣", "尾翼", "轮毂", "灯光", "车牌"
    };

    private final Listener listener;
    private final boolean compact;
    private final TextView summaryView;
    private final Button[] tabButtons = new Button[TAB_LABELS.length];
    private final LinearLayout optionStrip;
    private final HorizontalScrollView optionScroll;

    // Preview-only interactive buttons (never persisted)
    private final Button doorsBtn;
    private final Button hoodBtn;
    private final Button trunkBtn;
    private final Button lightsBtn;
    private final Button zoomInBtn;
    private final Button zoomOutBtn;

    private WorkshopConfig draft = new WorkshopConfig();
    private int activeTab;
    private boolean doorsOpen;
    private boolean hoodOpen;
    private boolean trunkOpen;
    private boolean lightsOn = true;

    private float lastTouchX;
    private float lastTouchY;
    private float lastPinchDist;
    private boolean dragging;
    private boolean pinching;
    private AlertDialog plateDialog;

    WorkshopOverlay(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        setOrientation(VERTICAL);
        setLayoutParams(new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        setVisibility(GONE);

        final DisplayMetrics dm = getResources().getDisplayMetrics();
        final float density = Math.max(0.5f, dm.density);
        final int wDp = Math.round(Math.max(dm.widthPixels, dm.heightPixels) / density);
        final int hDp = Math.round(Math.min(dm.widthPixels, dm.heightPixels) / density);
        compact = wDp <= 700 || hDp <= 380;

        // ---- 1. Top bar (返回 | 汽车工坊 + 摘要 | 保存改装) ----
        final LinearLayout topBar = new LinearLayout(context);
        topBar.setOrientation(HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setBackgroundColor(COLOR_PANEL_TOP);
        topBar.setPadding(dpi(12), dpi(compact ? 4 : 6), dpi(12), dpi(compact ? 4 : 6));

        final Button backBtn = makeActionButton("返回", false, v -> {
            dismissPlateDialog();
            listener.onCancel();
        });
        topBar.addView(backBtn, new LayoutParams(dpi(compact ? 78 : 88), dpi(48)));

        final LinearLayout titleWrap = new LinearLayout(context);
        titleWrap.setOrientation(HORIZONTAL);
        titleWrap.setGravity(Gravity.CENTER);
        titleWrap.setPadding(dpi(8), 0, dpi(8), 0);

        final TextView titleView = makeText("汽车工坊", compact ? 15f : 17f, COLOR_WHITE);
        titleView.setSingleLine(true);
        titleWrap.addView(titleView);

        summaryView = makeText("", compact ? 11f : 12f, COLOR_CYAN);
        summaryView.setMaxLines(2);
        summaryView.setEllipsize(TextUtils.TruncateAt.END);
        final LayoutParams sumLp = new LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sumLp.leftMargin = dpi(10);
        titleWrap.addView(summaryView, sumLp);

        topBar.addView(titleWrap, new LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        final Button saveBtn = makeActionButton("保存改装", true, v -> {
            dismissPlateDialog();
            listener.onSave(draft.copy());
        });
        topBar.addView(saveBtn, new LayoutParams(dpi(compact ? 108 : 120), dpi(48)));

        addView(topBar, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // ---- 2. Center 3D touch-drag & pinch-zoom showcase area + interactive tool pills ----
        final FrameLayout dragArea = new FrameLayout(context);
        dragArea.setClickable(true);
        dragArea.setContentDescription("单指拖动旋转，双指捏合缩放预览车辆");
        dragArea.setOnTouchListener((v, event) -> handlePreviewTouch(v, event));

        // Left-side compact zoom rail (放大 / 缩小, >=48dp)
        final LinearLayout zoomRail = new LinearLayout(context);
        zoomRail.setOrientation(VERTICAL);
        zoomRail.setGravity(Gravity.CENTER_HORIZONTAL);
        zoomInBtn = makeInteractButton("＋ 放大", false, v -> listener.onZoom(-0.75f));
        zoomOutBtn = makeInteractButton("－ 缩小", false, v -> listener.onZoom(0.75f));
        final int zoomW = dpi(compact ? 74 : 82);
        final int pillH = dpi(48);
        zoomRail.addView(zoomInBtn, new LayoutParams(zoomW, pillH));
        final LayoutParams zoLp = new LayoutParams(zoomW, pillH);
        zoLp.topMargin = dpi(6);
        zoomRail.addView(zoomOutBtn, zoLp);

        final FrameLayout.LayoutParams zoomRailLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.START | Gravity.CENTER_VERTICAL);
        zoomRailLp.leftMargin = dpi(10);
        dragArea.addView(zoomRail, zoomRailLp);

        // Right-side interactive panel toggle strip (2x2 grid so it stays compact vertically & never blocks bottom dock)
        final LinearLayout interactWrap = new LinearLayout(context);
        interactWrap.setOrientation(VERTICAL);
        interactWrap.setGravity(Gravity.END);

        final LinearLayout row1 = new LinearLayout(context);
        row1.setOrientation(HORIZONTAL);
        final LinearLayout row2 = new LinearLayout(context);
        row2.setOrientation(HORIZONTAL);

        final int iBtnW = dpi(compact ? 82 : 92);
        doorsBtn = makeInteractButton("车门", false, v -> {
            if (!WorkshopConfig.supportsDoors(draft.bodyModel)) return;
            doorsOpen = !doorsOpen;
            pushInteractState();
        });
        hoodBtn = makeInteractButton("引擎盖", false, v -> {
            if (!WorkshopConfig.supportsHood(draft.bodyModel)) return;
            hoodOpen = !hoodOpen;
            pushInteractState();
        });
        trunkBtn = makeInteractButton("后备箱", false, v -> {
            if (!WorkshopConfig.supportsTrunk(draft.bodyModel)) return;
            trunkOpen = !trunkOpen;
            pushInteractState();
        });
        lightsBtn = makeInteractButton("车灯", true, v -> {
            lightsOn = !lightsOn;
            pushInteractState();
        });

        row1.addView(doorsBtn, new LayoutParams(iBtnW, pillH));
        final LayoutParams r1b = new LayoutParams(iBtnW, pillH);
        r1b.leftMargin = dpi(6);
        row1.addView(hoodBtn, r1b);

        row2.addView(trunkBtn, new LayoutParams(iBtnW, pillH));
        final LayoutParams r2b = new LayoutParams(iBtnW, pillH);
        r2b.leftMargin = dpi(6);
        row2.addView(lightsBtn, r2b);

        interactWrap.addView(row1);
        final LayoutParams row2Lp = new LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        row2Lp.topMargin = dpi(6);
        interactWrap.addView(row2, row2Lp);

        final FrameLayout.LayoutParams interLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.END | Gravity.CENTER_VERTICAL);
        interLp.rightMargin = dpi(10);
        dragArea.addView(interactWrap, interLp);

        final TextView dragHint = makeText("单指 360° 旋转 · 双指捏合缩放", 10f, DesignTheme.TEXT_SECONDARY);
        dragHint.setSingleLine(true);
        dragHint.setPadding(dpi(9), dpi(4), dpi(9), dpi(4));
        final GradientDrawable hintBg = new GradientDrawable();
        hintBg.setColor(DesignTheme.SURFACE);
        hintBg.setCornerRadius(dp(10f));
        hintBg.setStroke(Math.max(1, dpi(1)), DesignTheme.BORDER);
        dragHint.setBackground(hintBg);
        final FrameLayout.LayoutParams hintLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        hintLp.bottomMargin = dpi(6);
        dragArea.addView(dragHint, hintLp);

        addView(dragArea, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // ---- 3. Bottom dock (7 category tabs + horizontal option strip) ----
        final LinearLayout dock = new LinearLayout(context);
        dock.setOrientation(VERTICAL);
        dock.setBackgroundColor(COLOR_PANEL_DOCK);
        dock.setClickable(true);

        final View divider = new View(context);
        divider.setBackgroundColor(COLOR_CYAN);
        divider.setAlpha(0.45f);
        dock.addView(divider, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, dpi(1.5f))));

        final HorizontalScrollView tabScroll = new HorizontalScrollView(context);
        tabScroll.setHorizontalScrollBarEnabled(true);
        tabScroll.setFillViewport(true);
        final LinearLayout tabRow = new LinearLayout(context);
        tabRow.setOrientation(HORIZONTAL);
        tabRow.setGravity(Gravity.CENTER_VERTICAL);
        tabRow.setPadding(dpi(8), dpi(4), dpi(8), dpi(2));

        for (int i = 0; i < TAB_LABELS.length; i++) {
            final int tabIdx = i;
            final Button tab = new Button(context);
            tab.setText(TAB_LABELS[i]);
            tab.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 12.5f : 13.5f);
            tab.setTypeface(Typeface.create(Typeface.DEFAULT_BOLD, Typeface.BOLD));
            tab.setAllCaps(false);
            tab.setSingleLine(true);
            tab.setGravity(Gravity.CENTER);
            tab.setMinHeight(dpi(48));
            tab.setMinimumHeight(dpi(48));
            tab.setMinWidth(dpi(compact ? 64 : 74));
            tab.setMinimumWidth(dpi(compact ? 64 : 74));
            tab.setPadding(dpi(12), dpi(4), dpi(12), dpi(4));
            bindAction(tab, v -> selectTab(tabIdx));
            tabButtons[i] = tab;

            final LayoutParams tLp = new LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, dpi(48));
            if (i > 0) tLp.leftMargin = dpi(6);
            tabRow.addView(tab, tLp);
        }
        tabScroll.addView(tabRow, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        dock.addView(tabScroll, new LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        optionScroll = new HorizontalScrollView(context);
        optionScroll.setHorizontalScrollBarEnabled(true);
        optionStrip = new LinearLayout(context);
        optionStrip.setOrientation(HORIZONTAL);
        optionStrip.setGravity(Gravity.CENTER_VERTICAL);
        optionStrip.setPadding(dpi(10), dpi(4), dpi(10), dpi(compact ? 6 : 10));
        optionScroll.addView(optionStrip, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        dock.addView(optionScroll, new LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        addView(dock, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    void open(WorkshopConfig savedConfig) {
        draft = savedConfig.copy();
        draft.sanitize();
        activeTab = 0;
        doorsOpen = false;
        hoodOpen = false;
        trunkOpen = false;
        lightsOn = true;
        refreshSummary();
        refreshTabStyles();
        refreshInteractButtons();
        rebuildOptions();
        optionScroll.scrollTo(0, 0);
        animate().cancel();
        setAlpha(0f);
        setVisibility(VISIBLE);
        animate().alpha(1f).setDuration(200L).start();
        listener.onInteractChanged(false, false, false, true);
        listener.onTabFocused(activeTab, false);
    }

    void close() {
        dismissPlateDialog();
        doorsOpen = false;
        hoodOpen = false;
        trunkOpen = false;
        lightsOn = true;
        dragging = pinching = false;
        animate().cancel();
        setVisibility(GONE);
    }

    boolean isOpen() {
        return getVisibility() == VISIBLE;
    }

    private void pushInteractState() {
        refreshInteractButtons();
        listener.onInteractChanged(doorsOpen, hoodOpen, trunkOpen, lightsOn);
    }

    private void refreshInteractButtons() {
        final int body = draft.bodyModel;
        styleInteractToggle(doorsBtn, doorsOpen ? "关车门" : "开车门", doorsOpen, WorkshopConfig.supportsDoors(body));
        final String hName = WorkshopConfig.hoodLabel(body);
        styleInteractToggle(hoodBtn, (hoodOpen ? "关" : "开") + hName, hoodOpen, WorkshopConfig.supportsHood(body));
        final String tName = WorkshopConfig.trunkLabel(body);
        styleInteractToggle(trunkBtn, (trunkOpen ? "关" : "开") + tName, trunkOpen, WorkshopConfig.supportsTrunk(body));
        styleInteractToggle(lightsBtn, lightsOn ? "车灯：开" : "车灯：关", lightsOn, true);
    }

    private void styleInteractToggle(Button b, String label, boolean active, boolean supported) {
        b.setText(label);
        b.setEnabled(supported);
        b.setAlpha(supported ? 1f : 0.38f);
        b.setTextColor(!supported ? COLOR_GREY : (active ? COLOR_WHITE : DesignTheme.TEXT_SECONDARY));
        final GradientDrawable bg = new GradientDrawable();
        bg.setCornerRadius(dp(10f));
        if (!supported) {
            bg.setColor(DesignTheme.SURFACE);
            bg.setStroke(Math.max(1, dpi(1)), DesignTheme.BORDER);
        } else if (active) {
            bg.setColor(DesignTheme.SURFACE_PRESSED);
            bg.setStroke(Math.max(1, dpi(1.8f)), COLOR_CYAN);
        } else {
            bg.setColor(DesignTheme.SURFACE);
            bg.setStroke(Math.max(1, dpi(1.2f)), COLOR_BORDER);
        }
        b.setSelected(active);
        b.setBackground(new android.graphics.drawable.RippleDrawable(
                android.content.res.ColorStateList.valueOf(0x55FFFFFF), bg, null));
    }

    private boolean handlePreviewTouch(View v, MotionEvent event) {
        final int action = event.getActionMasked();
        switch (action) {
            case MotionEvent.ACTION_DOWN -> {
                listener.onFeedback();
                lastTouchX = event.getX();
                lastTouchY = event.getY();
                dragging = true;
                pinching = false;
                return true;
            }
            case MotionEvent.ACTION_POINTER_DOWN -> {
                if (event.getPointerCount() >= 2) {
                    lastPinchDist = pointerDist(event);
                    pinching = true;
                    dragging = false;
                }
                return true;
            }
            case MotionEvent.ACTION_MOVE -> {
                if (pinching && event.getPointerCount() >= 2) {
                    final float dist = pointerDist(event);
                    if (lastPinchDist > 10f && dist > 10f) {
                        final float deltaPx = dist - lastPinchDist;
                        final float minDim = Math.max(1f, Math.min(v.getWidth(), v.getHeight()));
                        listener.onZoom(-deltaPx / minDim * 5.2f);
                    }
                    lastPinchDist = dist;
                    return true;
                }
                if (!dragging || event.getPointerCount() != 1) return false;
                final float x = event.getX();
                final float y = event.getY();
                final float dx = x - lastTouchX;
                final float dy = y - lastTouchY;
                lastTouchX = x;
                lastTouchY = y;
                final float w = Math.max(1f, v.getWidth());
                final float h = Math.max(1f, v.getHeight());
                listener.onOrbitDrag(-dx / w * 4.6f, dy / h * 2.1f);
                return true;
            }
            case MotionEvent.ACTION_POINTER_UP -> {
                if (event.getPointerCount() <= 2) {
                    pinching = false;
                    final int remainIdx = event.getActionIndex() == 0 ? 1 : 0;
                    if (remainIdx < event.getPointerCount()) {
                        lastTouchX = event.getX(remainIdx);
                        lastTouchY = event.getY(remainIdx);
                        dragging = true;
                    }
                } else {
                    int first = event.getActionIndex() == 0 ? 1 : 0;
                    int second = event.getActionIndex() <= 1 ? 2 : 1;
                    lastPinchDist = (float) Math.hypot(event.getX(first) - event.getX(second),
                            event.getY(first) - event.getY(second));
                }
                return true;
            }
            case MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                dragging = false;
                pinching = false;
                return true;
            }
            default -> {
                return false;
            }
        }
    }

    private static float pointerDist(MotionEvent event) {
        final float dx = event.getX(0) - event.getX(1);
        final float dy = event.getY(0) - event.getY(1);
        return (float) Math.hypot(dx, dy);
    }

    private void selectTab(int idx) {
        if (idx < 0 || idx >= TAB_LABELS.length || idx == activeTab) return;
        activeTab = idx;
        refreshTabStyles();
        rebuildOptions();
        optionScroll.scrollTo(0, 0);
        listener.onTabFocused(activeTab, activeTab == 5);
    }

    private void refreshSummary() {
        summaryView.setText(draft.summaryLine());
    }

    private void refreshTabStyles() {
        for (int i = 0; i < tabButtons.length; i++) {
            final boolean sel = (i == activeTab);
            final Button b = tabButtons[i];
            b.setSelected(sel);
            b.setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
            final GradientDrawable bg = new GradientDrawable();
            bg.setColor(sel ? COLOR_ACCENT : COLOR_CARD);
            bg.setCornerRadius(dp(8f));
            bg.setStroke(Math.max(1, dpi(sel ? 1.8f : 1f)), sel ? COLOR_CYAN : COLOR_BORDER);
            b.setBackground(new android.graphics.drawable.RippleDrawable(
                    android.content.res.ColorStateList.valueOf(0x55FFFFFF), bg, null));
        }
    }

    private void notifyDraftChanged(boolean plateChanged) {
        draft.sanitize();
        refreshSummary();
        refreshInteractButtons();
        rebuildOptions();
        listener.onPreviewChanged(draft, plateChanged);
        listener.onPartModified(activeTab);
    }

    private void rebuildOptions() {
        optionStrip.removeAllViews();
        switch (activeTab) {
            case 0 -> buildBodyOptions();
            case 1 -> buildPaintOptions();
            case 2 -> buildWrapOptions();
            case 3 -> buildSpoilerOptions();
            case 4 -> buildWheelOptions();
            case 5 -> buildLightOptions();
            case 6 -> buildPlateOptions();
            default -> { /* no-op */ }
        }
    }

    private void buildBodyOptions() {
        for (int i = 0; i < WorkshopConfig.BODY_NAMES.length; i++) {
            final int idx = i;
            addOptionChip(
                    WorkshopConfig.BODY_NAMES[i],
                    WorkshopConfig.BODY_SUBS[i],
                    draft.bodyModel == i,
                    -1,
                    v -> {
                        if (draft.bodyModel != idx) {
                            draft.bodyModel = idx;
                            doorsOpen = false;
                            hoodOpen = false;
                            trunkOpen = false;
                            pushInteractState();
                            notifyDraftChanged(false);
                        }
                    });
        }
    }

    private void buildPaintOptions() {
        for (int i = 0; i < WorkshopConfig.PAINT_NAMES.length; i++) {
            final int idx = i;
            addColorSwatch(
                    WorkshopConfig.PAINT_NAMES[i],
                    0xFF000000 | WorkshopConfig.PAINT_RGBS[i],
                    draft.paintIndex == i,
                    v -> {
                        draft.paintIndex = idx;
                        notifyDraftChanged(false);
                    });
        }
    }

    private void buildWrapOptions() {
        for (int i = 0; i < WorkshopConfig.WRAP_NAMES.length; i++) {
            final int idx = i;
            addOptionChip(
                    WorkshopConfig.WRAP_NAMES[i],
                    null,
                    draft.wrapStyle == i,
                    -1,
                    v -> {
                        draft.wrapStyle = idx;
                        notifyDraftChanged(false);
                    });
        }
    }

    private void buildSpoilerOptions() {
        for (int i = 0; i < WorkshopConfig.SPOILER_NAMES.length; i++) {
            final int idx = i;
            addOptionChip(
                    WorkshopConfig.SPOILER_NAMES[i],
                    null,
                    draft.spoilerStyle == i,
                    -1,
                    v -> {
                        draft.spoilerStyle = idx;
                        notifyDraftChanged(false);
                    });
        }
    }

    private void buildWheelOptions() {
        addGroupTag("样式");
        for (int i = 0; i < WorkshopConfig.WHEEL_NAMES.length; i++) {
            final int idx = i;
            addOptionChip(
                    WorkshopConfig.WHEEL_NAMES[i],
                    null,
                    draft.wheelStyle == i,
                    -1,
                    v -> {
                        draft.wheelStyle = idx;
                        notifyDraftChanged(false);
                    });
        }
        addVerticalSeparator();
        addGroupTag("配色");
        for (int i = 0; i < WorkshopConfig.WHEEL_COLOR_NAMES.length; i++) {
            final int idx = i;
            addOptionChip(
                    WorkshopConfig.WHEEL_COLOR_NAMES[i],
                    null,
                    draft.wheelColor == i,
                    0xFF000000 | WorkshopConfig.WHEEL_COLOR_RGBS[i],
                    v -> {
                        draft.wheelColor = idx;
                        notifyDraftChanged(false);
                    });
        }
    }

    private void buildLightOptions() {
        addGroupTag("底盘灯");
        for (int i = 0; i < WorkshopConfig.UNDERGLOW_NAMES.length; i++) {
            final int idx = i;
            addOptionChip(
                    WorkshopConfig.UNDERGLOW_NAMES[i],
                    null,
                    draft.underglowColor == i,
                    i == 0 ? -1 : (0xFF000000 | WorkshopConfig.UNDERGLOW_RGBS[i]),
                    v -> {
                        draft.underglowColor = idx;
                        notifyDraftChanged(false);
                    });
        }
        addVerticalSeparator();
        addGroupTag("排气焰");
        for (int i = 0; i < WorkshopConfig.EXHAUST_NAMES.length; i++) {
            final int idx = i;
            addOptionChip(
                    WorkshopConfig.EXHAUST_NAMES[i],
                    null,
                    draft.exhaustColor == i,
                    0xFF000000 | WorkshopConfig.EXHAUST_RGBS[i],
                    v -> {
                        draft.exhaustColor = idx;
                        notifyDraftChanged(false);
                    });
        }
    }

    private void buildPlateOptions() {
        final Button editBtn = makeActionButton("编辑车牌：" + draft.plateText, true, v -> showPlateEditor());
        editBtn.setSingleLine(true);
        editBtn.setEllipsize(TextUtils.TruncateAt.END);
        final LayoutParams eLp = new LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, dpi(compact ? 48 : 52));
        optionStrip.addView(editBtn, eLp);

        addVerticalSeparator();
        addGroupTag("快捷号牌");
        for (String preset : WorkshopConfig.PLATE_PRESETS) {
            final String p = preset;
            addOptionChip(
                    p,
                    null,
                    p.equals(draft.plateText),
                    -1,
                    v -> {
                        draft.plateText = p;
                        notifyDraftChanged(true);
                    });
        }
    }

    private void showPlateEditor() {
        dismissPlateDialog();
        final Context ctx = getContext();
        final LinearLayout box = new LinearLayout(ctx);
        box.setOrientation(VERTICAL);
        box.setPadding(dpi(20), dpi(12), dpi(20), dpi(6));

        final EditText input = new EditText(ctx);
        input.setSingleLine(true);
        input.setText(draft.plateText);
        input.selectAll();
        input.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
        input.setHint("如：极A·88888（最多 8 个字符）");
        input.setFilters(new InputFilter[]{new InputFilter.LengthFilter(WorkshopConfig.MAX_PLATE_LEN)});
        input.setMinHeight(dpi(48));
        box.addView(input, new LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        plateDialog = new AlertDialog.Builder(ctx)
                .setTitle("自定义车牌文字")
                .setMessage("支持中文、字母与数字，最多 8 个字符")
                .setView(box)
                .setPositiveButton("确定", (d, which) -> {
                    listener.onFeedback();
                    final String text = input.getText() != null ? input.getText().toString() : "";
                    draft.plateText = WorkshopConfig.sanitizePlateText(text);
                    notifyDraftChanged(true);
                })
                .setNegativeButton("取消", (d, which) -> listener.onFeedback())
                .setOnDismissListener(d -> {
                    plateDialog = null;
                })
                .create();
        plateDialog.show();
        input.setOnEditorActionListener((v, action, event) -> {
            if (action != android.view.inputmethod.EditorInfo.IME_ACTION_DONE || plateDialog == null) return false;
            plateDialog.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
            return true;
        });
        plateDialog.getButton(AlertDialog.BUTTON_POSITIVE).setSoundEffectsEnabled(false);
        plateDialog.getButton(AlertDialog.BUTTON_NEGATIVE).setSoundEffectsEnabled(false);
    }

    private void dismissPlateDialog() {
        if (plateDialog != null) {
            if (plateDialog.isShowing()) {
                plateDialog.dismiss();
            }
            plateDialog = null;
        }
    }

    private void addGroupTag(String text) {
        final TextView tv = makeText(text, 11f, COLOR_AMBER);
        tv.setSingleLine(true);
        final LayoutParams lp = new LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        if (optionStrip.getChildCount() > 0) lp.leftMargin = dpi(4);
        lp.rightMargin = dpi(6);
        optionStrip.addView(tv, lp);
    }

    private void bindAction(View view, OnClickListener action) {
        attachPressFeedback(view);
        view.setSoundEffectsEnabled(false);
        view.setOnClickListener(v -> {
            listener.onFeedback();
            action.onClick(v);
        });
    }

    private void addVerticalSeparator() {
        final View sep = new View(getContext());
        sep.setBackgroundColor(COLOR_BORDER);
        final LayoutParams lp = new LayoutParams(Math.max(1, dpi(1)), dpi(34));
        lp.leftMargin = dpi(10);
        lp.rightMargin = dpi(8);
        optionStrip.addView(sep, lp);
    }

    private void addColorSwatch(String name, int argb, boolean selected, OnClickListener click) {
        final Context ctx = getContext();
        final LinearLayout card = new LinearLayout(ctx);
        card.setOrientation(VERTICAL);
        card.setGravity(Gravity.CENTER);
        card.setClickable(true);
        card.setFocusable(true);
        bindAction(card, click);
        card.setMinimumWidth(dpi(compact ? 60 : 66));
        card.setMinimumHeight(dpi(compact ? 54 : 60));
        card.setPadding(dpi(7), dpi(5), dpi(7), dpi(5));
        card.setBackground(optionBackground(selected));

        final View dot = new View(ctx);
        final GradientDrawable circle = new GradientDrawable();
        circle.setShape(GradientDrawable.OVAL);
        circle.setColor(argb);
        circle.setStroke(dpi(selected ? 2 : 1), selected ? COLOR_WHITE : DesignTheme.BORDER);
        dot.setBackground(circle);
        final int dotPx = dpi(compact ? 24 : 28);
        card.addView(dot, new LayoutParams(dotPx, dotPx));

        final TextView lbl = makeText(name, compact ? 10f : 11f, selected ? COLOR_WHITE : COLOR_GREY);
        lbl.setSingleLine(true);
        lbl.setEllipsize(TextUtils.TruncateAt.END);
        final LayoutParams tLp = new LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tLp.topMargin = dpi(3);
        card.addView(lbl, tLp);

        final LayoutParams cLp = new LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        if (optionStrip.getChildCount() > 0) cLp.leftMargin = dpi(6);
        optionStrip.addView(card, cLp);
    }

    private void addOptionChip(String title, String sub, boolean selected, int dotArgb, OnClickListener click) {
        final Context ctx = getContext();
        final LinearLayout chip = new LinearLayout(ctx);
        chip.setOrientation(HORIZONTAL);
        chip.setGravity(Gravity.CENTER);
        chip.setClickable(true);
        chip.setFocusable(true);
        bindAction(chip, click);
        chip.setMinimumWidth(dpi(compact ? 64 : 74));
        chip.setMinimumHeight(dpi(compact ? 48 : 52));
        chip.setPadding(dpi(12), dpi(6), dpi(12), dpi(6));
        chip.setBackground(optionBackground(selected));

        if (dotArgb != -1) {
            final View dot = new View(ctx);
            final GradientDrawable circle = new GradientDrawable();
            circle.setShape(GradientDrawable.OVAL);
            circle.setColor(dotArgb);
            circle.setStroke(Math.max(1, dpi(1)), selected ? COLOR_WHITE : DesignTheme.BORDER);
            dot.setBackground(circle);
            final LayoutParams dLp = new LayoutParams(dpi(14), dpi(14));
            dLp.rightMargin = dpi(6);
            chip.addView(dot, dLp);
        }

        final LinearLayout textCol = new LinearLayout(ctx);
        textCol.setOrientation(VERTICAL);
        textCol.setGravity(Gravity.CENTER);

        final TextView tv = makeText(title, compact ? 12f : 13f, selected ? COLOR_WHITE : DesignTheme.TEXT_SECONDARY);
        tv.setSingleLine(true);
        textCol.addView(tv);

        if (sub != null && !sub.isEmpty()) {
            final TextView sv = makeText(sub, 10f, selected ? COLOR_CYAN : COLOR_GREY);
            sv.setSingleLine(true);
            final LayoutParams sLp = new LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            sLp.topMargin = dpi(2);
            textCol.addView(sv, sLp);
        }
        chip.addView(textCol);

        final LayoutParams cLp = new LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        if (optionStrip.getChildCount() > 0) cLp.leftMargin = dpi(6);
        optionStrip.addView(chip, cLp);
    }

    private Drawable optionBackground(boolean selected) {
        final GradientDrawable gd = new GradientDrawable();
        gd.setColor(selected ? COLOR_CARD_SELECTED : COLOR_CARD);
        gd.setCornerRadius(dp(10f));
        gd.setStroke(Math.max(1, dpi(selected ? 2f : 1f)), selected ? COLOR_CYAN : COLOR_BORDER);
        return gd;
    }

    private Button makeInteractButton(String label, boolean active, OnClickListener click) {
        final Button b = new Button(getContext());
        b.setText(label);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 11.5f : 12.5f);
        b.setTypeface(Typeface.create(Typeface.DEFAULT_BOLD, Typeface.BOLD));
        b.setAllCaps(false);
        b.setSingleLine(true);
        b.setGravity(Gravity.CENTER);
        b.setMinHeight(dpi(48));
        b.setMinimumHeight(dpi(48));
        b.setPadding(dpi(6), dpi(4), dpi(6), dpi(4));
        styleInteractToggle(b, label, active, true);
        bindAction(b, click);
        return b;
    }

    private Button makeActionButton(String label, boolean primary, OnClickListener click) {
        final Button b = new Button(getContext());
        b.setText(label);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 13f : 14f);
        b.setTextColor(COLOR_WHITE);
        b.setTypeface(Typeface.create(Typeface.DEFAULT_BOLD, Typeface.BOLD));
        b.setAllCaps(false);
        b.setSingleLine(true);
        b.setGravity(Gravity.CENTER);
        b.setMinHeight(dpi(48));
        b.setMinimumHeight(dpi(48));
        b.setPadding(dpi(12), dpi(6), dpi(12), dpi(6));

        final GradientDrawable normal = new GradientDrawable();
        normal.setColor(primary ? COLOR_ACCENT : COLOR_CARD_SELECTED);
        normal.setCornerRadius(dp(10f));
        normal.setStroke(Math.max(1, dpi(1.5f)), primary ? COLOR_CYAN : COLOR_BORDER);

        final GradientDrawable pressed = new GradientDrawable();
        pressed.setColor(primary ? DesignTheme.CYAN_MUTED : DesignTheme.SURFACE_PRESSED);
        pressed.setCornerRadius(dp(10f));
        pressed.setStroke(Math.max(1, dpi(1.5f)), COLOR_MAGENTA);

        final StateListDrawable sld = new StateListDrawable();
        sld.addState(new int[]{android.R.attr.state_pressed}, pressed);
        sld.addState(new int[]{}, normal);
        b.setBackground(sld);
        bindAction(b, click);
        return b;
    }

    private static void attachPressFeedback(View v) {
        v.setOnTouchListener((view, ev) -> {
            final int a = ev.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) {
                view.animate().scaleX(0.95f).scaleY(0.95f).setDuration(75L).start();
            } else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) {
                view.animate().scaleX(1f).scaleY(1f).setDuration(110L).start();
            }
            return false;
        });
    }

    private TextView makeText(String text, float sp, int color) {
        final TextView tv = new TextView(getContext());
        tv.setText(text);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        tv.setTextColor(color);
        tv.setTypeface(Typeface.create(Typeface.DEFAULT_BOLD, Typeface.BOLD));
        tv.setAllCaps(false);
        tv.setIncludeFontPadding(false);
        return tv;
    }

    private float dp(float v) {
        return v * getResources().getDisplayMetrics().density;
    }

    private int dpi(float v) {
        return Math.round(dp(v));
    }
}
