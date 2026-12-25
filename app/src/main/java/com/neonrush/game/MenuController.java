package com.neonrush.game;

import android.content.Context;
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
import android.graphics.drawable.GradientDrawable;
import android.text.TextUtils;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.IOException;
import java.io.InputStream;

import static com.neonrush.game.MainActivity.*;

final class MenuController {
    private final MainActivity host;

    MenuController(MainActivity host) {
        this.host = host;
    }

    private ImageView menuBgView;
    private View menuScrimView;
    private Bitmap menuBgBitmap;
    private float menuDragLastX;
    private float menuDragLastY;
    private boolean menuDragging;
    TextView carNameView;
    TextView carDetailView;
    private Button carPrevButton;
    private Button carNextButton;
    private final RowView[] modeRows = new RowView[MODE_TITLES.length];
    private TextView modeSubView;
    private TextView menuVehicleBadge;
    private final TrackCardView[] trackCards = new TrackCardView[TRACK_TITLES.length];
    private final Bitmap[] trackCardBitmaps = new Bitmap[TRACK_TITLES.length];
    private TextView menuBestView;
    private TextView menuVersionView;
    Button soundButton;

    private final java.util.concurrent.ExecutorService images = java.util.concurrent.Executors.newSingleThreadExecutor();
    private boolean backgroundRequested;
    private int backdropTier = -1;
    FrameLayout menuOverlay;
    // ---- immersive live 3D split menu (Left ~60% Live Car | Right ~40% Vertical Menu) ----
    FrameLayout buildMenuOverlay() {
        final DisplayMetrics dm = host.getResources().getDisplayMetrics();
        final int landPxW = Math.max(dm.widthPixels, dm.heightPixels);
        final int landPxH = Math.min(dm.widthPixels, dm.heightPixels);
        final float density = Math.max(0.5f, dm.density);
        final int screenWDp = Math.round(landPxW / density);
        final int screenHDp = Math.round(landPxH / density);
        final boolean compact = screenWDp <= 740 || screenHDp <= 390;

        menuOverlay = host.createOverlay(Color.TRANSPARENT);
        menuBgView = new ImageView(host);
        menuBgView.setScaleType(ImageView.ScaleType.CENTER_CROP);
        menuOverlay.addView(menuBgView, new FrameLayout.LayoutParams(-1, -1));

        menuScrimView = new View(host);
        menuOverlay.addView(menuScrimView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        updateMenuBackdropForQuality();

        final LinearLayout root = new LinearLayout(host);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(
                host.dpi(compact ? 10 : 16),
                host.dpi(compact ? 6 : 10),
                host.dpi(compact ? 10 : 16),
                host.dpi(compact ? 6 : 10));

        // ---- 1. Top title bar: Brand + Version | Best Lap + Sound / Settings / Update (>=48dp) ----
        final LinearLayout topBar = new LinearLayout(host);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        final GradientDrawable topBarBg = new GradientDrawable();
        topBarBg.setColor(DesignTheme.SURFACE);
        topBarBg.setCornerRadius(host.dp(12f));
        topBarBg.setStroke(Math.max(1, host.dpi(1)), DesignTheme.BORDER_SUBTLE);
        topBar.setBackground(topBarBg);
        topBar.setPadding(host.dpi(compact ? 10 : 14), host.dpi(compact ? 3 : 4), host.dpi(compact ? 8 : 10), host.dpi(compact ? 3 : 4));

        final LinearLayout brandCol = new LinearLayout(host);
        brandCol.setOrientation(LinearLayout.VERTICAL);
        final LinearLayout brandRow = new LinearLayout(host);
        brandRow.setOrientation(LinearLayout.HORIZONTAL);
        brandRow.setGravity(Gravity.CENTER_VERTICAL);

        final TextView title = host.makeText("极夜狂飙", compact ? 19f : 23f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        title.setSingleLine(true);
        title.setShadowLayer(host.dp(4f), 0f, host.dp(1f), DesignTheme.withAlpha(DesignTheme.CYAN, 150));
        brandRow.addView(title);

        final View accentPill = new View(host);
        final GradientDrawable pillBg = new GradientDrawable();
        pillBg.setColor(COLOR_CYAN);
        pillBg.setCornerRadius(host.dp(2f));
        accentPill.setBackground(pillBg);
        final LinearLayout.LayoutParams apLp = new LinearLayout.LayoutParams(host.dpi(3.5f), host.dpi(16));
        apLp.leftMargin = host.dpi(8);
        apLp.rightMargin = host.dpi(7);
        brandRow.addView(accentPill, apLp);

        final TextView subtitle = host.makeText("实景展厅 · 极夜改装", compact ? 10f : 11.5f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        subtitle.setSingleLine(true);
        subtitle.setEllipsize(TextUtils.TruncateAt.END);
        brandRow.addView(subtitle, new LinearLayout.LayoutParams(0, -2, 1f));
        brandCol.addView(brandRow);

        menuVersionView = host.makeText("当前版本 " + host.update.updateManager.getCurrentVersionName(),
                9.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        menuVersionView.setSingleLine(true);
        brandCol.addView(menuVersionView, host.wrapLp(1));

        topBar.addView(brandCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        menuBestView = host.makeText("最佳圈速  --:--.---", compact ? 10.5f : 12f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        menuBestView.setMaxLines(2);
        menuBestView.setEllipsize(TextUtils.TruncateAt.END);
        menuBestView.setPadding(host.dpi(8), host.dpi(5), host.dpi(8), host.dpi(5));
        menuBestView.setBackground(host.buttonBackground(false));
        menuBestView.setMinHeight(host.dpi(48));
        menuBestView.setMaxWidth(host.dpi(compact ? 138 : 190));
        menuBestView.setGravity(Gravity.CENTER);
        menuBestView.setFocusable(true);
        host.bindAction(menuBestView, v -> host.showRecords());
        topBar.addView(menuBestView, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        final int utilH = host.dpi(48);
        final int utilGap = host.dpi(5);

        soundButton = host.makeButton(host.soundEnabled ? "音效：开启" : "音效：关闭", false, v -> host.toggleSound());
        soundButton.setMinWidth(0);
        soundButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 11f : 12f);
        soundButton.setSingleLine(true);
        soundButton.setMinHeight(utilH);
        soundButton.setMinimumHeight(utilH);
        soundButton.setPadding(host.dpi(compact ? 8 : 10), host.dpi(4), host.dpi(compact ? 8 : 10), host.dpi(4));
        final LinearLayout.LayoutParams soundLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, utilH);
        soundLp.leftMargin = host.dpi(6);
        topBar.addView(soundButton, soundLp);

        final Button settingsBtn = host.makeButton("设置", false, v -> host.settings.openSettingsOverlay());
        settingsBtn.setMinWidth(0);
        settingsBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 11.5f : 12.5f);
        settingsBtn.setSingleLine(true);
        settingsBtn.setMinHeight(utilH);
        settingsBtn.setMinimumHeight(utilH);
        settingsBtn.setPadding(host.dpi(compact ? 10 : 12), host.dpi(4), host.dpi(compact ? 10 : 12), host.dpi(4));
        final LinearLayout.LayoutParams setLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, utilH);
        setLp.leftMargin = utilGap;
        topBar.addView(settingsBtn, setLp);

        host.update.updateButton = host.makeButton("检查更新", false, v -> host.update.onManualCheckUpdateClicked());
        host.update.updateButton.setMinWidth(0);
        host.update.updateButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 11f : 12f);
        host.update.updateButton.setSingleLine(true);
        host.update.updateButton.setMinHeight(utilH);
        host.update.updateButton.setMinimumHeight(utilH);
        host.update.updateButton.setPadding(host.dpi(compact ? 8 : 10), host.dpi(4), host.dpi(compact ? 8 : 10), host.dpi(4));
        final LinearLayout.LayoutParams updateLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, utilH);
        updateLp.leftMargin = utilGap;
        topBar.addView(host.update.updateButton, updateLp);

        root.addView(topBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // ---- 2. Left (~60%) Live 3D Car Close-Up Showcase + Right (~40%) Vertical Menu ----
        final LinearLayout splitRow = new LinearLayout(host);
        splitRow.setOrientation(LinearLayout.HORIZONTAL);
        splitRow.setGravity(Gravity.CENTER_VERTICAL);
        final LinearLayout.LayoutParams splitLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        splitLp.topMargin = host.dpi(compact ? 6 : 8);

        // 2a. Left ~60% open live 3D showcase viewport (drag-orbit + minimal bottom-left vehicle pill)
        final FrameLayout leftShowcase = new FrameLayout(host);
        final View showcaseWindow = new View(host);
        showcaseWindow.setClickable(true);
        showcaseWindow.setContentDescription("拖动环绕观赏实景展厅车辆");
        showcaseWindow.setOnTouchListener((v, ev) -> {
            if (host.raceTransitionPending || host.gameSettings.qualityTier == GameSettings.QUALITY_LOW) return false;
            final int act = ev.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN) {
                host.playUiFeedback();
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

        menuVehicleBadge = host.makeText("当前展车", compact ? 10.5f : 11.5f, DesignTheme.TEXT_PRIMARY, Typeface.DEFAULT_BOLD);
        menuVehicleBadge.setSingleLine(true);
        menuVehicleBadge.setEllipsize(TextUtils.TruncateAt.END);
        menuVehicleBadge.setPadding(host.dpi(10), host.dpi(5), host.dpi(10), host.dpi(5));
        final GradientDrawable badgeBg = new GradientDrawable();
        badgeBg.setColor(DesignTheme.SURFACE);
        badgeBg.setCornerRadius(host.dp(10f));
        badgeBg.setStroke(Math.max(1, host.dpi(1)), DesignTheme.BORDER_SUBTLE);
        menuVehicleBadge.setBackground(badgeBg);
        final FrameLayout.LayoutParams vBadgeLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.START);
        vBadgeLp.leftMargin = host.dpi(2);
        vBadgeLp.bottomMargin = host.dpi(4);
        leftShowcase.addView(menuVehicleBadge, vBadgeLp);

        splitRow.addView(leftShowcase, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 0.60f));

        // 2b. Right ~40% vertical glass menu panel (ScrollView safe for compact landscape heights)
        final FrameLayout rightCard = new FrameLayout(host);
        final GradientDrawable rightBg = new GradientDrawable();
        rightBg.setColor(DesignTheme.SURFACE);
        rightBg.setCornerRadius(host.dp(14f));
        rightBg.setStroke(Math.max(1, host.dpi(1.2f)), DesignTheme.BORDER);
        rightCard.setBackground(rightBg);

        final ScrollView rightScroll = new ScrollView(host);
        rightScroll.setFillViewport(true);
        rightScroll.setVerticalScrollBarEnabled(false);

        final LinearLayout rightMenu = new LinearLayout(host);
        rightMenu.setOrientation(LinearLayout.VERTICAL);
        rightMenu.setGravity(Gravity.CENTER_VERTICAL);
        rightMenu.setPadding(
                host.dpi(compact ? 10 : 12),
                host.dpi(compact ? 8 : 10),
                host.dpi(compact ? 10 : 12),
                host.dpi(compact ? 8 : 10));

        final int secGap = host.dpi(compact ? 5 : 7);

        // (1) Race Mode vertical block: 3 horizontal >=48dp tabs + compact active description
        rightMenu.addView(makeSectionLabel("比赛模式"), host.wrapLp(0));
        final LinearLayout modeStrip = new LinearLayout(host);
        modeStrip.setOrientation(LinearLayout.HORIZONTAL);
        HorizontalScrollView modeScroll = new HorizontalScrollView(host);
        modeScroll.setFillViewport(true);
        for (int i = 0; i < MODE_TITLES.length; i++) {
            final int index = i;
            final RowView row = new RowView(host, MODE_SHORT[i], null);
            row.setContentDescription(MODE_TITLES[i]);
            host.bindAction(row, v -> selectMode(index));
            modeRows[i] = row;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(host.dpi(48), host.dpi(48), 1f);
            if (i > 0) lp.leftMargin = host.dpi(4);
            modeStrip.addView(row, lp);
        }
        final LinearLayout.LayoutParams msLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        msLp.topMargin = host.dpi(3);
        modeScroll.addView(modeStrip);
        rightMenu.addView(modeScroll, msLp);

        modeSubView = host.makeText(MODE_SUBS[0], 10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        modeSubView.setMaxLines(2);
        modeSubView.setEllipsize(TextUtils.TruncateAt.END);
        rightMenu.addView(modeSubView, host.wrapLp(2));

        // (2) Track Selector vertical block: scrollable visual cards (>=48dp)
        final TextView trackLbl = makeSectionLabel("选择赛道 · 左右滑动");
        final LinearLayout.LayoutParams tlLp = host.wrapLp(0);
        tlLp.topMargin = secGap;
        rightMenu.addView(trackLbl, tlLp);

        final LinearLayout trackStrip = new LinearLayout(host);
        trackStrip.setOrientation(LinearLayout.HORIZONTAL);
        final int cardHeightPx = host.dpi(compact ? 54 : 60);
        final int cardTargetW = Math.max(host.dpi(100), Math.round(landPxW * 0.14f));
        for (int i = 0; i < TRACK_TITLES.length; i++) {
            final int index = i;
            final TrackCardView card = new TrackCardView(host, TRACK_TITLES[i], null);
            loadImage(index, TRACK_CARD_ASSETS[i], Math.min(cardTargetW, 512),
                    Math.min(Math.max(cardHeightPx, 96), 256));
            card.setContentDescription(TRACK_TITLES[i]);
            host.bindAction(card, v -> selectTrack(index));
            trackCards[i] = card;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(cardTargetW, cardHeightPx);
            if (i > 0) lp.leftMargin = host.dpi(4);
            trackStrip.addView(card, lp);
        }
        final LinearLayout.LayoutParams tsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tsLp.topMargin = host.dpi(3);
        HorizontalScrollView trackScroll = new HorizontalScrollView(host);
        trackScroll.addView(trackStrip);
        rightMenu.addView(trackScroll, tsLp);

        // (3) Performance Car Spec Selector (>=48dp arrows)
        final TextView carLbl = makeSectionLabel("性能方案");
        final LinearLayout.LayoutParams clLp = host.wrapLp(0);
        clLp.topMargin = secGap;
        rightMenu.addView(carLbl, clLp);

        final LinearLayout selector = new LinearLayout(host);
        selector.setOrientation(LinearLayout.HORIZONTAL);
        selector.setGravity(Gravity.CENTER_VERTICAL);
        final GradientDrawable carPanelBg = new GradientDrawable();
        carPanelBg.setColor(DesignTheme.SURFACE_RAISED);
        carPanelBg.setCornerRadius(host.dp(9f));
        carPanelBg.setStroke(Math.max(1, host.dpi(1)), COLOR_BORDER);
        selector.setBackground(carPanelBg);
        selector.setPadding(host.dpi(3), host.dpi(2), host.dpi(3), host.dpi(2));

        final int arrowBtnW = host.dpi(48);

        carPrevButton = host.makeButton("\u25C0", false, v -> host.selectCar(host.selectedCar - 1));
        carPrevButton.setContentDescription("上一个性能方案");
        carPrevButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17f);
        carPrevButton.setPadding(0, 0, 0, 0);
        carPrevButton.setMinWidth(arrowBtnW);
        carPrevButton.setMinimumWidth(arrowBtnW);
        carPrevButton.setMinHeight(arrowBtnW);
        carPrevButton.setMinimumHeight(arrowBtnW);
        selector.addView(carPrevButton, new LinearLayout.LayoutParams(arrowBtnW, arrowBtnW));

        final LinearLayout carMid = new LinearLayout(host);
        carMid.setOrientation(LinearLayout.VERTICAL);
        carMid.setGravity(Gravity.CENTER);
        carNameView = host.makeText(CAR_NAMES[0], compact ? 12.5f : 13.5f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        carNameView.setMaxLines(2);
        carNameView.setEllipsize(TextUtils.TruncateAt.END);
        carNameView.setGravity(Gravity.CENTER);
        carMid.addView(carNameView);

        carDetailView = host.makeText("", 9.5f, COLOR_GREEN, Typeface.DEFAULT_BOLD);
        carDetailView.setMaxLines(3);
        carDetailView.setEllipsize(TextUtils.TruncateAt.END);
        carDetailView.setGravity(Gravity.CENTER);
        carMid.addView(carDetailView, host.wrapLp(1));
        selector.addView(carMid, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        carNextButton = host.makeButton("\u25B6", false, v -> host.selectCar(host.selectedCar + 1));
        carNextButton.setContentDescription("下一个性能方案");
        carNextButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17f);
        carNextButton.setPadding(0, 0, 0, 0);
        carNextButton.setMinWidth(arrowBtnW);
        carNextButton.setMinimumWidth(arrowBtnW);
        carNextButton.setMinHeight(arrowBtnW);
        carNextButton.setMinimumHeight(arrowBtnW);
        selector.addView(carNextButton, new LinearLayout.LayoutParams(arrowBtnW, arrowBtnW));

        final LinearLayout.LayoutParams selectorLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        selectorLp.topMargin = host.dpi(3);
        rightMenu.addView(selector, selectorLp);

        // (4) Primary Vertical Action Stack: 开始比赛 + 汽车工坊 (>=48dp)
        final int startBtnH = host.dpi(compact ? 48 : 52);
        final Button start = host.makeButton("开始比赛", true, v -> host.startRace());
        start.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 15.5f : 17f);
        start.setSingleLine(true);
        start.setMinHeight(startBtnH);
        start.setMinimumHeight(startBtnH);
        start.setPadding(host.dpi(12), host.dpi(4), host.dpi(12), host.dpi(4));
        final LinearLayout.LayoutParams startLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, startBtnH);
        startLp.topMargin = host.dpi(compact ? 7 : 10);
        Button weather = host.makeButton("天气 · " + WEATHER[host.weather] + "  ›", false, v -> {
            host.weather = (host.weather + 1) % WEATHER.length;
            host.prefs.edit().putInt("feature_weather", host.weather).apply();
            ((Button) v).setText("天气 · " + WEATHER[host.weather] + "  ›");
        });
        rightMenu.addView(weather, new LinearLayout.LayoutParams(-1, host.dpi(48)));
        rightMenu.addView(start, startLp);

        final int wsBtnH = host.dpi(48);
        final Button workshopBtn = host.makeButton("打开汽车工坊", false, v -> host.workshop.openWorkshop());
        workshopBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, compact ? 13.5f : 14.5f);
        workshopBtn.setSingleLine(true);
        workshopBtn.setMinHeight(wsBtnH);
        workshopBtn.setMinimumHeight(wsBtnH);
        workshopBtn.setPadding(host.dpi(12), host.dpi(4), host.dpi(12), host.dpi(4));
        final LinearLayout.LayoutParams wsLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, wsBtnH);
        wsLp.topMargin = host.dpi(compact ? 5 : 7);
        rightMenu.addView(workshopBtn, wsLp);
        rightMenu.addView(host.makeButton("生涯锦标赛", false, v -> host.featurePages.career()), host.wrapLp(5));

