package com.neonrush.game;

import java.util.ArrayList;
import java.util.List;

/** Lifetime counters plus a bounded, newest-first local log. */
final class RaceHistory {
    static final int LIMIT = 12;
    int races, wins, podiums, trials;
    final List<Entry> recent = new ArrayList<>();

    static final class Entry {
        final long date;
        final int mode, track, position, time, lap, stars, metric;

        Entry(long date, int mode, int track, int position, int time, int lap, int stars) {
            this(date, mode, track, position, time, lap, stars, 0);
        }

        Entry(long date, int mode, int track, int position, int time, int lap, int stars, int metric) {
            this.date = date;
            this.mode = mode;
            this.track = track;
            this.position = position;
            this.time = time;
            this.lap = lap;
            this.stars = stars;
            this.metric = metric;
        }

        boolean valid() {
            return date > 0 && mode >= 0 && mode < 5 && track >= 0 && track < TrackCatalog.TITLES.length
                    && position > 0 && position <= 16 && time > 0 && lap >= 0 && lap <= time
                    && metric >= 0 && (mode != 4 || metric <= 8) && stars >= 1 && stars <= 3;
        }
    }

    static boolean hasRaceRanking(int mode) { return mode == 1 || mode == 2; }

    static String lapMessage(int mode, int lap, int laps, boolean finish, int last, int session, int personal) {
        String phase = finish ? "" : mode >= 2 ? "完成一圈" : lap == laps ? "最后一圈" : "第 " + lap + " 圈";
        if (last <= 0 || (session > 0 && last >= session)) return phase;
        String record = personal > 0 && last < personal ? "突破个人纪录" : "本场最佳圈";
        return phase.isEmpty() ? record : phase + " · " + record;
    }

    void add(Entry e) {
        if (e == null || !e.valid()) return;
        if (races < Integer.MAX_VALUE) races++;
        if (e.mode == 0) {
            if (trials < Integer.MAX_VALUE) trials++;
        } else if (hasRaceRanking(e.mode)) {
            if (e.position == 1 && wins < Integer.MAX_VALUE) wins++;
            if (e.position <= 3 && podiums < Integer.MAX_VALUE) podiums++;
        }
        recent.add(0, e);
        if (recent.size() > LIMIT) recent.remove(LIMIT);
    }

    String encode() {
        StringBuilder out = new StringBuilder();
        out.append(races).append(',').append(wins).append(',').append(podiums).append(',').append(trials);
        for (Entry e : recent) {
            out.append('\n').append(e.date).append(',').append(e.mode).append(',').append(e.track)
                    .append(',').append(e.position).append(',').append(e.time).append(',').append(e.lap)
                    .append(',').append(e.stars);
            if (e.mode >= 3) out.append(',').append(e.metric);
        }
        return out.toString();
    }

    static RaceHistory read(String raw) {
        RaceHistory h = new RaceHistory();
        if (raw == null || raw.isEmpty()) return h;
        String[] lines = raw.split("\n");
        for (int i = lines.length - 1; i > 0; i--) {
            String[] p = lines[i].split(",");
            if (p.length != 7 && p.length != 8) continue;
            try {
                if ((Integer.parseInt(p[1]) >= 3) != (p.length == 8)) continue;
                h.add(new Entry(Long.parseLong(p[0]), Integer.parseInt(p[1]), Integer.parseInt(p[2]),
                        Integer.parseInt(p[3]), Integer.parseInt(p[4]), Integer.parseInt(p[5]), Integer.parseInt(p[6]), p.length == 8 ? Integer.parseInt(p[7]) : 0));
            } catch (NumberFormatException ignored) { /* Keep other valid rows. */ }
        }
        if (lines.length == 0) return h;
        String[] totals = lines[0].split(",");
        if (totals.length == 4) {
            try {
                int races = Integer.parseInt(totals[0]), wins = Integer.parseInt(totals[1]);
                int podiums = Integer.parseInt(totals[2]), trials = Integer.parseInt(totals[3]);
                if (races >= h.races && wins >= h.wins && podiums >= h.podiums && trials >= h.trials
                        && wins <= podiums && podiums <= races - trials) {
                    h.races = races;
                    h.wins = wins;
                    h.podiums = podiums;
                    h.trials = trials;
                }
            } catch (NumberFormatException ignored) { /* Counts rebuilt from recent races. */ }
        }
        return h;
    }
}
