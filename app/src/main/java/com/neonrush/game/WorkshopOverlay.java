package com.neonrush.game;

import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Color;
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
 * 汽车工坊全屏覆盖层（夜色霓虹风格，与主菜单统一）：
 * 顶部栏（返回 / 标题与当前方案 / 保存改装）、中部 3D 触摸拖动预览区、
 * 底部 7 分类页签与横向选项卡（支持横屏小屏与大字体，所有按钮 ≥48dp）。
 */
final class WorkshopOverlay extends LinearLayout {

    interface Listener {
        void onPreviewChanged(WorkshopConfig draft, boolean plateChanged);
        void onOrbitDrag(float dxRad, float dyRad);
        void onTabFocused(int tabIndex, boolean showExhaust);
        void onSave(WorkshopConfig draft);
        void onCancel();
        void onImmersiveRestoreRequested();
    }

    private static final int COLOR_PANEL_TOP = 0xCC0A111C;
    private static final int COLOR_PANEL_DOCK = 0xE609101B;
    private static final int COLOR_CARD = 0xD8121D2B;
    private static final int COLOR_CARD_SELECTED = 0xFF16324B;
    private static final int COLOR_BORDER = 0xFF344B60;
    private static final int COLOR_ACCENT = 0xFF208EF5;
    private static final int COLOR_CYAN = 0xFF38D6FF;
    private static final int COLOR_AMBER = 0xFFFFB000;
    private static final int COLOR_WHITE = 0xFFF2F4F7;
    private static final int COLOR_GREY = 0xFF9AA3AD;

    private static final String[] TAB_LABELS = {
            "车型", "车色", "车衣", "尾翼", "轮毂", "灯光", "车牌"
    };

    private final Listener listener;
    private final boolean compact;
    private final TextView summaryView;
    private final Button[] tabButtons = new Button[TAB_LABELS.length];
    private final LinearLayout optionStrip;
    private final HorizontalScrollView optionScroll;

    private WorkshopConfig draft = new WorkshopConfig();
    private int activeTab;
    private float lastTouchX;
    private float lastTouchY;
    private boolean dragging;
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
        summaryView.setSingleLine(true);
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

        // ---- 2. Center 3D touch-drag showcase area ----
        final FrameLayout dragArea = new FrameLayout(context);
        dragArea.setClickable(true);
        dragArea.setContentDescription("拖动旋转预览车辆");
        dragArea.setOnTouchListener((v, event) -> handlePreviewTouch(v, event));

