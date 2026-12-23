import com.neonrush.game.TouchControlState;

/**
 * Pure JVM offline regression test for TouchControlState (multi-touch + L/R slide steering).
 */
public final class TouchControlStateTest {
    private static int assertions = 0;

    private static void check(boolean cond, String msg) {
        assertions++;
        if (!cond) throw new AssertionError("FAIL: " + msg);
    }

    private static void checkClose(float a, float b, String msg) {
        check(Math.abs(a - b) < 1e-4f, msg + " (expected=" + b + ", actual=" + a + ")");
    }

    private static TouchControlState makeDefaultLayout() {
        // Simulated 800x400 px landscape layout (default right-hand pedals, left-hand steering)
        TouchControlState s = new TouchControlState();
        s.setSlops(14f, 18f, 10f, 18f);
        // Left & Right steering pads at bottom-left with a 6px visual gap [120..126]
        s.setButtonRect(TouchControlState.BTN_LEFT,  20f, 300f, 120f, 384f);
        s.setButtonRect(TouchControlState.BTN_RIGHT, 126f, 300f, 226f, 384f);
        // Right-side thumb-arc action cluster
        s.setButtonRect(TouchControlState.BTN_BRAKE, 574f, 300f, 674f, 384f);
        s.setButtonRect(TouchControlState.BTN_GAS,   682f, 300f, 782f, 384f);
        s.setButtonRect(TouchControlState.BTN_DRIFT, 574f, 212f, 674f, 288f);
        s.setButtonRect(TouchControlState.BTN_BOOST, 682f, 216f, 782f, 292f);
        return s;
    }

    private static void testSlideSwitchLeftRightWithoutDropping() {
        TouchControlState s = makeDefaultLayout();
        // Press LEFT center
        int hit = s.onPointerDown(1, 70f, 340f);
        check(hit == TouchControlState.BTN_LEFT, "press left claims BTN_LEFT");
        checkClose(s.steering(), -1f, "steer is -1 on left");

        // Slide smoothly across the visual gap [120..126] onto RIGHT — ZERO frames with steer==0!
        for (float x = 80f; x <= 180f; x += 2f) {
            s.onPointerMove(1, x, 342f);
            float st = s.steering();
            check(st == -1f || st == 1f, "slide across L->R never drops to 0 at x=" + x);
            if (x < 123f) checkClose(st, -1f, "left of midpoint stays -1");
            else checkClose(st, 1f, "at/right of midpoint switches immediately to +1");
        }
        checkClose(s.steering(), 1f, "arrived on right");

        // Slide smoothly back RIGHT -> LEFT
        for (float x = 180f; x >= 60f; x -= 2f) {
            s.onPointerMove(1, x, 338f);
            float st = s.steering();
            check(st == -1f || st == 1f, "slide across R->L never drops to 0 at x=" + x);
        }
        checkClose(s.steering(), -1f, "returned smoothly to left");

        // Release
        s.onPointerUp(1);
        checkClose(s.steering(), 0f, "release returns to neutral");
    }

    private static void testSlideOutAndSlideBack() {
        TouchControlState s = makeDefaultLayout();
        s.onPointerDown(1, 175f, 340f);
        checkClose(s.steering(), 1f, "right pressed");

        // Slide far upward outside steering zone (y = 160 = 0.4 * 400)
        s.onPointerMove(1, 175f, 160f);
        checkClose(s.steering(), 0f, "sliding far outside releases steering");

        // Slide back onto RIGHT pad -> re-engages!
        s.onPointerMove(1, 175f, 340f);
        checkClose(s.steering(), 1f, "sliding back onto right re-engages");

        s.clearAll();
        checkClose(s.steering(), 0f, "clearAll releases steering");
    }

    private static void testSimultaneousOppositeSteerAndIndependentLift() {
        TouchControlState s = makeDefaultLayout();
        s.onPointerDown(1, 70f, 340f);
        checkClose(s.steering(), -1f, "left down");

        s.onPointerDown(2, 175f, 340f);
        checkClose(s.steering(), 0f, "both left and right pressed -> neutral 0");
        check(s.isHeld(TouchControlState.BTN_LEFT) && s.isHeld(TouchControlState.BTN_RIGHT), "both held");

        // Lift left pointer -> right stays cleanly active
        s.onPointerUp(1);
        checkClose(s.steering(), 1f, "lift left leaves right active");

        s.onPointerUp(2);
        checkClose(s.steering(), 0f, "lift right returns to neutral");
    }

