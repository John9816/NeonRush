// APEX CIRCUIT — native game engine: a realistic closed-circuit racer.
//   * Track      : 2 closed circuits built from Catmull-Rom splines (arena ~ 1 km)
//   * Physics    : arcade-sim car model (slip-limited grip, drivetrain, brakes)
//   * Opponents  : racing-line following AI with per-car pace / skill
//   * Rendering  : GLES 2.0 lit 3D meshes (road, kerbs, barriers, terrain,
//                  grandstands, trees, floodlights) + procedural sky dome
//   * Modes      : TIME TRIAL, GRAND PRIX (6 cars), ELIMINATION (last out / 15 s)
#include <jni.h>
#include <android/log.h>
#include <android/asset_manager_jni.h>
#include <atomic>
#include <mutex>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <string>

#include "glrender.h"
#include "carmodel.h"
#include "carcustom.h"
#include "carasset.h"
#include "raceinput.h"
#include "font.h"
#include "citylayout.h"

#define LOG_TAG "ApexCircuit"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

// ---------------------------------------------------------------------------
// Enums / tuning
// ---------------------------------------------------------------------------
enum State { ST_MENU = 0, ST_PLAYING = 1, ST_PAUSED = 2, ST_RESULT = 3, ST_WORKSHOP = 4 };
enum Mode { MODE_TIME = 0, MODE_GP = 1, MODE_ELIM = 2 };
enum Events { EV_CRASH = 1, EV_BOOST = 2, EV_LAP = 4, EV_FINISH = 8, EV_TICK = 16, EV_OFFTRACK = 32 };

static const float G = 9.81f;
static const float PI = 3.14159265358979f;
static const float WHEELBASE = 2.7f;
static const float CAR_HALF_W = 0.98f;
static const float CAR_HALF_L = 2.25f;

struct Rng {
    uint32_t s = 0x1234567u;
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float f01() { return float(next() & 0xffffff) / 16777216.f; }
    inline float range(float a, float b) { return a + (b - a) * f01(); }
};

// ---------------------------------------------------------------------------
// Track
// ---------------------------------------------------------------------------
struct TrackDef {
    const char* name;
    float halfWidth;     // road half width (m)
    float gripMul;       // surface grip
    std::vector<std::pair<float, float>> ctrl; // control points
};

static TrackDef gTrackDefs[2];

static void initTrackDefs() {
    gTrackDefs[0].name = "落日山谷";
    gTrackDefs[0].halfWidth = 5.6f;
    gTrackDefs[0].gripMul = 1.0f;
    gTrackDefs[0].ctrl = {
        { -160, -100 }, { -20, -120 }, { 120, -110 }, { 205, -60 }, { 225, 10 }, { 180, 70 },
        { 110, 70 }, { 70, 115 }, { 15, 140 }, { -55, 125 }, { -85, 75 }, { -130, 55 },
        { -190, 70 }, { -230, 10 }, { -215, -55 }
    };
    gTrackDefs[1].name = "盘山公路";
    gTrackDefs[1].halfWidth = 5.0f;
    gTrackDefs[1].gripMul = 0.96f;
    gTrackDefs[1].ctrl = {
        { -140, -120 }, { 0, -130 }, { 130, -105 }, { 190, -45 }, { 165, 20 }, { 95, 40 },
        { 75, 100 }, { 20, 150 }, { -45, 135 }, { -70, 80 }, { -125, 65 }, { -175, 100 },
        { -225, 60 }, { -215, -10 }, { -185, -80 }
    };
}

struct SplinePt { float x, y, z; float tx, tz; float nx, nz; float dist; float curvature; float width; };

struct Track {
    const TrackDef* def = nullptr;
    std::vector<SplinePt> pts;   // dense centreline (closed loop)
    float length = 0.f;
    float minX = 0, maxX = 0, minZ = 0, maxZ = 0;

    static float catmull(float p0, float p1, float p2, float p3, float t) {
        float t2 = t * t, t3 = t2 * t;
        return 0.5f * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3);
    }

    void build(const TrackDef& d) {
        def = &d;
        pts.clear();
        int n = int(d.ctrl.size());
        const int SUB = 26;
        // sample spline
        std::vector<SplinePt> raw;
        for (int i = 0; i < n; i++) {
            auto p0 = d.ctrl[(i - 1 + n) % n], p1 = d.ctrl[i], p2 = d.ctrl[(i + 1) % n], p3 = d.ctrl[(i + 2) % n];
            for (int k = 0; k < SUB; k++) {
                float t = float(k) / SUB;
                SplinePt s{};
                s.x = catmull(p0.first, p1.first, p2.first, p3.first, t);
                s.z = catmull(p0.second, p1.second, p2.second, p3.second, t);
                raw.push_back(s);
            }
        }
        int m = int(raw.size());
        // arc length + tangents
        float total = 0;
        for (int i = 0; i < m; i++) {
            SplinePt& a = raw[i];
            SplinePt& b = raw[(i + 1) % m];
            float dx = b.x - a.x, dz = b.z - a.z;
            float l = sqrtf(dx * dx + dz * dz);
            a.tx = dx / (l + 1e-6f); a.tz = dz / (l + 1e-6f);
            a.nx = -a.tz; a.nz = a.tx; // left normal
            a.dist = total;
            a.width = d.halfWidth;
            total += l;
        }
        length = total;
        // curvature (signed) from heading change
        for (int i = 0; i < m; i++) {
            SplinePt& a = raw[(i - 1 + m) % m];
            SplinePt& b = raw[i];
            SplinePt& c = raw[(i + 1) % m];
            float h0 = atan2f(b.tx, b.tz), h1 = atan2f(c.tx, c.tz);
            float dh = h1 - h0;
            while (dh > PI) dh -= 2 * PI;
            while (dh < -PI) dh += 2 * PI;
            float ds = (c.dist - b.dist + length) * 0.f + 0.f;
            float seg = sqrtf((c.x - b.x) * (c.x - b.x) + (c.z - b.z) * (c.z - b.z)) + 1e-4f;
            (void)ds;
            b.curvature = dh / seg;
        }
        // smooth curvature a little
        for (int pass = 0; pass < 3; pass++) {
            std::vector<float> tmp(m);
            for (int i = 0; i < m; i++) tmp[i] = (raw[(i - 1 + m) % m].curvature + raw[i].curvature * 2.f + raw[(i + 1) % m].curvature) * 0.25f;
            for (int i = 0; i < m; i++) raw[i].curvature = tmp[i];
        }
        pts = raw;
        minX = maxX = pts[0].x; minZ = maxZ = pts[0].z;
        for (auto& p : pts) { minX = std::min(minX, p.x); maxX = std::max(maxX, p.x); minZ = std::min(minZ, p.z); maxZ = std::max(maxZ, p.z); }
    }

    int count() const { return int(pts.size()); }
    float ds() const { return length / float(pts.size()); }

    // wrap arc-length distance
    float wrap(float s) const { while (s < 0) s += length; while (s >= length) s -= length; return s; }
    float sDelta(float from, float to) const {
        float d = to - from;
        while (d > length * 0.5f) d -= length;
        while (d < -length * 0.5f) d += length;
        return d;
    }

    // sample interpolated point at arc-length s
    SplinePt sample(float s) const {
        s = wrap(s);
        float f = s / ds();
        int i0 = int(f) % count();
        int i1 = (i0 + 1) % count();
        float t = f - floorf(f);
        const SplinePt& a = pts[i0];
        const SplinePt& b = pts[i1];
        SplinePt r{};
        r.x = lerpf(a.x, b.x, t); r.z = lerpf(a.z, b.z, t);
        r.tx = lerpf(a.tx, b.tx, t); r.tz = lerpf(a.tz, b.tz, t);
        float tl = sqrtf(r.tx * r.tx + r.tz * r.tz); r.tx /= tl; r.tz /= tl;
        r.nx = -r.tz; r.nz = r.tx;
        r.curvature = lerpf(a.curvature, b.curvature, t);
        r.dist = s;
        r.width = a.width;
        return r;
    }

    // closest centreline point to a world position; returns index & lateral offset
    void project(float x, float z, int hintIdx, float& outS, float& outLat, int& outIdx) const {
        int n = count();
        int best = hintIdx;
        float bestD = 1e30f;
        // search a window around the hint, then fall back to a full scan
        for (int k = -14; k <= 14; k++) {
            int i = (hintIdx + k + n * 4) % n;
            float dx = pts[i].x - x, dz = pts[i].z - z;
            float d = dx * dx + dz * dz;
            if (d < bestD) { bestD = d; best = i; }
        }
        if (bestD > 400.f) {
            bestD = 1e30f;
            for (int i = 0; i < n; i++) {
                float dx = pts[i].x - x, dz = pts[i].z - z;
                float d = dx * dx + dz * dz;
                if (d < bestD) { bestD = d; best = i; }
            }
        }
        // refine using the local tangent projection onto segment best-1..best+1
        const SplinePt& p = pts[best];
        float dx = x - p.x, dz = z - p.z;
        float along = dx * p.tx + dz * p.tz;
        float lat = dx * p.nx + dz * p.nz;
        outIdx = best;
        outS = wrap(p.dist + along);
        outLat = lat;
    }
};

// ---------------------------------------------------------------------------
// Vehicle catalog: three drivetrain families at three price tiers.
//   EV      — instant torque, heavy, single-speed, silent, quick recharge
//   HYBRID  — balanced, strong mid-range, moderate weight
//   PETROL  — light, revs build with speed, high top end, needs gears
// ---------------------------------------------------------------------------
enum Drive { DRV_EV = 0, DRV_HYBRID = 1, DRV_PETROL = 2 };

struct CarSpec {
    const char* name;
    const char* tagline;
    Drive drive;
    int priceK;        // price in thousands (¥)
    float power;       // acceleration at low speed (m/s^2)
    float topSpeed;    // m/s
    float grip;        // lateral grip multiplier
    float mass;        // heavier = slower steering response & braking
    float brakeG;      // braking deceleration (m/s^2)
    float boostMul;    // nitro power multiplier
    float chargeRate;  // nitro recharge per second
    int style;         // body style index (0 = GT coupe, 1 = low supercar)
    uint32_t paint;
    uint32_t accent;
};

static const CarSpec CAR_SPECS[6] = {
    // 0 — entry EV hatchback (SU7 海湾蓝 Aqua Blue)
    { "雷霆·新锐",      "纯电 · 都市新锐", DRV_EV,     129, 7.6f, 62.f, 1.02f, 1.28f, 15.f, 1.7f, 0.050f, 0, 0x1CA6D4, 0xE8ECEF },
    // 1 — premium EV sports saloon (SU7 寒武岩灰 Basalt Gray)
    { "雷霆·疾电",   "纯电 · 高性能轿跑", DRV_EV,     359, 10.4f, 72.f, 1.06f, 1.42f, 17.f, 1.9f, 0.058f, 1, 0x596573, 0xE8ECEF },
    // 2 — entry hybrid hatch (SU7 橄榄绿 Olive Green)
    { "凌风·先锋",    "混动 · 全能先锋",     DRV_HYBRID, 189, 8.3f, 64.f, 1.03f, 1.22f, 15.5f, 1.8f, 0.042f, 0, 0x5B7B58, 0x1B1E24 },
    // 3 — performance hybrid coupe (SU7 雅灰 Elegant Gray)
    { "凌风·破晓", "混动 · 性能旗舰",  DRV_HYBRID, 429, 10.8f, 74.f, 1.08f, 1.30f, 17.5f, 2.0f, 0.046f, 1, 0x9CA4AD, 0xE8ECEF },
    // 4 — entry petrol sports coupe (SU7 熔岩橙 Lava Orange)
    { "烈焰·追影",    "燃油 · 运动轿跑", DRV_PETROL, 249, 8.8f, 68.f, 1.05f, 1.16f, 16.f, 1.9f, 0.032f, 0, 0xE8531E, 0xE8ECEF },
    // 5 — flagship petrol supercar (SU7 霞光紫 Radiant Purple)
    { "烈焰·极夜", "燃油 · 超级跑车",     DRV_PETROL, 1299, 11.6f, 82.f, 1.10f, 1.14f, 18.f, 2.2f, 0.026f, 1, 0x8A5CA8, 0xFFD23D },
};
static const int NUM_SPECS = 6;

// ---------------------------------------------------------------------------
// Car
// ---------------------------------------------------------------------------
struct Car {
    // world state
    float x = 0, z = 0, y = 0, heading = 0; // heading: 0 = +Z, positive rotates toward +X
    float vx = 0, vz = 0;                   // world velocity
    float yawRate = 0;
    // track relation
    float s = 0, lat = 0, prevS = 0;
    int seg = 0;
    // physics
    float steer = 0;         // -1..1 smoothed
    float steerInput = 0;    // independent target; steer is the smoothed response
    float throttle = 1;      // 0..1
    float brake = 0;         // 0..1
    float speed = 0;         // forward speed m/s
    float slip = 0;          // 0..1 (tyre slip, for audio / smoke)
    bool offTrack = false;
    // race
    int lap = 0;             // completed laps
    float lapStart = 0, bestLap = 0, lastLap = 0;
    float progress = 0;      // total distance raced
    float lapDist = 0;       // distance covered since the last start-line crossing
    int position = 1;
    bool finished = false, out = false;
    float finishTime = 0;
    // appearance / spec
    int spec = 0;            // index into CAR_SPECS
    int style = 0;
    Color paint = col(0xE10600), accent = col(0xF2F4F7);
    // AI
    bool ai = true;
    float pace = 1.f;        // speed multiplier
    float lineOffset = 0.f;  // preferred lateral offset from centreline (m)
    float skill = 1.f;
    float aiTargetLat = 0.f;
    float aiBoost = 0.f;
    float boostCharge = 0.f; // 0..1
    bool boosting = false;
    float boostTime = 0;
    float wrongWayTimer = 0;
    float crashFlash = 0;
    float invuln = 0;
    float rpm = 0.2f;
    int gear = 1;
    float wheelSpin = 0;
};