        rightMenu.addView(host.makeButton("每日挑战", false, v -> host.featurePages.daily()), host.wrapLp(5));

        rightMenu.addView(host.makeButton("成就", false, v -> host.featurePages.achievements()), host.wrapLp(5));
        rightMenu.addView(host.makeButton("车库收藏", false, v -> host.featurePages.garage()), host.wrapLp(5));

        final TextView hint = host.makeText(
                "漂移并转向可集气 · 松开漂移键触发小喷",
                9.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        hint.setMaxLines(2);
        hint.setEllipsize(TextUtils.TruncateAt.END);
        hint.setGravity(Gravity.CENTER);
        final LinearLayout.LayoutParams hintLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        hintLp.topMargin = host.dpi(compact ? 4 : 6);
        rightMenu.addView(hint, hintLp);

        rightScroll.addView(rightMenu, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        rightCard.addView(rightScroll, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        final LinearLayout.LayoutParams rightLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 0.40f);
        rightLp.leftMargin = host.dpi(compact ? 8 : 12);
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
        try (InputStream probe = host.getAssets().open(assetPath)) {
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
        try (InputStream stream = host.getAssets().open(assetPath)) {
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

    private void loadImage(int index, String asset, int w, int h) {
        images.execute(() -> {
            Bitmap image = decodeSampledAssetBitmap(asset, w, h);
            if (image == null) return; // Keep the labeled gradient placeholder.
            host.runOnUiThread(() -> {
                if (images.isShutdown()) {
                    image.recycle();
                } else if (index < 0) {
                    menuBgBitmap = image;
                    menuBgView.setImageBitmap(image);
                } else {
                    trackCardBitmaps[index] = image;
                    trackCards[index].bitmap = image;
                    trackCards[index].invalidate();
                }
            });
        });
    }

    void releaseMenuBitmaps() {
        images.shutdownNow();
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

    TextView makeSectionLabel(String label) {
        return host.makeText(label, 11f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
    }

    void updateMenuBackdropForQuality() {
        if (menuOverlay == null || host.gameSettings == null) return;
        if (backdropTier == host.gameSettings.qualityTier) return;
        backdropTier = host.gameSettings.qualityTier;
        final boolean live3d = backdropTier > GameSettings.QUALITY_LOW;
        if (!live3d && !backgroundRequested) {
            backgroundRequested = true;
            DisplayMetrics dm = host.getResources().getDisplayMetrics();
            loadImage(-1, ASSET_MENU_BG, Math.min(dm.widthPixels, 1280), Math.min(dm.heightPixels, 853));
        }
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

    void updateMenuBest() {
        menuBestView.setText(host.bestLap > 0 ? "个人成绩 · " + HudView.formatTime(host.bestLap) : "个人成绩 · 暂无纪录");
    }

    void refreshMenuVehicleBadge() {
        if (menuVehicleBadge == null || host.workshop.savedWorkshop == null) return;
        final boolean live3d = (host.gameSettings == null || host.gameSettings.qualityTier > GameSettings.QUALITY_LOW);
        final String hint = live3d ? "  ·  拖动旋转" : "";
        menuVehicleBadge.setText("当前展车 · " + host.workshop.savedWorkshop.summaryLine() + hint);
    }

    void selectMode(int index) {
        host.selectedMode = clamp(index, 0, modeRows.length - 1);
        for (int i = 0; i < modeRows.length; i++) {
            modeRows[i].setRowSelected(i == host.selectedMode);
        }
        if (modeSubView != null) {
            modeSubView.setText(MODE_TITLES[host.selectedMode] + " · " + MODE_SUBS[host.selectedMode]);
        }
    }

    void updateCarArrows(int index) {
        carPrevButton.setEnabled(index > 0);
        carNextButton.setEnabled(index < CAR_MODEL_COUNT - 1);
    }

    void selectTrack(int index) {
        final boolean changed = host.selectedTrack != index;
        host.selectedTrack = clamp(index, 0, trackCards.length - 1);
        for (int i = 0; i < trackCards.length; i++) {
            trackCards[i].setCardSelected(i == host.selectedTrack);
        }
        TrackCardView selected = trackCards[host.selectedTrack];
        selected.post(() -> selected.requestRectangleOnScreen(
                new android.graphics.Rect(0, 0, selected.getWidth(), selected.getHeight()), true));
        if (changed && host.gameState == STATE_MENU && host.initialLoadDismissed && nativeReady()) {
            try {
                nativeMenuCameraNudge(host.selectedTrack);
            } catch (Throwable ignored) {
            }
        }
    }

    /**
     * Selectable menu row: a left accent bar plus a title (and optional subtitle).
     * Selected = red bar + #1E2126 background + white text; unselected = plain grey.
     */
    private final class RowView extends LinearLayout {
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint borderPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint barPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final TextView titleView;
        private final TextView subView;
        private boolean selected;

        RowView(Context context, String title, String subtitle) {
            super(context);
            setOrientation(LinearLayout.VERTICAL);
            setWillNotDraw(false);
            setForeground(new android.graphics.drawable.RippleDrawable(
                    android.content.res.ColorStateList.valueOf(0x55FFFFFF), null,
                    new android.graphics.drawable.ColorDrawable(Color.WHITE)));
            setClickable(true);
            setFocusable(true);
            setMinimumHeight(host.dpi(48));

            fillPaint.setStyle(Paint.Style.FILL);
            borderPaint.setStyle(Paint.Style.STROKE);
            borderPaint.setStrokeWidth(Math.max(1f, host.dp(1f)));
            barPaint.setStyle(Paint.Style.FILL);

            if (subtitle != null) {
                setPadding(host.dpi(18), host.dpi(9), host.dpi(14), host.dpi(9));
                titleView = host.makeText(title, 15f, COLOR_GREY, Typeface.DEFAULT_BOLD);
                addView(titleView, host.wrapLp(0));

                subView = host.makeText(subtitle, 10f, COLOR_GREY, Typeface.DEFAULT_BOLD);
                subView.setLetterSpacing(0.05f);
                addView(subView, host.wrapLp(4));
            } else {
                setGravity(Gravity.CENTER);
                setPadding(host.dpi(4), host.dpi(6), host.dpi(4), host.dpi(6));
                titleView = host.makeText(title, 12.5f, COLOR_GREY, Typeface.DEFAULT_BOLD);
                titleView.setSingleLine(true);
                titleView.setEllipsize(TextUtils.TruncateAt.END);
                titleView.setGravity(Gravity.CENTER);
                addView(titleView, host.wrapLp(0));
                subView = null;
            }
        }

        void setRowSelected(boolean value) {
            if (selected == value) return;
            selected = value;
            setSelected(value);
            titleView.setTextColor(selected ? COLOR_WHITE : COLOR_GREY);
            if (subView != null) {
                subView.setTextColor(selected ? DesignTheme.TEXT_SECONDARY : COLOR_GREY);
            }
            invalidate();
        }

        @Override
        public void draw(Canvas canvas) {
            final float w = getWidth();
            final float h = getHeight();
            final float radius = host.dp(6f);

            fillPaint.setColor(selected ? DesignTheme.SURFACE_PRESSED : DesignTheme.SURFACE);
            canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);

            borderPaint.setColor(selected ? COLOR_RED : 0x44FFFFFF);
            canvas.drawRoundRect(1f, 1f, w - 1f, h - 1f, radius, radius, borderPaint);

            if (selected) {
                barPaint.setColor(COLOR_RED);
                canvas.drawRect(0f, 0f, host.dp(4f), h, barPaint);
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
            setForeground(new android.graphics.drawable.RippleDrawable(
                    android.content.res.ColorStateList.valueOf(0x55FFFFFF), null,
                    new android.graphics.drawable.ColorDrawable(Color.WHITE)));
            setClickable(true);
            setFocusable(true);

            fallbackPaint.setStyle(Paint.Style.FILL);
            borderPaint.setStyle(Paint.Style.STROKE);
            barPaint.setStyle(Paint.Style.FILL);

            badgeView = host.makeText("已选", 8.5f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
            badgeView.setSingleLine(true);
            badgeView.setPadding(host.dpi(5), host.dpi(1.5f), host.dpi(5), host.dpi(1.5f));
            final GradientDrawable badgeBg = new GradientDrawable();
            badgeBg.setColor(COLOR_RED);
            badgeBg.setCornerRadius(host.dp(4f));
            badgeView.setBackground(badgeBg);
            badgeView.setVisibility(View.GONE);
            final FrameLayout.LayoutParams badgeLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.TOP | Gravity.END);
            badgeLp.topMargin = host.dpi(4);
            badgeLp.rightMargin = host.dpi(4);
            addView(badgeView, badgeLp);

            titleView = host.makeText(title, 11.5f, DesignTheme.TEXT_PRIMARY, Typeface.DEFAULT_BOLD);
            titleView.setMaxLines(2);
            titleView.setEllipsize(TextUtils.TruncateAt.END);
            titleView.setShadowLayer(host.dp(3f), 0f, host.dp(1f), 0xEE000000);
            final FrameLayout.LayoutParams titleLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.BOTTOM | Gravity.START);
            titleLp.leftMargin = host.dpi(6);
            titleLp.rightMargin = host.dpi(6);
            titleLp.bottomMargin = host.dpi(5);
            addView(titleView, titleLp);
        }

        void setCardSelected(boolean value) {
            if (selected == value) return;
            selected = value;
            setSelected(value);
            titleView.setTextColor(selected ? COLOR_WHITE : DesignTheme.TEXT_PRIMARY);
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
            final int topColor = selected ? DesignTheme.withAlpha(DesignTheme.BACKGROUND, 38) : DesignTheme.withAlpha(DesignTheme.BACKGROUND, 98);
            final int midColor = selected ? 0x48080D15 : 0x80080D15;
            final int botColor = selected ? DesignTheme.withAlpha(DesignTheme.BACKGROUND, 214) : DesignTheme.withAlpha(DesignTheme.BACKGROUND, 222);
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
            final float radius = host.dp(8f);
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
                fallbackPaint.setColor(selected ? COLOR_ROW_SELECTED : DesignTheme.SURFACE);
                canvas.drawRect(dstRect, fallbackPaint);
            }
            if (selected) {
                barPaint.setColor(COLOR_RED);
                canvas.drawRect(0f, 0f, host.dp(4f), h, barPaint);
            }
            canvas.restore();
        }

        @Override
        protected void dispatchDraw(Canvas canvas) {
            super.dispatchDraw(canvas);
            final int w = getWidth();
            final int h = getHeight();
            if (w <= 0 || h <= 0) return;
            final float strokeW = selected ? Math.max(2f, host.dp(2.2f)) : Math.max(1f, host.dp(1f));
            final float inset = strokeW * 0.5f;
            final float radius = Math.max(1f, host.dp(8f) - inset);
            borderPaint.setStrokeWidth(strokeW);
            borderPaint.setColor(selected ? COLOR_RED : DesignTheme.BORDER);
            borderRect.set(inset, inset, w - inset, h - inset);
            canvas.drawRoundRect(borderRect, radius, radius, borderPaint);
        }
    }

}
