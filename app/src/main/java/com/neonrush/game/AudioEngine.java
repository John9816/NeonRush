package com.neonrush.game;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Process;

/**
 * Fully procedural audio for APEX CIRCUIT.
 *
 * A single daemon thread synthesises 16-bit mono PCM at 44.1 kHz and streams it
 * to an AudioTrack (MODE_STREAM). The UI thread only writes volatile fields;
 * the synthesis loop never allocates. If the track cannot be created, audio
 * silently disables itself.
 *
 * Voices:
 *   - engine drone   : saw + sub octave through a one-pole lowpass, a little
 *                      roughness noise, pitch from rpm, level from speed.
 *   - road / wind    : filtered white noise proportional to speed.
 *   - SFX            : crash, boost whoosh, lap chime, finish fanfare, tick.
 * No background music.
 */
public final class AudioEngine {

    // ------------------------------------------------------------ format
    private static final int SAMPLE_RATE = 44100;
    private static final int BLOCK = 1024;              // samples per write
    private static final float MASTER_GAIN = 0.35f;     // keeps the mix below clipping
    private static final float TWO_PI = 6.2831853f;

    // ------------------------------------------------------------ engine
    private static final float ENGINE_IDLE_HZ = 52f;    // rpm 0
    private static final float ENGINE_MAX_HZ = 235f;    // rpm 1
    private static final float ENGINE_AMP = 0.40f;
    // ------------------------------------------------------------ drivetrain voicing
    /** Electric: higher whine, less sub/rumble, quieter. Petrol: deeper, more low end. */
    private static final float[] DRIVE_PITCH = {1.32f, 1.00f, 0.86f};
    private static final float[] DRIVE_LEVEL = {0.62f, 0.92f, 1.06f};
    private static final float[] DRIVE_SUB = {0.10f, 0.35f, 0.62f};
    private static final float[] DRIVE_LP_HZ = {2400f, 1200f, 760f};
    private static final float[] DRIVE_NOISE = {0.015f, 0.05f, 0.075f};
    // ------------------------------------------------------------ wind / tyres
    private static final float WIND_AMP = 0.16f;
    private static final float WIND_LP_HZ = 2600f;

    // ------------------------------------------------------------ SFX
    /** Event bitmask, mirrors nativeConsumeEvents(). */
    private static final int SFX_CRASH = 1;
    private static final int SFX_BOOST = 2;
    private static final int SFX_LAP = 4;
    private static final int SFX_FINISH = 8;
    private static final int SFX_TICK = 16;

    private static final float CRASH_SECONDS = 0.55f;
    private static final float BOOST_SECONDS = 0.95f;
    private static final float CHIME_NOTE_SECONDS = 0.12f;   // two notes
    private static final float FANFARE_NOTE_SECONDS = 0.15f; // three notes
    private static final float TICK_SECONDS = 0.075f;

    private static final int CRASH_SAMPLES = (int) (CRASH_SECONDS * SAMPLE_RATE);
    private static final int BOOST_SAMPLES = (int) (BOOST_SECONDS * SAMPLE_RATE);
    private static final int CHIME_HALF = (int) (CHIME_NOTE_SECONDS * SAMPLE_RATE);
    private static final int CHIME_SAMPLES = CHIME_HALF * 2;
    private static final int FANFARE_THIRD = (int) (FANFARE_NOTE_SECONDS * SAMPLE_RATE);
    private static final int FANFARE_SAMPLES = FANFARE_THIRD * 3;
    private static final int TICK_SAMPLES = (int) (TICK_SECONDS * SAMPLE_RATE);

    /** Two-note lap chime (A5 -> E6). */
    private static final float[] CHIME_HZ = {880.00f, 1318.51f};
    /** Three-note finish fanfare (D5 -> G5 -> D6). */
    private static final float[] FANFARE_HZ = {587.33f, 783.99f, 1174.66f};

    private static final float TICK_HZ_LOW = 880f;
    private static final float TICK_HZ_HIGH = 1450f;