struct Popup { float x, y, t, life; Color c; float cell; char txt[32]; };

// ---------------------------------------------------------------------------
// Game
// ---------------------------------------------------------------------------
struct Game {
    Renderer r;
    CarAsset carAsset;
    State state = ST_MENU;
    int mode = MODE_GP;
    int trackIdx = 0;
    Track track;

    Car cars[8];                 // fixed array: UI thread may read before GL init
    std::atomic<bool> ready{false}; // set true after cars/track are initialized
    int playerIdx = 0;

    // race control
    int totalLaps = 3;
    float raceTime = 0;
    float countdown = 3.2f;
    int lastCountdownInt = 4;
    float elimTimer = 15.f;
    float finishTimer = 0.f;
    bool playerFinished = false;
    float raceBestLap = 0;

    // environment
    float time = 0.f;
    float envTime = 0.f; // time of day 0..1 for sky/sun tint
    float worldTime = 0.f;

    // camera
    float camX = 0, camY = 0, camZ = 0, camYaw = 0, camPitch = 0;
    float camFov = 62.f;
    float camShake = 0;
    float camOrbit = 0;

    std::vector<Popup> popups;
    Rng rng;

    // controls (UI thread)
    std::atomic<uint32_t> controls{0};
    std::atomic<float> observedHeading{0}, observedSteer{0};
    std::atomic<int> events{0};

    int storedBestLapMs = 0;
    std::vector<float> staticMesh; // uploaded once on GL thread
    size_t staticVertCount = 0;
    bool staticMeshDirty = false;

    // workshop customization & showcase camera
    CarCustom::Config playerCustom{};
    std::vector<uint8_t> plateRgba;
    int plateW = 0, plateH = 0;
    bool plateTexDirty = false;
    float wsYaw = 0.62f;         // showcase orbit azimuth (0 = front, PI = rear)
    float wsPitch = 0.22f;       // showcase elevation angle
    float wsTargetYaw = 0.62f;
    bool wsUseTargetYaw = false;
    float wsAutoDelay = 0.f;
    bool wsShowExhaust = false;

    void init() {
        r.init();
        initTrackDefs();
        popups.reserve(16);
        buildTrack(0);
        setupGrid();
        state = ST_MENU;
        ready.store(true); // safe for the UI poll thread now
        LOGI("engine init, track length %.0f m", track.length);
    }

    void buildTrack(int idx) {
        trackIdx = idx;
        track.build(gTrackDefs[idx]);
        // dusk-to-night environment palette by track
        if (idx == 0) { envTime = 0.25f; r.fogColor = col(0x1D1B30); r.fogStart = 95.f; r.fogEnd = 360.f; }
        else { envTime = 0.62f; r.fogColor = col(0x16182C); r.fogStart = 85.f; r.fogEnd = 330.f; }
        buildStaticWorld();
    }

    // ---------------------------------------------------------------- JNI API
    void start(int m, int t) {
        mode = m;
        if (t != trackIdx || staticMesh.empty()) buildTrack(t);
        controls.store(0);
        totalLaps = (mode == MODE_ELIM) ? 99 : 3;
        raceTime = 0; countdown = 3.2f; lastCountdownInt = 4; elimTimer = 15.f;
        finishTimer = 0; playerFinished = false; raceBestLap = 0;
        popups.clear();
        setupGrid();
        state = ST_PLAYING;
        camOrbit = 0;
        LOGI("start mode=%d track=%d len=%.0f", m, t, track.length);
    }
    void pause() { controls.store(0); if (state == ST_PLAYING) state = ST_PAUSED; }
    void resume() { controls.store(0); if (state == ST_PAUSED) state = ST_PLAYING; }
    void toMenu() { controls.store(0); state = ST_MENU; setupGrid(); }
    void enterWorkshop() {
        controls.store(0);
        state = ST_WORKSHOP;
        wsYaw = 0.62f;
        wsPitch = 0.22f;
        wsTargetYaw = 0.62f;
        wsUseTargetYaw = false;
        wsAutoDelay = 0.f;
        wsShowExhaust = false;
    }
    void exitWorkshop() {
        wsShowExhaust = false;
        if (state == ST_WORKSHOP) {
            state = ST_MENU;
            setupGrid();
        }
    }
    void workshopDrag(float dxRad, float dyRad) {
        if (!std::isfinite(dxRad) || !std::isfinite(dyRad)) return;
        wsYaw += dxRad;
        wsPitch = clampf(wsPitch + dyRad, 0.06f, 0.56f);
        wsUseTargetYaw = false;
        wsAutoDelay = 4.0f;
    }
    void workshopFocus(int tabIndex) {
        // Nudge showcase camera toward the most informative angle for each tab (user drag overrides).
        float target = 0.62f; // front 3/4 for body / paint / wrap
        if (tabIndex == 3) target = 2.48f;      // spoiler -> rear 3/4
        else if (tabIndex == 4) target = 1.38f; // wheels -> side 3/4
        else if (tabIndex == 5) target = 2.30f; // lights & exhaust -> low rear 3/4
        else if (tabIndex == 6) target = 3.05f; // plate -> rear close view
        wsTargetYaw = target;
        wsUseTargetYaw = true;
        wsAutoDelay = 2.8f;
    }
    void setPlayerCustom(const CarCustom::Config& cfg) {
        playerCustom = CarCustom::sanitize(cfg);
        cars[playerIdx].paint = col(playerCustom.paintRgb);
    }
    void setPlateTexture(const uint8_t* rgba, int w, int h) {
        if (!rgba || w <= 0 || h <= 0 || w > 1024 || h > 512) return;
        plateRgba.assign(rgba, rgba + size_t(w) * size_t(h) * 4);
        plateW = w;
        plateH = h;
        plateTexDirty = true;
    }
    int consumeEvents() { return events.exchange(0); }

    // --------------------------------------------------------------- grid
    static const int NUM_CARS = 6;

    int playerSpec = 4; // PETROL P3 by default

    void setupGrid() {
        for (auto& c : cars) { c = Car(); c.ai = true; }
        int n = NUM_CARS;
        // Rivals take the remaining 5 specs so all 6 cars always wear distinct SU7 paints.
        static const int RIVAL_ORDER[NUM_SPECS] = { 5, 1, 3, 0, 2, 4 };
        int rivalSpecs[NUM_SPECS - 1]{};
        int rCount = 0;
        for (int idx : RIVAL_ORDER) {
            if (idx != playerSpec && rCount < NUM_SPECS - 1) rivalSpecs[rCount++] = idx;
        }
        for (int i = 0; i < n; i++) {
            Car& c = cars[i];
            int specIdx = (i == 0) ? playerSpec : rivalSpecs[(i - 1) % (NUM_SPECS - 1)];
            c.spec = specIdx;
            const CarSpec& sp = CAR_SPECS[specIdx];
            c.paint = (i == 0) ? col(playerCustom.paintRgb) : col(sp.paint);
            c.accent = col(sp.accent);
            c.style = sp.style;
            c.ai = (i != 0);
            // Rivals are normalised to the player's pace so any car gives a fair race.
            c.pace = (i == 0) ? 1.f : 0.93f + 0.025f * i;
            c.skill = (i == 0) ? 1.f : 0.86f + 0.03f * i;
            c.lineOffset = (i == 0) ? 0.f : ((i % 2) ? 1.6f : -1.6f);
            c.lap = 0; c.bestLap = 0; c.lastLap = 0; c.finished = false; c.out = false;
            c.boostCharge = 0.5f;
        }
        if (mode == MODE_TIME) { for (int i = 1; i < n; i++) cars[i].out = true; playerIdx = 0; }
        else { playerIdx = 0; }
        // place on grid: staggered rows behind the start line (s = length - offset)
        float rowGap = 9.5f;
        for (int i = 0; i < n; i++) {
            if (cars[i].out) continue;
            int slot = mode == MODE_TIME ? 0 : (i == playerIdx ? n - 1 : i - 1);
            int row = slot / 2, col = slot % 2; // player last, no overlapping start slots
            float back = 14.f + row * rowGap + col * 2.5f;
            float s = track.wrap(track.length - back);
            SplinePt p = track.sample(s);
            float lat = (col == 0 ? -1.9f : 1.9f);
            Car& c = cars[i];
            c.s = s; c.prevS = s; c.lat = lat;
            c.x = p.x + p.nx * lat; c.z = p.z + p.nz * lat;
            c.heading = atan2f(p.tx, p.tz);
            c.vx = c.vz = 0; c.speed = 0;
            c.seg = int(s / track.ds()) % track.count();
            c.progress = s - track.length; // negative before the line
        }
        // the player is the first car (index 0)
        playerIdx = 0;
        cars[playerIdx].ai = false;
        if (mode == MODE_TIME) {
            // time trial: player alone, starting on the line
            Car& c = cars[0];
            float s = track.wrap(track.length - 14.f);
            SplinePt p = track.sample(s);
            c.s = s; c.lat = 0; c.x = p.x; c.z = p.z; c.heading = atan2f(p.tx, p.tz);
            c.progress = s - track.length;
        }
        updatePositions();
    }

    // ---------------------------------------------------------------- update
    void update(float dt) {
        time += dt;
        for (size_t i = 0; i < popups.size();) {
            popups[i].t += dt;
            if (popups[i].t >= popups[i].life) popups.erase(popups.begin() + i); else i++;
        }
        for (auto& c : cars) c.crashFlash = std::max(0.f, c.crashFlash - dt * 2.5f);
        camShake = std::max(0.f, camShake - dt * 3.f);

        if (state == ST_WORKSHOP) { updateWorkshop(dt); return; }
        if (state == ST_PAUSED || state == ST_RESULT) { updateCamera(dt, true); return; }
        if (state == ST_MENU) { updateMenu(dt); updateCamera(dt, false); return; }
        updateRace(dt);
        updateCamera(dt, false);
    }

    void updateWorkshop(float dt) {
        if (wsUseTargetYaw) {
            float diff = wsTargetYaw - wsYaw;
            while (diff > PI) diff -= 2.f * PI;
            while (diff < -PI) diff += 2.f * PI;
            wsYaw += diff * (1.f - expf(-dt * 5.5f));
            if (fabsf(diff) < 0.015f) wsUseTargetYaw = false;
        } else if (wsAutoDelay > 0.f) {
            wsAutoDelay = std::max(0.f, wsAutoDelay - dt);
        } else {
            wsYaw += dt * 0.28f;
        }
        if (wsYaw > 2.f * PI) wsYaw -= 2.f * PI;
        if (wsYaw < -2.f * PI) wsYaw += 2.f * PI;
    }

    void updateMenu(float dt) {
        // attract mode: the player's car cruises the track on autopilot
        Car& c = cars[playerIdx];
        c.ai = true; c.pace = 0.55f;
        envTime += dt * 0.004f; if (envTime > 1.f) envTime -= 1.f;
        for (int i = 0; i < NUM_CARS; i++) {
            if (cars[i].out) continue;
            if (i != playerIdx && i > 2) { cars[i].out = true; continue; }
            driveAI(cars[i], dt, true);
            integrate(cars[i], dt, true);
            cars[i].wheelSpin += (cars[i].speed / 0.33f) * dt;
        }
        camOrbit += dt * 0.12f;
    }

