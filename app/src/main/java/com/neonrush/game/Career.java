package com.neonrush.game;

import java.util.Arrays;
import java.util.Comparator;

final class Career {
    record Stage(String name, int track, int mode, int difficulty, int weather) {}
    static final Stage[] STAGES = {
        new Stage("落日揭幕战", 0, 1, 0, 0),
        new Stage("盘山淘汰赛", 1, 2, 1, 1),
        new Stage("竞技场竞速赛", 2, 1, 2, 2),
        new Stage("赤峡淘汰赛", 3, 2, 1, 0),
        new Stage("松岭总决赛", 4, 1, 2, 2)
    };
    private static final int[] POINTS = {12, 9, 7, 5, 3, 1};
    private final int[] scores = new int[6];
    private final int[] lastRanks = {1, 2, 3, 4, 5, 6};
    int next;

    boolean finish(int station, int[] ranks) {
        if (station != next || complete() || ranks == null || ranks.length != scores.length) return false;
        int seen = 0;
        for (int rank : ranks) {
            if (rank < 1 || rank > scores.length || (seen & (1 << rank)) != 0) return false;
            seen |= 1 << rank;
        }
        for (int i = 0; i < scores.length; i++) {
            scores[i] += POINTS[ranks[i] - 1];
            lastRanks[i] = ranks[i];
        }
        next++;
        return true;
    }

    boolean complete() { return next == STAGES.length; }
    int score(int driver) { return scores[driver]; }
    Integer[] standings() {
        Integer[] order = {0, 1, 2, 3, 4, 5};
        Arrays.sort(order, Comparator.<Integer>comparingInt(i -> scores[i]).reversed()
                .thenComparingInt(i -> lastRanks[i]));
        return order;
    }

    String encode() {
        StringBuilder out = new StringBuilder().append(next);
        for (int i = 0; i < scores.length; i++) out.append(',').append(scores[i]).append(',').append(lastRanks[i]);
        return out.toString();
    }

    static Career read(String raw) {
        Career c = new Career();
        if (raw == null) return c;
        String[] fields = raw.split(",");
        if (fields.length != 13) return c;
        try {
            c.next = Integer.parseInt(fields[0]);
            if (c.next < 0 || c.next > STAGES.length) return new Career();
            int seen = 0, total = 0;
            for (int i = 0; i < 6; i++) {
                int score = Integer.parseInt(fields[1 + 2 * i]);
                int rank = Integer.parseInt(fields[2 + 2 * i]);
                if (score < c.next || score > c.next * POINTS[0] || rank < 1 || rank > 6
                        || (seen & (1 << rank)) != 0) return new Career();
                seen |= 1 << rank;
                c.scores[i] = score;
                c.lastRanks[i] = rank;
                total += score;
            }
            return total == c.next * 37 ? c : new Career();
        } catch (NumberFormatException ignored) { return new Career(); }
    }
}