    // ------------------------------------------------------------ shared with the UI thread
    private volatile boolean enabled = true;
    private volatile boolean running;
    private volatile boolean sfxCrash;
    private volatile boolean sfxBoost;
    private volatile boolean sfxLap;
    private volatile boolean sfxFinish;
    private volatile boolean sfxTick;
    /** Countdown seconds; used to pick the high "GO" tick pitch. */
    private volatile float countdown;
    /** Engine rpm 0..1 (pitch). */
    private volatile float rpm01;
    /** Speed in km/h (level of the engine + wind). */
    private volatile float speedKmh;
    /** 0 MENU, 1 PLAYING, 2 PAUSED, 3 RESULT. */
    private volatile int state = 0;
    /** 0 ELECTRIC, 1 HYBRID, 2 PETROL (nativeCarDriveType()). */
    private volatile int driveType = 2;

    private Thread thread;
    private AudioTrack track;

    // ------------------------------------------------------------ public API
    /** Starts the audio thread. No-op when already running or muted. */
    public synchronized void start() {
        if (running || !enabled) return;
        if (!openTrack()) {
            enabled = false;   // silently disable on devices without usable audio
            return;
        }
        running = true;
        thread = new Thread(this::audioLoop, "apex-audio");
        thread.setDaemon(true);
        thread.start();
    }

