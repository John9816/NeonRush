package com.neonrush.game;

public final class RaceHistoryTest {
    private static void check(boolean pass, String label) {
        if (!pass) throw new AssertionError(label);
    }

    public static void main(String[] args) {
        RaceHistory h = RaceHistory.read("");
        check(h.races == 0 && h.recent.isEmpty(), "first launch");
        for (int i = 1; i <= 15; i++) {
            h.add(new RaceHistory.Entry(i, i % 3, 2, i % 3 == 2 ? 3 : 1, 80000, 24000, 2));
            h = RaceHistory.read(h.encode());
        }
        check(h.recent.size() == 12 && h.recent.get(0).date == 15 && h.recent.get(11).date == 4, "bounded newest first");
        check(h.races == 15 && h.trials == 5 && h.wins == 5 && h.podiums == 10, "lifetime totals exclude trials from ranks");
        h.add(new RaceHistory.Entry(16, 2, 0, 6, 15000, 0, 1));
        check(RaceHistory.read(h.encode()).recent.get(0).lap == 0, "elimination before lap one");
        h = RaceHistory.read("bad\nxxx,1,0,1,1,1,1\n1,3,0,1,10,1,2\n2,0,1,1,20,8,3\ninvalid");
        check(h.races == 1 && h.trials == 1 && h.recent.get(0).lap == 8, "recover valid rows");
        check(!RaceHistory.lapMessage(0,2,3,false,100,0,0).contains("最后"), "second lap");
        check(RaceHistory.lapMessage(1,3,3,false,90,100,95).equals("最后一圈 · 突破个人纪录"), "last lap plus record");
        check(RaceHistory.lapMessage(1,3,3,true,90,90,95).isEmpty(), "finish and tie");
        check(RaceHistory.lapMessage(1,3,3,true,89,90,95).equals("突破个人纪录"), "finish record");
        check(RaceHistory.lapMessage(2,2,99,false,100,0,100).equals("完成一圈 · 本场最佳圈"), "elimination and equal personal time");
        h.add(null);
        check(h.races == 1, "missing entry does not affect totals");
        check(!RaceHistory.hasRaceRanking(0) && !RaceHistory.hasRaceRanking(3)
                && !RaceHistory.hasRaceRanking(4), "solo modes have no race rank");
        check(RaceHistory.hasRaceRanking(1) && RaceHistory.hasRaceRanking(2), "competitive modes have ranks");
        h = RaceHistory.read("2147483647,0,0,0");
        h.add(new RaceHistory.Entry(3, 3, 1, 1, 60000, 0, 2, 1000));
        check(h.races == Integer.MAX_VALUE && RaceHistory.read(h.encode()).recent.get(0).metric == 1000,
                "history counter saturates and the challenge entry round-trips");
        System.out.println("RaceHistoryTest: PASS");
    }
}
