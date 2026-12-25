package com.neonrush.game;

/**
 * Pure, zero-Android-dependency multi-touch & slide-steering controller state machine for NeonRush.
 *
 * Key guarantees:
 *  - Independent pointer ownership across all 6 driving buttons (up to 10 concurrent fingers).
 *  - Seamless horizontal thumb slide between LEFT and RIGHT steering pads with zero dead gap
 *    and zero dropped frames.
 *  - Sliding far outside the steering zone cleanly releases steering; sliding back re-engages.
 *  - Simultaneous LEFT + RIGHT press outputs neutral (0), lifting either restores the other.
 *  - Visible button bounds always win unconditionally over outer touch slop (no neighbor misfire).
 *  - Cancel / clear immediately releases every pointer so no pedal or steering can ever stick.
 */
public final class TouchControlState {

    public static final int BTN_NONE = -1;
    public static final int BTN_LEFT = 0;
    public static final int BTN_RIGHT = 1;
    public static final int BTN_GAS = 2;
    public static final int BTN_BRAKE = 3;
    public static final int BTN_DRIFT = 4;
    public static final int BTN_BOOST = 5;
    public static final int BTN_COUNT = 6;

    private static final int MAX_POINTERS = 10;
    private static final int ROLE_NONE = 0;
    private static final int ROLE_STEER = 1;
    private static final int ROLE_ACTION = 2;

    // Button rects: [btn][0=left, 1=top, 2=right, 3=bottom]
    private final float[][] rects = new float[BTN_COUNT][4];
    private float steerSlopX = 16f;
    private float steerSlopY = 20f;
    private float actionDownSlop = 10f;
    private float actionMoveSlop = 18f;

    // Fixed-capacity pointer table (zero heap allocation on touch hot path)
    private final int[] ptrIds = new int[MAX_POINTERS];
    private final int[] ptrRole = new int[MAX_POINTERS];
    private final int[] ptrBoundBtn = new int[MAX_POINTERS];
    private final int[] ptrActiveBtn = new int[MAX_POINTERS];
    private int ptrCount = 0;
    private boolean analog;
    private final float[] axes = new float[MAX_POINTERS];
    private float axis;

    public void setAnalog(boolean enabled) {
        if (analog != enabled) clearAll();
        analog = enabled;
    }

    private float slide(float x) {
        float center = (rects[BTN_LEFT][2] + rects[BTN_RIGHT][0]) * 0.5f;
        float radius = Math.max(1f, (rects[BTN_RIGHT][2] - rects[BTN_LEFT][0]) * 0.4f);
        float u = Math.abs(x - center) / radius;
        return Math.copySign(Math.max(0f, Math.min(1f, (u - 0.06f) / 0.94f)), x - center);
    }

    public boolean steeringHeld() { return held[BTN_LEFT] || held[BTN_RIGHT]; }

    public boolean visibleHit(float x, float y) {
        for (int b = 0; b < BTN_COUNT; b++) if (isInsideRect(b, x, y, 0)) return true;
        return false;
    }

    // Accessibility / keyboard pulse overrides (bitmask of 1 << btn)
    private int pulseMask = 0;

    // Cached held state per button
    private final boolean[] held = new boolean[BTN_COUNT];

    public void setButtonRect(int btn, float left, float top, float right, float bottom) {
        if (btn < 0 || btn >= BTN_COUNT) return;
        rects[btn][0] = left;
        rects[btn][1] = top;
        rects[btn][2] = right;
        rects[btn][3] = bottom;
    }

    public void setSlops(float steerSlopX, float steerSlopY, float actionDownSlop, float actionMoveSlop) {
        this.steerSlopX = Math.max(0f, steerSlopX);
        this.steerSlopY = Math.max(0f, steerSlopY);
        this.actionDownSlop = Math.max(0f, actionDownSlop);
        this.actionMoveSlop = Math.max(0f, actionMoveSlop);
    }

    public void setPulse(int btn, boolean active) {
        if (btn < 0 || btn >= BTN_COUNT) return;
        if (active) pulseMask |= (1 << btn);
        else pulseMask &= ~(1 << btn);
        recomputeHeld();
    }

