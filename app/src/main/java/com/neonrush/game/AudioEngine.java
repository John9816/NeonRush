package com.neonrush.game;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Process;

/**
 * Fully procedural audio for NeonRush (极夜狂飙).
 *
 * A single daemon thread synthesises 16-bit mono PCM at 44.1 kHz and streams it
 * to an AudioTrack (MODE_STREAM). The UI thread only writes volatile fields;
 * the synthesis loop never allocates. If the track cannot be created, audio
 * silently disables itself.
 *
 * Voices:
 *   - engine drone   : saw + sub octave through a one-pole lowpass, a little
 *                      roughness noise, pitch from rpm (including pre-rev during countdown).
 *   - road / wind    : filtered white noise proportional to speed.
 *   - drift tyres    : band-shaped friction hiss + subtle dual-tone squeal driven by drift intensity.
 *   - SFX            : crash, big nitro whoosh, drift mini-boost, boost-pad sweep,
 *                      lap chime, finish fanfare, countdown beep & GO chord.
 */
public final class AudioEngine {

    // ------------------------------------------------------------ format
    private static final int SAMPLE_RATE = 44100;
    private static final int BLOCK = 1024;              // samples per write
    private static final float MASTER_GAIN = 0.32f;     // comfortable volume, never harsh
    private static final float TWO_PI = 6.2831853f;

    // ------------------------------------------------------------ engine
    private static final float ENGINE_IDLE_HZ = 52f;    // rpm 0
    private static final float ENGINE_MAX_HZ = 240f;    // rpm 1
    private static final float ENGINE_AMP = 0.38f;
    // ------------------------------------------------------------ drivetrain voicing
    /** Electric: higher whine, less sub/rumble, quieter. Petrol: deeper, more low end. */
    private static final float[] DRIVE_PITCH = {1.32f, 1.00f, 0.86f};
    private static final float[] DRIVE_LEVEL = {0.62f, 0.92f, 1.04f};
    private static final float[] DRIVE_SUB = {0.10f, 0.35f, 0.60f};
    private static final float[] DRIVE_LP_HZ = {2400f, 1200f, 780f};
    private static final float[] DRIVE_NOISE = {0.015f, 0.05f, 0.072f};
    // ------------------------------------------------------------ wind / drift tyres
    private static final float WIND_AMP = 0.14f;
    private static final float WIND_LP_HZ = 2400f;
    private static final float DRIFT_AMP = 0.24f;

    // ------------------------------------------------------------ SFX event bitmask (mirrors game.cpp)
    private static final int SFX_CRASH = 1;
    private static final int SFX_BOOST = 2;
    private static final int SFX_LAP = 4;
    private static final int SFX_FINISH = 8;
    private static final int SFX_TICK = 16;
    private static final int SFX_MINI_BOOST = 64;
    private static final int SFX_PAD_BOOST = 128;
    private static final int SFX_GO = 256;

    private static final float CRASH_SECONDS = 0.52f;
    private static final float BOOST_SECONDS = 1.05f;
    private static final float MINI_BOOST_SECONDS = 0.42f;
    private static final float PAD_BOOST_SECONDS = 0.68f;
    private static final float CHIME_NOTE_SECONDS = 0.12f;   // two notes
    private static final float FANFARE_NOTE_SECONDS = 0.15f; // three notes
    private static final float TICK_SECONDS = 0.11f;
    private static final float GO_SECONDS = 0.28f;

    private static final int CRASH_SAMPLES = (int) (CRASH_SECONDS * SAMPLE_RATE);
    private static final int BOOST_SAMPLES = (int) (BOOST_SECONDS * SAMPLE_RATE);
    private static final int MINI_BOOST_SAMPLES = (int) (MINI_BOOST_SECONDS * SAMPLE_RATE);
    private static final int PAD_BOOST_SAMPLES = (int) (PAD_BOOST_SECONDS * SAMPLE_RATE);
    private static final int CHIME_HALF = (int) (CHIME_NOTE_SECONDS * SAMPLE_RATE);
    private static final int CHIME_SAMPLES = CHIME_HALF * 2;
    private static final int FANFARE_THIRD = (int) (FANFARE_NOTE_SECONDS * SAMPLE_RATE);
    private static final int FANFARE_SAMPLES = FANFARE_THIRD * 3;
    private static final int TICK_SAMPLES = (int) (TICK_SECONDS * SAMPLE_RATE);
    private static final int GO_SAMPLES = (int) (GO_SECONDS * SAMPLE_RATE);

