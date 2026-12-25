package com.neonrush.game;

import android.graphics.Typeface;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import static com.neonrush.game.MainActivity.*;

final class FeaturePages {
    private final MainActivity host;
    private FrameLayout overlay;
    FeaturePages(MainActivity host) { this.host = host; }

    boolean close() {
        if (overlay == null || overlay.getVisibility() != View.VISIBLE) return false;
        host.setOverlayVisibleAnimated(overlay, false);
        return true;
    }

    private LinearLayout page(String title) {
        FrameLayout root = host.featureRoot();
        if (overlay == null) {
            overlay = host.createOverlay(COLOR_SCRIM);
            root.addView(overlay, root.indexOfChild(host.update.updateOverlay));
        }
        overlay.removeAllViews();
        LinearLayout panel = host.createPanel();
        panel.setMinimumWidth(0);
        panel.setPadding(host.dpi(16), host.dpi(8), host.dpi(16), host.dpi(8));
        host.addPagePanel(overlay, panel, 530);
        TextView heading = host.makeText(title, 20f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        if (android.os.Build.VERSION.SDK_INT >= 28) heading.setAccessibilityHeading(true);
        heading.setGravity(Gravity.CENTER);
        panel.addView(heading, host.centerLp(2));
        ScrollView scroll = new ScrollView(host);
        panel.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        LinearLayout body = new LinearLayout(host);
        body.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(body);
        body.setPadding(0, host.dpi(4), 0, host.dpi(8));
        panel.addView(host.makeButton("返回", false, v -> close()), host.centerLp(4));
        host.setOverlayVisibleAnimated(overlay, true);
        return body;
    }

    private void line(LinearLayout body, String text, int color) {
        TextView label = host.makeText(text, 14f, color, Typeface.DEFAULT_BOLD);
        label.setGravity(Gravity.CENTER);
        body.addView(label, host.centerLp(6));
    }

    private void action(LinearLayout body, String title, boolean primary, Runnable run) {
        body.addView(host.makeButton(title, primary, v -> run.run()), host.centerLp(6));
    }

    void career() {
        LinearLayout body = page("生涯锦标赛");
        Career c = host.career;
        for (int i = 0; i < Career.STAGES.length; i++) {
            Career.Stage stage = Career.STAGES[i];
            String status = i < c.next ? "已完赛" : i == c.next ? "已解锁" : "未解锁";
            line(body, "第 " + (i + 1) + " 站 · " + stage.name() + " · " + status, i == c.next ? COLOR_CYAN : COLOR_WHITE);
            line(body, TRACK_TITLES[stage.track()] + " · " + MODE_TITLES[stage.mode()] + " · " + WEATHER[stage.weather()] + " · 难度 " + (stage.difficulty() + 1), COLOR_GREY);
        }
        if (c.complete()) {
            line(body, "总冠军 · " + driver(c.standings()[0]), COLOR_AMBER);
            action(body, "开启新赛季", false, () -> new android.app.AlertDialog.Builder(host)
                    .setTitle("开启新赛季？").setMessage("本赛季积分榜将被清空，已解锁的成就会保留。")
                    .setNegativeButton("取消", (d, w) -> host.playUiFeedback())
                    .setPositiveButton("开启新赛季", (d, w) -> { host.playUiFeedback(); host.resetCareer(); career(); })
                    .show());
        } else {
            action(body, "参加第 " + (c.next + 1) + " 站", true, () -> { close(); host.startCareer(); });
        }
        line(body, "积分榜 · 同分时末站名次优先", COLOR_CYAN);
        if (c.next == 0) line(body, "首站完赛后公布积分", COLOR_GREY);
        else for (int i : c.standings()) line(body, driver(i) + " · " + c.score(i) + " 分", COLOR_WHITE);
    }

    void daily() {
        java.time.LocalDate date = java.time.LocalDate.now();
        DailyChallenge goal = DailyChallenge.forDate(date);
        DailyChallenge.Streak streak = host.dailyStreak();
        LinearLayout body = page("每日挑战 · " + date);
        line(body, TRACK_TITLES[goal.track()] + " · " + MODE_TITLES[goal.mode()], COLOR_CYAN);
        line(body, goal.description(), COLOR_WHITE);
        line(body, "连续 " + streak.current(goal.day()) + " 天 · 最长 " + streak.best() + " 天", COLOR_GREY);
        if (goal.day() < streak.lastDay()) line(body, "设备日期早于上次完成日，请检查系统日期", COLOR_AMBER);
        else if (streak.claimed(goal.day())) line(body, "今日已完成", COLOR_AMBER);
        else action(body, "参加每日挑战", true, () -> { close(); host.startDaily(goal); });
    }

    void achievements() {
        LinearLayout body = page("成就");
        line(body, "已解锁 " + host.progression.awardCount() + "/" + Progression.AWARDS.length, COLOR_CYAN);
        for (int i = 0; i < Progression.AWARDS.length; i++) {
            Progression.Award award = Progression.AWARDS[i];
            boolean earned = host.progression.earned(i);
            line(body, award.name() + (earned ? " · 已解锁" : " · 待达成"), earned ? COLOR_AMBER : COLOR_WHITE);
            line(body, award.goal(), COLOR_GREY);
        }
    }

    private void bar(LinearLayout body, String title, int value, int max) {
        if (value < 0) return;
        line(body, title + " " + value, COLOR_GREY);
        android.widget.ProgressBar bar = new android.widget.ProgressBar(host, null, android.R.attr.progressBarStyleHorizontal);
        bar.setProgressTintList(android.content.res.ColorStateList.valueOf(COLOR_CYAN));
        bar.setMax(max);
        bar.setProgress(value);
        bar.setContentDescription(title + " " + value + "，刻度上限 " + max);
        body.addView(bar, new LinearLayout.LayoutParams(-1, host.dpi(10)));
    }

    void garage() {
        LinearLayout body = page("车库收藏");
        line(body, "车身图鉴 · 全部免费", COLOR_CYAN);
        line(body, "车身决定外观，下方可独立选择性能方案", COLOR_GREY);
        for (int i = 0; i < WorkshopConfig.BODY_NAMES.length; i++) {
            final int index = i;
            String name = WorkshopConfig.BODY_NAMES[i];
            boolean equipped = host.workshop.savedWorkshop.bodyModel == i;
            line(body, name + " · " + WorkshopConfig.BODY_SUBS[i], COLOR_WHITE);
            if (equipped) line(body, "当前展车", COLOR_AMBER);
            else action(body, "换上车身", false, () -> {
                host.workshop.equipBody(index);
                close();
            });
        }
        line(body, "性能方案 · 全部可用", COLOR_CYAN);
        int shown = 0;
        for (int i = 0; i < Math.min(CAR_MODEL_COUNT, nativeCarModelCount()); i++) {
            final int index = i;
            String info = nativeCarModelInfo(i);
            if (info == null) continue;
            String[] specs = info.split("[|]", -1);
            if (specs.length < 6 || specs[0].trim().isEmpty()) continue;
            ++shown;
            boolean selected = i == host.selectedCar;
            line(body, specs[0] + " · " + specs[1], COLOR_WHITE);
            bar(body, "极速（公里/时）", parseInt(specs[4], -1), 350);
            bar(body, "抓地指数", parseInt(specs[5], -1), 120);
            if (selected) line(body, "当前性能方案", COLOR_AMBER);
            else action(body, "选用方案", false, () -> { host.selectCar(index); close(); });
        }
        if (shown == 0) line(body, "暂时无法读取性能方案，请返回后重试", COLOR_GREY);
    }

    static String driver(int index) { return index == 0 ? "你" : "对手 " + index; }
}
