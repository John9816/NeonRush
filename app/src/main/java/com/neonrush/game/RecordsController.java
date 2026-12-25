package com.neonrush.game;

import android.content.SharedPreferences;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.text.SimpleDateFormat;
import java.util.Locale;
import static com.neonrush.game.MainActivity.*;

final class RecordsController {
    private final MainActivity host;
    private FrameLayout overlay;
    private RaceHistory history;

    RecordsController(MainActivity host) { this.host = host; }

    private SharedPreferences file() {
        return host.getSharedPreferences("race_history", MainActivity.MODE_PRIVATE);
    }

    private RaceHistory data() {
        if (history == null) history = RaceHistory.read(file().getString("v1", ""));
        return history;
    }

    void record(RaceHistory.Entry e) {
        data().add(e);
        file().edit().putString("v1", history.encode()).apply();
    }

    boolean close() {
        if (overlay == null || overlay.getVisibility() != View.VISIBLE) return false;
        host.setOverlayVisibleAnimated(overlay, false);
        return true;
    }

    private void line(LinearLayout parent, String label, float size, int color) {
        TextView text = host.makeText(label, size, color, Typeface.DEFAULT_BOLD);
        text.setGravity(Gravity.CENTER);
        parent.addView(text, host.centerLp(6));
    }

    void show(FrameLayout parent) {
        if (overlay == null) {
            overlay = host.createOverlay(COLOR_SCRIM);
            parent.addView(overlay, parent.indexOfChild(host.update.updateOverlay));
        }
        overlay.removeAllViews();
        RaceHistory h = data();
        LinearLayout panel = host.createPanel();
        panel.setMinimumWidth(0);
        panel.setPadding(host.dpi(16), host.dpi(8), host.dpi(16), host.dpi(8));
        overlay.addView(panel, new FrameLayout.LayoutParams(Math.min(parent.getWidth(), host.dpi(510)), -1, Gravity.CENTER));
        line(panel, "个人成绩", 20, COLOR_WHITE);
        ScrollView scroll = new ScrollView(host);
        panel.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        LinearLayout body = new LinearLayout(host);
        body.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(body);
        line(body, host.bestLap > 0 ? "个人最佳圈速  " + HudView.formatTime(host.bestLap) : "尚无有效圈速 · 跑完一圈并完成比赛即可记录", 15, COLOR_AMBER);
        line(body, "自 1.4.1 起  ·  参赛 " + h.races + "  ·  计时 " + h.trials + "  ·  冠军 " + h.wins + "  ·  前三 " + h.podiums, 12, COLOR_CYAN);
        if (h.recent.isEmpty()) {
            line(body, "暂无历史成绩。完成首场比赛后，可在这里查看用时、圈速和星级。", 14, COLOR_WHITE);
            body.addView(host.makeButton("开始比赛", true, v -> { close(); host.startRace(); }), host.centerLp(12));
        } else {
            line(body, "最近 " + h.recent.size() + " 场 · 最新在前", 12, COLOR_GREY);
            SimpleDateFormat date = new SimpleDateFormat("MM-dd HH:mm", Locale.CHINA);
            for (RaceHistory.Entry e : h.recent) {
                LinearLayout row = new LinearLayout(host);
                row.setOrientation(LinearLayout.VERTICAL);
                row.setBackgroundColor(DesignTheme.SURFACE);
                row.setPadding(0, 0, 0, host.dpi(7));
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
                lp.topMargin = host.dpi(6);
                body.addView(row, lp);
                String rank = switch (e.mode) {
                    case 0 -> "计时完成";
                    case 3 -> e.metric + " 分";
                    case 4 -> e.metric + "/8 检查点";
                    default -> "第 " + e.position + " 名";
                };
                line(row, TRACK_TITLES[e.track] + " · " + MODE_TITLES[e.mode] + "   " + rank + "   " + "★★★".substring(0, e.stars), 14, COLOR_WHITE);
                line(row, date.format(new java.util.Date(e.date)) + "   总用时 " + HudView.formatTime(e.time)
                        + (e.lap > 0 ? "   最佳圈 " + HudView.formatTime(e.lap) : "   未完成整圈"), 12, COLOR_GREY);
            }
        }
        panel.addView(host.makeButton("返回车库", false, v -> close()), host.centerLp(6));
        host.setOverlayVisibleAnimated(overlay, true);
    }
}