        final TextView dragHint = makeText("拖动旋转 360° 预览", 10f, 0xCCDFE8F4);
        dragHint.setSingleLine(true);
        dragHint.setPadding(dpi(9), dpi(4), dpi(9), dpi(4));
        final GradientDrawable hintBg = new GradientDrawable();
        hintBg.setColor(0x80080D15);
        hintBg.setCornerRadius(dp(10f));
        hintBg.setStroke(Math.max(1, dpi(1)), 0x55344B60);
        dragHint.setBackground(hintBg);
        final FrameLayout.LayoutParams hintLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.END);
        hintLp.rightMargin = dpi(12);
        hintLp.bottomMargin = dpi(6);
        dragArea.addView(dragHint, hintLp);

        addView(dragArea, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // ---- 3. Bottom dock (7 category tabs + horizontal option strip) ----
        final LinearLayout dock = new LinearLayout(context);
        dock.setOrientation(VERTICAL);
        dock.setBackgroundColor(COLOR_PANEL_DOCK);
        dock.setClickable(true); // prevent stray taps from falling through to GL

        // Subtle cyan/blue divider line at top of dock
        final View divider = new View(context);
        divider.setBackgroundColor(COLOR_BORDER);
        dock.addView(divider, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, dpi(1))));

        // Category tabs row
        final HorizontalScrollView tabScroll = new HorizontalScrollView(context);
        tabScroll.setHorizontalScrollBarEnabled(false);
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
            tab.setOnClickListener(v -> selectTab(tabIdx));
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

        // Option strip row
        optionScroll = new HorizontalScrollView(context);
        optionScroll.setHorizontalScrollBarEnabled(false);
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
        refreshSummary();
        refreshTabStyles();
        rebuildOptions();
        setVisibility(VISIBLE);
        listener.onTabFocused(activeTab, false);
    }

    void close() {
        dismissPlateDialog();
        setVisibility(GONE);
    }

    boolean isOpen() {
        return getVisibility() == VISIBLE;
    }

    private boolean handlePreviewTouch(View v, MotionEvent event) {
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN -> {
                lastTouchX = event.getX();
                lastTouchY = event.getY();
                dragging = true;
                return true;
            }
            case MotionEvent.ACTION_MOVE -> {
                if (!dragging) return false;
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
            case MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                dragging = false;
                return true;
            }
            default -> {
                return false;
            }
        }
    }

    private void selectTab(int idx) {
        if (idx < 0 || idx >= TAB_LABELS.length) return;
        activeTab = idx;
        refreshTabStyles();
        rebuildOptions();
        optionScroll.scrollTo(0, 0);
        listener.onTabFocused(activeTab, activeTab == 5);
    }

    private void refreshSummary() {
        summaryView.setText("· " + draft.summaryLine());
    }

    private void refreshTabStyles() {
        for (int i = 0; i < tabButtons.length; i++) {
            final boolean sel = (i == activeTab);
            final Button b = tabButtons[i];
            b.setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
            final GradientDrawable bg = new GradientDrawable();
            bg.setColor(sel ? COLOR_ACCENT : COLOR_CARD);
            bg.setCornerRadius(dp(6f));
            bg.setStroke(Math.max(1, dpi(sel ? 1.5f : 1f)), sel ? COLOR_CYAN : COLOR_BORDER);
            b.setBackground(bg);
        }
    }

    private void notifyDraftChanged(boolean plateChanged) {
        draft.sanitize();
        refreshSummary();
        rebuildOptions();
        listener.onPreviewChanged(draft, plateChanged);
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
                        draft.bodyModel = idx;
                        notifyDraftChanged(false);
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
        // 当前车牌显示与编辑按钮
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
        input.setSelection(input.getText().length());
        input.setHint("如：极A·88888（最多 8 字）");
        input.setFilters(new InputFilter[]{new InputFilter.LengthFilter(WorkshopConfig.MAX_PLATE_LEN)});
        input.setMinHeight(dpi(48));
        box.addView(input, new LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        plateDialog = new AlertDialog.Builder(ctx)
                .setTitle("自定义车牌文字")
                .setMessage("支持中文、字母与数字，最多 8 个字符")
                .setView(box)
                .setPositiveButton("确定", (d, which) -> {
                    final String text = input.getText() != null ? input.getText().toString() : "";
                    draft.plateText = WorkshopConfig.sanitizePlateText(text);
                    notifyDraftChanged(true);
                    listener.onImmersiveRestoreRequested();
                })
                .setNegativeButton("取消", (d, which) -> listener.onImmersiveRestoreRequested())
                .setOnDismissListener(d -> {
                    plateDialog = null;
                    listener.onImmersiveRestoreRequested();
                })
                .create();
        plateDialog.show();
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
        card.setOnClickListener(click);
        card.setMinimumWidth(dpi(compact ? 60 : 66));
        card.setMinimumHeight(dpi(compact ? 54 : 60));
        card.setPadding(dpi(7), dpi(5), dpi(7), dpi(5));
        card.setBackground(optionBackground(selected));

        final View dot = new View(ctx);
        final GradientDrawable circle = new GradientDrawable();
        circle.setShape(GradientDrawable.OVAL);
        circle.setColor(argb);
        circle.setStroke(dpi(selected ? 2 : 1), selected ? COLOR_WHITE : 0x88CFD8E3);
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
        chip.setOnClickListener(click);
        chip.setMinimumWidth(dpi(compact ? 64 : 74));
        chip.setMinimumHeight(dpi(compact ? 48 : 52));
        chip.setPadding(dpi(12), dpi(6), dpi(12), dpi(6));
        chip.setBackground(optionBackground(selected));

        if (dotArgb != -1) {
            final View dot = new View(ctx);
            final GradientDrawable circle = new GradientDrawable();
            circle.setShape(GradientDrawable.OVAL);
            circle.setColor(dotArgb);
            circle.setStroke(Math.max(1, dpi(1)), selected ? COLOR_WHITE : 0x88CFD8E3);
            dot.setBackground(circle);
            final LayoutParams dLp = new LayoutParams(dpi(14), dpi(14));
            dLp.rightMargin = dpi(6);
            chip.addView(dot, dLp);
        }

        final LinearLayout textCol = new LinearLayout(ctx);
        textCol.setOrientation(VERTICAL);
        textCol.setGravity(Gravity.CENTER);

        final TextView tv = makeText(title, compact ? 12f : 13f, selected ? COLOR_WHITE : 0xFFD0D8E2);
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
        gd.setCornerRadius(dp(8f));
        gd.setStroke(Math.max(1, dpi(selected ? 2f : 1f)), selected ? COLOR_CYAN : COLOR_BORDER);
        return gd;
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
        normal.setCornerRadius(dp(6f));
        normal.setStroke(Math.max(1, dpi(1)), primary ? COLOR_CYAN : COLOR_BORDER);

        final GradientDrawable pressed = new GradientDrawable();
        pressed.setColor(primary ? 0xFF1A73D8 : 0xFF23394D);
        pressed.setCornerRadius(dp(6f));
        pressed.setStroke(Math.max(1, dpi(1)), COLOR_WHITE);

        final StateListDrawable sld = new StateListDrawable();
        sld.addState(new int[]{android.R.attr.state_pressed}, pressed);
        sld.addState(new int[]{}, normal);
        b.setBackground(sld);
        b.setOnClickListener(click);
        return b;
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
