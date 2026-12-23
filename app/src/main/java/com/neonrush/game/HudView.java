package com.neonrush.game;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.View;

import java.util.Locale;

/**
 * QQ-Speed-inspired in-race HUD for NeonRush (极夜狂飙), drawn on a Canvas over the GL surface.
 *
 * Layout (landscape, zero overlap with RaceControlsView on 640x360..2772x1272):
 *   - Top-left     : Rank (e.g. 1/6) + Lap badge, and Minimap directly beneath it.
 *   - Top-right    : Lap times (current / best / last / total) + vehicle tag.
 *   - Bottom-right : Circular speedometer (ticks, needle, digital km/h, gear) + hugging arc nitro gauge.
 *   - Center       : 3-2-1-GO animated countdown, drift/boost/pad callouts, lap & off-track banners.
 */
public class HudView extends View {

    // ------------------------------------------------------------ palette
    private static final int WHITE = 0xFFF5F8FF;
    private static final int GREY = 0xFFA4B3C8;
    private static final int CYAN = 0xFF00F0FF;
    private static final int MAGENTA = 0xFFFF38C4;
    private static final int RED = 0xFFFF3358;
    private static final int AMBER = 0xFFFFC228;
    private static final int GOLD = 0xFFFFDF40;
    private static final int GREEN = 0xFF28FF8A;
    private static final int PANEL_BG = 0xD20A1426;
    private static final int PANEL_BORDER = 0x8838B8E8;
    private static final int TRACK_CASING = 0xAA050A14;
    private static final int TRACK_LINE = 0xFF38ECFF;

    // ------------------------------------------------------------ boost-state bitmask (mirrors game.cpp)
    public static final int BOOST_DRIFTING = 1;
    public static final int BOOST_MINI = 2;
    public static final int BOOST_BIG_NITRO = 4;
    public static final int BOOST_NITRO = 8;
    public static final int BOOST_PAD = 16;

    // ------------------------------------------------------------ timing
    private static final float CRASH_FLASH_SECONDS = 0.35f;
    private static final float LAP_FLASH_SECONDS = 1.50f;
    private static final float GO_SECONDS = 0.88f;
    private static final float OFF_TRACK_SECONDS = 1.15f;
    private static final float CALLOUT_SECONDS = 0.95f;

    // ------------------------------------------------------------ preallocated paints & geometry
    private final Paint numPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint rightPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint centerPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint labelPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint shapePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint arcPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint mapPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint needlePaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final RectF tmpRect = new RectF();
    private final RectF dialRect = new RectF();
    private final RectF nitroRect = new RectF();
    private final Path trackPath = new Path();
    private final Path arrowPath = new Path();
    private final Path vignettePath = new Path();

    // ------------------------------------------------------------ values pushed from MainActivity
    private int mode;
    private int position = 1;
    private int totalCars = 1;
    private int lap = 1;
    private int totalLaps = 3;
    private int lapTimeMs;
    private int bestLapMs;
    private int lastLapMs;
    private int raceTimeMs;
    private int sessionBestMs;
    private float speedKmh;
    private int gear = 1;
    private float rpm;
    private float boost;
    private float countdown = -1f;
    private float driftIntensity;
    private int boostState;

    private String carName = "";
    private int carDrive = -1;
    private boolean showFps = false;
    private float fpsValue = 60f;
    private int controlSize = GameSettings.CTRL_SIZE_NORMAL;

    // minimap snapshot (reallocated only when count grows)
    private float[] mapPts = new float[0];
    private int mapCount;
    private float[] carData = new float[0];
    private int carCount;

    // ------------------------------------------------------------ animation state (UI thread only)
    private long lastDrawNanos;
    private float animClock;
    private float crashFlash;
    private float lapFlash;
    private long goStartNanos = -1L;
    private long offTrackNanos = -1L;
    private long calloutStartNanos = -1L;
    private String calloutText = "";
    private int calloutColor = CYAN;
    private float lastCountdown = -1f;

