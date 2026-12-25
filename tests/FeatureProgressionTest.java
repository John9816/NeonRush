package com.neonrush.game;

import java.time.LocalDate;

public final class FeatureProgressionTest {
    private static void check(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }

    public static void main(String[] args) {
        Career career = new Career();
        int[] ranks = {1, 2, 3, 4, 5, 6};
        check(career.finish(0, ranks), "first career stage should finish");
        check(career.next == 1 && career.score(0) == 12, "career points and unlock");
        Career restored = Career.read(career.encode());
        check(restored.next == 1 && restored.score(0) == 12, "career persistence");
        check(!career.finish(0, ranks), "career cannot replay locked stage");

        DailyChallenge first = DailyChallenge.forDate(LocalDate.of(2026, 12, 25));
        DailyChallenge same = DailyChallenge.forDate(LocalDate.of(2026, 12, 25));
        check(first.equals(same), "daily challenge must be deterministic");
        DailyChallenge.Streak streak = DailyChallenge.Streak.EMPTY.claim(first.day());
        check(streak.count() == 1 && streak.claimed(first.day()), "daily streak claim");
        DailyChallenge.Streak continued = streak.claim(first.day() + 1);
        check(continued.count() == 2 && continued.best() == 2, "daily streak continuation");

        Progression progression = new Progression(300, 0, 1, 1, 1);
        check(progression.buy(0, 1) && progression.coins == 40, "garage purchase");
        check(!progression.buy(0, 2), "insufficient coins rejected");
        check(progression.evaluate(true, false, 0, 0, false, 0).contains("首胜"), "win achievement");
        check(progression.earned(0) && progression.coins == 120, "achievement reward");
        check(Progression.raceReward(3, 1, 3) == 43, "drift reward");
        System.out.println("PASS: FeatureProgressionTest");
    }
}