    /** Stops the audio thread and releases the track. */
    public synchronized void stop() {
        running = false;
        Thread t = thread;
        thread = null;
        if (t != null) {
            try {
                t.join(500L);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
        releaseTrack();
    }

    /** Mutes / unmutes, starting or stopping the thread as needed. */
    public synchronized void setEnabled(boolean on) {
        if (enabled == on) return;
        enabled = on;
        if (on) {
            start();
        } else {
            stop();
        }
    }

    public boolean isEnabled() {
        return enabled;
    }

    /** Engine pitch, 0..1 (nativeRpm()). */
    public void setRpm(float rpm) {
        rpm01 = Math.max(0f, Math.min(1f, rpm));
    }

    /** Road speed in km/h (nativeSpeedKmh()). */
    public void setSpeed(float kmh) {
        speedKmh = Math.max(0f, kmh);
    }

    /** Countdown seconds (nativeCountdown()); < 0 once the race is running. */
    public void setCountdown(float seconds) {
        countdown = seconds;
    }

    /** 0 MENU, 1 PLAYING, 2 PAUSED, 3 RESULT. */
    public void setState(int newState) {
        state = newState;
    }

    /** 0 ELECTRIC (quiet whine), 1 HYBRID (balanced), 2 PETROL (deep rumble). */
    public void setDriveType(int drive) {
        // Clamp to 0..2 without allocating; keep the audio loop allocation-free.
        driveType = drive < 0 ? 0 : (drive > 2 ? 2 : drive);
    }

    /**
     * Event bitmask from nativeConsumeEvents():
     * 1 crash, 2 boost, 4 lap complete, 8 race finished, 16 countdown tick.
     */
    public void trigger(int eventBits) {
        if ((eventBits & SFX_CRASH) != 0) sfxCrash = true;
        if ((eventBits & SFX_BOOST) != 0) sfxBoost = true;
        if ((eventBits & SFX_LAP) != 0) sfxLap = true;
        if ((eventBits & SFX_FINISH) != 0) sfxFinish = true;
        if ((eventBits & SFX_TICK) != 0) sfxTick = true;
    }

    // ------------------------------------------------------------ track setup
    private boolean openTrack() {
        try {
            final int minBuf = AudioTrack.getMinBufferSize(
                    SAMPLE_RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
            // ~2048 samples of buffering (2 blocks), never below the platform minimum.
            final int bufBytes = Math.max(minBuf, BLOCK * 2 * 2);
            final AudioTrack t = new AudioTrack.Builder()
                    .setAudioAttributes(new AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build())
                    .setAudioFormat(new AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(SAMPLE_RATE)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                            .build())
                    .setBufferSizeInBytes(bufBytes)
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build();
            if (t.getState() != AudioTrack.STATE_INITIALIZED) {
                t.release();
                return false;
            }
            track = t;      // store first so a failing play() still releases the track
            t.play();
            return true;
        } catch (Throwable t) {
            releaseTrack();
            return false;
        }
    }

    private void releaseTrack() {
        final AudioTrack t = track;
        track = null;
        if (t != null) {
            try {
                t.pause();
                t.flush();
                t.stop();
            } catch (Throwable ignored) {
                // best effort cleanup
            }
            try {
                t.release();
            } catch (Throwable ignored) {
                // best effort cleanup
            }
        }
    }

    // ------------------------------------------------------------ synthesis loop
    private void audioLoop() {
        try {
            Process.setThreadPriority(Process.THREAD_PRIORITY_URGENT_AUDIO);
        } catch (Throwable ignored) {
            // non-fatal
        }

        final short[] block = new short[BLOCK];

        // engine oscillators
        double engPhase = 0.0;
        double subPhase = 0.0;
        float engLp = 0f;
        float engAmpSm = 0f;

        // wind / road noise
        float windLp = 0f;
        float windAmpSm = 0f;
        final float windLpCoef = onePole(WIND_LP_HZ);

        // shared noise generator (xorshift32, allocation free)
        int rng = 0x1234567;

        // SFX state
        int crashLeft = 0;
        float crashHp = 0f, crashPrev = 0f;
        double crashPhase = 0.0;

        int boostLeft = 0;
        float boostLp = 0f;
        double boostPhase = 0.0;

        int chimeLeft = 0;
        double chimePhase = 0.0;

        int fanfareLeft = 0;
        double fanfarePhase = 0.0;

        int tickLeft = 0;
        double tickPhase = 0.0;
        double tickInc = 0.0;

        final float engAmpStep = 0.03f;   // per-block smoothing
        final float windAmpStep = 0.03f;

        // AudioTrack.write() blocks while the device drains, so the loop paces itself.
        while (running) {
            // ---- pick up SFX requests (cleared from the audio side) ----
            if (sfxCrash) {
                sfxCrash = false;
                crashLeft = CRASH_SAMPLES;
                crashHp = 0f;
                crashPrev = 0f;
                crashPhase = 0.0;
            }
            if (sfxBoost) {
                sfxBoost = false;
                boostLeft = BOOST_SAMPLES;
                boostLp = 0f;
                boostPhase = 0.0;
            }
            if (sfxLap) {
                sfxLap = false;
                chimeLeft = CHIME_SAMPLES;
                chimePhase = 0.0;
            }
            if (sfxFinish) {
                sfxFinish = false;
                fanfareLeft = FANFARE_SAMPLES;
                fanfarePhase = 0.0;
            }
            if (sfxTick) {
                sfxTick = false;
                tickLeft = TICK_SAMPLES;
                tickPhase = 0.0;
                // Short "go" beep is higher pitched than the 3-2-1 beeps.
                final float cd = countdown;
                tickInc = (cd >= 0f && cd < 0.6f ? TICK_HZ_HIGH : TICK_HZ_LOW) / SAMPLE_RATE;
            }

            // ---- per-block parameters ----
            final boolean playing = state == 1;
            final float rpm = rpm01;
            final float sp = Math.min(1f, speedKmh / 320f);

            final float engTarget = playing ? ENGINE_AMP * (0.28f + 0.72f * sp) : 0f;
            final float windTarget = playing ? WIND_AMP * sp * sp : 0f;
            // Drivetrain voicing, sampled once per block (no allocations).
            final int drv = driveType;
            final float driveLevel = DRIVE_LEVEL[drv];
            final float subMix = DRIVE_SUB[drv];
            final float noiseMix = DRIVE_NOISE[drv];
            final float driveLpCoef = onePole(DRIVE_LP_HZ[drv]);
            engAmpSm += (engTarget * driveLevel - engAmpSm) * engAmpStep;
            windAmpSm += (windTarget - windAmpSm) * windAmpStep;

            final double engFreq = (ENGINE_IDLE_HZ + (ENGINE_MAX_HZ - ENGINE_IDLE_HZ) * rpm)
                    * DRIVE_PITCH[drv];
            final double engInc = engFreq / SAMPLE_RATE;
            final double subInc = engFreq * 0.5 / SAMPLE_RATE;

            // ---- render one block ----
            for (int i = 0; i < BLOCK; i++) {
                float s = 0f;

                // engine: saw + sub octave, a touch of noise, one-pole lowpass
                if (engAmpSm > 0.0001f) {
                    engPhase += engInc;
                    if (engPhase >= 1.0) engPhase -= 1.0;
                    subPhase += subInc;
                    if (subPhase >= 1.0) subPhase -= 1.0;

                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);   // -1..1

                    final float saw = (float) (engPhase * 2.0 - 1.0);
                    final float sub = (float) (subPhase * 2.0 - 1.0);
                    final float raw = saw + sub * subMix + n * noiseMix;
                    engLp += (raw - engLp) * driveLpCoef;
                    s += engLp * engAmpSm;
                }

                // road / wind noise
                if (windAmpSm > 0.0001f) {
                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    windLp += (n - windLp) * windLpCoef;
                    s += windLp * windAmpSm;
                }

                // ---- crash: noise burst + falling thud ----
                if (crashLeft > 0) {
                    crashLeft--;
                    final float t = 1f - crashLeft / (float) CRASH_SAMPLES;   // 0 -> 1
                    final float env = (1f - t) * (1f - t);

                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    final float hp = n - crashPrev;
                    crashPrev = n;
                    crashHp += (hp - crashHp) * 0.55f;
                    s += crashHp * env * 0.55f;

                    crashPhase += (95.0 - 45.0 * t) / SAMPLE_RATE;
                    if (crashPhase >= 1.0) crashPhase -= 1.0;
                    s += (float) Math.sin(crashPhase * TWO_PI) * env * 0.35f;
                }

                // ---- boost: rising filtered whoosh ----
                if (boostLeft > 0) {
                    boostLeft--;
                    final float t = 1f - boostLeft / (float) BOOST_SAMPLES;   // 0 -> 1
                    final float env = (float) Math.sin(Math.PI * Math.min(1f, t * 1.15f));

                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    boostLp += (n - boostLp) * (0.05f + 0.42f * t);

                    boostPhase += (150.0 + 950.0 * t * t) / SAMPLE_RATE;
                    if (boostPhase >= 1.0) boostPhase -= 1.0;

                    s += (boostLp * 1.35f + (float) Math.sin(boostPhase * TWO_PI) * 0.32f) * env * 0.30f;
                }

                // ---- lap complete: short two-tone chime ----
                if (chimeLeft > 0) {
                    chimeLeft--;
                    final int idx = CHIME_SAMPLES - chimeLeft;        // 0..CHIME_SAMPLES-1
                    final int note = idx < CHIME_HALF ? 0 : 1;
                    final int local = idx - note * CHIME_HALF;
                    chimePhase += CHIME_HZ[note] / SAMPLE_RATE;
                    if (chimePhase >= 1.0) chimePhase -= 1.0;
                    float env = 1f - local / (float) CHIME_HALF;
                    env *= env;
                    s += (float) Math.sin(chimePhase * TWO_PI) * env * 0.30f;
                }

                // ---- race finish: three-note fanfare ----
                if (fanfareLeft > 0) {
                    fanfareLeft--;
                    final int idx = FANFARE_SAMPLES - fanfareLeft;
                    final int note = Math.min(2, idx / FANFARE_THIRD);
                    final int local = idx - note * FANFARE_THIRD;
                    fanfarePhase += FANFARE_HZ[note] / SAMPLE_RATE;
                    if (fanfarePhase >= 1.0) fanfarePhase -= 1.0;
                    float env = 1f - local / (float) FANFARE_THIRD;
                    env *= env;
                    final float ph = (float) fanfarePhase;
                    final float tri = ph < 0.5f ? (ph * 4f - 1f) : (3f - ph * 4f);
                    s += (tri * 0.5f + (float) Math.sin(fanfarePhase * TWO_PI) * 0.5f) * env * 0.28f;
                }

                // ---- countdown tick: short beep ----
                if (tickLeft > 0) {
                    tickLeft--;
                    tickPhase += tickInc;
                    if (tickPhase >= 1.0) tickPhase -= 1.0;
                    final float env = tickLeft / (float) TICK_SAMPLES;
                    s += (float) Math.sin(tickPhase * TWO_PI) * env * 0.26f;
                }

                // master gain + soft clip + 16-bit conversion
                s *= MASTER_GAIN;
                if (s > 0.98f) s = 0.98f;
                else if (s < -0.98f) s = -0.98f;
                block[i] = (short) (s * 32767f);
            }

            // ---- push to the device ----
            final AudioTrack trk = track;
            if (trk == null) break;
            int written = 0;
            while (written < BLOCK && running) {
                final int n = trk.write(block, written, BLOCK - written);
                if (n <= 0) break;
                written += n;
            }
        }
    }

    /** One-pole lowpass coefficient for a given cutoff frequency. */
    private static float onePole(float cutoffHz) {
        final float c = 1f - (float) Math.exp(-2.0 * Math.PI * cutoffHz / SAMPLE_RATE);
        return Math.max(0.0001f, Math.min(1f, c));
    }
}