    /**
     * Handles a pointer going down. Returns the claimed button (BTN_LEFT..BTN_BOOST),
     * or BTN_NONE if the touch did not hit any driving control.
     */
    public int onPointerDown(int pointerId, float x, float y) {
        if (removePointer(pointerId)) recomputeHeld();
        if (ptrCount == MAX_POINTERS) return BTN_NONE;
        int exact = hitActionButton(x, y, 0);
        if (exact != BTN_NONE) {
            addPointer(pointerId, ROLE_ACTION, exact, exact);
            recomputeHeld();
            return exact;
        }

        // 1. Check steering slide-zone (LEFT, RIGHT, or the horizontal bridge between them)
        if (isInsideSteerDownZone(x, y)) {
            int btn = resolveSteerSide(x);
            addPointer(pointerId, ROLE_STEER, btn, btn);
            axes[ptrCount - 1] = slide(x);
            recomputeHeld();
            return btn;
        }

        // 2. Check right-side action buttons: visible rect wins unconditionally, then nearest padded
        int hit = hitActionButton(x, y, actionDownSlop);
        if (hit != BTN_NONE) {
            addPointer(pointerId, ROLE_ACTION, hit, hit);
            recomputeHeld();
            return hit;
        }

        return BTN_NONE;
    }

    /**
     * Updates an already-tracked pointer's position.
     * Returns true if any button held state changed (e.g., slide-switching LEFT <-> RIGHT).
     */
    public boolean onPointerMove(int pointerId, float x, float y) {
        int idx = findPointer(pointerId);
        if (idx < 0) return false;

        int prevBtn = ptrActiveBtn[idx];
        int nextBtn = prevBtn;

        if (ptrRole[idx] == ROLE_STEER) {
            if (isInsideSteerSlideZone(x, y)) {
                nextBtn = resolveSteerSide(x);
                axes[idx] = slide(x);
            } else {
                nextBtn = BTN_NONE;
            }
        } else if (ptrRole[idx] == ROLE_ACTION) {
            int bound = ptrBoundBtn[idx];
            int hit = hitActionButton(x, y, 0);
            if (hit != BTN_NONE) ptrBoundBtn[idx] = bound = hit;
            nextBtn = isInsideRect(bound, x, y, actionMoveSlop) ? bound : BTN_NONE;
        }

        if (nextBtn == prevBtn && !analog) return false;
        ptrActiveBtn[idx] = nextBtn;
        return recomputeHeld();
    }

    /** Releases a single tracked pointer. Returns true if held state changed. */
    public boolean onPointerUp(int pointerId) {
        if (!removePointer(pointerId)) return false;
        return recomputeHeld();
    }

    /** Immediately releases all pointers and pulses (cancel, pause, focus loss). */
    public boolean clearAll() {
        boolean hadAny = (ptrCount > 0 || pulseMask != 0);
        ptrCount = 0;
        pulseMask = 0;
        boolean changed = recomputeHeld();
        return hadAny || changed;
    }

    public boolean hasActivePointers() {
        return ptrCount > 0;
    }

    public boolean isTrackingPointer(int pointerId) {
        return findPointer(pointerId) >= 0;
    }

    public int pointerActiveButton(int pointerId) {
        int idx = findPointer(pointerId);
        return idx >= 0 ? ptrActiveBtn[idx] : BTN_NONE;
    }

    public boolean isHeld(int btn) {
        return btn >= 0 && btn < BTN_COUNT && held[btn];
    }

    public float steering() {
        if (analog && (pulseMask & 3) == 0) return axis;
        return (held[BTN_RIGHT] ? 1f : 0f) - (held[BTN_LEFT] ? 1f : 0f);
    }

    public boolean braking() {
        return held[BTN_BRAKE];
    }

    public boolean boosting() {
        return held[BTN_BOOST];
    }

    public boolean drifting() {
        return held[BTN_DRIFT];
    }

    public float throttle(boolean autoThrottle) {
        return held[BTN_BRAKE] ? 0f : (autoThrottle || held[BTN_GAS] || held[BTN_BOOST] ? 1f : 0f);
    }

    private boolean isInsideSteerDownZone(float x, float y) {
        float minX = Math.min(rects[BTN_LEFT][0], rects[BTN_RIGHT][0]);
        float maxX = Math.max(rects[BTN_LEFT][2], rects[BTN_RIGHT][2]);
        float minY = Math.min(rects[BTN_LEFT][1], rects[BTN_RIGHT][1]);
        float maxY = Math.max(rects[BTN_LEFT][3], rects[BTN_RIGHT][3]);
        if (maxX <= minX || maxY <= minY) return false;
        return x >= minX - steerSlopX && x <= maxX + steerSlopX
                && y >= minY - steerSlopY && y <= maxY + steerSlopY;
    }

