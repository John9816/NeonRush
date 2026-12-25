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

        check(Career.read(null).next == 0, "missing career data starts a new career");
        check(!career.finish(1, new int[]{1, 1, 3, 4, 5, 6}) && career.next == 1,
                "invalid standings must leave the active stage intact");

        DailyChallenge first = DailyChallenge.forDate(LocalDate.of(2026, 12, 25));
        DailyChallenge same = DailyChallenge.forDate(LocalDate.of(2026, 12, 25));
        check(first.equals(same), "daily challenge must be deterministic");
        DailyChallenge.Streak streak = DailyChallenge.Streak.EMPTY.claim(first.day());
        check(streak.count() == 1 && streak.claimed(first.day()), "daily streak claim");
        DailyChallenge.Streak continued = streak.claim(first.day() + 1);
        check(continued.count() == 2 && continued.best() == 2, "daily streak continuation");

        check(continued.claim(first.day() + 1).equals(continued), "same day cannot pay twice");
        check(continued.claim(first.day()).equals(continued), "clock rollback cannot pay twice");
        check(continued.current(first.day() + 2) == 2 && continued.current(first.day() + 3) == 0,
                "streak stays active until a full day is missed");
        check(continued.claim(first.day() + 3).count() == 1, "missed day restarts streak");
        check(new DailyChallenge.Streak(first.day(), Integer.MAX_VALUE, Integer.MAX_VALUE)
                .claim(first.day() + 1).count() == Integer.MAX_VALUE, "streak must not overflow");
        DailyChallenge race = new DailyChallenge(first.day(), 1, 1, 3);
        check(!race.meets(1, 1, 0, 0) && !race.meets(1, 1, -1, 0), "invalid ranks cannot earn a reward");
        check(race.meets(1, 1, 3, 0) && !race.meets(1, 1, 4, 0), "daily rank cutoff");

        Progression progression = new Progression(0, 0);
        check(progression.evaluate(true, false, 0, 0, false, 0, 0, 5).contains("首胜"), "win achievement");
        check(progression.earned(0), "achievement persistence state");
        check(progression.evaluate(false, false, 0, 0, false, 0, 1, 5).isEmpty(), "first body usage");
        progression.evaluate(false, false, 0, 0, false, 0, 2, 5);
        progression.evaluate(false, false, 0, 0, false, 0, 3, 5);
        check(progression.evaluate(false, false, 0, 0, false, 0, 4, 5).contains("百变座驾"), "all free bodies used in races");
        check(!progression.evaluate(false, false, 2400, 0, false, 0, 4, 5).isEmpty(), "drift achievement");
        check(TrackCatalog.TITLES.length == 5, "two rally tracks registered");
        Career fullSeason = new Career();
        for (int i = 0; i < Career.STAGES.length; i++) {
            int[] field = {1, 2, 3, 4, 5, 6};
            Career.Stage stage = Career.STAGES[i];
            check(stage.track() >= 0 && stage.track() < TrackCatalog.TITLES.length, "career track valid");
            check(fullSeason.finish(i, field), "career stage advances");
        }
        check(fullSeason.complete() && Career.STAGES.length >= 5, "career includes both rally rounds");
        System.out.println("PASS: FeatureProgressionTest");
    }
}