    public HudView(Context context) {
        super(context);
        setClickable(false);
        setFocusable(false);
        setWillNotDraw(false);

        final Typeface bold = Typeface.create(Typeface.DEFAULT_BOLD, Typeface.BOLD);
        final Typeface condensed = Typeface.create("sans-serif-condensed", Typeface.BOLD);
        final Typeface mono = Typeface.create(Typeface.MONOSPACE, Typeface.BOLD);

        numPaint.setTypeface(condensed);
        numPaint.setTextAlign(Paint.Align.LEFT);
        numPaint.setLetterSpacing(0.05f);

        rightPaint.setTypeface(mono);
        rightPaint.setTextAlign(Paint.Align.RIGHT);

        centerPaint.setTypeface(bold);
        centerPaint.setTextAlign(Paint.Align.CENTER);
        centerPaint.setLetterSpacing(0.03f);

        labelPaint.setTypeface(bold);
        labelPaint.setTextAlign(Paint.Align.LEFT);
        labelPaint.setLetterSpacing(0.02f);

        shapePaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeCap(Paint.Cap.BUTT);

        arcPaint.setStyle(Paint.Style.STROKE);
        arcPaint.setStrokeCap(Paint.Cap.ROUND);

        mapPaint.setStyle(Paint.Style.STROKE);
        mapPaint.setStrokeCap(Paint.Cap.ROUND);
        mapPaint.setStrokeJoin(Paint.Join.ROUND);

        needlePaint.setStyle(Paint.Style.STROKE);
        needlePaint.setStrokeCap(Paint.Cap.ROUND);

        vignettePath.setFillType(Path.FillType.EVEN_ODD);
    }

    // ------------------------------------------------------------ public API
    public void setRaceData(int mode, int position, int totalCars, int lap, int totalLaps,
                            int lapTimeMs, int bestLapMs, int lastLapMs, int raceTimeMs,
                            int storedBestMs, float speedKmh, int gear, float rpm,
                            float boost, float countdown, float driftIntensity, int boostState) {
        this.mode = mode;
        this.position = Math.max(1, position);
        this.totalCars = Math.max(1, totalCars);
        this.lap = Math.max(1, lap);
        this.totalLaps = Math.max(1, totalLaps);
        this.lapTimeMs = Math.max(0, lapTimeMs);
        this.bestLapMs = Math.max(0, bestLapMs);
        this.lastLapMs = Math.max(0, lastLapMs);
        this.raceTimeMs = Math.max(0, raceTimeMs);
        this.speedKmh = Math.max(0f, speedKmh);
        this.gear = Math.max(0, Math.min(6, gear));
        this.rpm = clamp01(rpm);
        this.boost = clamp01(boost);
        this.countdown = countdown;
        this.driftIntensity = clamp01(driftIntensity);
        this.boostState = boostState;

        sessionBestMs = bestLapMs > 0 ? bestLapMs : Math.max(0, storedBestMs);

        final long now = System.nanoTime();
        if (lastCountdown > 0f && countdown <= 0f) {
            goStartNanos = now;
        }
        lastCountdown = countdown;
    }

    public void setMinimap(float[] src, int count) {
        final int n = Math.max(0, Math.min(count, src.length / 2));
        if (mapPts.length < n * 2) mapPts = new float[n * 2];
        System.arraycopy(src, 0, mapPts, 0, n * 2);
        mapCount = n;
    }

    public void setCars(float[] src, int count) {
        final int n = Math.max(0, Math.min(count, src.length / 8));
        if (carData.length < n * 8) carData = new float[n * 8];
        System.arraycopy(src, 0, carData, 0, n * 8);
        carCount = n;
    }

    public void setCarInfo(String name, int driveType) {
        this.carName = name == null ? "" : name;
        this.carDrive = driveType;
    }

    public void setShowFps(boolean show) {
        this.showFps = show;
    }

    public void setFps(float fps) {
        this.fpsValue = Math.max(0f, Math.min(240f, fps));
    }

    public void setControlSize(int sizeMode) {
        this.controlSize = sizeMode;
    }

    private static String driveLabel(int drive) {
        return switch (drive) {
            case 0 -> "纯电";
            case 1 -> "混动";
            case 2 -> "燃油";
            default -> "";
        };
    }

    private static int driveColor(int drive) {
        return switch (drive) {
            case 0 -> GREEN;
            case 1 -> AMBER;
            case 2 -> RED;
            default -> GREY;
        };
    }

    public void flashCrash() { crashFlash = 1f; }
    public void flashLap() { lapFlash = 1f; }
    public void flashOffTrack() { offTrackNanos = System.nanoTime(); }

    public void showBoostCallout(String label, int color) {
        calloutText = label == null ? "" : label;
        calloutColor = color;
        calloutStartNanos = System.nanoTime();
    }

    public void resetTransient() {
        crashFlash = 0f;
        lapFlash = 0f;
        goStartNanos = -1L;
        offTrackNanos = -1L;
        calloutStartNanos = -1L;
        calloutText = "";
        lastCountdown = -1f;
        lastDrawNanos = 0L;
    }