    /** Two-note lap chime (A5 -> E6). */
    private static final float[] CHIME_HZ = {880.00f, 1318.51f};
    /** Three-note finish fanfare (D5 -> G5 -> D6). */
    private static final float[] FANFARE_HZ = {587.33f, 783.99f, 1174.66f};

    private static final float TICK_HZ = 659.25f;       // E5 clean countdown pip
    private static final float GO_HZ_ROOT = 1046.50f;   // C6
    private static final float GO_HZ_FIFTH = 1567.98f;  // G6

    // ------------------------------------------------------------ synthwave BGM notes (D minor pentatonic)
    private static final float[] BGM_BASS_HZ = {
            73.42f, 73.42f, 87.31f, 87.31f, 65.41f, 65.41f, 55.00f, 65.41f
    };
    private static final float[] BGM_ARP_HZ = {
            293.66f, 349.23f, 440.00f, 523.25f, 440.00f, 349.23f, 329.63f, 293.66f,
            349.23f, 440.00f, 587.33f, 523.25f, 440.00f, 392.00f, 329.63f, 261.63f
    };
    private static final int BGM_STEP_SAMPLES = (int) (SAMPLE_RATE * 60.0 / 128.0 / 4.0); // 16th note @ 128 BPM

    // ------------------------------------------------------------ shared with the UI thread
    private volatile boolean enabled = true;        // legacy SFX toggle
    private volatile float sfxVolume = 0.85f;
    private volatile boolean bgmEnabled = true;
    private volatile float bgmVolume = 0.45f;
    private volatile boolean lifecyclePaused = false;
    private volatile boolean running;
    private volatile boolean sfxCrash;
    private volatile boolean sfxBoost;
    private volatile boolean sfxMiniBoost;
    private volatile boolean sfxPadBoost;
    private volatile boolean sfxLap;
    private volatile boolean sfxFinish;
    private volatile boolean sfxTick;
    private volatile boolean sfxGo;
    /** Countdown seconds; >0 during 3-2-1 countdown. */
    private volatile float countdown;
    /** Engine rpm 0..1 (pitch). */
    private volatile float rpm01;
    /** Speed in km/h (level of the engine + wind). */
    private volatile float speedKmh;
    /** Drift intensity 0..1 (controls tyre screech/friction). */
    private volatile float driftIntensity;
    /** 0 MENU, 1 PLAYING, 2 PAUSED, 3 RESULT, 4 WORKSHOP. */
    private volatile int state = 0;
    /** 0 ELECTRIC, 1 HYBRID, 2 PETROL (nativeCarDriveType()). */
    private volatile int driveType = 2;

    private Thread thread;
    private AudioTrack track;

