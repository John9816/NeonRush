package com.neonrush.game;

import android.graphics.Color;

/** Shared night showroom palette and motion values for every 2D game surface. */
final class DesignTheme {
    private DesignTheme() {}
    static final int BACKGROUND = 0xFF080B10;
    static final int SURFACE = 0xD910151D;
    static final int SURFACE_RAISED = 0xE6121A23;
    static final int SURFACE_PRESSED = 0xFF19252D;
    static final int CYAN = 0xFF72D9D2;
    static final int CYAN_MUTED = 0xFF4B9E9C;
    static final int AMBER = 0xFFE0AD69;
    static final int TEXT_PRIMARY = 0xFFF1F3F2;
    static final int TEXT_SECONDARY = 0xFF9AA4A8;
    static final int TEXT_TERTIARY = 0xFF667176;
    static final int DANGER = 0xFFE06C68;
    static final int BORDER = 0x664E6268;
    static final int BORDER_SUBTLE = 0x3378878B;
    static final int SCRIM = 0xCC05080C;
    static final float RADIUS_SMALL_DP = 6f;
    static final float RADIUS_MEDIUM_DP = 10f;
    static final float RADIUS_LARGE_DP = 14f;
    static final float BORDER_DP = 1f;
    static final long MOTION_FAST_MS = 140L;
    static final long MOTION_STANDARD_MS = 220L;
    static final long MOTION_SLOW_MS = 300L;
    static int withAlpha(int color, int alpha) {
        return Color.argb(Math.max(0, Math.min(255, alpha)), Color.red(color), Color.green(color), Color.blue(color));
    }
}