    // ------------------------------------------------------------ view callbacks
    @Override
    protected void onVisibilityChanged(View changedView, int visibility) {
        super.onVisibilityChanged(changedView, visibility);
        if (visibility != View.VISIBLE) {
            lastDrawNanos = 0L;
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        vignettePath.reset();
        vignettePath.addRect(0f, 0f, w, h, Path.Direction.CW);
        final float inset = Math.min(w, h) * 0.22f;
        vignettePath.addRect(inset, inset, w - inset, h - inset, Path.Direction.CW);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        final float w = getWidth();
        final float h = getHeight();
        if (w <= 0f || h <= 0f) return;

        final long now = System.nanoTime();
        float dt = lastDrawNanos == 0L ? 0.016f : (now - lastDrawNanos) * 1e-9f;
        lastDrawNanos = now;
        if (dt < 0f || dt > 0.1f) dt = 0.016f;
        animClock += dt;

        if (crashFlash > 0f) crashFlash = Math.max(0f, crashFlash - dt / CRASH_FLASH_SECONDS);
        if (lapFlash > 0f) lapFlash = Math.max(0f, lapFlash - dt / LAP_FLASH_SECONDS);

        drawRankAndLapCard(canvas, w, h);
        drawMinimapCard(canvas, w, h);
        drawLapTimesCard(canvas, w, h);
        if (showFps) drawFpsBadge(canvas, w, h);
        drawCircularSpeedometer(canvas, w, h);
        drawDriftStatusPill(canvas, w, h);
        drawBoostCallout(canvas, w, h, now);
        drawOffTrackBanner(canvas, w, h, now);
        drawCountdown(canvas, w, h, now);
        drawLapFlash(canvas, w, h);
        drawCrashVignette(canvas, w, h);
    }

    // ------------------------------------------------------------ helpers
    private static float clamp01(float v) {
        return v < 0f ? 0f : (v > 1f ? 1f : v);
    }

    private static int withAlpha(int color, int alpha) {
        return (color & 0x00FFFFFF) | (Math.max(0, Math.min(255, alpha)) << 24);
    }

    private static int to255(float v) {
        return Math.max(0, Math.min(255, Math.round(v * 255f)));
    }

    public static String formatTime(int ms) {
        return ms <= 0 ? "--:--.---" : formatClock(ms);
    }

    private static String formatClock(int ms) {
        final int safe = Math.max(0, ms);
        final int minutes = safe / 60000;
        final int seconds = (safe / 1000) % 60;
        final int millis = safe % 1000;
        return String.format(Locale.US, "%d:%02d.%03d", minutes, seconds, millis);
    }

    private void drawGlassPanel(Canvas c, float l, float t, float r, float b, float radius, int accentColor) {
        tmpRect.set(l, t, r, b);
        shapePaint.setColor(PANEL_BG);
        c.drawRoundRect(tmpRect, radius, radius, shapePaint);

        strokePaint.setColor(PANEL_BORDER);
        strokePaint.setStrokeWidth(Math.max(1.5f, radius * 0.14f));
        c.drawRoundRect(tmpRect, radius, radius, strokePaint);

        // Top neon accent strip
        shapePaint.setColor(accentColor);
        tmpRect.set(l + radius * 0.6f, t, r - radius * 0.6f, t + Math.max(2.5f, radius * 0.24f));
        c.drawRoundRect(tmpRect, radius * 0.15f, radius * 0.15f, shapePaint);
    }

    private void text(Canvas c, Paint p, String s, float x, float y, float size, int color) {
        p.setTextSize(size);
        p.setColor(color);
        c.drawText(s, x, y, p);
    }

    private void textRight(Canvas c, Paint p, String s, float x, float y, float size, int color) {
        p.setTextSize(size);
        p.setColor(color);
        c.drawText(s, x, y, p);
    }

    private void textCenter(Canvas c, Paint p, String s, float cx, float cy, float size, int color) {
        p.setTextSize(size);
        p.setColor(color);
        final float baseline = cy - (p.ascent() + p.descent()) * 0.5f;
        c.drawText(s, cx, baseline, p);
    }

    // ------------------------------------------------------------ top-left: rank & lap
    private void drawRankAndLapCard(Canvas c, float w, float h) {
        final float l = w * 0.022f;
        final float t = h * 0.028f;
        final float r = w * 0.225f;
        final float b = h * 0.232f;
        drawGlassPanel(c, l, t, r, b, h * 0.020f, CYAN);

        final float x = l + w * 0.016f;
        final float topLabelY = t + h * 0.052f;
        final float bigNumY = t + h * 0.142f;

        if (mode == 0) {
            text(c, labelPaint, "圈数", x, topLabelY, h * 0.030f, CYAN);
            text(c, numPaint, lap + "/" + totalLaps, x, bigNumY, h * 0.088f, WHITE);
            text(c, labelPaint, "单人计时挑战", x, b - h * 0.022f, h * 0.030f, GREY);
        } else {
            text(c, labelPaint, "实时排名", x, topLabelY, h * 0.030f, CYAN);
            final int posColor = position == 1 ? GOLD : (position == 2 ? 0xFFE6F0FF : (position == 3 ? 0xFFFFA95E : WHITE));
            final String posStr = Integer.toString(position);
            text(c, numPaint, posStr, x, bigNumY, h * 0.095f, posColor);
            numPaint.setTextSize(h * 0.095f);
            final float posW = numPaint.measureText(posStr);
            text(c, numPaint, "/" + totalCars, x + posW + h * 0.010f, bigNumY - h * 0.008f, h * 0.044f, GREY);

            // Lap indicator cleanly placed on right/bottom of card
            text(c, labelPaint, "第 " + lap + "/" + totalLaps + " 圈", x, b - h * 0.020f, h * 0.032f, WHITE);
        }
    }

    // ------------------------------------------------------------ top-left below rank: minimap
    private void drawMinimapCard(Canvas c, float w, float h) {
        if (mapCount < 2) return;

        float minX = Float.MAX_VALUE, minY = Float.MAX_VALUE;
        float maxX = -Float.MAX_VALUE, maxY = -Float.MAX_VALUE;
        for (int i = 0; i < mapCount; i++) {
            final float px = mapPts[i * 2];
            final float py = mapPts[i * 2 + 1];
            if (px < minX) minX = px;
            if (px > maxX) maxX = px;
            if (py < minY) minY = py;
            if (py > maxY) maxY = py;
        }
        final float spanX = Math.max(1e-3f, maxX - minX);
        final float spanY = Math.max(1e-3f, maxY - minY);

        final float panelL = w * 0.022f;
        final float panelR = w * 0.225f;
        final float panelT = h * 0.248f;
        final float panelB = h * 0.505f;
        final float panelW = panelR - panelL;
        final float panelH = panelB - panelT;

        drawGlassPanel(c, panelL, panelT, panelR, panelB, h * 0.020f, MAGENTA);

        final float padX = panelW * 0.11f;
        final float padY = panelH * 0.12f;
        final float availW = Math.max(1f, panelW - padX * 2f);
        final float availH = Math.max(1f, panelH - padY * 2f);
        final float scale = Math.min(availW / spanX, availH / spanY);
        final float drawW = spanX * scale;
        final float drawH = spanY * scale;
        final float drawL = panelL + (panelW - drawW) * 0.5f;
        final float drawT = panelT + (panelH - drawH) * 0.5f;

        // Closed track loop path
        trackPath.reset();
        for (int i = 0; i < mapCount; i++) {
            final float nx = (mapPts[i * 2] - minX) / spanX;
            final float ny = (mapPts[i * 2 + 1] - minY) / spanY;
            final float sx = drawL + nx * drawW;
            final float sy = drawT + (1f - ny) * drawH;
            if (i == 0) trackPath.moveTo(sx, sy);
            else trackPath.lineTo(sx, sy);
        }
        trackPath.close();

        // Dark track casing + neon cyan track outline
        mapPaint.setColor(TRACK_CASING);
        mapPaint.setStrokeWidth(Math.max(4.5f, h * 0.011f));
        c.drawPath(trackPath, mapPaint);

        mapPaint.setColor(TRACK_LINE);
        mapPaint.setStrokeWidth(Math.max(2.2f, h * 0.005f));
        c.drawPath(trackPath, mapPaint);

        // Start/finish white marker at mapPts[0]
        final float sfX = drawL + ((mapPts[0] - minX) / spanX) * drawW;
        final float sfY = drawT + (1f - (mapPts[1] - minY) / spanY) * drawH;
        shapePaint.setColor(WHITE);
        c.drawCircle(sfX, sfY, Math.max(2.5f, h * 0.006f), shapePaint);

        // AI opponent dots first
        final float dotR = Math.max(3.0f, h * 0.0075f);
        final float playerR = dotR * 1.45f;
        for (int i = 0; i < carCount; i++) {
            final int o = i * 8;
            if (carData[o + 5] > 0.5f) continue;
            final float nx = (clamp01(carData[o]) - minX) / spanX;
            final float ny = (clamp01(carData[o + 1]) - minY) / spanY;
            final float sx = drawL + clamp01(nx) * drawW;
            final float sy = drawT + (1f - clamp01(ny)) * drawH;
            final int col = 0xFF000000
                    | (to255(carData[o + 2]) << 16)
                    | (to255(carData[o + 3]) << 8)
                    | to255(carData[o + 4]);
            shapePaint.setColor(0xEE080D16);
            c.drawCircle(sx, sy, dotR + 1.5f, shapePaint);
            shapePaint.setColor(col);
            c.drawCircle(sx, sy, dotR, shapePaint);
        }

        // Highlighted player marker on top with pulsing neon ring & heading chevron
        for (int i = 0; i < carCount; i++) {
            final int o = i * 8;
            if (carData[o + 5] <= 0.5f) continue;
            final float nx = (clamp01(carData[o]) - minX) / spanX;
            final float ny = (clamp01(carData[o + 1]) - minY) / spanY;
            final float sx = drawL + clamp01(nx) * drawW;
            final float sy = drawT + (1f - clamp01(ny)) * drawH;
            final float pulse = 1.0f + 0.25f * (float) Math.sin(animClock * 7.5f);

            shapePaint.setColor(withAlpha(GOLD, 0x66));
            c.drawCircle(sx, sy, playerR * 1.65f * pulse, shapePaint);

            shapePaint.setColor(GOLD);
            c.drawCircle(sx, sy, playerR, shapePaint);

            strokePaint.setColor(WHITE);
            strokePaint.setStrokeWidth(Math.max(1.5f, h * 0.003f));
            c.drawCircle(sx, sy, playerR, strokePaint);

            // Small directional pointer showing car heading (x = sin(h), screen y = -cos(h))
            final float heading = carData[o + 6];
            final float dx = (float) Math.sin(heading);
            final float dy = -(float) Math.cos(heading);
            final float tipR = playerR * 1.95f;
            final float sideR = playerR * 0.85f;
            arrowPath.reset();
            arrowPath.moveTo(sx + dx * tipR, sy + dy * tipR);
            arrowPath.lineTo(sx - dy * sideR, sy + dx * sideR);
            arrowPath.lineTo(sx + dy * sideR, sy - dx * sideR);
            arrowPath.close();
            shapePaint.setColor(WHITE);
            c.drawPath(arrowPath, shapePaint);
        }
    }

    // ------------------------------------------------------------ top-right: lap times + car info
    private void drawLapTimesCard(Canvas c, float w, float h) {
        final float l = w * 0.745f;
        final float t = h * 0.028f;
        final float r = w * 0.978f;
        final float b = h * 0.315f;
        drawGlassPanel(c, l, t, r, b, h * 0.020f, AMBER);

        final float right = r - w * 0.016f;
        float y = t + h * 0.068f;
        final float lineH = h * 0.052f;
        final float size = h * 0.038f;

        textRight(c, rightPaint, "本圈 " + formatClock(lapTimeMs), right, y, size, WHITE);
        y += lineH;
        textRight(c, rightPaint, "最佳 " + formatTime(sessionBestMs), right, y, size,
                bestLapMs > 0 ? GOLD : withAlpha(WHITE, 0xCC));
        y += lineH;
        if (lastLapMs > 0) {
            textRight(c, rightPaint, "上圈 " + formatTime(lastLapMs), right, y, size,
                    withAlpha(CYAN, 0xE6));
            y += lineH;
        }
        textRight(c, rightPaint, "总计 " + formatClock(raceTimeMs), right, y, size, GREY);

        if (!carName.isEmpty()) {
            final float tagY = b - h * 0.020f;
            final float tagSize = h * 0.025f;
            final String drv = driveLabel(carDrive);
            final String combined = drv.isEmpty() ? carName : (carName + " · " + drv);
            textRight(c, rightPaint, combined, right, tagY, tagSize, driveColor(carDrive));
        }
    }

    private void drawFpsBadge(Canvas c, float w, float h) {
        final float r = w * 0.978f;
        final float t = h * 0.332f;
        final float bw = Math.max(w * 0.088f, h * 0.16f);
        final float bh = h * 0.062f;
        final float l = r - bw;
        final int fpsInt = Math.round(fpsValue);
        final int fpsCol = fpsInt >= 48 ? GREEN : (fpsInt >= 30 ? AMBER : RED);
        drawGlassPanel(c, l, t, r, t + bh, h * 0.014f, fpsCol);
        textCenter(c, centerPaint, fpsInt + " FPS", (l + r) * 0.5f, t + bh * 0.68f, h * 0.032f, fpsCol);
    }

    // ------------------------------------------------------------ bottom-right: circular speedometer + arc nitro bar
    private void drawCircularSpeedometer(Canvas c, float w, float h) {
        final float density = getResources().getDisplayMetrics().density;
        final float pedalLeft = RaceControlsView.rightClusterLeftPx(w, h, density, controlSize);

        final float outerR = Math.min(h * 0.195f, w * 0.118f);
        final float dialR = outerR * 0.84f;
        final float margin = Math.max(8f * density, w * 0.014f);

        // Place dial cleanly in the lower-right quadrant right beside the pedal block
        final float cx = Math.max(w * 0.50f, pedalLeft - margin - outerR);
        final float cy = h - Math.max(10f * density, h * 0.032f) - outerR;

        // Dial dark glass background
        shapePaint.setColor(0xDC081326);
        c.drawCircle(cx, cy, dialR, shapePaint);

        // Subtle inner rim
        strokePaint.setColor(0x88246A9A);
        strokePaint.setStrokeWidth(Math.max(1.5f, dialR * 0.028f));
        c.drawCircle(cx, cy, dialR, strokePaint);

        // Speedometer 270-degree sweep (135 deg -> 405 deg)
        final float startDeg = 135f;
        final float sweepDeg = 270f;
        final float maxKmh = 360f;
        final float speedFrac = clamp01(speedKmh / maxKmh);

        final float speedArcR = dialR * 0.86f;
        dialRect.set(cx - speedArcR, cy - speedArcR, cx + speedArcR, cy + speedArcR);

        // Background track arc
        arcPaint.setStrokeWidth(Math.max(3f, dialR * 0.085f));
        arcPaint.setColor(0x28FFFFFF);
        c.drawArc(dialRect, startDeg, sweepDeg, false, arcPaint);

        // Active glowing speed arc
        if (speedFrac > 0.005f) {
            final int speedCol = (boostState & (BOOST_BIG_NITRO | BOOST_PAD)) != 0 ? CYAN
                    : (speedKmh >= 260f ? MAGENTA : (speedKmh >= 180f ? 0xFF38D4FF : GREEN));
            arcPaint.setColor(speedCol);
            c.drawArc(dialRect, startDeg, sweepDeg * speedFrac, false, arcPaint);
        }

        // Tick marks (0..360 km/h in 20 km/h steps = 19 ticks)
        final int ticks = 18;
        for (int i = 0; i <= ticks; i++) {
            final float frac = i / (float) ticks;
            final double rad = Math.toRadians(startDeg + sweepDeg * frac);
            final float cos = (float) Math.cos(rad);
            final float sin = (float) Math.sin(rad);
            final boolean major = (i % 2 == 0);
            final boolean redZone = (i >= 14); // >= 280 km/h
            final float rOut = dialR * 0.96f;
            final float rIn = dialR * (major ? 0.78f : 0.85f);
            strokePaint.setStrokeWidth(Math.max(1.2f, dialR * (major ? 0.036f : 0.020f)));
            strokePaint.setColor(redZone ? RED : (major ? WHITE : 0xAA89A4C4));
            c.drawLine(cx + cos * rIn, cy + sin * rIn, cx + cos * rOut, cy + sin * rOut, strokePaint);
        }

        // Glowing needle
        final double needleRad = Math.toRadians(startDeg + sweepDeg * speedFrac);
        final float nCos = (float) Math.cos(needleRad);
        final float nSin = (float) Math.sin(needleRad);
        final float needleLen = dialR * 0.74f;
        final float tailLen = dialR * 0.16f;
        // Soft outer glow behind needle
        needlePaint.setStrokeWidth(Math.max(4f, dialR * 0.085f));
        needlePaint.setColor(withAlpha((boostState & BOOST_BIG_NITRO) != 0 ? CYAN : RED, 0x66));
        c.drawLine(cx - nCos * tailLen, cy - nSin * tailLen,
                cx + nCos * needleLen, cy + nSin * needleLen, needlePaint);
        // Crisp needle core
        needlePaint.setStrokeWidth(Math.max(2f, dialR * 0.038f));
        needlePaint.setColor(WHITE);
        c.drawLine(cx - nCos * tailLen, cy - nSin * tailLen,
                cx + nCos * needleLen, cy + nSin * needleLen, needlePaint);

        // Center hub
        shapePaint.setColor(0xFF1A2A44);
        c.drawCircle(cx, cy, dialR * 0.11f, shapePaint);
        shapePaint.setColor(CYAN);
        c.drawCircle(cx, cy, dialR * 0.055f, shapePaint);

        // Digital km/h readout + unit + gear pill inside lower center of dial
        final String kmhStr = Integer.toString(Math.round(speedKmh));
        textCenter(c, centerPaint, kmhStr, cx, cy + dialR * 0.28f, dialR * 0.44f, WHITE);
        textCenter(c, centerPaint, "km/h", cx, cy + dialR * 0.56f, dialR * 0.17f, GREY);

        final String gearStr = gear == 0 ? "倒挡" : (carDrive == 0 ? "纯电" : (gear + "挡"));
        textCenter(c, centerPaint, gearStr, cx, cy - dialR * 0.34f, dialR * 0.21f, gear == 0 ? RED : AMBER);

        // ---- Concentric outer curved Nitro Gauge hugging the speedometer ----
        final float nitroStart = 148f;
        final float nitroSweep = 244f;
        nitroRect.set(cx - outerR, cy - outerR, cx + outerR, cy + outerR);

        // Nitro gauge background track
        arcPaint.setStrokeWidth(Math.max(4.5f, outerR * 0.095f));
        arcPaint.setColor(0x5512263C);
        c.drawArc(nitroRect, nitroStart, nitroSweep, false, arcPaint);

        // Nitro gauge active fill
        final boolean fullNitro = boost >= 0.94f;
        final boolean driftingNow = (boostState & BOOST_DRIFTING) != 0;
        final int nitroCol;
        if (fullNitro) {
            final float pulse = 0.5f + 0.5f * (float) Math.sin(animClock * 11f);
            nitroCol = pulse > 0.5f ? GOLD : CYAN;
        } else if (driftingNow) {
            nitroCol = MAGENTA;
        } else {
            nitroCol = CYAN;
        }
        if (boost > 0.005f) {
            // Glow halo under nitro arc
            arcPaint.setStrokeWidth(Math.max(7.5f, outerR * 0.15f));
            arcPaint.setColor(withAlpha(nitroCol, fullNitro ? 0x88 : 0x48));
            c.drawArc(nitroRect, nitroStart, nitroSweep * boost, false, arcPaint);
            // Core nitro arc
            arcPaint.setStrokeWidth(Math.max(4.5f, outerR * 0.095f));
            arcPaint.setColor(nitroCol);
            c.drawArc(nitroRect, nitroStart, nitroSweep * boost, false, arcPaint);
        }

        // Bottom arc label: nitro status
        final String nitroLabel = fullNitro ? "氮气满!" : ("氮气 " + Math.round(boost * 100f) + "%");
        textCenter(c, centerPaint, nitroLabel, cx, cy + outerR * 0.87f, dialR * 0.185f,
                fullNitro ? GOLD : CYAN);
    }

    // ------------------------------------------------------------ drift & boost feedback
    private void drawDriftStatusPill(Canvas c, float w, float h) {
        if ((boostState & BOOST_DRIFTING) == 0) return;
        final float cx = w * 0.50f;
        final float cy = h * 0.235f;
        final float bw = w * 0.19f;
        final float bh = h * 0.068f;
        final float r = bh * 0.45f;

        tmpRect.set(cx - bw * 0.5f, cy - bh * 0.5f, cx + bw * 0.5f, cy + bh * 0.5f);
        shapePaint.setColor(0xDD14182E);
        c.drawRoundRect(tmpRect, r, r, shapePaint);
        strokePaint.setColor(MAGENTA);
        strokePaint.setStrokeWidth(Math.max(2f, h * 0.004f));
        c.drawRoundRect(tmpRect, r, r, strokePaint);

        textCenter(c, centerPaint, "漂移集气", cx, cy - bh * 0.14f, h * 0.028f, WHITE);

        // Mini charge bar inside drift pill
        final float barW = bw * 0.78f;
        final float barH = Math.max(4f, bh * 0.16f);
        final float barL = cx - barW * 0.5f;
        final float barT = cy + bh * 0.16f;
        tmpRect.set(barL, barT, barL + barW, barT + barH);
        shapePaint.setColor(0x44FFFFFF);
        c.drawRoundRect(tmpRect, barH * 0.5f, barH * 0.5f, shapePaint);
        tmpRect.set(barL, barT, barL + barW * Math.max(0.12f, driftIntensity), barT + barH);
        shapePaint.setColor(driftIntensity > 0.65f ? GOLD : CYAN);
        c.drawRoundRect(tmpRect, barH * 0.5f, barH * 0.5f, shapePaint);
    }

    private void drawBoostCallout(Canvas c, float w, float h, long now) {
        if (calloutStartNanos < 0L || calloutText.isEmpty()) return;
        final float age = (now - calloutStartNanos) * 1e-9f;
        if (age < 0f || age > CALLOUT_SECONDS) {
            calloutStartNanos = -1L;
            return;
        }
        final float t = age / CALLOUT_SECONDS;
        final float pop = t < 0.18f ? (1.32f - 0.32f * (t / 0.18f)) : 1.0f;
        final float alphaF = t > 0.65f ? (1f - t) / 0.35f : 1f;
        final int alpha = to255(alphaF);
        final float cx = w * 0.50f;
        final float cy = h * 0.32f - h * 0.03f * t;

        textCenter(c, centerPaint, calloutText, cx + 2f, cy + 2f, h * 0.056f * pop, withAlpha(0xFF060B14, alpha));
        textCenter(c, centerPaint, calloutText, cx, cy, h * 0.056f * pop, withAlpha(calloutColor, alpha));
    }

    // ------------------------------------------------------------ banners & 3-2-1-GO countdown
    private void drawOffTrackBanner(Canvas c, float w, float h, long now) {
        if (offTrackNanos < 0L) return;
        final float age = (now - offTrackNanos) * 1e-9f;
        if (age < 0f || age > OFF_TRACK_SECONDS) {
            offTrackNanos = -1L;
            return;
        }
        final float remain = OFF_TRACK_SECONDS - age;
        final int alpha = (int) (255f * Math.min(1f, remain / 0.4f));

        final float bw = w * 0.22f;
        final float bh = h * 0.060f;
        final float cx = w * 0.5f;
        final float cy = h * 0.36f;
        tmpRect.set(cx - bw * 0.5f, cy - bh * 0.5f, cx + bw * 0.5f, cy + bh * 0.5f);
        final float r = bh * 0.22f;
        shapePaint.setColor(withAlpha(AMBER, alpha));
        c.drawRoundRect(tmpRect, r, r, shapePaint);
        textCenter(c, centerPaint, "已驶离赛道", cx, cy, h * 0.031f,
                withAlpha(0xFF0B0C0E, alpha));
    }

    private void drawCountdown(Canvas c, float w, float h, long now) {
        final float cx = w * 0.5f;
        final float cy = h * 0.43f;
        if (countdown > 0f) {
            final int num = Math.max(1, Math.min(3, (int) Math.ceil(countdown)));
            final float frac = clamp01(countdown - (float) Math.floor(countdown));
            final float pop = 1.0f + 0.38f * frac * frac;
            final int ringCol = num == 3 ? RED : (num == 2 ? AMBER : GOLD);

            final float discR = h * 0.135f * pop;
            // Dark translucent glow core
            shapePaint.setColor(0xCC091326);
            c.drawCircle(cx, cy, discR, shapePaint);

            // Outer neon countdown sweep ring
            final float ringR = discR * 1.06f;
            tmpRect.set(cx - ringR, cy - ringR, cx + ringR, cy + ringR);
            arcPaint.setStrokeWidth(Math.max(5f, h * 0.018f));
            arcPaint.setColor(withAlpha(ringCol, 0x44));
            c.drawCircle(cx, cy, ringR, arcPaint);
            arcPaint.setColor(ringCol);
            c.drawArc(tmpRect, -90f, 360f * frac, false, arcPaint);

            // Big bold countdown digit
            final String label = Integer.toString(num);
            textCenter(c, centerPaint, label, cx + 3f, cy + 3f, discR * 1.38f, 0xCC050914);
            textCenter(c, centerPaint, label, cx, cy, discR * 1.38f, WHITE);
            return;
        }
        if (goStartNanos >= 0L) {
            final float age = (now - goStartNanos) * 1e-9f;
            if (age >= 0f && age <= GO_SECONDS) {
                final float t = age / GO_SECONDS;
                final float scale = 0.88f + 0.42f * (float) Math.sin(Math.min(1f, t * 2.2f) * Math.PI * 0.5f);
                final float fade = 1f - t;
                final int alpha = to255(Math.min(1f, fade * 1.7f));

                // Expanding shockwave ring
                final float ringR = h * (0.14f + 0.22f * t);
                strokePaint.setStrokeWidth(Math.max(3f, h * 0.015f * (1f - t)));
                strokePaint.setColor(withAlpha(CYAN, alpha));
                c.drawCircle(cx, cy, ringR, strokePaint);

                textCenter(c, centerPaint, "GO!", cx + 4f, cy + 4f, h * 0.19f * scale, withAlpha(0xFF04101C, alpha));
                textCenter(c, centerPaint, "GO!", cx, cy, h * 0.19f * scale, withAlpha(GREEN, alpha));
            } else if (age > GO_SECONDS) {
                goStartNanos = -1L;
            }
        }
    }

    private void drawLapFlash(Canvas c, float w, float h) {
        if (lapFlash <= 0.001f) return;
        final int alpha = (int) (255f * Math.min(1f, lapFlash * 1.6f));
        textCenter(c, centerPaint, "第 " + lap + "/" + totalLaps + " 圈", w * 0.5f, h * 0.21f,
                h * 0.062f, withAlpha(GOLD, alpha));
    }

    private void drawCrashVignette(Canvas c, float w, float h) {
        if (crashFlash <= 0.001f) return;
        final int alpha = Math.min(255, (int) (crashFlash * 200f));
        shapePaint.setColor(withAlpha(RED, alpha));
        c.drawPath(vignettePath, shapePaint);
    }
}