    // ------------------------------------------------------------ public API
    /** Starts the audio thread if either SFX or BGM is enabled and not lifecycle-paused. */
    public synchronized void start() {
        if (running || lifecyclePaused) return;
        if (!enabled && !bgmEnabled) return;
        if (!openTrack()) {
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

    /** Mutes / unmutes SFX (legacy API preserved). */
    public synchronized void setEnabled(boolean on) {
        if (enabled == on) return;
        enabled = on;
        syncThreadState();
    }

    public boolean isEnabled() {
        return enabled;
    }

    public synchronized void applySettings(boolean sfxOn, float sfxVol, boolean bgmOn, float bgmVol) {
        enabled = sfxOn;
        sfxVolume = Math.max(0f, Math.min(1f, sfxVol));
        bgmEnabled = bgmOn;
        bgmVolume = Math.max(0f, Math.min(1f, bgmVol));
        syncThreadState();
    }

    public synchronized void setLifecyclePaused(boolean paused) {
        lifecyclePaused = paused;
        if (paused) {
            stop();
        } else {
            syncThreadState();
        }
    }

    private void syncThreadState() {
        if (lifecyclePaused) {
            stop();
            return;
        }
        if (enabled || bgmEnabled) {
            start();
        } else {
            stop();
        }
    }

    /** Engine pitch, 0..1 (nativeRpm()). */
    public void setRpm(float rpm) {
        rpm01 = Math.max(0f, Math.min(1f, rpm));
    }

    /** Road speed in km/h (nativeSpeedKmh()). */
    public void setSpeed(float kmh) {
        speedKmh = Math.max(0f, kmh);
    }

    /** Drift friction intensity, 0..1 (nativeDriftIntensity()). */
    public void setDriftIntensity(float intensity) {
        driftIntensity = Math.max(0f, Math.min(1f, intensity));
    }

    /** Countdown seconds (nativeCountdown()); <= 0 once the race is running. */
    public void setCountdown(float seconds) {
        countdown = seconds;
    }

    /** 0 MENU, 1 PLAYING, 2 PAUSED, 3 RESULT, 4 WORKSHOP. */
    public void setState(int newState) {
        state = newState;
    }

    /** 0 ELECTRIC (quiet whine), 1 HYBRID (balanced), 2 PETROL (deep rumble). */
    public void setDriveType(int drive) {
        driveType = drive < 0 ? 0 : (drive > 2 ? 2 : drive);
    }

    /**
     * Event bitmask from nativeConsumeEvents():
     * 1 crash, 2 boost, 4 lap, 8 finish, 16 countdown tick,
     * 64 drift mini-boost, 128 boost pad, 256 GO launch.
     */
    public void trigger(int eventBits) {
        if ((eventBits & SFX_CRASH) != 0) sfxCrash = true;
        if ((eventBits & SFX_BOOST) != 0) sfxBoost = true;
        if ((eventBits & SFX_MINI_BOOST) != 0) sfxMiniBoost = true;
        if ((eventBits & SFX_PAD_BOOST) != 0) sfxPadBoost = true;
        if ((eventBits & SFX_LAP) != 0) sfxLap = true;
        if ((eventBits & SFX_FINISH) != 0) sfxFinish = true;
        if ((eventBits & SFX_TICK) != 0) sfxTick = true;
        if ((eventBits & SFX_GO) != 0) sfxGo = true;
    }

    // ------------------------------------------------------------ track setup
    private boolean openTrack() {
        try {
            final int minBuf = AudioTrack.getMinBufferSize(
                    SAMPLE_RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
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
            track = t;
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
            }
            try {
                t.release();
            } catch (Throwable ignored) {
            }
        }
    }

    // ------------------------------------------------------------ synthesis loop
    private void audioLoop() {
        try {
            Process.setThreadPriority(Process.THREAD_PRIORITY_URGENT_AUDIO);
        } catch (Throwable ignored) {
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

        // drift tyre screech / friction
        float driftAmpSm = 0f;
        float driftLp = 0f;
        float driftHpPrev = 0f;
        double driftOsc1 = 0.0;
        double driftOsc2 = 0.0;
        final float driftLpCoef = onePole(2200f);

        // shared noise generator (xorshift32, allocation free)
        int rng = 0x1234567;

        // SFX state
        int crashLeft = 0;
        float crashHp = 0f, crashPrev = 0f;
        double crashPhase = 0.0;

        int boostLeft = 0;
        float boostLp = 0f;
        double boostPhase = 0.0;
        double boostSubPhase = 0.0;

        int miniLeft = 0;
        float miniLp = 0f;
        double miniPhase = 0.0;

        int padLeft = 0;
        float padLp = 0f;
        double padPhase1 = 0.0;
        double padPhase2 = 0.0;

        int chimeLeft = 0;
        double chimePhase = 0.0;

        int fanfareLeft = 0;
        double fanfarePhase = 0.0;

        int tickLeft = 0;
        double tickPhase = 0.0;

        int goLeft = 0;
        double goPhase1 = 0.0;
        double goPhase2 = 0.0;

        // procedural synthwave BGM state (zero heap allocation)
        int bgmSample = 0;
        double bgmBassPhase = 0.0;
        double bgmArpPhase = 0.0;
        double bgmPadPhase1 = 0.0;
        double bgmPadPhase2 = 0.0;
        float bgmBassLp = 0f;
        float bgmAmpSm = 0f;
        final float bgmLpCoef = onePole(520f);

        final float engAmpStep = 0.04f;
        final float windAmpStep = 0.03f;
        final float driftAmpStep = 0.08f;

        while (running) {
            // ---- pick up SFX requests ----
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
                boostSubPhase = 0.0;
            }
            if (sfxMiniBoost) {
                sfxMiniBoost = false;
                miniLeft = MINI_BOOST_SAMPLES;
                miniLp = 0f;
                miniPhase = 0.0;
            }
            if (sfxPadBoost) {
                sfxPadBoost = false;
                padLeft = PAD_BOOST_SAMPLES;
                padLp = 0f;
                padPhase1 = 0.0;
                padPhase2 = 0.0;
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
            }
            if (sfxGo) {
                sfxGo = false;
                goLeft = GO_SAMPLES;
                goPhase1 = 0.0;
                goPhase2 = 0.0;
            }

            // ---- per-block parameters ----
            final boolean playing = state == 1;
            final float rpm = rpm01;
            final float sp = Math.min(1f, speedKmh / 320f);
            final float cd = countdown;

            // Respond to pre-rev during countdown as well as normal driving speed
            final float revBoost = (cd > 0f) ? (rpm * 0.55f) : (0.28f + 0.72f * sp);
            final float engTarget = playing ? ENGINE_AMP * revBoost : 0f;
            final float windTarget = (playing && cd <= 0f) ? WIND_AMP * sp * sp : 0f;
            final float driftTarget = (playing && cd <= 0f) ? DRIFT_AMP * driftIntensity : 0f;

            final int drv = driveType;
            final float driveLevel = DRIVE_LEVEL[drv];
            final float subMix = DRIVE_SUB[drv];
            final float noiseMix = DRIVE_NOISE[drv];
            final float driveLpCoef = onePole(DRIVE_LP_HZ[drv]);
            engAmpSm += (engTarget * driveLevel - engAmpSm) * engAmpStep;
            windAmpSm += (windTarget - windAmpSm) * windAmpStep;
            driftAmpSm += (driftTarget - driftAmpSm) * driftAmpStep;

            final double engFreq = (ENGINE_IDLE_HZ + (ENGINE_MAX_HZ - ENGINE_IDLE_HZ) * rpm)
                    * DRIVE_PITCH[drv];
            final double engInc = engFreq / SAMPLE_RATE;
            final double subInc = engFreq * 0.5 / SAMPLE_RATE;
            final double driftInc1 = (820.0 + 180.0 * sp) / SAMPLE_RATE;
            final double driftInc2 = (1240.0 + 220.0 * sp) / SAMPLE_RATE;

            final float sfxGain = enabled ? sfxVolume : 0f;
            final boolean isPausedState = (state == 2);
            final float bgmTarget = (bgmEnabled && !isPausedState) ? bgmVolume * (playing ? 0.30f : 0.20f) : 0f;
            bgmAmpSm += (bgmTarget - bgmAmpSm) * 0.05f;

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
                    final float n = (rng >> 8) * (1f / 8388608f);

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

                // drift tyre friction: band-shaped noise + soft dual-harmonic tyre squeal
                if (driftAmpSm > 0.0002f) {
                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    final float hp = n - driftHpPrev * 0.82f;
                    driftHpPrev = n;
                    driftLp += (hp - driftLp) * driftLpCoef;

                    driftOsc1 += driftInc1;
                    if (driftOsc1 >= 1.0) driftOsc1 -= 1.0;
                    driftOsc2 += driftInc2;
                    if (driftOsc2 >= 1.0) driftOsc2 -= 1.0;
                    final float squeal = (float) Math.sin(driftOsc1 * TWO_PI) * 0.20f
                            + (float) Math.sin(driftOsc2 * TWO_PI) * 0.10f;
                    s += (driftLp * 0.95f + squeal) * driftAmpSm;
                }

                // ---- crash: noise burst + falling thud ----
                if (crashLeft > 0) {
                    crashLeft--;
                    final float t = 1f - crashLeft / (float) CRASH_SAMPLES;
                    final float env = (1f - t) * (1f - t);

                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    final float hp = n - crashPrev;
                    crashPrev = n;
                    crashHp += (hp - crashHp) * 0.55f;
                    s += crashHp * env * 0.50f;

                    crashPhase += (98.0 - 48.0 * t) / SAMPLE_RATE;
                    if (crashPhase >= 1.0) crashPhase -= 1.0;
                    s += (float) Math.sin(crashPhase * TWO_PI) * env * 0.36f;
                }

                // ---- big nitro boost: deep jet whoosh + rising turbine ----
                if (boostLeft > 0) {
                    boostLeft--;
                    final float t = 1f - boostLeft / (float) BOOST_SAMPLES;
                    final float env = (float) Math.sin(Math.PI * Math.min(1f, t * 1.12f));

                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    boostLp += (n - boostLp) * (0.06f + 0.45f * t);

                    boostPhase += (165.0 + 980.0 * t * t) / SAMPLE_RATE;
                    if (boostPhase >= 1.0) boostPhase -= 1.0;
                    boostSubPhase += (72.0 + 48.0 * t) / SAMPLE_RATE;
                    if (boostSubPhase >= 1.0) boostSubPhase -= 1.0;

                    s += (boostLp * 1.30f
                            + (float) Math.sin(boostPhase * TWO_PI) * 0.28f
                            + (float) Math.sin(boostSubPhase * TWO_PI) * 0.24f) * env * 0.32f;
                }

                // ---- drift mini-boost: snappy short turbo pop ----
                if (miniLeft > 0) {
                    miniLeft--;
                    final float t = 1f - miniLeft / (float) MINI_BOOST_SAMPLES;
                    final float env = (1f - t) * (float) Math.sin(Math.PI * Math.min(1f, t * 2.2f + 0.1f));

                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    miniLp += (n - miniLp) * (0.14f + 0.35f * t);

                    miniPhase += (260.0 + 620.0 * t) / SAMPLE_RATE;
                    if (miniPhase >= 1.0) miniPhase -= 1.0;
                    s += (miniLp * 0.85f + (float) Math.sin(miniPhase * TWO_PI) * 0.36f) * env * 0.28f;
                }

                // ---- boost pad: futuristic ascending chord sweep + air rush ----
                if (padLeft > 0) {
                    padLeft--;
                    final float t = 1f - padLeft / (float) PAD_BOOST_SAMPLES;
                    final float env = (1f - t * 0.85f) * Math.min(1f, t * 14f);

                    rng ^= rng << 13;
                    rng ^= rng >>> 17;
                    rng ^= rng << 5;
                    final float n = (rng >> 8) * (1f / 8388608f);
                    padLp += (n - padLp) * (0.10f + 0.40f * t);

                    padPhase1 += (380.0 + 740.0 * t) / SAMPLE_RATE;
                    if (padPhase1 >= 1.0) padPhase1 -= 1.0;
                    padPhase2 += (570.0 + 1110.0 * t) / SAMPLE_RATE;
                    if (padPhase2 >= 1.0) padPhase2 -= 1.0;

                    final float sweep = (float) Math.sin(padPhase1 * TWO_PI) * 0.34f
                            + (float) Math.sin(padPhase2 * TWO_PI) * 0.20f;
                    s += (sweep + padLp * 0.72f) * env * 0.28f;
                }

                // ---- lap complete: short two-tone chime ----
                if (chimeLeft > 0) {
                    chimeLeft--;
                    final int idx = CHIME_SAMPLES - chimeLeft;
                    final int note = idx < CHIME_HALF ? 0 : 1;
                    final int local = idx - note * CHIME_HALF;
                    chimePhase += CHIME_HZ[note] / SAMPLE_RATE;
                    if (chimePhase >= 1.0) chimePhase -= 1.0;
                    float env = 1f - local / (float) CHIME_HALF;
                    env *= env;
                    s += (float) Math.sin(chimePhase * TWO_PI) * env * 0.28f;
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
                    s += (tri * 0.5f + (float) Math.sin(fanfarePhase * TWO_PI) * 0.5f) * env * 0.26f;
                }

                // ---- countdown 3-2-1 beep ----
                if (tickLeft > 0) {
                    tickLeft--;
                    tickPhase += TICK_HZ / SAMPLE_RATE;
                    if (tickPhase >= 1.0) tickPhase -= 1.0;
                    final float env = tickLeft / (float) TICK_SAMPLES;
                    s += (float) Math.sin(tickPhase * TWO_PI) * env * 0.28f;
                }

                // ---- countdown GO launch chord ----
                if (goLeft > 0) {
                    goLeft--;
                    goPhase1 += GO_HZ_ROOT / SAMPLE_RATE;
                    if (goPhase1 >= 1.0) goPhase1 -= 1.0;
                    goPhase2 += GO_HZ_FIFTH / SAMPLE_RATE;
                    if (goPhase2 >= 1.0) goPhase2 -= 1.0;
                    final float env = goLeft / (float) GO_SAMPLES;
                    final float chord = (float) Math.sin(goPhase1 * TWO_PI) * 0.65f
                            + (float) Math.sin(goPhase2 * TWO_PI) * 0.35f;
                    s += chord * env * 0.34f;
                }

                // scale SFX & engine voices by independent sfxGain
                s *= sfxGain;

                // ---- procedural neon-synthwave BGM voice ----
                if (bgmAmpSm > 0.0002f) {
                    final int step = bgmSample / BGM_STEP_SAMPLES;
                    final int stepLocal = bgmSample - step * BGM_STEP_SAMPLES;
                    bgmSample++;
                    if (bgmSample >= BGM_STEP_SAMPLES * 64) bgmSample = 0;

                    final float bassHz = BGM_BASS_HZ[(step / 8) & 7];
                    bgmBassPhase += bassHz / SAMPLE_RATE;
                    if (bgmBassPhase >= 1.0) bgmBassPhase -= 1.0;
                    final float bassRaw = (float) (bgmBassPhase * 2.0 - 1.0);
                    bgmBassLp += (bassRaw - bgmBassLp) * bgmLpCoef;
                    final float stepEnv = 1f - stepLocal / (float) BGM_STEP_SAMPLES;
                    final float bassGate = ((step & 1) == 0 || playing) ? (0.35f + 0.65f * stepEnv) : 0.25f;

                    final float arpHz = BGM_ARP_HZ[step & 15];
                    bgmArpPhase += arpHz / SAMPLE_RATE;
                    if (bgmArpPhase >= 1.0) bgmArpPhase -= 1.0;
                    final float arpPh = (float) bgmArpPhase;
                    final float arpTri = arpPh < 0.5f ? (arpPh * 4f - 1f) : (3f - arpPh * 4f);
                    final float arpEnv = stepEnv * stepEnv;
                    final float arpMix = playing ? 0.28f : 0.16f;

                    bgmPadPhase1 += (bassHz * 2.0) / SAMPLE_RATE;
                    if (bgmPadPhase1 >= 1.0) bgmPadPhase1 -= 1.0;
                    bgmPadPhase2 += (bassHz * 3.0) / SAMPLE_RATE;
                    if (bgmPadPhase2 >= 1.0) bgmPadPhase2 -= 1.0;
                    final float pad = ((float) Math.sin(bgmPadPhase1 * TWO_PI)
                            + (float) Math.sin(bgmPadPhase2 * TWO_PI) * 0.6f) * 0.14f;

                    s += (bgmBassLp * bassGate * 0.45f + arpTri * arpEnv * arpMix + pad) * bgmAmpSm;
                }

                // master gain + smooth soft clip + 16-bit conversion
                s *= MASTER_GAIN;
                s = s / (1f + Math.abs(s) * 0.35f);
                if (s > 0.96f) s = 0.96f;
                else if (s < -0.96f) s = -0.96f;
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
