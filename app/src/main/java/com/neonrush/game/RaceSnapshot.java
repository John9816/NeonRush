package com.neonrush.game;

/** Reusable buffer populated from a single simulation tick under the native state lock. */
final class RaceSnapshot {
    private static final ThreadLocal<RaceSnapshot> QUERY = ThreadLocal.withInitial(RaceSnapshot::new);
    private final float[] data = new float[23];

    private static native void read(float[] out);

    void refresh() { read(data); }

    static RaceSnapshot readCurrent() {
        RaceSnapshot snapshot = QUERY.get();
        snapshot.refresh();
        return snapshot;
    }

    int state() { return (int) data[0]; }
    float speedKmh() { return data[1]; }
    int gear() { return (int) data[2]; }
    float rpm() { return data[3]; }
    int position() { return (int) data[4]; }
    int totalCars() { return (int) data[5]; }
    int lap() { return (int) data[6]; }
    int totalLaps() { return (int) data[7]; }
    int lapTimeMs() { return (int) data[8]; }
    int bestLapMs() { return (int) data[9]; }
    int lastLapMs() { return (int) data[10]; }
    int raceTimeMs() { return (int) data[11]; }
    float countdown() { return data[12]; }
    float boost() { return data[13]; }
    int mode() { return (int) data[14]; }
    float driftIntensity() { return data[15]; }
    int boostState() { return (int) data[16]; }
    float playerSteer() { return data[17]; }
    int lapDeltaMs() { return (int) data[18]; }
    float remaining() { return data[20]; }
    int driftScore() { return (int) data[21]; }
    int gates() { return (int) data[22]; }
    float fps() { return data[19]; }
}
