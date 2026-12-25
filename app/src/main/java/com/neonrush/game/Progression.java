package com.neonrush.game;

import java.util.ArrayList;
import java.util.List;

final class Progression {
    record Award(String name, String goal, int coins) {}
    static final Award[] AWARDS = {
        new Award("首胜", "赢得一场竞速或淘汰赛", 80),
        new Award("漂移王", "单场漂移挑战达到 2400 分", 120),
        new Award("圈速突破", "刷新已建立的个人圈速纪录", 75),
        new Award("集齐座驾", "收藏全部五款车身", 180),
        new Award("冲刺专家", "通过冲刺的全部八个检查点", 80),
        new Award("生涯总冠军", "在赛季积分榜上夺冠", 200),
        new Award("连续出勤", "连续三天完成每日挑战", 100)
    };
    static final int[] BODY_PRICES = {0, 260, 680, 320, 440};
    static final int ALL_BODIES = (1 << BODY_PRICES.length) - 1;
    int coins, awards, bodies, wings, wheels;

    Progression(int coins, int awards, int bodies, int wings, int wheels) {
        this.coins = Math.max(0, coins);
        this.awards = awards;
        this.bodies = bodies | 1;
        this.wings = wings | 1;
        this.wheels = wheels | 1;
    }

    void credit(int amount) { coins = (int) Math.min(Integer.MAX_VALUE, (long) coins + Math.max(0, amount)); }
    boolean earned(int i) { return (awards & (1 << i)) != 0; }
    boolean owns(int group, int i) { return (((group == 0 ? bodies : group == 3 ? wings : wheels) >>> i) & 1) != 0; }
    static int price(int group, int index) {
        if (group == 0) return BODY_PRICES[index];
        return index == 0 ? 0 : (group == 3 ? 70 : 95) + index * 30;
    }
    boolean buy(int group, int index) {
        if (owns(group, index)) return false;
        int price = price(group, index);
        if (coins < price) return false;
        coins -= price;
        if (group == 0) bodies |= 1 << index;
        else if (group == 3) wings |= 1 << index;
        else wheels |= 1 << index;
        return true;
    }

    void preserveEquipped(int body, int wing, int wheel) {
        bodies |= 1 << body;
        wings |= 1 << wing;
        wheels |= 1 << wheel;
    }

    List<String> evaluate(boolean win, boolean record, int driftScore, int gates, boolean champion, int streak) {
        boolean[] reached = {win, driftScore >= 2400, record, (bodies & ALL_BODIES) == ALL_BODIES,
                gates == 8, champion, streak >= 3};
        List<String> unlocked = new ArrayList<>();
        for (int i = 0; i < reached.length; i++) {
            if (!reached[i] || earned(i)) continue;
            awards |= 1 << i;
            credit(AWARDS[i].coins());
            unlocked.add(AWARDS[i].name());
        }
        return unlocked;
    }

    static int raceReward(int mode, int position, int stars) {
        return (mode == 1 || mode == 2) ? 24 + 8 * Math.max(0, 6 - position) : 16 + 9 * stars;
    }
}