    void updateRace(float dt) {
        bool racing = countdown <= 0.f;
        if (!racing) {
            int ci = int(ceilf(countdown));
            if (ci != lastCountdownInt) { lastCountdownInt = ci; events |= EV_TICK; }
            countdown -= dt;
            if (countdown <= 0.f) { countdown = 0.f; events |= EV_TICK; }
            // hold cars on the grid
            for (int i = 0; i < NUM_CARS; i++) if (!cars[i].out) { cars[i].speed = 0; }
            return;
        }
        raceTime += dt;
        // elimination timer
        if (mode == MODE_ELIM) {
            elimTimer -= dt;
            if (elimTimer <= 0.f) {
                elimTimer = 15.f;
                eliminateLast();
            }
        }
        // player input
        Car& pl = cars[playerIdx];
        const RaceInput input = RaceInput::unpack(controls.load());
        // A +Z chase camera sees +X on its left: UI right must decrease yaw.
        pl.steerInput = -input.steer;
        pl.brake = input.brake ? 1.f : 0.f;
        bool wantBoost = input.boost && pl.boostCharge > 0.05f && !pl.finished;
        if (wantBoost && !pl.boosting) { pl.boosting = true; events |= EV_BOOST; pl.boostTime = 0; }
        if (!wantBoost) pl.boosting = false;
        pl.throttle = pl.finished ? 0.25f : input.throttle;
        if (pl.finished) { pl.ai = true; pl.pace = 0.5f; pl.boosting = false; }

        for (int i = 0; i < NUM_CARS; i++) {
            Car& c = cars[i];
            if (c.out) continue;
            if (c.ai) driveAI(c, dt, false);
            integrate(c, dt, false);
            c.wheelSpin += (c.speed / 0.33f) * dt;
            if (c.boosting) {
                c.boostCharge = std::max(0.f, c.boostCharge - dt * 0.32f);
                c.boostTime += dt;
                if (c.boostCharge <= 0.f) c.boosting = false;
            } else {
                c.boostCharge = std::min(1.f, c.boostCharge + dt * CAR_SPECS[c.spec].chargeRate);
            }
            // lap detection: crossing the start line from the end of the lap.
            // A car only scores a lap if it has covered most of the circuit since
            // its last crossing (guards against the short roll off the grid).
            float prevWrapped = c.prevS, curWrapped = c.s;
            bool crossed = prevWrapped > track.length * 0.75f && curWrapped < track.length * 0.25f;
            if (crossed && c.lapDist > track.length * 0.5f) {
                c.lap++;
                float lapT = raceTime - c.lapStart;
                c.lastLap = lapT;
                if (c.bestLap <= 0.f || lapT < c.bestLap) c.bestLap = lapT;
                if (i == playerIdx) {
                    events |= EV_LAP;
                }
                c.lapStart = raceTime;
                c.lapDist = 0.f;
                if (c.lap >= totalLaps && !c.finished) {
                    c.finished = true;
                    c.finishTime = raceTime;
                    if (i == playerIdx) {
                        playerFinished = true;
                        events |= EV_FINISH;
                        state = ST_RESULT;
                        LOGI("player finished P%d time %.2f best %.2f", c.position, c.finishTime, c.bestLap);
                    }
                }
            }
            // accumulate distance travelled along the centreline (for lap scoring)
            c.lapDist += fabsf(track.sDelta(prevWrapped, curWrapped));
            c.prevS = c.s;
            c.progress = c.lap * track.length + c.s;
        }
        updatePositions();
        // rubber-band AI a touch toward the player
        if (!playerFinished) {
            Car& p = cars[playerIdx];
            for (int i = 1; i < NUM_CARS; i++) {
                if (cars[i].out || cars[i].finished) continue;
                float gap = p.progress - cars[i].progress;
                float base = 0.93f + 0.025f * i;
                cars[i].pace = base + clampf(gap * 0.00018f, -0.04f, 0.05f);
            }
        }
    }

    void eliminateLast() {
        int worst = -1; float worstProg = 1e30f;
        for (int i = 0; i < NUM_CARS; i++) {
            if (cars[i].out || cars[i].finished) continue;
            if (cars[i].progress < worstProg) { worstProg = cars[i].progress; worst = i; }
        }
        if (worst >= 0) {
            cars[worst].out = true;
            LOGI("eliminated car %d", worst);
            if (worst == playerIdx) {
                events |= EV_FINISH;
                state = ST_RESULT;
                playerFinished = true;
            }
        }
    }