    private static void testFourFingerMultitouchAndBrakePriority() {
        TouchControlState s = makeDefaultLayout();
        // Finger 1: steer right, Finger 2: gas, Finger 3: drift
        s.onPointerDown(1, 175f, 340f);
        s.onPointerDown(2, 730f, 340f);
        s.onPointerDown(3, 620f, 250f);
        checkClose(s.steering(), 1f, "multi steer right");
        checkClose(s.throttle(false), 1f, "multi gas");
        check(s.drifting(), "multi drift");
        check(!s.braking(), "not braking");

        // Slide thumb 1 from right -> left while holding gas + drift (counter-steer mid-drift!)
        s.onPointerMove(1, 70f, 340f);
        checkClose(s.steering(), -1f, "counter-steer while gas+drift held");
        checkClose(s.throttle(false), 1f, "gas unaffected by steer slide");
        check(s.drifting(), "drift unaffected by steer slide");

        // Finger 4 presses brake while gas is still held -> brake overrides throttle!
        s.onPointerDown(4, 620f, 340f);
        check(s.braking(), "brake active");
        checkClose(s.throttle(false), 0f, "brake overrides gas throttle");
        checkClose(s.throttle(true), 0f, "brake overrides auto-throttle too");

        // Release brake -> held gas immediately resumes!
        s.onPointerUp(4);
        check(!s.braking(), "brake released");
        checkClose(s.throttle(false), 1f, "held gas resumes cleanly after brake release");

        // Lift drift, press boost
        s.onPointerUp(3);
        check(!s.drifting(), "drift released");
        s.onPointerDown(5, 730f, 254f);
        check(s.boosting(), "boost active");
        checkClose(s.throttle(false), 1f, "boost implies throttle");

        // Cancel clears every finger
        s.clearAll();
        checkClose(s.steering(), 0f, "cleared steer");
        checkClose(s.throttle(false), 0f, "cleared throttle");
        check(!s.braking() && !s.drifting() && !s.boosting(), "cleared all pedals");
        check(!s.hasActivePointers(), "no dangling pointers");
    }

    private static void testVisibleRectWinsOverNeighborSlop() {
        TouchControlState s = makeDefaultLayout();
        // Tap inside GAS right near its left edge (x = 683, just 1px inside GAS, 9px from BRAKE)
        int hit = s.onPointerDown(10, 683f, 340f);
        check(hit == TouchControlState.BTN_GAS, "visible GAS rect must win over BRAKE slop");
        check(!s.braking(), "must not misfire BRAKE");
        s.onPointerUp(10);

        // Tap inside DRIFT near bottom edge (y = 287, inside DRIFT, within slop of BRAKE)
        hit = s.onPointerDown(11, 620f, 287f);
        check(hit == TouchControlState.BTN_DRIFT, "visible DRIFT rect must win over BRAKE slop");
        check(!s.braking(), "must not misfire BRAKE from DRIFT");
        s.onPointerUp(11);
    }

    private static void testLeftHandModeSlideSwitch() {
        TouchControlState s = new TouchControlState();
        s.setSlops(14f, 18f, 10f, 18f);
        // Left-hand mode: steering pads at bottom-right
        s.setButtonRect(TouchControlState.BTN_LEFT,  574f, 300f, 674f, 384f);
        s.setButtonRect(TouchControlState.BTN_RIGHT, 680f, 300f, 780f, 384f);
        s.setButtonRect(TouchControlState.BTN_GAS,    20f, 300f, 120f, 384f);
        s.setButtonRect(TouchControlState.BTN_BRAKE, 128f, 300f, 228f, 384f);
        s.setButtonRect(TouchControlState.BTN_BOOST,  20f, 216f, 120f, 292f);
        s.setButtonRect(TouchControlState.BTN_DRIFT, 128f, 212f, 228f, 288f);

        s.onPointerDown(1, 620f, 340f);
        s.onPointerDown(2, 70f, 340f);
        checkClose(s.steering(), -1f, "left-hand mode steer left");
        checkClose(s.throttle(false), 1f, "left-hand mode gas");
        s.onPointerMove(1, 730f, 340f);
        checkClose(s.steering(), 1f, "left-hand mode slide-switch to right");
        checkClose(s.throttle(false), 1f, "left-hand mode gas preserved");
        s.clearAll();
    }

    public static void main(String[] args) {
        testSlideSwitchLeftRightWithoutDropping();
        testSlideOutAndSlideBack();
        testSimultaneousOppositeSteerAndIndependentLift();
        testFourFingerMultitouchAndBrakePriority();
        testVisibleRectWinsOverNeighborSlop();
        testLeftHandModeSlideSwitch();
        System.out.println("PASS: TouchControlStateTest (" + assertions + " assertions passed)");
    }
}
