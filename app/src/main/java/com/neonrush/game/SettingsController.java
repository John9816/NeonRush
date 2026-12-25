package com.neonrush.game;

import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import static com.neonrush.game.MainActivity.*;

final class SettingsController {
    private final MainActivity host;

    SettingsController(MainActivity host) {
        this.host = host;
    }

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
    private final Button[] steerModeButtons = new Button[GameSettings.STEER_MODE_LABELS.length];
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

    FrameLayout settingsOverlay;
    // ---- settings overlay (画质分级 / 音效与BGM / 操作布局 / 帧率显示) ----
    FrameLayout buildSettingsOverlay() {
        settingsOverlay = host.createOverlay(COLOR_SCRIM);
        final DisplayMetrics dm = host.getResources().getDisplayMetrics();
        final int panelW = Math.min(host.dpi(520), Math.max(host.dpi(340), dm.widthPixels - host.dpi(40)));
        final int maxPanelH = Math.max(1, dm.heightPixels - host.dpi(16));

        final LinearLayout panel = host.createPanel();
        panel.setMinimumWidth(0);
        panel.setPadding(host.dpi(22), host.dpi(16), host.dpi(22), host.dpi(16));

        final LinearLayout header = new LinearLayout(host);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        final TextView title = host.makeText("游戏设置", 20f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        header.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        final Button closeBtn = host.makeButton("完成", true, v -> closeSettingsOverlay());
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        closeBtn.setPadding(host.dpi(14), host.dpi(4), host.dpi(14), host.dpi(4));
        header.addView(closeBtn, new LinearLayout.LayoutParams(host.dpi(84), host.dpi(48)));
        panel.addView(header, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        final ScrollView scroll = new ScrollView(host);
        scroll.setVerticalScrollBarEnabled(true);
        final LinearLayout body = new LinearLayout(host);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding(0, host.dpi(10), 0, host.dpi(6));

        // 1. 画质分级
        body.addView(host.menu.makeSectionLabel("画质"), host.wrapLp(0));
        final LinearLayout qRow = new LinearLayout(host);
        qRow.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < GameSettings.QUALITY_LABELS.length; i++) {
            final int tier = i;
            final Button b = host.makeButton(GameSettings.QUALITY_LABELS[i], false, v -> {
                host.gameSettings.qualityTier = tier;
                host.applySettingsEverywhere(true);
            });
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
            b.setPadding(host.dpi(8), host.dpi(4), host.dpi(8), host.dpi(4));
            qualityButtons[i] = b;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, host.dpi(48), 1f);
            if (i > 0) lp.leftMargin = host.dpi(8);
            qRow.addView(b, lp);
        }
        final LinearLayout.LayoutParams qRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        qRowLp.topMargin = host.dpi(6);
        body.addView(qRow, qRowLp);

        qualityDescView = host.makeText("", 11f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        body.addView(qualityDescView, host.wrapLp(5));

        // 2. 音效与 BGM 音量
        body.addView(host.menu.makeSectionLabel("音效与背景音乐"), host.wrapLp(12));
        final LinearLayout sfxRow = new LinearLayout(host);
        sfxRow.setOrientation(LinearLayout.HORIZONTAL);
        sfxRow.setGravity(Gravity.CENTER_VERTICAL);
        settingsSfxToggle = host.makeButton("音效：开启", false, v -> {
            host.gameSettings.sfxEnabled = !host.gameSettings.sfxEnabled;
            host.applySettingsEverywhere(true);
            if (host.gameSettings.sfxEnabled) host.audio.playUiTap();
        });
        settingsSfxToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsSfxToggle.setPadding(host.dpi(8), host.dpi(4), host.dpi(8), host.dpi(4));
        sfxRow.addView(settingsSfxToggle, new LinearLayout.LayoutParams(host.dpi(92), host.dpi(48)));

        settingsSfxSeek = new SeekBar(host);
        settingsSfxSeek.setContentDescription("音效音量");
        settingsSfxSeek.setMinimumHeight(host.dpi(48));
        settingsSfxSeek.setMax(100);
        settingsSfxSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            private boolean dragging;
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && host.gameSettings != null) {
                    host.gameSettings.sfxVolume = progress / 100f;
                    settingsSfxVal.setText(progress + "%");
                    applyAudio();
                    if (!dragging) commitSlider();
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) { dragging = true; }
            @Override public void onStopTrackingTouch(SeekBar sb) {
                dragging = false;
                commitSlider();
            }
        });
        final LinearLayout.LayoutParams sfxSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        sfxSeekLp.leftMargin = host.dpi(10);
        sfxRow.addView(settingsSfxSeek, sfxSeekLp);

        settingsSfxVal = host.makeText("85%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsSfxVal.setGravity(Gravity.END);
        sfxRow.addView(settingsSfxVal, new LinearLayout.LayoutParams(host.dpi(44), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams sfxRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sfxRowLp.topMargin = host.dpi(6);
        body.addView(sfxRow, sfxRowLp);

        final LinearLayout bgmRow = new LinearLayout(host);
        bgmRow.setOrientation(LinearLayout.HORIZONTAL);
        bgmRow.setGravity(Gravity.CENTER_VERTICAL);
        settingsBgmToggle = host.makeButton("音乐：开启", false, v -> {
            host.gameSettings.bgmEnabled = !host.gameSettings.bgmEnabled;
            host.applySettingsEverywhere(true);
        });
        settingsBgmToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsBgmToggle.setPadding(host.dpi(8), host.dpi(4), host.dpi(8), host.dpi(4));
        bgmRow.addView(settingsBgmToggle, new LinearLayout.LayoutParams(host.dpi(92), host.dpi(48)));

        settingsBgmSeek = new SeekBar(host);
        settingsBgmSeek.setContentDescription("背景音乐音量");
        settingsBgmSeek.setMinimumHeight(host.dpi(48));
        settingsBgmSeek.setMax(100);
        settingsBgmSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            private boolean dragging;
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && host.gameSettings != null) {
                    host.gameSettings.bgmVolume = progress / 100f;
                    settingsBgmVal.setText(progress + "%");
                    applyAudio();
                    if (!dragging) commitSlider();
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) { dragging = true; }
            @Override public void onStopTrackingTouch(SeekBar sb) {
                dragging = false;
                commitSlider();
            }
        });
        final LinearLayout.LayoutParams bgmSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        bgmSeekLp.leftMargin = host.dpi(10);
        bgmRow.addView(settingsBgmSeek, bgmSeekLp);

        settingsBgmVal = host.makeText("45%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsBgmVal.setGravity(Gravity.END);
        bgmRow.addView(settingsBgmVal, new LinearLayout.LayoutParams(host.dpi(44), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams bgmRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        bgmRowLp.topMargin = host.dpi(6);
        body.addView(bgmRow, bgmRowLp);

        // 3. 操控方式（按键 / 陀螺仪 / 按键+陀螺仪）与陀螺仪设置
        body.addView(host.menu.makeSectionLabel("转向操控方式"), host.wrapLp(12));
        final LinearLayout modeRow = new LinearLayout(host);
        modeRow.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < GameSettings.STEER_MODE_LABELS.length; i++) {
            final int modeIdx = i;
            final Button b = host.makeButton(GameSettings.STEER_MODE_LABELS[i], false, v -> {
                if (GameSettings.usesGyro(modeIdx)
                        && host.gyroController != null && !host.gyroController.hasSensor()) {
                    Toast.makeText(host, "当前设备未检测到陀螺仪/重力传感器，已保持按键操控", Toast.LENGTH_SHORT).show();
                    host.gameSettings.steerMode = GameSettings.STEER_MODE_BUTTONS;
                } else {
                    host.gameSettings.steerMode = modeIdx;
                }
                host.applySettingsEverywhere(true);
            });
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
            b.setPadding(host.dpi(6), host.dpi(4), host.dpi(6), host.dpi(4));
            steerModeButtons[i] = b;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, host.dpi(48), 1f);
            if (i > 0) lp.leftMargin = host.dpi(8);
            modeRow.addView(b, lp);
        }
        final LinearLayout.LayoutParams modeRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        modeRowLp.topMargin = host.dpi(6);
        body.addView(modeRow, modeRowLp);

        settingsGyroPanel = new LinearLayout(host);
        settingsGyroPanel.setOrientation(LinearLayout.VERTICAL);
        settingsGyroPanel.setPadding(host.dpi(10), host.dpi(8), host.dpi(10), host.dpi(8));
        final GradientDrawable gyroPanelBg = new GradientDrawable();
        gyroPanelBg.setColor(DesignTheme.SURFACE);
        gyroPanelBg.setCornerRadius(host.dp(10f));
        gyroPanelBg.setStroke(Math.max(1, host.dpi(1)), DesignTheme.BORDER);
        settingsGyroPanel.setBackground(gyroPanelBg);

        settingsGyroStatusView = host.makeText("传感器：等待检测", 11f, COLOR_CYAN, Typeface.DEFAULT_BOLD);
        settingsGyroPanel.addView(settingsGyroStatusView, host.wrapLp(0));

        // 陀螺仪灵敏度滑杆（50% ~ 200%）
        final LinearLayout gSensRow = new LinearLayout(host);
        gSensRow.setOrientation(LinearLayout.HORIZONTAL);
        gSensRow.setGravity(Gravity.CENTER_VERTICAL);
        gSensRow.addView(host.makeText("陀螺仪灵敏度", 12f, COLOR_WHITE, Typeface.DEFAULT_BOLD),
                new LinearLayout.LayoutParams(host.dpi(96), ViewGroup.LayoutParams.WRAP_CONTENT));
        settingsGyroSensSeek = new SeekBar(host);
        settingsGyroSensSeek.setContentDescription("陀螺仪灵敏度");
        settingsGyroSensSeek.setMinimumHeight(host.dpi(48));
        settingsGyroSensSeek.setMax(150); // 0..150 -> 50%..200%
        settingsGyroSensSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            private boolean dragging;
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && host.gameSettings != null) {
                    host.gameSettings.gyroSensitivity = (50 + progress) / 100f;
                    settingsGyroSensVal.setText((50 + progress) + "%");
                    applyGyro();
                    if (!dragging) commitSlider();
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) { dragging = true; }
            @Override public void onStopTrackingTouch(SeekBar sb) {
                dragging = false;
                commitSlider();
            }
        });
        final LinearLayout.LayoutParams gSensSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        gSensSeekLp.leftMargin = host.dpi(8);
        gSensRow.addView(settingsGyroSensSeek, gSensSeekLp);
        settingsGyroSensVal = host.makeText("100%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsGyroSensVal.setGravity(Gravity.END);
        gSensRow.addView(settingsGyroSensVal, new LinearLayout.LayoutParams(host.dpi(48), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams gSensRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gSensRowLp.topMargin = host.dpi(6);
        settingsGyroPanel.addView(gSensRow, gSensRowLp);

        // 陀螺仪死区滑杆（1.0° ~ 10.0°，步进 0.5°）
        final LinearLayout gDzRow = new LinearLayout(host);
        gDzRow.setOrientation(LinearLayout.HORIZONTAL);
        gDzRow.setGravity(Gravity.CENTER_VERTICAL);
        gDzRow.addView(host.makeText("陀螺仪死区", 12f, COLOR_WHITE, Typeface.DEFAULT_BOLD),
                new LinearLayout.LayoutParams(host.dpi(96), ViewGroup.LayoutParams.WRAP_CONTENT));
        settingsGyroDeadzoneSeek = new SeekBar(host);
        settingsGyroDeadzoneSeek.setContentDescription("陀螺仪死区");
        settingsGyroDeadzoneSeek.setMinimumHeight(host.dpi(48));
        settingsGyroDeadzoneSeek.setMax(18); // 0..18 -> 1.0°..10.0° (0.5° step)
        settingsGyroDeadzoneSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            private boolean dragging;
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && host.gameSettings != null) {
                    host.gameSettings.gyroDeadzoneDeg = 1.0f + progress * 0.5f;
                    settingsGyroDeadzoneVal.setText(host.gameSettings.gyroDeadzoneDeg + "°");
                    applyGyro();
                    if (!dragging) commitSlider();
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) { dragging = true; }
            @Override public void onStopTrackingTouch(SeekBar sb) {
                dragging = false;
                commitSlider();
            }
        });
        final LinearLayout.LayoutParams gDzSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        gDzSeekLp.leftMargin = host.dpi(8);
        gDzRow.addView(settingsGyroDeadzoneSeek, gDzSeekLp);
        settingsGyroDeadzoneVal = host.makeText("3.5°", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsGyroDeadzoneVal.setGravity(Gravity.END);
        gDzRow.addView(settingsGyroDeadzoneVal, new LinearLayout.LayoutParams(host.dpi(48), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams gDzRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gDzRowLp.topMargin = host.dpi(6);
        settingsGyroPanel.addView(gDzRow, gDzRowLp);

        // 校准按钮行
        final LinearLayout gCalRow = new LinearLayout(host);
        gCalRow.setOrientation(LinearLayout.HORIZONTAL);
        settingsGyroCalibrateBtn = host.makeButton("校准陀螺仪", true, v -> host.calibrateGyroNeutral(true));
        settingsGyroCalibrateBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsGyroCalibrateBtn.setPadding(host.dpi(8), host.dpi(4), host.dpi(8), host.dpi(4));
        gCalRow.addView(settingsGyroCalibrateBtn, new LinearLayout.LayoutParams(0, host.dpi(48), 1.6f));

        settingsGyroResetBtn = host.makeButton("重置水平", false, v -> {
            if (host.gameSettings != null) {
                host.gameSettings.gyroNeutralDeg = 0f;
                host.applySettingsEverywhere(true);
                Toast.makeText(host, "已重置为标准水平中立", Toast.LENGTH_SHORT).show();
            }
        });
        settingsGyroResetBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsGyroResetBtn.setPadding(host.dpi(8), host.dpi(4), host.dpi(8), host.dpi(4));
        final LinearLayout.LayoutParams gResetLp = new LinearLayout.LayoutParams(0, host.dpi(48), 1f);
        gResetLp.leftMargin = host.dpi(8);
        gCalRow.addView(settingsGyroResetBtn, gResetLp);
        final LinearLayout.LayoutParams gCalRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gCalRowLp.topMargin = host.dpi(8);
        settingsGyroPanel.addView(gCalRow, gCalRowLp);

        final LinearLayout.LayoutParams gyroPanelLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gyroPanelLp.topMargin = host.dpi(8);
        body.addView(settingsGyroPanel, gyroPanelLp);

        // 4. 操作按键大小、转向灵敏度与震动反馈
        body.addView(host.menu.makeSectionLabel("操作按键大小与手感"), host.wrapLp(12));
        final LinearLayout szRow = new LinearLayout(host);
        szRow.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < GameSettings.CTRL_SIZE_LABELS.length; i++) {
            final int sz = i;
            final Button b = host.makeButton(GameSettings.CTRL_SIZE_LABELS[i], false, v -> {
                host.gameSettings.controlSize = sz;
                host.applySettingsEverywhere(true);
            });
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f);
            b.setPadding(host.dpi(8), host.dpi(4), host.dpi(8), host.dpi(4));
            ctrlSizeButtons[i] = b;
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, host.dpi(48), 1f);
            if (i > 0) lp.leftMargin = host.dpi(8);
            szRow.addView(b, lp);
        }
        final LinearLayout.LayoutParams szRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        szRowLp.topMargin = host.dpi(6);
        body.addView(szRow, szRowLp);

        // 转向灵敏度滑杆（60% ~ 150%，持久化）
        final LinearLayout sensRow = new LinearLayout(host);
        sensRow.setOrientation(LinearLayout.HORIZONTAL);
        sensRow.setGravity(Gravity.CENTER_VERTICAL);
        final TextView sensLabel = host.makeText("转向灵敏度", 12.5f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        sensRow.addView(sensLabel, new LinearLayout.LayoutParams(host.dpi(92), ViewGroup.LayoutParams.WRAP_CONTENT));

        settingsSteerSensSeek = new SeekBar(host);
        settingsSteerSensSeek.setContentDescription("转向灵敏度");
        settingsSteerSensSeek.setMinimumHeight(host.dpi(48));
        settingsSteerSensSeek.setMax(180); // 0.5% steps
        settingsSteerSensSeek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            private boolean dragging;
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                if (fromUser && host.gameSettings != null) {
                    host.gameSettings.steerSensitivity = (120 + progress) / 200f;
                    settingsSteerSensVal.setText(steerPercent(progress));
                    nativeSetSteerSensitivity(host.gameSettings.steerSensitivity);
                    if (!dragging) commitSlider();
                }
            }
            @Override public void onStartTrackingTouch(SeekBar sb) { dragging = true; }
            @Override public void onStopTrackingTouch(SeekBar sb) {
                dragging = false;
                commitSlider();
            }
        });
        final LinearLayout.LayoutParams sensSeekLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        sensSeekLp.leftMargin = host.dpi(10);
        sensRow.addView(settingsSteerSensSeek, sensSeekLp);

        settingsSteerSensVal = host.makeText("100%", 12f, COLOR_WHITE, Typeface.MONOSPACE);
        settingsSteerSensVal.setGravity(Gravity.END);
        sensRow.addView(settingsSteerSensVal, new LinearLayout.LayoutParams(host.dpi(64), ViewGroup.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams sensRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sensRowLp.topMargin = host.dpi(8);
        body.addView(sensRow, sensRowLp);

        final LinearLayout extraRow = new LinearLayout(host);
        extraRow.setOrientation(LinearLayout.HORIZONTAL);
        settingsAutoThrottleToggle = host.makeButton("自动油门：关", false, v -> {
            final boolean next = !host.prefs.getBoolean(KEY_AUTO_THROTTLE, false);
            host.prefs.edit().putBoolean(KEY_AUTO_THROTTLE, next).apply();
            if (host.raceControls != null) host.raceControls.setAutoThrottle(next);
            host.pushControlsIfChanged(false);
            refreshSettingsOverlayUi();
        });
        settingsAutoThrottleToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsAutoThrottleToggle.setPadding(host.dpi(6), host.dpi(4), host.dpi(6), host.dpi(4));
        extraRow.addView(settingsAutoThrottleToggle, new LinearLayout.LayoutParams(0, host.dpi(48), 1f));

        settingsHandToggle = host.makeButton("右手油门", false, v -> {
            host.gameSettings.leftHandMode = !host.gameSettings.leftHandMode;
            host.applySettingsEverywhere(true);
        });
        settingsHandToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsHandToggle.setPadding(host.dpi(6), host.dpi(4), host.dpi(6), host.dpi(4));
        final LinearLayout.LayoutParams handLp = new LinearLayout.LayoutParams(0, host.dpi(48), 1f);
        handLp.leftMargin = host.dpi(8);
        extraRow.addView(settingsHandToggle, handLp);

        settingsFpsToggle = host.makeButton("帧率：关", false, v -> {
            host.gameSettings.showFps = !host.gameSettings.showFps;
            host.applySettingsEverywhere(true);
        });
        settingsFpsToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsFpsToggle.setPadding(host.dpi(6), host.dpi(4), host.dpi(6), host.dpi(4));
        final LinearLayout.LayoutParams fpsLp = new LinearLayout.LayoutParams(0, host.dpi(48), 1f);
        fpsLp.leftMargin = host.dpi(8);
        extraRow.addView(settingsFpsToggle, fpsLp);
        final LinearLayout.LayoutParams extraRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        extraRowLp.topMargin = host.dpi(8);
        body.addView(extraRow, extraRowLp);

        settingsHapticsToggle = host.makeButton("振动反馈：开启", false, v -> {
            host.gameSettings.hapticsEnabled = !host.gameSettings.hapticsEnabled;
            host.applySettingsEverywhere(true);
            if (host.gameSettings.hapticsEnabled && host.haptics != null) {
                host.haptics.onMiniBoost();
            }
        });
        settingsHapticsToggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        settingsHapticsToggle.setPadding(host.dpi(8), host.dpi(4), host.dpi(8), host.dpi(4));
        final LinearLayout.LayoutParams hapLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, host.dpi(48));
        hapLp.topMargin = host.dpi(8);
        body.addView(settingsHapticsToggle, hapLp);

        final Button tutorialReplay = host.makeButton("重看新手驾驶指南", false,
                v -> host.showTutorialAgain());
        final LinearLayout.LayoutParams tutorialLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, host.dpi(48));
        tutorialLp.topMargin = host.dpi(8);
        body.addView(tutorialReplay, tutorialLp);

        scroll.addView(body, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams scrollLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        scrollLp.topMargin = host.dpi(4);
        panel.addView(scroll, scrollLp);

        final FrameLayout.LayoutParams panelLp = new FrameLayout.LayoutParams(
                panelW, Math.min(maxPanelH, host.dpi(420)), Gravity.CENTER);
        settingsOverlay.addView(panel, panelLp);
        settingsOverlay.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            int w = Math.min(host.dpi(520), Math.max(1, r - l - host.dpi(16)));
            int h = Math.min(host.dpi(420), Math.max(1, b - t - host.dpi(12)));
            if (panelLp.width == w && panelLp.height == h) return;
            panelLp.width = w;
            panelLp.height = h;
            panel.setLayoutParams(panelLp);
        });
        refreshSettingsOverlayUi();
        return settingsOverlay;
    }

    private void commitSlider() {
        host.gameSettings.save(host.prefs);
        host.playUiFeedback();
    }

    private void applyAudio() {
        GameSettings s = host.gameSettings;
        host.audio.applySettings(s.sfxEnabled, s.sfxVolume, s.bgmEnabled, s.bgmVolume);
    }

    private static String steerPercent(int step) {
        return (60 + step / 2) + (step % 2 == 0 ? "%" : ".5%");
    }

    private void applyGyro() {
        GameSettings s = host.gameSettings;
        host.gyroController.setParams(s.gyroSensitivity, s.gyroDeadzoneDeg, s.gyroNeutralDeg);
        updateGyroSettingsLiveLabel();
    }

    void openSettingsOverlay() {
        refreshSettingsOverlayUi();
        host.setOverlayVisibleAnimated(settingsOverlay, true);
        host.syncGyroSensorState();
    }

    void closeSettingsOverlay() {
        host.setOverlayVisibleAnimated(settingsOverlay, false);
        host.syncGyroSensorState();
        host.setImmersive();
    }

    void updateGyroSettingsLiveLabel() {
        if (settingsGyroStatusView == null || host.gameSettings == null) return;
        final boolean hasSensor = host.gyroController != null && host.gyroController.hasSensor();
        if (!hasSensor) {
            settingsGyroStatusView.setText("未检测到陀螺仪/重力传感器 · 仅可使用按键操控");
            settingsGyroStatusView.setTextColor(COLOR_AMBER);
            return;
        }
        final String src = host.gyroController.getSensorSourceLabel();
        final float relDeg = host.gyroController.isActive() ? host.gyroController.getRelativeTiltDeg() : 0f;
        final String neutralTxt = String.format(java.util.Locale.CHINA, "%.1f°", host.gameSettings.gyroNeutralDeg);
        final String relTxt = String.format(java.util.Locale.CHINA, "%+.1f°", relDeg);
        settingsGyroStatusView.setText("传感：" + src + " · 当前倾角 " + relTxt + " · 中立偏移 " + neutralTxt);
        settingsGyroStatusView.setTextColor(COLOR_CYAN);
    }

    void refreshSettingsOverlayUi() {
        if (host.gameSettings == null || qualityButtons[0] == null) return;
        for (int i = 0; i < qualityButtons.length; i++) {
            final boolean sel = (i == host.gameSettings.qualityTier);
            qualityButtons[i].setBackground(host.buttonBackground(sel));
            qualityButtons[i].setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
        }
        if (qualityDescView != null) {
            qualityDescView.setText(GameSettings.QUALITY_DESCS[host.gameSettings.qualityTier]);
        }
        if (settingsSfxToggle != null) {
            settingsSfxToggle.setText(host.gameSettings.sfxEnabled ? "音效：开启" : "音效：关闭");
            settingsSfxToggle.setBackground(host.buttonBackground(host.gameSettings.sfxEnabled));
        }
        if (settingsSfxSeek != null) {
            final int p = Math.round(host.gameSettings.sfxVolume * 100f);
            if (settingsSfxSeek.getProgress() != p) settingsSfxSeek.setProgress(p);
            if (settingsSfxVal != null) settingsSfxVal.setText(p + "%");
        }
        if (settingsBgmToggle != null) {
            settingsBgmToggle.setText(host.gameSettings.bgmEnabled ? "音乐：开启" : "音乐：关闭");
            settingsBgmToggle.setBackground(host.buttonBackground(host.gameSettings.bgmEnabled));
        }
        if (settingsBgmSeek != null) {
            final int p = Math.round(host.gameSettings.bgmVolume * 100f);
            if (settingsBgmSeek.getProgress() != p) settingsBgmSeek.setProgress(p);
            if (settingsBgmVal != null) settingsBgmVal.setText(p + "%");
        }
        final boolean hasSensor = host.gyroController != null && host.gyroController.hasSensor();
        for (int i = 0; i < steerModeButtons.length; i++) {
            if (steerModeButtons[i] == null) continue;
            final boolean sel = (i == host.gameSettings.steerMode);
            steerModeButtons[i].setBackground(host.buttonBackground(sel));
            steerModeButtons[i].setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
            steerModeButtons[i].setAlpha((GameSettings.usesGyro(i) && !hasSensor) ? 0.45f : 1f);
        }
        if (settingsGyroPanel != null) {
            final boolean gyroSelected = GameSettings.usesGyro(host.gameSettings.steerMode);
            settingsGyroPanel.setVisibility(gyroSelected ? View.VISIBLE : View.GONE);
        }
        updateGyroSettingsLiveLabel();
        if (settingsGyroSensSeek != null) {
            final int pct = Math.round(host.gameSettings.gyroSensitivity * 100f);
            final int p = Math.max(0, Math.min(150, pct - 50));
            if (settingsGyroSensSeek.getProgress() != p) settingsGyroSensSeek.setProgress(p);
            if (settingsGyroSensVal != null) settingsGyroSensVal.setText((50 + p) + "%");
        }
        if (settingsGyroDeadzoneSeek != null) {
            final int p = Math.max(0, Math.min(18, Math.round((host.gameSettings.gyroDeadzoneDeg - 1.0f) * 2.0f)));
            if (settingsGyroDeadzoneSeek.getProgress() != p) settingsGyroDeadzoneSeek.setProgress(p);
            if (settingsGyroDeadzoneVal != null) {
                settingsGyroDeadzoneVal.setText(String.format(java.util.Locale.CHINA, "%.1f°", 1.0f + p * 0.5f));
            }
        }
        for (int i = 0; i < ctrlSizeButtons.length; i++) {
            final boolean sel = (i == host.gameSettings.controlSize);
            ctrlSizeButtons[i].setBackground(host.buttonBackground(sel));
            ctrlSizeButtons[i].setTextColor(sel ? COLOR_WHITE : COLOR_GREY);
        }
        if (settingsSteerSensSeek != null) {
            final int pct = Math.round(host.gameSettings.steerSensitivity * 200f);
            final int p = Math.max(0, Math.min(180, pct - 120));
            if (settingsSteerSensSeek.getProgress() != p) settingsSteerSensSeek.setProgress(p);
            if (settingsSteerSensVal != null) settingsSteerSensVal.setText(steerPercent(p));
        }
        if (settingsAutoThrottleToggle != null && host.prefs != null) {
            final boolean autoOn = host.prefs.getBoolean(KEY_AUTO_THROTTLE, false);
            settingsAutoThrottleToggle.setText(autoOn ? "自动油门：开" : "自动油门：关");
            settingsAutoThrottleToggle.setBackground(host.buttonBackground(autoOn));
        }
        if (settingsHandToggle != null) {
            settingsHandToggle.setText(host.gameSettings.leftHandMode ? "左手油门" : "右手油门");
            settingsHandToggle.setBackground(host.buttonBackground(host.gameSettings.leftHandMode));
        }
        if (settingsFpsToggle != null) {
            settingsFpsToggle.setText(host.gameSettings.showFps ? "帧率：开" : "帧率：关");
            settingsFpsToggle.setBackground(host.buttonBackground(host.gameSettings.showFps));
        }
        if (settingsHapticsToggle != null) {
            settingsHapticsToggle.setText(host.gameSettings.hapticsEnabled ? "振动反馈：开启" : "振动反馈：关闭");
            settingsHapticsToggle.setBackground(host.buttonBackground(host.gameSettings.hapticsEnabled));
        }
    }

    boolean isSettingsOpen() {
        return settingsOverlay != null && settingsOverlay.getVisibility() == View.VISIBLE;
    }

}
