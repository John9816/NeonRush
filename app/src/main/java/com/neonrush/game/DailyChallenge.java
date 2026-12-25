package com.neonrush.game;

import java.time.LocalDate;
import java.util.Random;

record DailyChallenge(long day, int track, int mode, int target) {
    static DailyChallenge forDate(LocalDate date) {
        long day = date.toEpochDay();
        Random random = new Random(day * 0x9E3779B97F4A7C15L);
        int track = random.nextInt(TrackCatalog.TITLES.length);
        int mode = new int[]{3, 4, 1}[random.nextInt(3)];
        int target = switch (mode) {
            case 3 -> 600 + 150 * random.nextInt(4);
            case 4 -> 4 + random.nextInt(3);
            default -> 3 + random.nextInt(2);
        };
        return new DailyChallenge(day, track, mode, target);
    }

    boolean meets(int actualTrack, int actualMode, int position, int metric) {
        return actualTrack == track && actualMode == mode && (mode == 1 ? position > 0 && position <= target : metric >= target);
    }

    String description() {
        return switch (mode) {
            case 3 -> "获得至少 " + target + " 漂移积分";
            case 4 -> "通过至少 " + target + " 个检查点";
            default -> "取得前 " + target + " 名";
        };
    }

    record Streak(long lastDay, int count, int best) {
        static final Streak EMPTY = new Streak(Long.MIN_VALUE, 0, 0);
        boolean claimed(long day) { return day <= lastDay; }
        Streak claim(long day) {
            if (claimed(day)) return this;
            int next = lastDay == day - 1 ? (int) Math.min(Integer.MAX_VALUE, Math.max(0L, count) + 1) : 1;
            return new Streak(day, next, Math.max(best, next));
        }
        int current(long day) { return day <= lastDay + 1 ? count : 0; }
    }
}
