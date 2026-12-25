package com.neonrush.game;

import java.util.ArrayList;
import java.util.List;

final class Progression {
    record Award(String name, String goal) {}
    static final Award[] AWARDS = {
        new Award("首胜", "赢得一场竞速或淘汰赛"),
        new Award("漂移王", "单场漂移挑战达到 2400 分"),
        new Award("圈速突破", "刷新已建立的个人圈速纪录"),
        new Award("百变座驾", "使用全部五款车身各完成一次比赛"),
        new Award("冲刺专家", "通过冲刺的全部八个检查点"),
        new Award("生涯总冠军", "在赛季积分榜上夺冠"),
        new Award("连续出勤", "连续三天完成每日挑战")
    };
    int awards, racedBodies;

    Progression(int awards, int racedBodies) {
        this.awards = awards;
        this.racedBodies = racedBodies;
    }

    int awardCount() { return Integer.bitCount(awards & ((1 << AWARDS.length) - 1)); }
    boolean earned(int i) { return (awards & (1 << i)) != 0; }
    List<String> evaluate(boolean win, boolean record, int driftScore, int gates, boolean champion, int streak,
                          int body, int bodyCount) {
        if (body >= 0 && body < bodyCount) racedBodies |= 1 << body;
        int allBodies = (1 << bodyCount) - 1;
        boolean[] reached = {win, driftScore >= 2400, record, bodyCount > 0 && (racedBodies & allBodies) == allBodies,
                gates == 8, champion, streak >= 3};
        List<String> unlocked = new ArrayList<>();
        for (int i = 0; i < reached.length; i++) {
            if (!reached[i] || earned(i)) continue;
            awards |= 1 << i;
            unlocked.add(AWARDS[i].name());
        }
        return unlocked;
    }
}