    void updatePositions() {
        std::vector<int> order;
        for (int i = 0; i < NUM_CARS; i++) if (!cars[i].out) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            if (cars[a].finished != cars[b].finished) return cars[a].finished;
            if (cars[a].finished && cars[b].finished) return cars[a].finishTime < cars[b].finishTime;
            return cars[a].progress > cars[b].progress;
        });
        for (size_t k = 0; k < order.size(); k++) cars[order[k]].position = int(k) + 1;
    }

    // ---------------------------------------------------------------- physics
    static inline float maxSteerAt(float speed) {
        float k = clampf(speed / 62.f, 0.f, 1.f);
        return lerpf(0.42f, 0.085f, powf(k, 0.75f));
    }

    void integrate(Car& c, float dt, bool attract) {
        float grip = track.def->gripMul;
        bool off = fabsf(c.lat) > track.def->halfWidth - 0.4f;
        if (off != c.offTrack) {
            c.offTrack = off;
            if (!c.ai && off) events |= EV_OFFTRACK;
        }
        float surfaceGrip = grip * (off ? 0.62f : 1.f);

        // --- steering ---
        float maxSteer = maxSteerAt(c.speed);
        float steerTarget = clampf(c.steerInput, -1.f, 1.f);
        c.steer = lerpf(c.steer, steerTarget, 1.f - expf(-dt * 12.f));
        float steerAngle = c.steer * maxSteer;

        // --- drivetrain (per-spec) ---
        const CarSpec& sp = CAR_SPECS[c.spec];
        float enginePower = sp.power;
        float topSpeed = sp.topSpeed * c.pace * (c.boosting ? 1.16f : 1.f);
        float drag = 0.00042f * c.speed * c.speed * sp.topSpeed + (c.speed > 0.f ? 0.35f : 0.f);
        float accel = 0.f;
        if (c.throttle > 0.f) {
            // Petrol builds power with revs (weak off the line, strong up top);
            // EV has full torque from zero (flat curve, tapers at speed);
            // hybrid sits between the two.
            float vNorm = clampf(c.speed / sp.topSpeed, 0.f, 1.f);
            float curve;
            if (sp.drive == DRV_EV)        curve = 1.f - 0.72f * vNorm;
            else if (sp.drive == DRV_PETROL) curve = 0.74f + 0.36f * vNorm - 0.80f * vNorm * vNorm;
            else                            curve = 0.86f + 0.16f * vNorm - 0.80f * vNorm * vNorm;
            float power = enginePower * c.throttle * curve;
            if (c.boosting) power *= sp.boostMul;
            accel += power * surfaceGrip;
        }
        accel -= drag;
        if (c.brake > 0.f) accel -= sp.brakeG * c.brake * surfaceGrip;
        if (c.speed < 0.f) c.speed = 0.f;

        // --- slip angle & lateral grip ---
        float slipAngle = atan2f(c.vx * cosf(c.heading) - c.vz * sinf(c.heading),
                                 c.vz * cosf(c.heading) + c.vx * sinf(c.heading) + 1e-4f);
        float maxLat = 11.5f * sp.grip * surfaceGrip;
        float latForce = clampf(-slipAngle * 9.0f, -maxLat, maxLat);
        c.slip = clampf(fabsf(slipAngle) * 3.2f, 0.f, 1.f);

        // --- integrate velocity in car frame ---
        c.speed += accel * dt;
        c.speed = clampf(c.speed, 0.f, topSpeed);
        float vLat = c.vx * cosf(c.heading) - c.vz * sinf(c.heading);
        vLat += latForce * dt * 1.2f;
        vLat *= expf(-dt * 2.6f);

        // yaw from bicycle model
        float yawTarget = 0.f;
        if (c.speed > 0.5f) yawTarget = (c.speed / WHEELBASE) * tanf(steerAngle);
        c.yawRate = lerpf(c.yawRate, yawTarget, 1.f - expf(-dt * 7.f));
        c.heading += c.yawRate * dt;

        // world velocity from forward + lateral components
        float fx = sinf(c.heading), fz = cosf(c.heading);
        float lx = cosf(c.heading), lz = -sinf(c.heading);
        c.vx = fx * c.speed + lx * vLat;
        c.vz = fz * c.speed + lz * vLat;
        c.x += c.vx * dt;
        c.z += c.vz * dt;

        // project onto the track
        track.project(c.x, c.z, c.seg, c.s, c.lat, c.seg);
        float halfW = track.def->halfWidth;
        // wall / barrier collision
        float wallLimit = halfW + 1.6f;
        if (fabsf(c.lat) > wallLimit) {
            float sign = c.lat > 0 ? 1.f : -1.f;
            float push = fabsf(c.lat) - wallLimit;
            SplinePt p = track.pts[c.seg];
            c.x -= p.nx * sign * push;
            c.z -= p.nz * sign * push;
            c.lat = sign * wallLimit;
            // scrub speed and kill lateral velocity into the wall
            float into = (c.vx * p.nx + c.vz * p.nz) * sign;
            if (into > 0.f) {
                c.vx -= p.nx * sign * into * 1.3f;
                c.vz -= p.nz * sign * into * 1.3f;
                c.speed *= (1.f - clampf(into * 0.05f, 0.f, 0.35f));
                if (into > 3.f && !c.ai) { camShake = std::max(camShake, 0.5f); c.crashFlash = 1.f; events |= EV_CRASH; }
            }
            // steer back toward the track
            float targetHeading = atan2f(p.tx, p.tz);
            float diff = targetHeading - c.heading;
            while (diff > PI) diff -= 2 * PI;
            while (diff < -PI) diff += 2 * PI;
            c.heading += diff * clampf(dt * 2.5f, 0.f, 1.f);
        }
        // car-to-car collisions
        if (!attract) {
            for (int j = 0; j < NUM_CARS; j++) {
                if (j == (&c - &cars[0]) || cars[j].out) continue;
                Car& o = cars[j];
                float dx = o.x - c.x, dz = o.z - c.z;
                float d2 = dx * dx + dz * dz;
                float minD = 2.35f;
                if (d2 < minD * minD && d2 > 1e-4f) {
                    float d = sqrtf(d2);
                    float nx = dx / d, nz = dz / d;
                    float overlap = minD - d;
                    c.x -= nx * overlap * 0.5f; c.z -= nz * overlap * 0.5f;
                    o.x += nx * overlap * 0.5f; o.z += nz * overlap * 0.5f;
                    float rel = (o.vx - c.vx) * nx + (o.vz - c.vz) * nz;
                    if (rel < 0.f) {
                        c.vx += nx * rel * 0.5f; c.vz += nz * rel * 0.5f;
                        o.vx -= nx * rel * 0.5f; o.vz -= nz * rel * 0.5f;
                        c.speed *= 0.97f; o.speed *= 0.97f;
                        if ((&c == &cars[playerIdx] || j == playerIdx) && fabsf(rel) > 2.f) {
                            camShake = std::max(camShake, 0.3f);
                            if (!c.ai) events |= EV_CRASH;
                        }
                    }
                }
            }
        }
        // recompute forward speed after collisions
        c.speed = c.vx * fx + c.vz * fz;
        if (c.speed < 0.f) c.speed = 0.f;
        // gear / rpm for the HUD and audio
        const CarSpec& gsp = CAR_SPECS[c.spec];
        float kmh = c.speed * 3.6f;
        float topKmh = gsp.topSpeed * 3.6f;
        if (gsp.drive == DRV_EV) {
            // single-speed reduction: rpm rises linearly with speed
            c.gear = 1;
            c.rpm = clampf(0.08f + 0.88f * (kmh / topKmh), 0.05f, 0.99f);
        } else {
            int gears = (gsp.drive == DRV_PETROL) ? 6 : 5;
            float band = topKmh / float(gears);
            c.gear = clampf(int(kmh / band) + 1, 1, gears);
            float gearMin = (c.gear - 1) * band, gearMax = c.gear * band;
            c.rpm = clampf(0.20f + 0.75f * (kmh - gearMin) / (gearMax - gearMin + 1e-3f), 0.15f, 0.99f);
        }
    }

    // ---------------------------------------------------------------- AI
    void driveAI(Car& c, float dt, bool attract) {
        float lookAhead = 8.f + c.speed * 0.55f;
        SplinePt ahead = track.sample(c.s + lookAhead);
        // racing line: drift toward the inside of the upcoming corner
        float curv = ahead.curvature;
        float inside = clampf(-curv * 60.f, -1.f, 1.f) * (track.def->halfWidth - 2.2f);
        float targetLat = inside * 0.75f + c.lineOffset;
        // avoid cars directly ahead
        for (int j = 0; j < NUM_CARS; j++) {
            if (j == (&c - &cars[0]) || cars[j].out) continue;
            Car& o = cars[j];
            float ds = track.sDelta(c.s, o.s);
            if (ds > 0.5f && ds < 14.f && fabsf(o.lat - c.lat) < 2.4f) {
                float side = (c.lat > o.lat) ? 1.f : -1.f;
                if (fabsf(c.lat) > track.def->halfWidth - 2.5f) side = -side;
                targetLat = o.lat + side * 2.6f;
                if (ds < 7.f) c.throttle = 0.55f;
            }
        }
        c.aiTargetLat = lerpf(c.aiTargetLat, targetLat, 1.f - expf(-dt * 2.2f));
        // pure pursuit: aim at the look-ahead point
        float tx = ahead.x + ahead.nx * c.aiTargetLat;
        float tz = ahead.z + ahead.nz * c.aiTargetLat;
        float desired = atan2f(tx - c.x, tz - c.z);
        float diff = desired - c.heading;
        while (diff > PI) diff -= 2 * PI;
        while (diff < -PI) diff += 2 * PI;
        c.steerInput = clampf(diff * 2.4f, -1.f, 1.f);

        // speed target from upcoming curvature
        float maxLatAccel = 11.f * c.skill;
        float kAbs = fabsf(curv) + 1e-5f;
        float cornerSpeed = sqrtf(maxLatAccel / kAbs);
        cornerSpeed = std::min(cornerSpeed, 78.f * c.pace);
        if (attract) cornerSpeed = 22.f;
        c.throttle = 1.f;
        c.brake = 0.f;
        if (c.speed > cornerSpeed * 1.04f) { c.brake = clampf((c.speed - cornerSpeed) * 0.25f, 0.f, 1.f); c.throttle = 0.f; }
        // AI boost on straights
        if (!attract && fabsf(curv) < 0.004f && c.speed > 40.f && c.boostCharge > 0.6f) {
            if (!c.boosting) { c.boosting = true; }
        } else if (c.boosting && (fabsf(curv) > 0.01f || c.boostCharge <= 0.02f)) {
            c.boosting = false;
        }
    }

    // ---------------------------------------------------------------- camera
    void updateCamera(float dt, bool frozen) {
        Car& p = cars[playerIdx];
        float fx = sinf(p.heading), fz = cosf(p.heading);
        float speed = p.speed;
        if (state == ST_MENU) {
            // attract-mode: slow cinematic chase
            float dist = 7.5f + 2.5f * sinf(time * 0.3f);
            float height = 2.6f + 0.5f * sinf(time * 0.23f + 1.f);
            camX = p.x - fx * dist + cosf(p.heading) * 2.2f * sinf(camOrbit * 0.6f);
            camZ = p.z - fz * dist;
            camY = 1.4f + height;
            camYaw = p.heading + 0.15f * sinf(camOrbit);
            camPitch = -0.13f;
            camFov = 52.f;
            return;
        }
        float back = 7.6f + speed * 0.05f;
        float height = 2.75f + speed * 0.012f;
        float wantX = p.x - fx * back, wantZ = p.z - fz * back, wantY = height;
        float k = frozen ? 0.f : 1.f - expf(-dt * 9.f);
        camX = lerpf(camX, wantX, k); camY = lerpf(camY, wantY, k); camZ = lerpf(camZ, wantZ, k);
        float yawTarget = p.heading - p.steer * 0.12f;
        camYaw = lerpf(camYaw, yawTarget, k);
        camPitch = lerpf(camPitch, -0.105f - clampf(speed / 400.f, 0.f, 0.05f), k);
        camFov = lerpf(camFov, 56.f + clampf(speed / 78.f, 0.f, 1.f) * 14.f + (p.boosting ? 6.f : 0.f), frozen ? 0.f : 1.f - expf(-dt * 4.f));
    }

    // ---------------------------------------------------------------- render
    void render() {
        if (r.W <= 0 || r.H <= 0) return;
        if (plateTexDirty && carAsset.ready() && !plateRgba.empty()) {
            carAsset.updatePlateTexture(plateRgba.data(), plateW, plateH);
            plateTexDirty = false;
        }
        if (state == ST_WORKSHOP) {
            renderWorkshop();
            return;
        }
        float aspect = float(r.W) / float(r.H);
        float shake = camShake;
        float sx = shake > 0.001f ? sinf(time * 61.f) * shake * 0.05f : 0.f;
        float sy = shake > 0.001f ? cosf(time * 53.f) * shake * 0.04f : 0.f;
        float cy = camY + sy;
        float fwdX = sinf(camYaw), fwdZ = cosf(camYaw);
        float pitch = camPitch;
        float tgtX = camX + fwdX * 10.f + sx;
        float tgtZ = camZ + fwdZ * 10.f;
        float tgtY = cy + sinf(pitch) * 10.f;

        // dusk-to-night sky / light palette (smooth loop over envTime without day reset)
        float dusk = 0.5f - 0.5f * cosf(envTime * 2.f * PI);
        Color skyTop = colMix(col(0x0D112B), col(0x07091B), dusk);
        Color skyMidC = colMix(col(0x25224E), col(0x181B3E), dusk);
        Color skyHor = colMix(col(0xD4625E), col(0x9C4462), dusk);
        Color fogC = colMix(col(0x1E1B32), col(0x14172B), dusk);
        r.sunDir[0] = lerpf(0.44f, 0.32f, dusk);
        r.sunDir[1] = lerpf(0.34f, 0.30f, dusk);
        r.sunDir[2] = lerpf(0.52f, 0.54f, dusk);
        r.fogColor = fogC;
        r.skyTime = time;
        r.skyZenith = skyTop; r.skyMid = skyMidC; r.skyHorizon = skyHor;

        Mat4 proj = Mat4::perspective(camFov, aspect, 0.35f, 900.f);
        Mat4 view = Mat4::lookAt(camX, cy, camZ, tgtX, tgtY, tgtZ, 0.f, 1.f, 0.f);
        Mat4 vp = Mat4::mul(proj, view);

        // camera basis vectors for the sky shader
        float fx = tgtX - camX, fy = tgtY - cy, fz = tgtZ - camZ;
        float fl = sqrtf(fx * fx + fy * fy + fz * fz); if (fl < 1e-6f) fl = 1.f;
        fx /= fl; fy /= fl; fz /= fl;
        float rx = fy * 0.f - fz * 1.f, ry = fz * 0.f - fx * 0.f, rz = fx * 1.f - fy * 0.f; // fwd x up(0,1,0)
        float rl = sqrtf(rx * rx + ry * ry + rz * rz); if (rl < 1e-6f) rl = 1.f;
        rx /= rl; ry /= rl; rz /= rl;
        float ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;
        float camArr[3] = { camX, cy, camZ };
        float rightArr[3] = { rx, ry, rz }, upArr[3] = { ux, uy, uz }, fwdArr[3] = { fx, fy, fz };
        float tanY = tanf(camFov * 0.5f * PI / 180.f);
        r.setCamera(vp, camArr, rightArr, upArr, fwdArr, tanY, aspect);

        r.begin();
        // ---- cars & dynamic speed/light effects (zero per-frame heap allocations) ----
        struct CarDraw {
            Mat4 root;
            CarCustom::Config cfg;
            float wheelSpin;
            bool isPlayer;
            float distance;
        };
        CarDraw detailedCars[NUM_CARS];
        int detailedCount = 0;
        for (int i = 0; i < NUM_CARS; i++) {
            Car& c = cars[i];
            if (c.out) continue;
            if (state == ST_MENU && i != playerIdx && i > 2) continue;
            float y = groundY(c.x, c.z) + (c.offTrack ? -0.02f : 0.f);
            Mat4 root = Mat4::mul(Mat4::translate(c.x, y, c.z), Mat4::mul(Mat4::rotY(c.heading), Mat4::rotZ(-c.steer * 0.035f * clampf(c.speed / 20.f, 0.f, 1.f))));
            float dx = c.x - camX, dz = c.z - camZ;
            float distance = dx * dx + dz * dz;
            const bool isPl = (i == playerIdx);
            bool useDetailed = carAsset.ready() && (isPl || distance < 65.f * 65.f);

            CarCustom::Config drawCfg{};
            if (isPl) {
                drawCfg = playerCustom;
            } else {
                // Mix Xiaomi SU7 and Lynk & Co 08 across AI opponents when both models are loaded.
                drawCfg.bodyModel = (i % 2 == 1 && carAsset.hasModel(CarCustom::BODY_LYNK08))
                    ? CarCustom::BODY_LYNK08
                    : CarCustom::BODY_SU7;
                drawCfg.paintRgb = CAR_SPECS[c.spec].paint;
            }

            if (useDetailed) {
                detailedCars[detailedCount++] = { root, drawCfg, c.wheelSpin, isPl, distance };
            } else {
                buildCarMesh(r.mesh, root, c.paint, c.accent, c.style, true);
            }

            const CarAsset::ModelKind kind = useDetailed ? carAsset.resolvedKind(drawCfg.bodyModel) : CarAsset::ModelKind::None;
            if (isPl && playerCustom.underglowColor > 0) {
                buildUnderglow(r.fxMesh, root, CarCustom::underglowRgb(playerCustom.underglowColor), time);
            }
            if (c.boosting) {
                const int exIdx = isPl ? playerCustom.exhaustColor : CarCustom::EXHAUST_BLUE;
                buildNitroFlame(r.fxMesh, root, c.speed, time, i, kind, CarCustom::exhaustPalette(exIdx));
            }
            if (c.brake > 0.1f) {
                buildBrakeGlow(r.fxMesh, root, c.brake, kind);
            }
        }
        if (staticMeshDirty) {
            r.uploadStaticMesh(staticMesh);
            staticMeshDirty = false;
        }
        r.uploadMesh();
        r.drawWorld(staticVertCount, Mat4::identity());
        for (int i = 0; i < detailedCount; i++) {
            carAsset.draw(r, detailedCars[i].root, detailedCars[i].cfg, detailedCars[i].wheelSpin,
                          detailedCars[i].isPlayer, false);
        }
        std::sort(detailedCars, detailedCars + detailedCount, [](const CarDraw& a, const CarDraw& b) { return a.distance > b.distance; });
        for (int i = 0; i < detailedCount; i++) {
            carAsset.draw(r, detailedCars[i].root, detailedCars[i].cfg, detailedCars[i].wheelSpin,
                          detailedCars[i].isPlayer, true);
        }
        r.drawFx();

        // ---- subtle outer-edge speed streaks at high speed / nitro ----
        if (state == ST_PLAYING) {
            drawSpeedLines(cars[playerIdx]);
        }
        // ---- HUD overlay drawn by the native side (countdown popups etc.) ----
        if (state == ST_PAUSED || state == ST_RESULT) {
            r.ui.rect(0, 0, float(r.W), float(r.H), { 0.02f, 0.02f, 0.03f, 0.55f });
        }
        drawPopups();
        r.drawUi();
    }

    // ---------------------------------------------------------------- workshop 3D showcase
    void renderWorkshop() {
        const float aspect = float(r.W) / float(r.H);
        const float fov = 44.f;
        const float dist = 5.55f;
        // Shift target slightly downward so the car sits in the upper-middle viewport above the bottom dock.
        const float tgtX = 0.f, tgtY = 0.44f, tgtZ = 0.f;
        const float cp = cosf(wsPitch), sp = sinf(wsPitch);
        const float ex = sinf(wsYaw) * cp * dist;
        const float ey = tgtY + sp * dist + 0.18f;
        const float ez = cosf(wsYaw) * cp * dist;

        r.sunDir[0] = 0.45f; r.sunDir[1] = 0.72f; r.sunDir[2] = 0.52f;
        r.skyZenith = col(0x070B1C);
        r.skyMid = col(0x161D3A);
        r.skyHorizon = col(0x2B3B62);
        r.fogColor = col(0x0D1224);
        r.fogStart = 28.f;
        r.fogEnd = 85.f;
        r.skyTime = time;

        Mat4 proj = Mat4::perspective(fov, aspect, 0.2f, 120.f);
        Mat4 view = Mat4::lookAt(ex, ey, ez, tgtX, tgtY, tgtZ, 0.f, 1.f, 0.f);
        Mat4 vp = Mat4::mul(proj, view);

        float fx = tgtX - ex, fy = tgtY - ey, fz = tgtZ - ez;
        float fl = sqrtf(fx * fx + fy * fy + fz * fz); if (fl < 1e-6f) fl = 1.f;
        fx /= fl; fy /= fl; fz /= fl;
        float rx = -fz, ry = 0.f, rz = fx;
        float rl = sqrtf(rx * rx + rz * rz); if (rl < 1e-6f) rl = 1.f;
        rx /= rl; rz /= rl;
        float ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;
        float camArr[3] = { ex, ey, ez };
        float rightArr[3] = { rx, ry, rz }, upArr[3] = { ux, uy, uz }, fwdArr[3] = { fx, fy, fz };
        r.setCamera(vp, camArr, rightArr, upArr, fwdArr, tanf(fov * 0.5f * PI / 180.f), aspect);

        r.begin();
        // ---- dark neon showroom floor + turntable plinth ----
        const Color floorCol = col(0x111624);
        const Color deckTop = col(0x1C2334);
        const Color deckEdge = col(0x131826);
        const Color ringCyan = colEmissive(0x20D8FF, 0.96f);
        const Color ringMag = colEmissive(0xEC3EA4, 0.92f);
        const Color gridLine = colEmissive(0x1A3452, 0.55f);
        {
            const float fS = 24.f;
            float A[3] = { -fS, -0.10f, -fS }, B[3] = { fS, -0.10f, -fS }, C[3] = { fS, -0.10f, fS }, D[3] = { -fS, -0.10f, fS };
            r.mesh.quad3(A, D, C, B, floorCol);
            // Subtle floor grid strips
            for (int g = -5; g <= 5; g++) {
                float p = float(g) * 2.8f;
                r.mesh.box(Mat4::identity(), p - 0.025f, -0.095f, -15.f, p + 0.025f, -0.090f, 15.f, gridLine);
                r.mesh.box(Mat4::identity(), -15.f, -0.095f, p - 0.025f, 15.f, -0.090f, p + 0.025f, gridLine);
            }
            // Circular turntable platform (top at Y = -0.002 so tires touch Y = 0 cleanly)
            const int segs = 36;
            const float rad = 3.15f;
            const float rimOut = 3.24f;
            const float topY = -0.002f, botY = -0.10f;
            for (int s = 0; s < segs; s++) {
                float a0 = 2.f * PI * float(s) / float(segs);
                float a1 = 2.f * PI * float(s + 1) / float(segs);
                float x0 = cosf(a0), z0 = sinf(a0);
                float x1 = cosf(a1), z1 = sinf(a1);
                r.mesh.tri(0.f, topY, 0.f, x1 * rad, topY, z1 * rad, x0 * rad, topY, z0 * rad, 0.f, 1.f, 0.f, deckTop);
                // Glowing bevel ring around turntable edge
                float R0[3] = { x0 * rad, topY, z0 * rad };
                float R1[3] = { x1 * rad, topY, z1 * rad };
                float R2[3] = { x1 * rimOut, topY - 0.015f, z1 * rimOut };
                float R3[3] = { x0 * rimOut, topY - 0.015f, z0 * rimOut };
                r.mesh.quad3(R0, R1, R2, R3, (s % 2 == 0) ? ringCyan : colMix(ringCyan, ringMag, 0.35f));
                // Side apron
                float S0[3] = { x0 * rimOut, botY, z0 * rimOut };
                float S1[3] = { x1 * rimOut, botY, z1 * rimOut };
                r.mesh.quad3(R3, R2, S1, S0, deckEdge);
            }
            // Backdrop cyber garage light columns
            const float pDist = 9.5f;
            for (int k = 0; k < 6; k++) {
                float ang = float(k) * (2.f * PI / 6.f) + 0.52f;
                float px = cosf(ang) * pDist, pz = sinf(ang) * pDist;
                Mat4 pm = Mat4::mul(Mat4::translate(px, -0.1f, pz), Mat4::rotY(-ang));
                r.mesh.box(pm, -0.28f, 0.f, -0.28f, 0.28f, 5.5f, 0.28f, col(0x141926));
                r.mesh.box(pm, -0.32f, 0.4f, -0.06f, -0.26f, 5.1f, 0.06f, (k % 2 == 0) ? ringCyan : ringMag);
            }
        }

        const Mat4 carRoot = Mat4::identity();
        if (!carAsset.ready()) {
            buildCarMesh(r.mesh, carRoot, col(playerCustom.paintRgb), col(0xE8ECEF), 0, true);
        }
        if (playerCustom.underglowColor > 0) {
            buildUnderglow(r.fxMesh, carRoot, CarCustom::underglowRgb(playerCustom.underglowColor), time);
        }
        if (wsShowExhaust) {
            const CarAsset::ModelKind kind = carAsset.resolvedKind(playerCustom.bodyModel);
            buildNitroFlame(r.fxMesh, carRoot, 48.f, time, 0, kind, CarCustom::exhaustPalette(playerCustom.exhaustColor));
        }

        r.uploadMesh();
        r.drawDynamicWorld(Mat4::identity());
        if (carAsset.ready()) {
            carAsset.draw(r, carRoot, playerCustom, 0.f, true, false);
            carAsset.draw(r, carRoot, playerCustom, 0.f, true, true);
        }
        r.drawFx();
        // Restore race fog defaults for when user exits workshop
        r.fogStart = 95.f;
        r.fogEnd = 360.f;
    }

    static inline void transformPoint(const Mat4& m, float lx, float ly, float lz, float out[3]) {
        out[0] = m.m[0] * lx + m.m[4] * ly + m.m[8] * lz + m.m[12];
        out[1] = m.m[1] * lx + m.m[5] * ly + m.m[9] * lz + m.m[13];
        out[2] = m.m[2] * lx + m.m[6] * ly + m.m[10] * lz + m.m[14];
    }

    // Soft layered additive neon underglow pool + under-sill light strips.
    static void buildUnderglow(MeshBatch& fx, const Mat4& root, uint32_t rgb, float t) {
        if (rgb == 0u) return;
        const float pulse = 0.88f + 0.12f * sinf(t * 3.8f);
        const Color outerGlow = col(rgb, 0.24f * pulse);
        const Color midGlow = col(rgb, 0.42f * pulse);
        const Color tubeCore = col(rgb, 0.82f * pulse);
        const float yPool = 0.032f;
        const float yInner = 0.042f;
        const float yTube = 0.155f;

        // Outer soft neon ground halo
        float P[4][3];
        transformPoint(root, -1.22f, yPool, -2.20f, P[0]);
        transformPoint(root,  1.22f, yPool, -2.20f, P[1]);
        transformPoint(root,  1.22f, yPool,  2.20f, P[2]);
        transformPoint(root, -1.22f, yPool,  2.20f, P[3]);
        fx.quad3(P[0], P[1], P[2], P[3], outerGlow);

        // Inner brighter core under chassis
        transformPoint(root, -0.96f, yInner, -1.88f, P[0]);
        transformPoint(root,  0.96f, yInner, -1.88f, P[1]);
        transformPoint(root,  0.96f, yInner,  1.88f, P[2]);
        transformPoint(root, -0.96f, yInner,  1.88f, P[3]);
        fx.quad3(P[0], P[1], P[2], P[3], midGlow);

        // Side sill LED strips (visible from side & 3/4 angles)
        for (int side = -1; side <= 1; side += 2) {
            const float x0 = float(side) * 0.88f;
            const float x1 = float(side) * 0.94f;
            transformPoint(root, x0, yTube, -1.10f, P[0]);
            transformPoint(root, x1, yTube - 0.02f, -1.10f, P[1]);
            transformPoint(root, x1, yTube - 0.02f,  1.10f, P[2]);
            transformPoint(root, x0, yTube,  1.10f, P[3]);
            fx.quad3(P[0], P[1], P[2], P[3], tubeCore);
        }
    }

    // Flickering dual nitro exhaust cones + glow fins (supports custom exhaust flame color & model nozzles).
    static void buildNitroFlame(MeshBatch& fx, const Mat4& root, float speed, float t, int carIdx,
                                CarAsset::ModelKind kind, CarCustom::ExhaustPalette pal) {
        const float speedK = clampf(speed / 72.f, 0.f, 1.f);
        float nozzleX = 0.46f, nozzleY = 0.26f, nozzleZ = -2.24f;
        if (kind == CarAsset::ModelKind::XiaomiSU7) {
            const auto m = CarCustom::vehicleMounts(CarCustom::BODY_SU7);
            nozzleX = m.exhaustX; nozzleY = m.exhaustY; nozzleZ = m.exhaustZ;
        } else if (kind == CarAsset::ModelKind::LynkCo08) {
            const auto m = CarCustom::vehicleMounts(CarCustom::BODY_LYNK08);
            nozzleX = m.exhaustX; nozzleY = m.exhaustY; nozzleZ = m.exhaustZ;
        }
        const int segs = 6;
        for (int side = -1; side <= 1; side += 2) {
            const float nx = float(side) * nozzleX;
            const float phase = float(carIdx) * 2.13f + float(side) * 1.47f;
            const float flick = 0.80f + 0.18f * sinf(t * 58.f + phase) + 0.10f * cosf(t * 97.f + phase * 1.7f);
            const float outerLen = (1.10f + 0.65f * speedK) * flick;
            const float innerLen = outerLen * 0.56f;
            const float outerR = 0.145f * (0.90f + 0.15f * flick);
            const float innerR = 0.072f;

            const Color outerCol = col(pal.outer, 0.52f);
            const Color innerCol = col(pal.inner, 0.88f);
            const Color finCol = col(pal.fin, 0.36f);

            float tipOuter[3], tipInner[3];
            transformPoint(root, nx, nozzleY, nozzleZ - outerLen, tipOuter);
            transformPoint(root, nx, nozzleY, nozzleZ - innerLen, tipInner);

            for (int s = 0; s < segs; s++) {
                float a0 = 2.f * PI * float(s) / float(segs);
                float a1 = 2.f * PI * float(s + 1) / float(segs);
                float c0 = cosf(a0), s0 = sinf(a0);
                float c1 = cosf(a1), s1 = sinf(a1);
                float p0[3], p1[3], q0[3], q1[3];
                transformPoint(root, nx + c0 * outerR, nozzleY + s0 * outerR, nozzleZ, p0);
                transformPoint(root, nx + c1 * outerR, nozzleY + s1 * outerR, nozzleZ, p1);
                fx.tri(p0[0], p0[1], p0[2], p1[0], p1[1], p1[2], tipOuter[0], tipOuter[1], tipOuter[2], 0.f, 1.f, 0.f, outerCol);

                transformPoint(root, nx + c0 * innerR, nozzleY + s0 * innerR, nozzleZ - 0.03f, q0);
                transformPoint(root, nx + c1 * innerR, nozzleY + s1 * innerR, nozzleZ - 0.03f, q1);
                fx.tri(q0[0], q0[1], q0[2], q1[0], q1[1], q1[2], tipInner[0], tipInner[1], tipInner[2], 0.f, 1.f, 0.f, innerCol);
            }

            // Crossed horizontal & vertical glow fins for crisp visibility directly behind the car
            const float midZ = nozzleZ - outerLen * 0.32f;
            const float finR = outerR * 1.45f;
            float base[3], hL[3], hR[3], vD[3], vU[3];
            transformPoint(root, nx, nozzleY, nozzleZ + 0.01f, base);
            transformPoint(root, nx - finR, nozzleY, midZ, hL);
            transformPoint(root, nx + finR, nozzleY, midZ, hR);
            transformPoint(root, nx, nozzleY - finR, midZ, vD);
            transformPoint(root, nx, nozzleY + finR, midZ, vU);
            fx.quad3(base, hL, tipOuter, hR, finCol);
            fx.quad3(base, vD, tipOuter, vU, finCol);
        }
    }

    // Additive crimson taillight flare while braking (aligned per vehicle model).
    static void buildBrakeGlow(MeshBatch& fx, const Mat4& root, float brake, CarAsset::ModelKind kind) {
        const float k = clampf(brake, 0.f, 1.f);
        const Color core = col(0xFF2838, 0.72f * k);
        const Color halo = col(0xFF1428, 0.28f * k);
        if (kind == CarAsset::ModelKind::XiaomiSU7) {
            float A[3], B[3], C[3], D[3];
            const float barY = 0.718f;
            transformPoint(root, -0.38f, barY - 0.022f, -2.248f, A);
            transformPoint(root,  0.38f, barY - 0.022f, -2.248f, B);
            transformPoint(root,  0.38f, barY + 0.022f, -2.248f, C);
            transformPoint(root, -0.38f, barY + 0.022f, -2.248f, D);
            fx.quad3(A, B, C, D, core);

            transformPoint(root, -0.42f, barY - 0.055f, -2.268f, A);
            transformPoint(root,  0.42f, barY - 0.055f, -2.268f, B);
            transformPoint(root,  0.42f, barY + 0.055f, -2.268f, C);
            transformPoint(root, -0.42f, barY + 0.055f, -2.268f, D);
            fx.quad3(A, B, C, D, halo);

            const float sideY = 0.740f;
            for (int side = -1; side <= 1; side += 2) {
                const float s = float(side);
                const float xIn = s * 0.38f, xOut = s * 0.72f;
                const float zIn = -2.220f, zOut = -2.125f;
                transformPoint(root, xIn,  sideY - 0.048f, zIn,  A);
                transformPoint(root, xOut, sideY - 0.048f, zOut, B);
                transformPoint(root, xOut, sideY + 0.048f, zOut, C);
                transformPoint(root, xIn,  sideY + 0.048f, zIn,  D);
                fx.quad3(A, B, C, D, core);

                const float hxIn = s * 0.32f, hxOut = s * 0.78f;
                transformPoint(root, hxIn,  sideY - 0.095f, zIn  - 0.025f, A);
                transformPoint(root, hxOut, sideY - 0.095f, zOut - 0.025f, B);
                transformPoint(root, hxOut, sideY + 0.095f, zOut - 0.025f, C);
                transformPoint(root, hxIn,  sideY + 0.095f, zIn  - 0.025f, D);
                fx.quad3(A, B, C, D, halo);
            }
            return;
        }
        if (kind == CarAsset::ModelKind::LynkCo08) {
            // Lynk & Co 08 full-width energy-crystal taillight bar at Y~1.01m, Z=-2.21m
            float A[3], B[3], C[3], D[3];
            const float barY = 1.010f;
            transformPoint(root, -0.62f, barY - 0.028f, -2.212f, A);
            transformPoint(root,  0.62f, barY - 0.028f, -2.212f, B);
            transformPoint(root,  0.62f, barY + 0.028f, -2.212f, C);
            transformPoint(root, -0.62f, barY + 0.028f, -2.212f, D);
            fx.quad3(A, B, C, D, core);

            transformPoint(root, -0.68f, barY - 0.068f, -2.235f, A);
            transformPoint(root,  0.68f, barY - 0.068f, -2.235f, B);
            transformPoint(root,  0.68f, barY + 0.068f, -2.235f, C);
            transformPoint(root, -0.68f, barY + 0.068f, -2.235f, D);
            fx.quad3(A, B, C, D, halo);

            for (int side = -1; side <= 1; side += 2) {
                const float s = float(side);
                transformPoint(root, s * 0.62f, barY - 0.032f, -2.195f, A);
                transformPoint(root, s * 0.80f, barY - 0.032f, -1.980f, B);
                transformPoint(root, s * 0.80f, barY + 0.032f, -1.980f, C);
                transformPoint(root, s * 0.62f, barY + 0.032f, -2.195f, D);
                fx.quad3(A, B, C, D, core);
            }
            return;
        }
        const float zCore = -2.29f, zHalo = -2.32f;
        const float ly = 0.66f;
        for (int side = -1; side <= 1; side += 2) {
            const float cx = float(side) * 0.62f;
            float A[3], B[3], C[3], D[3];
            transformPoint(root, cx - 0.18f, ly - 0.055f, zCore, A);
            transformPoint(root, cx + 0.18f, ly - 0.055f, zCore, B);
            transformPoint(root, cx + 0.18f, ly + 0.055f, zCore, C);
            transformPoint(root, cx - 0.18f, ly + 0.055f, zCore, D);
            fx.quad3(A, B, C, D, core);

            transformPoint(root, cx - 0.30f, ly - 0.11f, zHalo, A);
            transformPoint(root, cx + 0.30f, ly - 0.11f, zHalo, B);
            transformPoint(root, cx + 0.30f, ly + 0.11f, zHalo, C);
            transformPoint(root, cx - 0.30f, ly + 0.11f, zHalo, D);
            fx.quad3(A, B, C, D, halo);
        }
    }

    // Restrained peripheral radial speed streaks at high velocity or during nitro.
    void drawSpeedLines(const Car& pl) {
        float speedFactor = clampf((pl.speed - 50.f) / 30.f, 0.f, 1.f);
        float intensity = clampf(speedFactor * 0.75f + (pl.boosting ? 0.45f : 0.f), 0.f, 1.f);
        if (intensity <= 0.02f) return;
        const float cx = float(r.W) * 0.5f;
        const float cy = float(r.H) * 0.5f;
        const float diag = sqrtf(cx * cx + cy * cy);
        const int count = 16;
        const Color lineCol = pl.boosting
            ? col(0x66EEFF, 0.22f * intensity)
            : col(0xDCEBFF, 0.14f * intensity);
        for (int i = 0; i < count; i++) {
            float angle = (2.f * PI * float(i)) / float(count) + 0.11f * sinf(float(i) * 3.7f);
            float phase = fmodf(time * (pl.boosting ? 4.2f : 2.6f) + float(i) * 0.37f, 1.f);
            float rInner = diag * (0.76f + 0.16f * phase);
            float rOuter = rInner + diag * (0.14f + 0.10f * intensity);
            float ca = cosf(angle), sa = sinf(angle);
            float px = -sa * 2.2f, py = ca * 2.2f;
            float ix = cx + ca * rInner, iy = cy + sa * rInner;
            float ox = cx + ca * rOuter, oy = cy + sa * rOuter;
            r.ui.tri(ix, iy, ox + px, oy + py, ox - px, oy - py, lineCol);
        }
    }

    // ground height at a world position: track is flat at y=0, urban ground gently slopes outside the corridor
    float groundY(float x, float z) const {
        float d = trackDistToCentre(x, z);
        float undul = 0.18f * sinf(x * 0.045f) * cosf(z * 0.052f) + 0.12f * sinf((x + z) * 0.031f);
        return undul * smoothstepf(track.def->halfWidth + 4.f, track.def->halfWidth + 30.f, d) - 0.06f * (1.f - smoothstepf(track.def->halfWidth + 1.f, track.def->halfWidth + 6.f, d));
    }
    float trackDistToCentre(float x, float z) const {
        int n = track.count();
        float best = 1e30f;
        // coarse scan every 3rd point then refine
        for (int i = 0; i < n; i += 3) {
            float dx = track.pts[i].x - x, dz = track.pts[i].z - z;
            float d = dx * dx + dz * dz;
            if (d < best) best = d;
        }
        return sqrtf(best);
    }

    // ---------------------------------------------------------------- popups
    void popup(const char* txt, float x, float y, float life, Color c, float cell) {
        if (popups.size() >= 14) popups.erase(popups.begin());
        Popup p; p.x = x; p.y = y; p.t = 0; p.life = life; p.c = c; p.cell = cell;
        snprintf(p.txt, sizeof(p.txt), "%s", txt);
        popups.push_back(p);
    }
    void drawPopups() {
        for (const auto& p : popups) {
            float k = p.t / p.life;
            float a = k < 0.12f ? k / 0.12f : (k > 0.72f ? (1.f - k) / 0.28f : 1.f);
            float pop = 1.f + 0.28f * (1.f - smoothstepf(0.f, 0.16f, k));
            float cell = p.cell * r.H * pop;
            float tw = textWidth(p.txt, cell);
            float x = p.x * r.W - tw * 0.5f;
            float y = (p.y - 0.06f * k) * r.H - cell * 3.5f;
            Color c = p.c; c.a = clampf(a, 0.f, 1.f);
            drawGlowText(r, p.txt, x, y, cell, c);
        }
    }

    // ---------------------------------------------------------------- static world builder
    void buildStaticWorld() {
        staticMesh.clear();
        MeshBatch mb;
        mb.reserve(72000);
        buildRoad(mb);
        buildTerrain(mb);
        buildTrackside(mb);
        staticMesh.swap(mb.v);
        staticVertCount = staticMesh.size() / 10;
        staticMeshDirty = true; // defer GL upload to render() on the GL thread
        LOGI("static world: %zu verts (%zu tris)", staticVertCount, staticVertCount / 3);
    }

    void buildRoad(MeshBatch& mb) {
        int n = track.count();
        float hw = track.def->halfWidth;
        Color asphaltA = col(0x262932), asphaltB = col(0x2F333E);
        Color kerbRed = colEmissive(0xC81C38, 0.35f), kerbWhite = colEmissive(0xDDE4EE, 0.35f);
        Color edgeLine = colEmissive(0xDCE8F5, 0.48f);
        Color centerDash = colEmissive(0xF0C878, 0.45f);
        Color sidewalkA = col(0x262A36), sidewalkB = col(0x303544);
        for (int i = 0; i < n; i++) {
            const SplinePt& a = track.pts[i];
            const SplinePt& b = track.pts[(i + 1) % n];
            float segT = float(i) / n;
            // dark wet-look urban night asphalt with subtle longitudinal sheen
            Color asph = colMix(asphaltA, asphaltB, 0.5f + 0.5f * sinf(segT * 900.f));
            float A[3] = { a.x - a.nx * hw, 0.f, a.z - a.nz * hw };
            float B[3] = { a.x + a.nx * hw, 0.f, a.z + a.nz * hw };
            float C[3] = { b.x + b.nx * hw, 0.f, b.z + b.nz * hw };
            float D[3] = { b.x - b.nx * hw, 0.f, b.z - b.nz * hw };
            mb.quad3(A, B, C, D, asph);
            // crisp semi-emissive edge lines
            for (int side = -1; side <= 1; side += 2) {
                float e0 = side * (hw - 0.12f), e1 = side * (hw - 0.32f);
                float E0[3] = { a.x + a.nx * e0, 0.01f, a.z + a.nz * e0 };
                float E1[3] = { a.x + a.nx * e1, 0.01f, a.z + a.nz * e1 };
                float E2[3] = { b.x + b.nx * e1, 0.01f, b.z + b.nz * e1 };
                float E3[3] = { b.x + b.nx * e0, 0.01f, b.z + b.nz * e0 };
                mb.quad3(E0, E1, E2, E3, edgeLine);
            }
            // warm-amber night highway centre dashes
            if ((i / 3) % 2 == 0) {
                float c0 = 0.14f;
                float C0[3] = { a.x + a.nx * c0, 0.012f, a.z + a.nz * c0 };
                float C1[3] = { a.x - a.nx * c0, 0.012f, a.z - a.nz * c0 };
                float C2[3] = { b.x - b.nx * c0, 0.012f, b.z - b.nz * c0 };
                float C3[3] = { b.x + b.nx * c0, 0.012f, b.z + b.nz * c0 };
                mb.quad3(C0, C1, C2, C3, centerDash);
            }
            // kerbs + dark urban concrete sidewalk shoulder
            bool red = ((i / 2) % 2) == 0;
            Color kc = red ? kerbRed : kerbWhite;
            for (int side = -1; side <= 1; side += 2) {
                float k0 = side * hw, k1 = side * (hw + 0.9f);
                float K0[3] = { a.x + a.nx * k0, 0.04f, a.z + a.nz * k0 };
                float K1[3] = { a.x + a.nx * k1, 0.02f, a.z + a.nz * k1 };
                float K2[3] = { b.x + b.nx * k1, 0.02f, b.z + b.nz * k1 };
                float K3[3] = { b.x + b.nx * k0, 0.04f, b.z + b.nz * k0 };
                mb.quad3(K0, K1, K2, K3, kc);
                // urban concrete sidewalk / shoulder beyond the kerb
                float g0 = side * (hw + 0.9f), g1 = side * (hw + 5.6f);
                float G0[3] = { a.x + a.nx * g0, 0.02f, a.z + a.nz * g0 };
                float G1[3] = { a.x + a.nx * g1, -0.02f, a.z + a.nz * g1 };
                float G2[3] = { b.x + b.nx * g1, -0.02f, b.z + b.nz * g1 };
                float G3[3] = { b.x + b.nx * g0, 0.02f, b.z + b.nz * g0 };
                mb.quad3(G0, G1, G2, G3, colMix(sidewalkA, sidewalkB, 0.5f + 0.35f * sinf(segT * 360.f)));
            }
            // start / finish line checker across the road
            if (i == 0) {
                int cols = 12;
                for (int cc = 0; cc < cols; cc++) {
                    float l0 = -hw + (2.f * hw) * cc / cols, l1 = -hw + (2.f * hw) * (cc + 1) / cols;
                    for (int rr = 0; rr < 2; rr++) {
                        float z0 = rr * 0.9f, z1 = (rr + 1) * 0.9f;
                        Color ck = ((cc + rr) % 2) ? col(0x11131A) : colEmissive(0xE8EEF5, 0.45f);
                        float Q0[3] = { a.x + a.nx * l0 + a.tx * z0, 0.015f, a.z + a.nz * l0 + a.tz * z0 };
                        float Q1[3] = { a.x + a.nx * l1 + a.tx * z0, 0.015f, a.z + a.nz * l1 + a.tz * z0 };
                        float Q2[3] = { a.x + a.nx * l1 + a.tx * z1, 0.015f, a.z + a.nz * l1 + a.tz * z1 };
                        float Q3[3] = { a.x + a.nx * l0 + a.tx * z1, 0.015f, a.z + a.nz * l0 + a.tz * z1 };
                        mb.quad3(Q0, Q1, Q2, Q3, ck);
                    }
                }
            }
        }
    }

    void buildTerrain(MeshBatch& mb) {
        // dark urban asphalt / concrete city ground with subtle city-block variation
        float bx0 = track.minX - 260.f, bx1 = track.maxX + 260.f;
        float bz0 = track.minZ - 260.f, bz1 = track.maxZ + 260.f;
        int NX = 46, NZ = 46;
        Color blockAsphalt = col(0x181B24);
        Color blockConcrete = col(0x212532);
        Color blockPlaza = col(0x272B3A);
        Color curbZone = col(0x2A2F3D);
        for (int ix = 0; ix < NX; ix++) {
            for (int iz = 0; iz < NZ; iz++) {
                float x0 = lerpf(bx0, bx1, float(ix) / NX), x1 = lerpf(bx0, bx1, float(ix + 1) / NX);
                float z0 = lerpf(bz0, bz1, float(iz) / NZ), z1 = lerpf(bz0, bz1, float(iz + 1) / NZ);
                float y00 = groundY(x0, z0), y10 = groundY(x1, z0), y11 = groundY(x1, z1), y01 = groundY(x0, z1);
                float cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f;
                float d = trackDistToCentre(cx, cz);
                if (d < track.def->halfWidth + 5.8f) continue; // road + sidewalk covers this
                int gx = int(floorf(cx / 34.f));
                int gz = int(floorf(cz / 34.f));
                int hash = ((gx * 73856093) ^ (gz * 19349663)) & 3;
                Color c = (hash == 0) ? blockAsphalt : (hash == 1 ? blockConcrete : blockPlaza);
                if ((gx & 3) == 0 || (gz & 3) == 0) {
                    // subtle dark arterial cross-street grid tone
                    c = colMix(c, blockAsphalt, 0.55f);
                }
                if (d < track.def->halfWidth + 14.f) c = colMix(c, curbZone, 0.35f);
                float A[3] = { x0, y00, z0 }, B[3] = { x1, y10, z0 }, C[3] = { x1, y11, z1 }, D[3] = { x0, y01, z1 };
                mb.quad3(A, D, C, B, c);
            }
        }
    }

    static inline Color neonColorFor(NeonPalette pal) {
        switch (pal) {
            case NeonPalette::Cyan:    return colEmissive(0x22E2F8, 0.95f);
            case NeonPalette::Magenta: return colEmissive(0xEC3EA4, 0.95f);
            case NeonPalette::Amber:   return colEmissive(0xFFA62B, 0.95f);
            default:                   return col(0x222634);
        }
    }

    void buildTrackside(MeshBatch& mb) {
        int n = track.count();
        float hw = track.def->halfWidth;

        // ---- 1. Urban barriers with restrained cyan / magenta neon edge strips ----
        Color barrierA = col(0x252A36), barrierB = col(0x2F3544), barrierPost = col(0x1B1F29);
        Color neonLeft = colEmissive(0x1EC8E8, 0.90f);
        Color neonRight = colEmissive(0xD83A8C, 0.90f);
        for (int i = 0; i < n; i += 2) {
            const SplinePt& a = track.pts[i];
            const SplinePt& b = track.pts[(i + 2) % n];
            for (int side = -1; side <= 1; side += 2) {
                float off = side * (hw + 2.3f);
                float px = a.x + a.nx * off, pz = a.z + a.nz * off;
                float qx = b.x + b.nx * off, qz = b.z + b.nz * off;
                Color bc = ((i / 2) % 2) ? barrierA : barrierB;
                float A[3] = { px, 0.f, pz }, B[3] = { qx, 0.f, qz }, C[3] = { qx, 0.95f, qz }, D[3] = { px, 0.95f, pz };
                mb.quad3(A, B, C, D, bc);
                Color stripCol = (side > 0) ? neonLeft : neonRight;
                float A2[3] = { px, 0.95f, pz }, B2[3] = { qx, 0.95f, qz }, C2[3] = { qx, 1.05f, qz }, D2[3] = { px, 1.05f, pz };
                mb.quad3(A2, B2, C2, D2, stripCol);
                if (i % 8 == 0) {
                    Mat4 m = Mat4::translate(px, 0.f, pz);
                    mb.box(m, -0.09f, 0.f, -0.09f, 0.09f, 1.05f, 0.09f, barrierPost);
                }
            }
        }

        // ---- 2. Deterministic city skyline + windows + alternating streetlamps ----
        std::vector<CityTrackPt> cityPts;
        cityPts.reserve(size_t(n));
        for (int i = 0; i < n; i++) {
            const SplinePt& p = track.pts[i];
            cityPts.push_back({ p.x, p.z, p.tx, p.tz, p.nx, p.nz, p.curvature });
        }
        CityLayoutConfig cityCfg{};
        cityCfg.roadHalfWidth = hw;
        cityCfg.seed = 0x4E454F4Eu ^ (uint32_t(trackIdx) * 0x9E3779B9u);
        auto exclusions = cityStartAreaExclusions(cityPts[0], hw);
        CityLayout city = buildCityLayout(cityPts, exclusions, cityCfg);

        static const uint32_t FACADE_HEX[5] = { 0x222634, 0x282C3C, 0x2E3140, 0x1E2330, 0x323442 };
        static const uint32_t ROOF_HEX[5]   = { 0x161924, 0x1A1E2B, 0x1E212E, 0x141822, 0x212330 };
        const Color winColors[3] = {
            colEmissive(0xFFD47A, 0.96f), // warm yellow
            colEmissive(0xF2A64E, 0.94f), // warm amber
            colEmissive(0xCBE2FF, 0.96f), // cool white-blue
        };

        for (const auto& b : city.buildings) {
            float baseY = groundY(b.cx, b.cz);
            Mat4 xf = Mat4::mul(Mat4::translate(b.cx, baseY, b.cz), Mat4::rotY(b.yaw));
            Color wallCol = col(FACADE_HEX[b.facadeStyle % 5]);
            Color roofCol = col(ROOF_HEX[b.facadeStyle % 5]);
            // Sink foundation -1.5m so buildings sit solidly on gently sloped ground
            mb.boxNoBottom(xf, -b.halfW, -1.5f, -b.halfL, b.halfW, b.height, b.halfL, wallCol, roofCol);

            if (b.crownHeight > 0.f) {
                float cw = b.halfW * 0.56f;
                float cl = b.halfL * 0.56f;
                mb.boxNoBottom(xf, -cw, b.height, -cl, cw, b.height + b.crownHeight, cl, roofCol, col(0x11141E));
            }

            // Lit window quads (budgeted globally in citylayout.h)
            for (int wi = 0; wi < b.windowCount; wi++) {
                const CityWindow& w = city.windows[size_t(b.windowOffset + wi)];
                Color wc = winColors[w.colorKind % 3];
                float P0[3], P1[3], P2[3], P3[3];
                const float eps = 0.06f;
                if (w.face == 0) { // +X
                    float x = b.halfW + eps;
                    transformPoint(xf, x, w.y0, w.u0, P0);
                    transformPoint(xf, x, w.y0, w.u1, P1);
                    transformPoint(xf, x, w.y1, w.u1, P2);
                    transformPoint(xf, x, w.y1, w.u0, P3);
                } else if (w.face == 1) { // -X
                    float x = -b.halfW - eps;
                    transformPoint(xf, x, w.y0, w.u1, P0);
                    transformPoint(xf, x, w.y0, w.u0, P1);
                    transformPoint(xf, x, w.y1, w.u0, P2);
                    transformPoint(xf, x, w.y1, w.u1, P3);
                } else if (w.face == 2) { // +Z
                    float z = b.halfL + eps;
                    transformPoint(xf, w.u0, w.y0, z, P0);
                    transformPoint(xf, w.u1, w.y0, z, P1);
                    transformPoint(xf, w.u1, w.y1, z, P2);
                    transformPoint(xf, w.u0, w.y1, z, P3);
                } else { // -Z
                    float z = -b.halfL - eps;
                    transformPoint(xf, w.u1, w.y0, z, P0);
                    transformPoint(xf, w.u0, w.y0, z, P1);
                    transformPoint(xf, w.u0, w.y1, z, P2);
                    transformPoint(xf, w.u1, w.y1, z, P3);
                }
                mb.quad3(P0, P1, P2, P3, wc);
            }

            // Restrained cyan / magenta / amber neon rooftop or vertical corner accents
            if (b.neon != NeonPalette::None) {
                Color nc = neonColorFor(b.neon);
                const float ne = 0.08f;
                const float sSign = (b.side >= 0) ? 1.f : -1.f; // street-facing local X sign
                const float sx = sSign * (b.halfW + ne);
                float Q0[3], Q1[3], Q2[3], Q3[3];
                if (!b.verticalNeon) {
                    float y0 = b.height - 0.56f, y1 = b.height - 0.20f;
                    // Street-facing roofline strip
                    transformPoint(xf, sx, y0, -b.halfL, Q0);
                    transformPoint(xf, sx, y0,  b.halfL, Q1);
                    transformPoint(xf, sx, y1,  b.halfL, Q2);
                    transformPoint(xf, sx, y1, -b.halfL, Q3);
                    mb.quad3(Q0, Q1, Q2, Q3, nc);
                    // Both end-face roofline returns
                    for (int ez = -1; ez <= 1; ez += 2) {
                        float fz = float(ez) * (b.halfL + ne);
                        transformPoint(xf, -b.halfW, y0, fz, Q0);
                        transformPoint(xf,  b.halfW, y0, fz, Q1);
                        transformPoint(xf,  b.halfW, y1, fz, Q2);
                        transformPoint(xf, -b.halfW, y1, fz, Q3);
                        mb.quad3(Q0, Q1, Q2, Q3, nc);
                    }
                } else {
                    // Sleek vertical corner accent strip + short rooftop crown bar
                    float cz = b.halfL - 0.55f;
                    transformPoint(xf, sx, 3.0f, cz - 0.14f, Q0);
                    transformPoint(xf, sx, 3.0f, cz + 0.14f, Q1);
                    transformPoint(xf, sx, b.height - 0.35f, cz + 0.14f, Q2);
                    transformPoint(xf, sx, b.height - 0.35f, cz - 0.14f, Q3);
                    mb.quad3(Q0, Q1, Q2, Q3, nc);

                    float y0 = b.height - 0.52f, y1 = b.height - 0.22f;
                    transformPoint(xf, sx, y0, -b.halfL * 0.55f, Q0);
                    transformPoint(xf, sx, y0,  b.halfL * 0.55f, Q1);
                    transformPoint(xf, sx, y1,  b.halfL * 0.55f, Q2);
                    transformPoint(xf, sx, y1, -b.halfL * 0.55f, Q3);
                    mb.quad3(Q0, Q1, Q2, Q3, nc);
                }
            }
        }

        // ---- 3. Alternating urban streetlamps along both sides ----
        const Color poleCol = col(0x212633);
        const Color armCol = col(0x2A303F);
        const Color headCol = col(0x1A1E29);
        const Color lampGlow = colEmissive(0xFFEAC2, 0.98f);
        for (const auto& lamp : city.lamps) {
            float ly = groundY(lamp.x, lamp.z);
            Mat4 xf = Mat4::mul(Mat4::translate(lamp.x, ly, lamp.z), Mat4::rotY(lamp.yaw));
            float dir = float(lamp.side); // local +X = -n (points to road when side == +1)
            mb.box(xf, -0.09f, -0.5f, -0.09f, 0.09f, lamp.height, 0.09f, poleCol);
            float ax0 = std::min(0.f, dir * lamp.armLen);
            float ax1 = std::max(0.f, dir * lamp.armLen);
            mb.box(xf, ax0, lamp.height - 0.16f, -0.07f, ax1, lamp.height, 0.07f, armCol);
            float tipX = dir * lamp.armLen;
            mb.box(xf, tipX - 0.34f, lamp.height - 0.24f, -0.15f, tipX + 0.34f, lamp.height - 0.08f, 0.15f, headCol);
            mb.box(xf, tipX - 0.28f, lamp.height - 0.30f, -0.11f, tipX + 0.28f, lamp.height - 0.23f, 0.11f, lampGlow);
        }

        // ---- 4. Start / Finish neon gantry spanning pts[0] ----
        {
            const SplinePt& p = track.pts[0];
            float yaw = atan2f(p.tx, p.tz);
            Mat4 gm = Mat4::mul(Mat4::translate(p.x, 0.f, p.z), Mat4::rotY(yaw));
            float spanX = hw + 3.0f;
            Color steel = col(0x1B202C), fascia = col(0x141824);
            Color gCyan = colEmissive(0x22E2F8, 0.95f);
            Color gMag  = colEmissive(0xEC3EA4, 0.95f);
            Color gAmb  = colEmissive(0xFFA62B, 0.95f);
            Color gRed  = colEmissive(0xFF3344, 0.98f);
            // Side support towers outside barriers
            for (int side = -1; side <= 1; side += 2) {
                float sx = float(side) * spanX;
                mb.box(gm, sx - 0.42f, -0.5f, -0.52f, sx + 0.42f, 7.4f, 0.52f, steel);
                Color trim = (side < 0) ? gCyan : gMag;
                mb.box(gm, sx - 0.46f, 0.6f, -0.12f, sx + 0.46f, 7.2f, 0.12f, trim);
            }
            // Overhead bridge (bottom at y = 5.8m, well above cars & chase camera)
            mb.box(gm, -spanX - 0.45f, 5.8f, -0.72f, spanX + 0.45f, 7.2f, 0.72f, fascia);
            // Geometric neon signage blocks on front and back fascia (no brand text)
            for (int fz = -1; fz <= 1; fz += 2) {
                float z0 = float(fz) * 0.73f;
                float z1 = float(fz) * 0.79f;
                float za = std::min(z0, z1), zb = std::max(z0, z1);
                mb.box(gm, -spanX + 0.4f, 6.92f, za,  spanX - 0.4f, 7.08f, zb, gCyan);
                mb.box(gm, -spanX + 0.4f, 5.92f, za,  spanX - 0.4f, 6.06f, zb, gMag);
                mb.box(gm, -3.4f, 6.24f, za, -0.4f, 6.72f, zb, gCyan);
                mb.box(gm,  0.4f, 6.24f, za,  3.4f, 6.72f, zb, gAmb);
            }
            // 5 start-light pods suspended beneath the bridge
            for (int k = -2; k <= 2; k++) {
                float lx = float(k) * 1.15f;
                mb.box(gm, lx - 0.24f, 5.42f, -0.26f, lx + 0.24f, 5.80f, 0.26f, steel);
                mb.box(gm, lx - 0.16f, 5.48f, -0.30f, lx + 0.16f, 5.72f, 0.30f, gRed);
            }
        }

        // ---- 5. Night-remodeled grandstand near the start line (+n side, facing road) ----
        {
            const SplinePt& p = track.pts[0];
            float bx = p.x + p.nx * (hw + 6.5f), bz = p.z + p.nz * (hw + 6.5f);
            float yaw = atan2f(p.tx, p.tz);
            Mat4 m = Mat4::mul(Mat4::translate(bx, 0.f, bz), Mat4::rotY(yaw));
            Color stand = col(0x1E2330), seatA = col(0x2A3142), seatB = col(0x6B1F38), roof = col(0x161A25);
            Color canopyNeon = colEmissive(0x22D8F2, 0.94f);
            Color sideNeon = colEmissive(0xE84498, 0.92f);
            // Stepped tiers rise away from the road along local -X (+n direction)
            for (int t = 0; t < 6; t++) {
                float x0 = -float(t) * 1.4f, x1 = -float(t + 1) * 1.4f;
                float y0 = float(t) * 0.95f, y1 = float(t + 1) * 0.95f;
                float z0 = -22.f, z1 = 22.f;
                float P0[3], P1[3], P2[3], P3[3];
                Color tc = (t % 2) ? seatB : seatA;
                // tread
                transformPoint(m, x0, y1, z0, P0);
                transformPoint(m, x1, y1, z0, P1);
                transformPoint(m, x1, y1, z1, P2);
                transformPoint(m, x0, y1, z1, P3);
                mb.quad3(P0, P1, P2, P3, tc);
                // riser facing road (+X)
                transformPoint(m, x0, y0, z0, P0);
                transformPoint(m, x0, y1, z0, P1);
                transformPoint(m, x0, y1, z1, P2);
                transformPoint(m, x0, y0, z1, P3);
                mb.quad3(P0, P1, P2, P3, stand);
            }
            // Side walls, solid back wall, and lit upper VIP skybox windows
            mb.box(m, -8.8f, -0.5f, -22.5f, 0.2f, 6.2f, -22.0f, stand);
            mb.box(m, -8.8f, -0.5f,  22.0f, 0.2f, 6.2f,  22.5f, stand);
            mb.box(m, -9.0f, -0.5f, -22.5f, -8.4f, 9.6f, 22.5f, stand);
            for (int k = -4; k <= 4; k++) {
                float wz = float(k) * 4.4f;
                Color vc = (k % 2 == 0) ? colEmissive(0xFFD684, 0.92f) : colEmissive(0xCBE4FF, 0.92f);
                mb.box(m, -8.42f, 6.4f, wz - 1.55f, -8.28f, 8.2f, wz + 1.55f, vc);
            }
            // Roof canopy + front cyan neon edge + side geometric accents
            mb.box(m, -9.4f, 9.6f, -23.0f, 1.2f, 10.0f, 23.0f, roof);
            mb.box(m,  1.15f, 9.62f, -23.0f, 1.32f, 9.96f, 23.0f, canopyNeon);
            mb.box(m, -8.6f, 5.75f, -22.62f, 0.1f, 6.05f, -22.48f, sideNeon);
            mb.box(m, -8.6f, 5.75f,  22.48f, 0.1f, 6.05f,  22.62f, sideNeon);
            for (int k = -1; k <= 1; k++) {
                mb.box(m, -0.35f, 0.f, float(k) * 20.f - 0.28f, 0.20f, 9.6f, float(k) * 20.f + 0.28f, stand);
            }
        }

        // ---- 6. Night-remodeled pit / garage building (-n side, facing road) ----
        {
            const SplinePt& p = track.pts[0];
            float bx = p.x - p.nx * (hw + 18.f), bz = p.z - p.nz * (hw + 18.f);
            float yaw = atan2f(p.tx, p.tz);
            Mat4 m = Mat4::mul(Mat4::translate(bx, 0.f, bz), Mat4::rotY(yaw));
            Color body = col(0x1E2330), plinth = col(0x141822), roofCap = col(0x171B26);
            Color bayGlow = colEmissive(0xE8C27A, 0.88f);
            Color ctrlCool = colEmissive(0xCBE4FF, 0.94f);
            Color ctrlWarm = colEmissive(0xFFD47A, 0.94f);
            Color pitCyan = colEmissive(0x22E2F8, 0.94f);
            Color pitAmber = colEmissive(0xFFA62B, 0.94f);

            mb.boxNoBottom(m, -5.0f, -0.5f, -26.f, 5.0f, 6.8f, 26.f, body, roofCap);
            mb.box(m, -5.2f, -0.5f, -26.2f, 5.2f, 0.55f, 26.2f, plinth);
            mb.box(m, -5.3f, 6.8f, -26.3f, 5.3f, 7.25f, 26.3f, roofCap);

            // Track-facing wall is local -X (since building sits on -n = local +X)
            for (int k = -3; k <= 3; k++) {
                float gz = float(k) * 6.6f;
                // Illuminated pit garage bay
                mb.box(m, -5.12f, 0.55f, gz - 2.35f, -4.96f, 3.45f, gz + 2.35f, plinth);
                mb.box(m, -5.08f, 0.72f, gz - 2.15f, -4.98f, 3.28f, gz + 2.15f, bayGlow);
                // Upper race-control windows
                Color uc = (k % 2 == 0) ? ctrlCool : ctrlWarm;
                mb.box(m, -5.10f, 4.35f, gz - 2.25f, -4.98f, 5.75f, gz + 2.25f, uc);
            }
            // Geometric neon roofline signage blocks (no real brand text)
            mb.box(m, -5.38f, 6.86f, -24.5f, -5.26f, 7.16f, -4.0f, pitCyan);
            mb.box(m, -5.38f, 6.86f,  -2.5f, -5.26f, 7.16f,  2.5f, pitAmber);
            mb.box(m, -5.38f, 6.86f,   4.0f, -5.26f, 7.16f, 24.5f, pitCyan);
        }
    }
};