    private boolean isInsideSteerSlideZone(float x, float y) {
        float minX = Math.min(rects[BTN_LEFT][0], rects[BTN_RIGHT][0]);
        float maxX = Math.max(rects[BTN_LEFT][2], rects[BTN_RIGHT][2]);
        float minY = Math.min(rects[BTN_LEFT][1], rects[BTN_RIGHT][1]);
        float maxY = Math.max(rects[BTN_LEFT][3], rects[BTN_RIGHT][3]);
        if (maxX <= minX || maxY <= minY) return false;
        // Slightly wider horizontal tolerance while sliding so fast thumb flicks never drop steering,
        // while vertical escape (sliding far upward off the pads) cleanly releases steering.
        return x >= minX - steerSlopX * 1.4f && x <= maxX + steerSlopX * 1.4f
                && y >= minY - steerSlopY && y <= maxY + steerSlopY * 1.3f;
    }

    private int resolveSteerSide(float x) {
        // Exact midpoint between LEFT right-edge and RIGHT left-edge -> zero dead zone when sliding!
        float midX = (rects[BTN_LEFT][2] + rects[BTN_RIGHT][0]) * 0.5f;
        return x < midX ? BTN_LEFT : BTN_RIGHT;
    }

    private int hitActionButton(float x, float y, float pad) {
        // Stage 1: Exact visible rect match wins unconditionally
        for (int b = BTN_GAS; b <= BTN_BOOST; b++) {
            if (isInsideRect(b, x, y, 0f)) return b;
        }
        // Stage 2: Nearest padded rect within slop
        int best = BTN_NONE;
        float bestDist2 = Float.MAX_VALUE;
        for (int b = BTN_GAS; b <= BTN_BOOST; b++) {
            if (!isInsideRect(b, x, y, pad)) continue;
            float cx = (rects[b][0] + rects[b][2]) * 0.5f;
            float cy = (rects[b][1] + rects[b][3]) * 0.5f;
            float dx = x - cx;
            float dy = y - cy;
            float d2 = dx * dx + dy * dy;
            if (d2 < bestDist2) {
                bestDist2 = d2;
                best = b;
            }
        }
        return best;
    }

    private boolean isInsideRect(int btn, float x, float y, float pad) {
        float[] r = rects[btn];
        if (r[2] <= r[0] || r[3] <= r[1]) return false;
        return x >= r[0] - pad && x <= r[2] + pad && y >= r[1] - pad && y <= r[3] + pad;
    }

    private int findPointer(int pointerId) {
        for (int i = 0; i < ptrCount; i++) {
            if (ptrIds[i] == pointerId) return i;
        }
        return -1;
    }

    private void addPointer(int pointerId, int role, int boundBtn, int activeBtn) {
        if (ptrCount >= MAX_POINTERS) return;
        ptrIds[ptrCount] = pointerId;
        ptrRole[ptrCount] = role;
        ptrBoundBtn[ptrCount] = boundBtn;
        ptrActiveBtn[ptrCount] = activeBtn;
        ptrCount++;
    }

    private boolean removePointer(int pointerId) {
        int idx = findPointer(pointerId);
        if (idx < 0) return false;
        int last = ptrCount - 1;
        if (idx != last) {
            axes[idx] = axes[last];
            ptrIds[idx] = ptrIds[last];
            ptrRole[idx] = ptrRole[last];
            ptrBoundBtn[idx] = ptrBoundBtn[last];
            ptrActiveBtn[idx] = ptrActiveBtn[last];
        }
        ptrCount--;
        return true;
    }

    private boolean recomputeHeld() {
        float previous = axis;
        axis = 0f;
        if (analog) {
            for (int i = 0; i < ptrCount; i++) {
                if (ptrRole[i] == ROLE_STEER && ptrActiveBtn[i] != BTN_NONE) {
                    axis = axes[i];
                    break;
                }
            }
        }
        boolean changed = axis != previous;
        for (int b = 0; b < BTN_COUNT; b++) {
            boolean now = (pulseMask & (1 << b)) != 0;
            if (!now) {
                for (int i = 0; i < ptrCount; i++) {
                    if (ptrActiveBtn[i] == b) {
                        now = true;
                        break;
                    }
                }
            }
            if (held[b] != now) {
                held[b] = now;
                changed = true;
            }
        }
        return changed;
    }
}
