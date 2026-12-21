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
 * In-race HUD for APEX CIRCUIT, drawn entirely on a Canvas on top of the GL surface.
 *
 * Non-interactive race telemetry. RaceControlsView owns the visible touch buttons.
 *
 * Everything is expressed as a fraction of the view height (or of the view size
 * for anchors), so the layout holds up from 2772x1272 down to small phones.
 * The view is only VISIBLE while the native state is PLAYING, so the animation
 * clock it keeps (crash vignette, lap flash, countdown) only runs in a race.
 */
public class HudView extends View {


    // ------------------------------------------------------------ palette
    private static final int WHITE = 0xFFF2F4F7;
    private static final int GREY = 0xFF9AA3AD;
    private static final int RED = 0xFFE10600;
    private static final int AMBER = 0xFFFFB000;
    private static final int GREEN = 0xFF22C55E;
    private static final int TRACK_LINE = 0xFF6B7280;
    private static final int PANEL_BORDER = 0xFF2A2E35;

    // ------------------------------------------------------------ timing
    private static final float CRASH_FLASH_SECONDS = 0.35f;
    private static final float LAP_FLASH_SECONDS = 1.50f;
    private static final float GO_SECONDS = 0.80f;
    private static final float OFF_TRACK_SECONDS = 1.20f;

    // ------------------------------------------------------------ paints
    private final Paint numPaint = new Paint(Paint.ANTI_ALIAS_FLAG);     // left aligned numbers
    private final Paint rightPaint = new Paint(Paint.ANTI_ALIAS_FLAG);   // right aligned times
    private final Paint centerPaint = new Paint(Paint.ANTI_ALIAS_FLAG);  // centred labels
    private final Paint labelPaint = new Paint(Paint.ANTI_ALIAS_FLAG);   // small tracked labels
    private final Paint shapePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint mapPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final RectF tmpRect = new RectF();
    private final Path trackPath = new Path();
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

    // selected car identity shown under the speedometer
    private String carName = "";
    private int carDrive = -1;

    // minimap snapshot (copied on the UI thread, reallocated only when the count grows)
    private float[] mapPts = new float[0];
    private int mapCount;
    private float[] carData = new float[0];
    private int carCount;

    // ------------------------------------------------------------ animation state (UI thread only)
    private long lastDrawNanos;
    private float crashFlash;
    private float lapFlash;
    private long goStartNanos = -1L;
    private long offTrackNanos = -1L;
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
        numPaint.setLetterSpacing(0.08f);

        rightPaint.setTypeface(mono);
        rightPaint.setTextAlign(Paint.Align.RIGHT);

        centerPaint.setTypeface(bold);
        centerPaint.setTextAlign(Paint.Align.CENTER);
        centerPaint.setLetterSpacing(0.02f);

        labelPaint.setTypeface(bold);
        labelPaint.setTextAlign(Paint.Align.LEFT);
        labelPaint.setLetterSpacing(0.02f);

        shapePaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeCap(Paint.Cap.BUTT);
        mapPaint.setStyle(Paint.Style.STROKE);
        mapPaint.setStrokeCap(Paint.Cap.ROUND);
        mapPaint.setStrokeJoin(Paint.Join.ROUND);
        vignettePath.setFillType(Path.FillType.EVEN_ODD);
    }

    // ------------------------------------------------------------ public API
    /** Pushes every per-frame race value. Called from the UI-thread poll loop. */
    public void setRaceData(int mode, int position, int totalCars, int lap, int totalLaps,
                            int lapTimeMs, int bestLapMs, int lastLapMs, int raceTimeMs,
                            int storedBestMs, float speedKmh, int gear, float rpm,
                            float boost, float countdown) {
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
        this.gear = Math.max(1, Math.min(6, gear));
        this.rpm = clamp01(rpm);
        this.boost = clamp01(boost);
        this.countdown = countdown;

        // Session best: the best lap set in this session, else the stored best lap.
        sessionBestMs = bestLapMs > 0 ? bestLapMs : Math.max(0, storedBestMs);

        // "出发！" fires exactly once, when the countdown crosses from >0 to <=0.
        final long now = System.nanoTime();
        if (lastCountdown > 0f && countdown <= 0f) {
            goStartNanos = now;
        }
        lastCountdown = countdown;
    }

    /** Copies the minimap centreline (2 floats per point). */
    public void setMinimap(float[] src, int count) {
        final int n = Math.max(0, Math.min(count, src.length / 2));
        if (mapPts.length < n * 2) mapPts = new float[n * 2];
        for (int i = 0; i < n * 2; i++) mapPts[i] = src[i];
        mapCount = n;
    }

    /** Copies the car dots (8 floats per car). */
    public void setCars(float[] src, int count) {
        final int n = Math.max(0, Math.min(count, src.length / 8));
        if (carData.length < n * 8) carData = new float[n * 8];
        for (int i = 0; i < n * 8; i++) carData[i] = src[i];
        carCount = n;
    }


    /** Sets the selected car identity shown under the speedometer. */
    public void setCarInfo(String name, int driveType) {
        this.carName = name == null ? "" : name;
        this.carDrive = driveType;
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

    /** Starts the red screen-edge vignette. */
    public void flashCrash() {
        crashFlash = 1f;
    }

    /** Starts the "LAP x/y" flash. */
    public void flashLap() {
        lapFlash = 1f;
    }

    /** Starts the amber "已驶离赛道" banner. */
    public void flashOffTrack() {
        offTrackNanos = System.nanoTime();
    }

    /** Clears the transient effects (used whenever a new race starts). */
    public void resetTransient() {
        crashFlash = 0f;
        lapFlash = 0f;
        goStartNanos = -1L;
        offTrackNanos = -1L;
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
        // Even-odd ring used for the crash vignette: screen rect minus inner rect.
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

        if (crashFlash > 0f) crashFlash = Math.max(0f, crashFlash - dt / CRASH_FLASH_SECONDS);
        if (lapFlash > 0f) lapFlash = Math.max(0f, lapFlash - dt / LAP_FLASH_SECONDS);

        drawTelemetryPanels(canvas, w, h);
        drawPositionBlock(canvas, w, h);
        drawLapTimes(canvas, w, h);
        drawMinimap(canvas, w, h);
        drawSpeedometer(canvas, w, h);
        drawOffTrackBanner(canvas, w, h, now);
        drawCountdown(canvas, w, h, now);
        drawLapFlash(canvas, w, h);
        drawCrashVignette(canvas, w, h);
    }

    // ------------------------------------------------------------ small helpers
    private static float clamp01(float v) {
        return v < 0f ? 0f : (v > 1f ? 1f : v);
    }

    private static int withAlpha(int color, int alpha) {
        return (color & 0x00FFFFFF) | (Math.max(0, Math.min(255, alpha)) << 24);
    }

    private static int to255(float v) {
        return Math.max(0, Math.min(255, Math.round(v * 255f)));
    }

    /** mm:ss.mmm lap time; "--:--.---" when no lap has been set yet. */
    public static String formatTime(int ms) {
        return ms <= 0 ? "--:--.---" : formatClock(ms);
    }

    /** mm:ss.mmm; 0 renders as "0:00.000" (used for the running race clock). */
    private static String formatClock(int ms) {
        final int safe = Math.max(0, ms);
        final int minutes = safe / 60000;
        final int seconds = (safe / 1000) % 60;
        final int millis = safe % 1000;
        return String.format(Locale.US, "%d:%02d.%03d", minutes, seconds, millis);
    }

    /** Left aligned text, baseline at y. */
    private void text(Canvas c, Paint p, String s, float x, float y, float size, int color) {
        p.setTextSize(size);
        p.setColor(color);
        c.drawText(s, x, y, p);
    }

    /** Right aligned text, baseline at y. */
    private void textRight(Canvas c, Paint p, String s, float x, float y, float size, int color) {
        p.setTextSize(size);
        p.setColor(color);
        c.drawText(s, x, y, p);
    }

    /** Text centred horizontally and vertically around (cx, cy). */
    private void textCenter(Canvas c, Paint p, String s, float cx, float cy, float size, int color) {
        p.setTextSize(size);
        p.setColor(color);
        final float baseline = cy - (p.ascent() + p.descent()) * 0.5f;
        c.drawText(s, cx, baseline, p);
    }


    // ------------------------------------------------------------ top-left: position + lap
    private void drawTelemetryPanels(Canvas canvas, float w, float h) {
        shapePaint.setColor(0xC808111C);
        tmpRect.set(w*0.025f,h*0.025f,w*0.23f,h*0.52f);
        canvas.drawRoundRect(tmpRect,h*0.02f,h*0.02f,shapePaint);
        tmpRect.set(w*0.745f,h*0.025f,w*0.975f,h*0.34f);
        canvas.drawRoundRect(tmpRect,h*0.02f,h*0.02f,shapePaint);
    }

    private void drawPositionBlock(Canvas c, float w, float h) {
        final float x = w * 0.045f;
        final float top = h * 0.085f;
        final float baseY = top + h * 0.085f;

        if (mode == 0) {
            // TIME TRIAL: no position, the lap counter takes its place.
            text(c, labelPaint, "圈数", x, top, h * 0.032f, withAlpha(GREY, 0xE6));
            text(c, numPaint, lap + "/" + totalLaps, x, baseY, h * 0.085f, WHITE);
        } else {
            text(c, labelPaint, "排名", x, top, h * 0.032f, withAlpha(GREY, 0xE6));
            final String pos = Integer.toString(position);
            text(c, numPaint, pos, x, baseY, h * 0.085f, WHITE);
            numPaint.setTextSize(h * 0.085f);
            final float posW = numPaint.measureText(pos);
            text(c, numPaint, "/" + totalCars, x + posW + h * 0.014f, baseY,
                    h * 0.042f, GREY);
        }

        // lap counter under the block
        text(c, labelPaint, mode == 0 ? "单人计时" : "圈数 " + lap + "/" + totalLaps, x, top + h * 0.155f,
                h * 0.034f, WHITE);
    }

    // ------------------------------------------------------------ top-right: lap times
    private void drawLapTimes(Canvas c, float w, float h) {
        final float right = w - w * 0.045f;
        float y = h * 0.115f;
        final float lineH = h * 0.055f;
        final float size = h * 0.042f;

        textRight(c, rightPaint, "本圈  " + formatClock(lapTimeMs), right, y, size, WHITE);
        y += lineH;

        // Amber while it is the session best (i.e. once a lap has actually been set).
        textRight(c, rightPaint, "最佳 " + formatTime(sessionBestMs), right, y, size,
                bestLapMs > 0 ? AMBER : withAlpha(WHITE, 0xCC));
        y += lineH;

        if (lastLapMs > 0) {
            textRight(c, rightPaint, "上圈 " + formatTime(lastLapMs), right, y, size,
                    withAlpha(WHITE, 0xCC));
            y += lineH;
        }
        textRight(c, rightPaint, "总计 " + formatClock(raceTimeMs), right, y, size, GREY);
    }

    // ------------------------------------------------------------ top centre-right: minimap
    private void drawMinimap(Canvas c, float w, float h) {
        if (mapCount < 2) return;

        // Normalised bounds of the centreline -> keeps the panel tight to the track.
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

        final float panelH = h * 0.16f;
        final float pad = h * 0.018f;
        final float innerH = panelH - pad * 2f;
        float panelW = innerH * (spanX / spanY) + pad * 2f;
        panelW = Math.max(h * 0.16f, Math.min(panelW, w * 0.28f));

        // Top centre-right: between the HUD centre and the lap-time column.
        final float panelR = w * 0.62f;
        final float panelL = panelR - panelW;
        final float panelT = h * 0.055f;
        final float panelB = panelT + panelH;

        tmpRect.set(panelL, panelT, panelR, panelB);
        final float radius = h * 0.016f;
        shapePaint.setColor(0xE614161A);
        c.drawRoundRect(tmpRect, radius, radius, shapePaint);
        strokePaint.setColor(PANEL_BORDER);
        strokePaint.setStrokeWidth(Math.max(1f, h * 0.0015f));
        c.drawRoundRect(tmpRect, radius, radius, strokePaint);

        // inner drawing rect, 10% padding on every side
        final float padX = panelW * 0.10f;
        final float padY = panelH * 0.10f;
        final float drawL = panelL + padX;
        final float drawT = panelT + padY;
        final float drawW = Math.max(1f, panelW - padX * 2f);
        final float drawH = Math.max(1f, panelH - padY * 2f);

        // centreline polyline
        trackPath.reset();
        for (int i = 0; i < mapCount; i++) {
            final float nx = (mapPts[i * 2] - minX) / spanX;
            final float ny = (mapPts[i * 2 + 1] - minY) / spanY;
            final float sx = drawL + nx * drawW;
            final float sy = drawT + (1f - ny) * drawH;   // screen y grows downwards
            if (i == 0) trackPath.moveTo(sx, sy);
            else trackPath.lineTo(sx, sy);
        }
        mapPaint.setColor(TRACK_LINE);
        mapPaint.setStrokeWidth(Math.max(2f, h * 0.0028f));
        c.drawPath(trackPath, mapPaint);

        // opponent dots first, player last so it sits on top
        final float dotR = Math.max(2.5f, h * 0.0055f);
        final float playerR = dotR * 1.45f;
        for (int i = 0; i < carCount; i++) {
            final int o = i * 8;
            if (carData[o + 5] > 0.5f) continue;
            final float sx = drawL + clamp01(carData[o]) * drawW;
            final float sy = drawT + (1f - clamp01(carData[o + 1])) * drawH;
            final int col = 0xFF000000
                    | (to255(carData[o + 2]) << 16)
                    | (to255(carData[o + 3]) << 8)
                    | to255(carData[o + 4]);
            shapePaint.setColor(col);
            c.drawCircle(sx, sy, dotR, shapePaint);
        }
        for (int i = 0; i < carCount; i++) {
            final int o = i * 8;
            if (carData[o + 5] <= 0.5f) continue;
            final float sx = drawL + clamp01(carData[o]) * drawW;
            final float sy = drawT + (1f - clamp01(carData[o + 1])) * drawH;
            shapePaint.setColor(WHITE);
            c.drawCircle(sx, sy, playerR, shapePaint);
            strokePaint.setColor(RED);
            strokePaint.setStrokeWidth(Math.max(1.5f, h * 0.003f));
            c.drawCircle(sx, sy, playerR + h * 0.004f, strokePaint);
        }
    }

    // ------------------------------------------------------------ left: speedometer (above controls)
    private void drawSpeedometer(Canvas c, float w, float h) {
        final float x = w * 0.045f;
        final float baseY = h * 0.39f;

        final String kmh = Integer.toString(Math.round(speedKmh));
        text(c, numPaint, kmh, x, baseY, h * 0.115f, WHITE);
        numPaint.setTextSize(h * 0.115f);
        final float numW = numPaint.measureText(kmh);
        text(c, labelPaint, "公里/时", x + numW + h * 0.018f, baseY, h * 0.032f, GREY);

        // gear indicator, right of the speed
        final float gearX = x + numW + h * 0.24f;
        text(c, numPaint, gear + " 挡", gearX, baseY, h * 0.048f, AMBER);

        // segmented RPM bar; the last 15% is the red zone
        final float barL = x;
        final float barT = h * 0.42f;
        final float barR = x + w * 0.16f;
        final float barB = h * 0.447f;
        final int segments = 24;
        final float gap = (barR - barL) * 0.012f;
        final float segW = ((barR - barL) - gap * (segments - 1)) / segments;
        final int lit = Math.round(clamp01(rpm) * segments);
        final int redFrom = (int) (segments * 0.85f);
        final float radius = (barB - barT) * 0.30f;

        for (int i = 0; i < segments; i++) {
            final float l = barL + i * (segW + gap);
            tmpRect.set(l, barT, l + segW, barB);
            if (i >= lit) {
                shapePaint.setColor(0x26FFFFFF);
            } else {
                shapePaint.setColor(i >= redFrom ? RED : WHITE);
            }
            c.drawRoundRect(tmpRect, radius, radius, shapePaint);
        }

        // selected car + drivetrain, below the speedometer / RPM bar
        if (!carName.isEmpty()) {
            final float labelY = h * 0.485f;
            final float size = h * 0.026f;
            final String label = driveLabel(carDrive);
            text(c, labelPaint, carName, x, labelY, size, withAlpha(WHITE, 0xE6));
            labelPaint.setTextSize(size);
            final float nameW = labelPaint.measureText(carName);
            if (!label.isEmpty()) {
                text(c, labelPaint, "\u2022  " + label, x + nameW + h * 0.012f, labelY,
                        size, driveColor(carDrive));
            }
        }
    }


    // ------------------------------------------------------------ banners
    private void drawOffTrackBanner(Canvas c, float w, float h, long now) {
        if (offTrackNanos < 0L) return;
        final float age = (now - offTrackNanos) * 1e-9f;
        if (age < 0f || age > OFF_TRACK_SECONDS) {
            offTrackNanos = -1L;
            return;
        }
        // Fade out over the last 0.4 s.
        final float remain = OFF_TRACK_SECONDS - age;
        final int alpha = (int) (255f * Math.min(1f, remain / 0.4f));

        final float bw = w * 0.22f;
        final float bh = h * 0.062f;
        final float cx = w * 0.5f;
        final float cy = h * 0.30f;
        tmpRect.set(cx - bw * 0.5f, cy - bh * 0.5f, cx + bw * 0.5f, cy + bh * 0.5f);
        final float r = bh * 0.18f;
        shapePaint.setColor(withAlpha(AMBER, alpha));
        c.drawRoundRect(tmpRect, r, r, shapePaint);
        textCenter(c, centerPaint, "已驶离赛道", cx, cy, h * 0.032f,
                withAlpha(0xFF0B0C0E, alpha));
    }

    private void drawCountdown(Canvas c, float w, float h, long now) {
        if (countdown > 0f) {
            final String label = Integer.toString(Math.max(1, (int) Math.ceil(countdown)));
            final float cx = w * 0.5f;
            final float cy = h * 0.42f;
            final float discR = h * 0.13f;
            shapePaint.setColor(RED);
            c.drawCircle(cx, cy, discR, shapePaint);
            textCenter(c, centerPaint, label, cx, cy, discR * 1.35f, WHITE);
            return;
        }
        if (goStartNanos >= 0L) {
            final float age = (now - goStartNanos) * 1e-9f;
            if (age >= 0f && age <= GO_SECONDS) {
                final float fade = 1f - age / GO_SECONDS;
                final int alpha = (int) (255f * Math.min(1f, fade * 1.6f));
                textCenter(c, centerPaint, "出发！", w * 0.5f, h * 0.42f, h * 0.16f,
                        withAlpha(GREEN, alpha));
            } else if (age > GO_SECONDS) {
                goStartNanos = -1L;
            }
        }
    }

    private void drawLapFlash(Canvas c, float w, float h) {
        if (lapFlash <= 0.001f) return;
        final int alpha = (int) (255f * Math.min(1f, lapFlash * 1.6f));
        textCenter(c, centerPaint, "圈数 " + lap + "/" + totalLaps, w * 0.5f, h * 0.20f,
                h * 0.062f, withAlpha(WHITE, alpha));
    }

    private void drawCrashVignette(Canvas c, float w, float h) {
        if (crashFlash <= 0.001f) return;
        final int alpha = Math.min(255, (int) (crashFlash * 200f));
        shapePaint.setColor(withAlpha(RED, alpha));
        c.drawPath(vignettePath, shapePaint);
    }
}