static Game g;
static std::mutex gMutex; // serialise UI state commands with GL simulation, not touch input

// ---------------------------------------------------------------------------
// JNI
// ---------------------------------------------------------------------------
extern "C" {

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeInit(JNIEnv* env, jclass, jobject assets) { std::lock_guard<std::mutex> lock(gMutex);
    static bool done = false;
    if (!done) { g.init(); done = true; }
    else { g.r.init(); g.staticMeshDirty = true; } // recreate GPU resources after EGL context loss
    g.carAsset.load(AAssetManager_fromJava(env, assets));
    if (!g.plateRgba.empty()) g.plateTexDirty = true;
    LOGI("nativeInit done, detailed=%d su7=%d lynk08=%d",
         g.carAsset.ready(), g.carAsset.hasModel(CarCustom::BODY_SU7), g.carAsset.hasModel(CarCustom::BODY_LYNK08));
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeResize(JNIEnv*, jclass, jint w, jint h) { std::lock_guard<std::mutex> lock(gMutex);
    g.r.resize(w, h);
    LOGI("resize %dx%d", w, h);
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeFrame(JNIEnv*, jclass, jfloat dt) { std::lock_guard<std::mutex> lock(gMutex);
    if (dt < 0.f) dt = 0.f;
    if (dt > 0.05f) dt = 0.05f;
    g.update(dt);
    g.observedHeading.store(g.cars[g.playerIdx].heading);
    g.observedSteer.store(g.cars[g.playerIdx].steer);
    g.render();
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeStart(JNIEnv*, jclass, jint mode, jint track) { std::lock_guard<std::mutex> lock(gMutex); g.start(mode, track); }
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativePause(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); g.pause(); }
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeResume(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); g.resume(); }
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeToMenu(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); g.toMenu(); }

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetControls(JNIEnv*, jclass, jfloat steer, jfloat throttle, jboolean brake, jboolean boost) {
    g.controls.store(RaceInput::pack(steer, throttle, brake, boost));
}
JNIEXPORT jfloatArray JNICALL Java_com_neonrush_game_MainActivity_nativeControlTelemetry(JNIEnv* env, jclass) {
    RaceInput input = RaceInput::unpack(g.controls.load());
    float values[] = {input.steer, input.throttle, input.brake ? 1.f : 0.f,
        input.boost ? 1.f : 0.f, g.observedHeading.load(), g.observedSteer.load()};
    jfloatArray out = env->NewFloatArray(6);
    if (out) env->SetFloatArrayRegion(out, 0, 6, values);
    return out;
}

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeState(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return int(g.state); }
JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativeSpeedKmh(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.cars[g.playerIdx].speed * 3.6f; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeGear(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.cars[g.playerIdx].gear; }
JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativeRpm(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.cars[g.playerIdx].rpm; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativePosition(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.cars[g.playerIdx].position; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeTotalCars(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    int n = 0; for (int i = 0; i < Game::NUM_CARS; i++) if (!g.cars[i].out) n++; return n;
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeLap(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return std::min(g.cars[g.playerIdx].lap + 1, g.totalLaps); }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeTotalLaps(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.totalLaps; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeLapTimeMs(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    float t = g.cars[g.playerIdx].lapStart > 0 ? g.raceTime - g.cars[g.playerIdx].lapStart : (g.countdown > 0 ? 0.f : g.raceTime);
    return int(std::max(0.f, t) * 1000.f);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeBestLapMs(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    float b = g.cars[g.playerIdx].bestLap; return int(b * 1000.f);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeLastLapMs(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    float b = g.cars[g.playerIdx].lastLap; return int(b * 1000.f);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeRaceTimeMs(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return int(std::max(0.f, g.raceTime) * 1000.f); }
JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativeCountdown(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.countdown; }
JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativeBoost(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.cars[g.playerIdx].boostCharge; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeFinalPosition(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.cars[g.playerIdx].position; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeMode(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.mode; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeConsumeEvents(JNIEnv*, jclass) { return g.consumeEvents(); }
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetBest(JNIEnv*, jclass, jint ms) { std::lock_guard<std::mutex> lock(gMutex); g.storedBestLapMs = ms; }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeBest(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.storedBestLapMs; }

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeMinimapCount(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return g.track.count() / 4; }
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeGetMinimap(JNIEnv* env, jclass, jfloatArray out) { std::lock_guard<std::mutex> lock(gMutex);
    int n = g.track.count() / 4;
    std::vector<float> tmp(n * 2);
    float w = std::max(1.f, g.track.maxX - g.track.minX), h = std::max(1.f, g.track.maxZ - g.track.minZ);
    for (int i = 0; i < n; i++) {
        const SplinePt& p = g.track.pts[i * 4];
        tmp[i * 2] = (p.x - g.track.minX) / w;
        tmp[i * 2 + 1] = (p.z - g.track.minZ) / h;
    }
    env->SetFloatArrayRegion(out, 0, n * 2, tmp.data());
}

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarCount(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    int n = 0; for (int i = 0; i < Game::NUM_CARS; i++) if (!g.cars[i].out) n++; return n;
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeGetCars(JNIEnv* env, jclass, jfloatArray out) { std::lock_guard<std::mutex> lock(gMutex);
    float w = std::max(1.f, g.track.maxX - g.track.minX), h = std::max(1.f, g.track.maxZ - g.track.minZ);
    std::vector<float> tmp;
    for (int i = 0; i < Game::NUM_CARS; i++) {
        if (g.cars[i].out) continue;
        const Car& c = g.cars[i];
        tmp.push_back((c.x - g.track.minX) / w);
        tmp.push_back((c.z - g.track.minZ) / h);
        tmp.push_back(c.paint.r); tmp.push_back(c.paint.g); tmp.push_back(c.paint.b);
        tmp.push_back(i == g.playerIdx ? 1.f : 0.f);
        tmp.push_back(0.f); tmp.push_back(0.f);
    }
    env->SetFloatArrayRegion(out, 0, jint(tmp.size()), tmp.data());
}

// ---- vehicle catalogue / selection ----
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarModelCount(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    return NUM_SPECS;
}
// fields separated by '|': name, tagline, driveName, priceK, topKmh, grip
JNIEXPORT jstring JNICALL Java_com_neonrush_game_MainActivity_nativeCarModelInfo(JNIEnv* env, jclass, jint idx) { std::lock_guard<std::mutex> lock(gMutex);
    if (idx < 0 || idx >= NUM_SPECS) return env->NewStringUTF("");
    const CarSpec& sp = CAR_SPECS[idx];
    const char* drive = sp.drive == DRV_EV ? "纯电" : (sp.drive == DRV_HYBRID ? "混动" : "燃油");
    char buf[256];
    snprintf(buf, sizeof(buf), "%s|%s|%s|%d|%d|%d",
             sp.name, sp.tagline, drive, sp.priceK, int(sp.topSpeed * 3.6f), int(sp.grip * 100.f));
    return env->NewStringUTF(buf);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarDrive(JNIEnv*, jclass, jint idx) { std::lock_guard<std::mutex> lock(gMutex);
    if (idx < 0 || idx >= NUM_SPECS) return 0;
    return int(CAR_SPECS[idx].drive);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSelectCar(JNIEnv*, jclass, jint idx) { std::lock_guard<std::mutex> lock(gMutex);
    if (idx >= 0 && idx < NUM_SPECS) g.playerSpec = idx;
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeSelectedCar(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    return g.playerSpec;
}
JNIEXPORT jstring JNICALL Java_com_neonrush_game_MainActivity_nativeCarName(JNIEnv* env, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    return env->NewStringUTF(CAR_SPECS[g.playerSpec].name);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarDriveType(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex);
    return int(CAR_SPECS[g.playerSpec].drive);
}
JNIEXPORT jboolean JNICALL Java_com_neonrush_game_MainActivity_nativeReady(JNIEnv*, jclass) {
    return g.ready.load() ? JNI_TRUE : JNI_FALSE;
}

// ---- workshop customization & 3D showcase ----
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeEnterWorkshop(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.enterWorkshop();
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeExitWorkshop(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.exitWorkshop();
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeWorkshopDrag(JNIEnv*, jclass, jfloat dxRad, jfloat dyRad) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.workshopDrag(dxRad, dyRad);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeWorkshopFocus(JNIEnv*, jclass, jint tabIndex) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.workshopFocus(tabIndex);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeWorkshopShowExhaust(JNIEnv*, jclass, jboolean show) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.wsShowExhaust = (show == JNI_TRUE);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetWorkshopConfig(
        JNIEnv*, jclass, jint bodyModel, jint paintRgb, jint wrapStyle, jint spoilerStyle,
        jint wheelStyle, jint wheelColor, jint underglowColor, jint exhaustColor) {
    std::lock_guard<std::mutex> lock(gMutex);
    CarCustom::Config cfg{};
    cfg.bodyModel = bodyModel;
    cfg.paintRgb = static_cast<uint32_t>(paintRgb) & 0xFFFFFFu;
    cfg.wrapStyle = wrapStyle;
    cfg.spoilerStyle = spoilerStyle;
    cfg.wheelStyle = wheelStyle;
    cfg.wheelColor = wheelColor;
    cfg.underglowColor = underglowColor;
    cfg.exhaustColor = exhaustColor;
    g.setPlayerCustom(cfg);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetPlateTexture(
        JNIEnv* env, jclass, jintArray argbPixels, jint w, jint h) {
    if (!argbPixels || w <= 0 || h <= 0 || w > 1024 || h > 512) return;
    const jsize expected = w * h;
    if (env->GetArrayLength(argbPixels) < expected) return;
    std::vector<jint> tmp(static_cast<size_t>(expected));
    env->GetIntArrayRegion(argbPixels, 0, expected, tmp.data());
    std::vector<uint8_t> rgba(static_cast<size_t>(expected) * 4);
    for (jsize i = 0; i < expected; i++) {
        const uint32_t p = static_cast<uint32_t>(tmp[size_t(i)]);
        rgba[size_t(i) * 4 + 0] = static_cast<uint8_t>((p >> 16) & 0xFFu); // R
        rgba[size_t(i) * 4 + 1] = static_cast<uint8_t>((p >> 8) & 0xFFu);  // G
        rgba[size_t(i) * 4 + 2] = static_cast<uint8_t>(p & 0xFFu);         // B
        rgba[size_t(i) * 4 + 3] = static_cast<uint8_t>((p >> 24) & 0xFFu); // A
    }
    std::lock_guard<std::mutex> lock(gMutex);
    g.setPlateTexture(rgba.data(), w, h);
}

} // extern "C"
