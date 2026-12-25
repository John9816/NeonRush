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
#include "racemechanics.h"
#include "font.h"
#include "citylayout.h"
#include "workshop.h"

#define LOG_TAG "ApexCircuit"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

// ---------------------------------------------------------------------------
// Enums / tuning
// ---------------------------------------------------------------------------
enum State { ST_MENU = 0, ST_PLAYING = 1, ST_PAUSED = 2, ST_RESULT = 3, ST_WORKSHOP = 4 };
enum Mode { MODE_TIME = 0, MODE_GP = 1, MODE_ELIM = 2 };
enum Events {
    EV_CRASH = 1,
    EV_BOOST = 2,
    EV_LAP = 4,
    EV_FINISH = 8,
    EV_TICK = 16,
    EV_OFFTRACK = 32,
    EV_MINI_BOOST = 64,
    EV_PAD_BOOST = 128,
    EV_GO = 256,
    EV_LAUNCH_GOOD = 512,
    EV_LAUNCH_PERFECT = 1024,
};

static const float PI = 3.14159265358979f;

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

static constexpr int TRACK_COUNT = 3;
static TrackDef gTrackDefs[TRACK_COUNT];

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
    // Track 3: Kenney Racing Kit CC0 Stadium Circuit — wide high-grip neon speedway with
    // fast sweeping arena turns, technical S-chicane, long main grandstand straight, and 6 boost pads.
    gTrackDefs[2].name = "霓虹竞技场";
    gTrackDefs[2].halfWidth = 6.2f;
    gTrackDefs[2].gripMul = 1.04f;
    gTrackDefs[2].ctrl = {
        { -170, -115 }, { 10, -118 }, { 170, -110 }, { 245, -55 }, { 245, 35 }, { 175, 95 },
        { 95, 75 }, { 35, 125 }, { -40, 145 }, { -120, 115 }, { -145, 50 }, { -215, 35 },
        { -245, -30 }, { -220, -90 }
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
            SplinePt& b = raw[i];
            SplinePt& c = raw[(i + 1) % m];
            float h0 = atan2f(b.tx, b.tz), h1 = atan2f(c.tx, c.tz);
            float dh = h1 - h0;
            while (dh > PI) dh -= 2 * PI;
            while (dh < -PI) dh += 2 * PI;
            float seg = sqrtf((c.x - b.x) * (c.x - b.x) + (c.z - b.z) * (c.z - b.z)) + 1e-4f;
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
    RaceMech::CheckpointState checkpoints{}; // ordered Q1/Q2/Q3 sector gate tracker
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
    bool bigNitro = false;
    float nitroLatchTimer = 0.f;
    float boostSurgeTimer = 0.f;
    float boostTime = 0;
    // drift & boost-pad state
    RaceMech::DriftState drift{};
    bool driftInput = false;
    bool aiDrifting = false;
    float padBoostTimer = 0.f;
    float padCooldown = 0.f;
    float launchBoostTimer = 0.f;
    float smokeEmitAcc = 0.f;
    float skidEmitAcc = 0.f;
    float boostSparkAcc = 0.f;
    float wrongWayTimer = 0;
    bool wrongWay = false;
    float crashFlash = 0;
    float invuln = 0;
    float rpm = 0.2f;
    int gear = 1;
    float wheelSpin = 0;
    float wheelSteer = 0.f;  // visual front wheel yaw (rad)
    float bodyRoll = 0.f;    // damped outward chassis roll (rad)
    float bodyPitch = 0.f;   // damped longitudinal pitch dive/squat (rad)
    float visY = 0.f;        // smoothed suspension vertical offset
    float prevSpeed = 0.f;
};

struct Popup { float x, y, t, life; Color c; float cell; char txt[32]; };

// Zero-allocation pooled particles & skid marks
enum ParticleKind : uint8_t { PT_SMOKE = 0, PT_SPARK = 1, PT_BOOST_MOTE = 2 };
struct Particle {
    float x = 0, y = 0, z = 0;
    float vx = 0, vy = 0, vz = 0;
    float age = 0, life = 0, size = 0.3f;
    uint32_t rgb = 0xFFFFFF;
    uint8_t kind = PT_SMOKE;
    bool alive = false;
};
struct SkidMark {
    float x0 = 0, z0 = 0, x1 = 0, z1 = 0;
    float nx = 1, nz = 0;
    float age = 0, life = 0;
    bool alive = false;
};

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

    // per-race telemetry stats & best-lap split/ghost tracker
    RaceMech::LapSplitTracker playerSplits{};
    float playerMaxSpeedKmh = 0.f;
    int playerDriftCount = 0;
    bool playerDriftCounted = false;
    int playerMiniBoostCount = 0;
    int playerLaunchGrade = 0;
    std::vector<int> playerLapTimesMs;

    // environment
    float time = 0.f;
    float envTime = 0.f; // time of day 0..1 for sky/sun tint
    float worldTime = 0.f;

    // camera & handling physics state
    float camX = 0, camY = 0, camZ = 0, camYaw = 0, camPitch = 0;
    float camFov = 55.f;
    float camShake = 0;
    float camOrbit = 0;
    RaceMech::HandlingConfig handling{};
    RaceMech::ChaseCameraState chaseCam{};

    std::vector<Popup> popups;
    Rng rng;

    // boost pads (built once per track) & fixed-capacity FX pools (zero per-frame heap alloc)
    std::vector<RaceMech::BoostPad> boostPads;
    static constexpr int MAX_PARTICLES = 192;
    Particle particles[MAX_PARTICLES]{};
    int particleCursor = 0;
    static constexpr int MAX_SKIDS = 96;
    SkidMark skids[MAX_SKIDS]{};
    int skidCursor = 0;

    // controls (UI thread)
    std::atomic<uint32_t> controls{0};
    std::atomic<float> steerSensitivity{1.0f};
    std::atomic<float> observedHeading{0}, observedSteer{0};
    std::atomic<int> events{0};

    int storedBestLapMs = 0;
    std::vector<float> staticMesh; // uploaded once on GL thread
    size_t staticVertCount = 0;
    bool staticMeshDirty = false;

    // workshop customization, unified tuning-shop camera, transitions, swap feedback & quality tier
    AAssetManager* assetMgr = nullptr;
    CarCustom::Config playerCustom{};
    CarCustom::InteractState wsInteract{};
    std::vector<uint8_t> plateRgba;
    int plateW = 0, plateH = 0;
    bool plateTexDirty = false;
    float wsYaw = Workshop::MENU_YAW;
    float wsPitch = Workshop::MENU_PITCH;
    float wsDist = Workshop::MENU_DIST;
    float wsTgtX = 0.f, wsTgtY = Workshop::MENU_TARGET_Y, wsTgtZ = 0.f;
    float wsFov = 42.f;
    float wsProjShiftX = Workshop::MENU_PROJ_SHIFT_X;
    float wsTargetYaw = Workshop::DEFAULT_YAW;
    float wsTargetPitch = Workshop::DEFAULT_PITCH;
    float wsTargetDist = Workshop::DEFAULT_DIST;
    float wsTargetX = 0.f, wsTargetY = Workshop::TARGET_Y, wsTargetZ = 0.f;
    bool wsUseTargetCam = false;
    float wsAutoDelay = 0.f;
    bool wsShowExhaust = false;
    // Instant customization feedback (suspension bounce + holographic flash ring + part pop scale)
    float wsSwapBounce = 0.f;
    float wsSwapFlash = 0.f; // 0 = inactive, >0 advances 0..1 over 0.45s
    int wsSwapTab = 0;
    float wsSpoilerPop = 1.f;
    float wsWheelPop = 1.f;
    // Cinematic camera rush-in transition when pressing Start Race from live 3D menu
    bool menuLaunching = false;
    float menuLaunchT = 0.f;
    int qualityTier = CarCustom::QUALITY_HIGH;
    int appliedAnisoTier = -1;
    int showroomBuiltQuality = -1;
    float fpsSmooth = 60.f;
    std::atomic<bool> firstFrameRendered{false};

    void clearPools() {
        for (auto& p : particles) p.alive = false;
        particleCursor = 0;
        for (auto& s : skids) s.alive = false;
        skidCursor = 0;
    }

    void spawnParticle(ParticleKind kind, float x, float y, float z,
                       float vx, float vy, float vz, float life, float size, uint32_t rgb) {
        const int cap = std::min(MAX_PARTICLES, CarCustom::qualityBudget(qualityTier).maxParticles);
        Particle& p = particles[particleCursor % cap];
        particleCursor = (particleCursor + 1) % cap;
        p.x = x; p.y = y; p.z = z;
        p.vx = vx; p.vy = vy; p.vz = vz;
        p.age = 0.f; p.life = life; p.size = size;
        p.rgb = rgb; p.kind = kind; p.alive = true;
    }

    void spawnSkid(float x0, float z0, float x1, float z1, float nx, float nz, float life) {
        const int cap = std::min(MAX_SKIDS, CarCustom::qualityBudget(qualityTier).maxSkids);
        SkidMark& sk = skids[skidCursor % cap];
        skidCursor = (skidCursor + 1) % cap;
        sk.x0 = x0; sk.z0 = z0; sk.x1 = x1; sk.z1 = z1;
        sk.nx = nx; sk.nz = nz;
        sk.age = 0.f; sk.life = life; sk.alive = true;
    }

    void spawnWallSparks(float x, float y, float z, float wallNx, float wallNz,
                         float carVx, float carVz, int count) {
        for (int k = 0; k < count; k++) {
            float spread = rng.range(-0.9f, 0.9f);
            float bounce = rng.range(3.5f, 11.f);
            float svx = -wallNx * bounce + carVx * rng.range(0.15f, 0.45f) + spread * 4.5f;
            float svz = -wallNz * bounce + carVz * rng.range(0.15f, 0.45f) - spread * 4.5f;
            float svy = rng.range(2.0f, 6.8f);
            uint32_t colHex = (k % 3 == 0) ? 0xFFF2B2 : ((k % 3 == 1) ? 0xFFAE24 : 0xFF5A18);
            spawnParticle(PT_SPARK, x, y + rng.range(0.05f, 0.45f), z,
                          svx, svy, svz, rng.range(0.22f, 0.48f), rng.range(0.14f, 0.26f), colHex);
        }
    }

    void updatePools(float dt) {
        for (auto& p : particles) {
            if (!p.alive) continue;
            p.age += dt;
            if (p.age >= p.life) { p.alive = false; continue; }
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            p.z += p.vz * dt;
            if (p.kind == PT_SMOKE) {
                float damp = expf(-dt * 2.2f);
                p.vx *= damp; p.vz *= damp;
                p.vy += dt * 0.45f;
            } else if (p.kind == PT_SPARK) {
                p.vy -= 14.5f * dt;
                if (p.y < 0.04f) { p.y = 0.04f; p.vy = fabsf(p.vy) * 0.35f; }
            } else {
                float damp = expf(-dt * 3.5f);
                p.vx *= damp; p.vy *= damp; p.vz *= damp;
            }
        }
        for (auto& sk : skids) {
            if (!sk.alive) continue;
            sk.age += dt;
            if (sk.age >= sk.life) sk.alive = false;
        }
    }

    void init() {
        r.init();
        showroomBuiltQuality = -1;
        initTrackDefs();
        popups.reserve(16);
        buildTrack(0);
        setupGrid();
        state = ST_MENU;
        ready.store(true); // safe for the UI poll thread now
        LOGI("engine init, track length %.0f m, boostPads=%zu", track.length, boostPads.size());
    }

    void buildTrack(int idx) {
        idx = CarCustom::clampInt(idx, 0, TRACK_COUNT - 1);
        trackIdx = idx;
        track.build(gTrackDefs[idx]);
        // Build deterministic boost pads on straight exits after corners (6 pads on Arena track)
        std::vector<RaceMech::TrackSample> samples;
        samples.reserve(track.pts.size());
        for (const auto& p : track.pts) {
            samples.push_back({ p.x, p.z, p.tx, p.tz, p.nx, p.nz, p.dist, p.curvature });
        }
        boostPads = RaceMech::placeBoostPads(samples, track.length, track.def->halfWidth, idx == 2 ? 6 : 5);
        // brighter vibrant dusk-to-night environment palette by track
        if (idx == 0) { envTime = 0.22f; r.fogColor = col(0x28264E); r.fogStart = 125.f; r.fogEnd = 460.f; }
        else if (idx == 1) { envTime = 0.58f; r.fogColor = col(0x20244A); r.fogStart = 115.f; r.fogEnd = 430.f; }
        else { envTime = 0.14f; r.fogColor = col(0x2A3268); r.fogStart = 140.f; r.fogEnd = 520.f; }
        clearPools();
        buildStaticWorld();
    }

    // ---------------------------------------------------------------- JNI API
    void start(int m, int t) {
        mode = m;
        t = CarCustom::clampInt(t, 0, TRACK_COUNT - 1);
        if (t != trackIdx || staticMesh.empty()) buildTrack(t);
        controls.store(0);
        menuLaunching = false;
        menuLaunchT = 0.f;
        totalLaps = (mode == MODE_ELIM) ? 99 : 3;
        raceTime = 0; countdown = 3.0f; lastCountdownInt = 4; elimTimer = 15.f;
        finishTimer = 0; playerFinished = false; raceBestLap = 0;
        playerSplits.resetAll();
        playerMaxSpeedKmh = 0.f;
        playerDriftCount = 0;
        playerDriftCounted = false;
        playerMiniBoostCount = 0;
        playerLaunchGrade = 0;
        playerLapTimesMs.clear();
        popups.clear();
        clearPools();
        setupGrid();
        state = ST_PLAYING;
        camOrbit = 0;
        RaceMech::resetChaseCamera(chaseCam, cars[playerIdx].heading);
        updateCamera(0.f, true);
        LOGI("start mode=%d track=%d len=%.0f pads=%zu", m, t, track.length, boostPads.size());
    }
    void pause() { controls.store(0); if (state == ST_PLAYING) state = ST_PAUSED; }
    void resume() { controls.store(0); if (state == ST_PAUSED) state = ST_PLAYING; }
    void toMenu() {
        controls.store(0);
        menuLaunching = false;
        menuLaunchT = 0.f;
        wsFov = 42.f;
        wsYaw = Workshop::MENU_YAW;
        wsPitch = Workshop::MENU_PITCH;
        wsDist = Workshop::MENU_DIST;
        wsTgtX = 0.f; wsTgtY = Workshop::MENU_TARGET_Y; wsTgtZ = 0.f;
        wsProjShiftX = Workshop::MENU_PROJ_SHIFT_X;
        wsUseTargetCam = false;
        wsInteract = {};
        state = ST_MENU;
        setupGrid();
    }
    void beginRaceTransition() {
        if (state != ST_MENU) return;
        menuLaunching = true;
        menuLaunchT = 0.f;
    }
    void menuCameraNudge(int trackIndex) {
        if (state != ST_MENU || menuLaunching) return;
        // Subtle hero angle nudge when user picks different tracks on the live 3D menu
        static const float TRACK_YAWS[3] = { 0.56f, 0.92f, 0.34f };
        wsTargetYaw = TRACK_YAWS[CarCustom::clampInt(trackIndex, 0, 2)];
        wsTargetPitch = Workshop::MENU_PITCH;
        wsTargetDist = Workshop::MENU_DIST;
        wsTargetX = 0.f; wsTargetY = Workshop::MENU_TARGET_Y; wsTargetZ = 0.f;
        wsUseTargetCam = true;
        wsAutoDelay = 2.6f;
    }
    void enterWorkshop() {
        controls.store(0);
        menuLaunching = false;
        menuLaunchT = 0.f;
        state = ST_WORKSHOP;
        // Smooth camera glide from current live menu pose into workshop hero pose (zero snap!)
        const Workshop::FocusPreset fp = Workshop::focusPreset(0);
        wsTargetYaw = fp.yaw;
        wsTargetPitch = fp.pitch;
        wsTargetDist = fp.dist;
        wsTargetX = fp.tgtX;
        wsTargetY = fp.tgtY;
        wsTargetZ = fp.tgtZ;
        wsUseTargetCam = true;
        wsAutoDelay = 3.5f;
        wsShowExhaust = false;
        wsInteract = {};
    }
    void exitWorkshop() {
        wsShowExhaust = false;
        wsInteract = {};
        if (state == ST_WORKSHOP) {
            state = ST_MENU;
            // Smooth camera glide back out to menu showcase framing (zero snap!)
            wsTargetYaw = Workshop::MENU_YAW;
            wsTargetPitch = Workshop::MENU_PITCH;
            wsTargetDist = Workshop::MENU_DIST;
            wsTargetX = 0.f;
            wsTargetY = Workshop::MENU_TARGET_Y;
            wsTargetZ = 0.f;
            wsUseTargetCam = true;
            wsAutoDelay = 2.0f;
            setupGrid();
        }
    }
    void workshopDrag(float dxRad, float dyRad) {
        if (!std::isfinite(dxRad) || !std::isfinite(dyRad)) return;
        wsYaw += dxRad;
        wsPitch = clampf(wsPitch + dyRad, Workshop::MIN_PITCH, Workshop::MAX_PITCH);
        wsUseTargetCam = false;
        wsAutoDelay = 4.0f;
    }
    void workshopZoom(float delta) {
        if (!std::isfinite(delta)) return;
        wsDist = clampf(wsDist + delta, Workshop::MIN_DIST, Workshop::MAX_DIST);
        wsUseTargetCam = false;
        wsAutoDelay = std::max(wsAutoDelay, 2.0f);
    }
    void workshopInteract(bool doors, bool hood, bool trunk, bool lights) {
        wsInteract.doorsOpen = doors;
        wsInteract.hoodOpen = hood;
        wsInteract.trunkOpen = trunk;
        wsInteract.lightsOn = lights;
        wsAutoDelay = std::max(wsAutoDelay, 3.0f);
    }
    void setQualityTier(int tier) {
        qualityTier = CarCustom::clampInt(tier, 0, CarCustom::QUALITY_COUNT - 1);
    }
    void workshopFocus(int tabIndex) {
        const Workshop::FocusPreset fp = Workshop::focusPreset(tabIndex);
        wsTargetYaw = fp.yaw;
        wsTargetPitch = fp.pitch;
        wsTargetDist = fp.dist;
        wsTargetX = fp.tgtX;
        wsTargetY = fp.tgtY;
        wsTargetZ = fp.tgtZ;
        wsUseTargetCam = true;
        wsAutoDelay = 3.5f;
    }
    void workshopPartFeedback(int category) {
        wsSwapBounce = 1.0f;
        wsSwapFlash = 0.001f;
        wsSwapTab = category;
        if (category == 3) wsSpoilerPop = 0.78f;
        else if (category == 4) wsWheelPop = 0.80f;
        wsAutoDelay = std::max(wsAutoDelay, 2.5f);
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
        for (int i = 0; i < n; i++) {
            cars[i].visY = groundY(cars[i].x, cars[i].z);
        }
        RaceMech::resetChaseCamera(chaseCam, cars[playerIdx].heading);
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
        updatePools(dt);
        if (state == ST_MENU) { updateMenu(dt); return; }
        updateRace(dt);
        updateCamera(dt, false);
    }

    void updateShowroomCamera(float dt, bool inWorkshop) {
        const float k = 1.f - expf(-dt * 6.0f);
        if (wsSwapBounce > 0.f) {
            wsSwapBounce = std::max(0.f, wsSwapBounce - dt * 2.9f);
        }
        if (wsSwapFlash > 0.f) {
            wsSwapFlash += dt * 2.15f;
            if (wsSwapFlash >= 1.f) wsSwapFlash = 0.f;
        }
        wsSpoilerPop += (1.f - wsSpoilerPop) * (1.f - expf(-dt * 12.f));
        wsWheelPop += (1.f - wsWheelPop) * (1.f - expf(-dt * 12.f));

        if (!inWorkshop && menuLaunching) {
            // Dramatic push-in launch transition toward vehicle nose before entering race grid
            menuLaunchT = std::min(1.f, menuLaunchT + dt * 2.35f);
            const float e = menuLaunchT * menuLaunchT * (3.f - 2.f * menuLaunchT);
            float diff = 0.28f - wsYaw;
            while (diff > PI) diff -= 2.f * PI;
            while (diff < -PI) diff += 2.f * PI;
            wsYaw += diff * (1.f - expf(-dt * 7.5f));
            wsPitch = lerpf(wsPitch, 0.085f, k * 1.4f);
            wsDist = lerpf(wsDist, 2.35f, e * 0.45f + k * 0.6f);
            wsTgtX = lerpf(wsTgtX, 0.f, k);
            wsTgtY = lerpf(wsTgtY, 0.56f, k);
            wsTgtZ = lerpf(wsTgtZ, 1.05f, k);
            wsFov = lerpf(wsFov, 57.f, e * 0.55f + k * 0.35f);
            wsProjShiftX = lerpf(wsProjShiftX, 0.f, k * 1.6f);
            return;
        }

        const float targetShiftX = inWorkshop ? 0.f : Workshop::MENU_PROJ_SHIFT_X;
        wsProjShiftX = lerpf(wsProjShiftX, targetShiftX, k);
        wsFov = lerpf(wsFov, inWorkshop ? 42.f : 40.f, k);
        if (wsUseTargetCam) {
            float diff = wsTargetYaw - wsYaw;
            while (diff > PI) diff -= 2.f * PI;
            while (diff < -PI) diff += 2.f * PI;
            wsYaw += diff * k;
            wsPitch = lerpf(wsPitch, wsTargetPitch, k);
            wsDist = lerpf(wsDist, wsTargetDist, k);
            wsTgtX = lerpf(wsTgtX, wsTargetX, k);
            wsTgtY = lerpf(wsTgtY, wsTargetY, k);
            wsTgtZ = lerpf(wsTgtZ, wsTargetZ, k);
            if (fabsf(diff) < 0.015f && fabsf(wsPitch - wsTargetPitch) < 0.008f
                && fabsf(wsDist - wsTargetDist) < 0.03f
                && fabsf(wsTgtZ - wsTargetZ) < 0.02f) {
                wsUseTargetCam = false;
            }
        } else if (wsAutoDelay > 0.f) {
            wsAutoDelay = std::max(0.f, wsAutoDelay - dt);
        } else {
            wsYaw += dt * (inWorkshop ? Workshop::AUTO_ORBIT_SPEED : Workshop::MENU_ORBIT_SPEED);
            if (!inWorkshop) {
                // Keep menu showcase target gently centered while orbiting
                wsPitch = lerpf(wsPitch, Workshop::MENU_PITCH, dt * 1.5f);
                wsDist = lerpf(wsDist, Workshop::MENU_DIST, dt * 1.5f);
                wsTgtX = lerpf(wsTgtX, 0.f, dt * 2.0f);
                wsTgtY = lerpf(wsTgtY, Workshop::MENU_TARGET_Y, dt * 2.0f);
                wsTgtZ = lerpf(wsTgtZ, 0.f, dt * 2.0f);
            }
        }
        if (wsYaw > 2.f * PI) wsYaw -= 2.f * PI;
        if (wsYaw < -2.f * PI) wsYaw += 2.f * PI;
    }

    void updateWorkshop(float dt) {
        wsInteract.doorAnim = CarCustom::stepInteractAnim(wsInteract.doorAnim, wsInteract.doorsOpen, dt);
        wsInteract.hoodAnim = CarCustom::stepInteractAnim(wsInteract.hoodAnim, wsInteract.hoodOpen, dt);
        wsInteract.trunkAnim = CarCustom::stepInteractAnim(wsInteract.trunkAnim, wsInteract.trunkOpen, dt);
        updateShowroomCamera(dt, true);
    }

    void updateMenu(float dt) {
        wsInteract.doorsOpen = wsInteract.hoodOpen = wsInteract.trunkOpen = false;
        wsInteract.lightsOn = true;
        wsInteract.doorAnim = CarCustom::stepInteractAnim(wsInteract.doorAnim, false, dt);
        wsInteract.hoodAnim = CarCustom::stepInteractAnim(wsInteract.hoodAnim, false, dt);
        wsInteract.trunkAnim = CarCustom::stepInteractAnim(wsInteract.trunkAnim, false, dt);
        updateShowroomCamera(dt, false);
    }

    void updateRace(float dt) {
        bool racing = countdown <= 0.f;
        if (!racing) {
            const RaceInput input = RaceInput::unpack(controls.load());
            int ci = int(ceilf(countdown));
            if (ci != lastCountdownInt && ci >= 1 && ci <= 3) {
                lastCountdownInt = ci;
                events |= EV_TICK;
            }
            countdown -= dt;
            // Hold cars on the grid, and drive the interactive launch RPM gauge
            for (int i = 0; i < NUM_CARS; i++) {
                if (!cars[i].out) {
                    cars[i].speed = 0.f;
                    cars[i].vx = 0.f;
                    cars[i].vz = 0.f;
                }
            }
            Car& pl = cars[playerIdx];
            pl.rpm = RaceMech::stepCountdownLaunchRpm(pl.rpm, input.throttle, input.brake, dt);
            if (countdown <= 0.f) {
                countdown = 0.f;
                events |= EV_GO;
                const RaceMech::LaunchResult launch =
                        RaceMech::evaluateLaunchBoost(pl.rpm, input.throttle, input.brake);
                playerLaunchGrade = int(launch.grade);
                if (launch.grade != RaceMech::LAUNCH_NONE) {
                    pl.launchBoostTimer = launch.boostDuration;
                    pl.boostCharge = std::min(1.f, pl.boostCharge + launch.nitroBonus);
                    pl.boostSurgeTimer = std::max(
                            pl.boostSurgeTimer,
                            launch.grade == RaceMech::LAUNCH_PERFECT ? 0.36f : 0.22f);
                    chaseCam.shake = std::max(
                            chaseCam.shake,
                            launch.grade == RaceMech::LAUNCH_PERFECT ? 0.11f : 0.06f);
                    events |= (launch.grade == RaceMech::LAUNCH_PERFECT) ? EV_LAUNCH_PERFECT : EV_LAUNCH_GOOD;
                }
            }
            return;
        }

        // Fixed-ceiling physics substepping (<= 1/120 s per step, max 6 steps) aligned directly with
        // the latest atomic touch/key controls so 30/60/90/120Hz all feel identical with zero jitter.
        const int steps = std::max(1, std::min(handling.maxSubsteps, int(ceilf(dt / handling.fixedDt))));
        const float subDt = dt / float(steps);
        for (int step = 0; step < steps; ++step) {
            stepRacePhysics(subDt);
        }

        // Brief finish-line celebration window before transitioning to result overlay
        if (playerFinished && state == ST_PLAYING) {
            finishTimer -= dt;
            if (finishTimer <= 0.f) {
                finishTimer = 0.f;
                state = ST_RESULT;
            }
        }

        // Emit drift rear-tire smoke, skid marks, and boost trail motes once per render frame
        for (int i = 0; i < NUM_CARS; i++) {
            if (!cars[i].out) emitCarParticles(cars[i], i == playerIdx, dt);
        }
    }

    void stepRacePhysics(float dt) {
        const RaceInput input = RaceInput::unpack(controls.load());
        raceTime += dt;
        // elimination timer
        if (mode == MODE_ELIM) {
            elimTimer -= dt;
            if (elimTimer <= 0.f) {
                elimTimer = 15.f;
                eliminateLast();
            }
        }
        // player input (sampled fresh each physics step for instant press response)
        Car& pl = cars[playerIdx];
        // A +Z chase camera sees +X on its left: UI right must decrease yaw.
        pl.steerInput = -input.steer;
        pl.brake = input.brake ? 1.f : 0.f;
        pl.driftInput = input.drift && !input.brake && !pl.finished;

        if (!pl.finished) {
            if (input.boost && !input.brake) {
                if (!pl.boosting && pl.boostCharge >= 0.94f) {
                    // Full-tank QQ-Speed big nitro burst: latches automatically with explosive surge!
                    pl.boosting = true;
                    pl.bigNitro = true;
                    pl.nitroLatchTimer = 2.65f;
                    pl.boostSurgeTimer = 0.44f;
                    pl.boostTime = 0.f;
                    chaseCam.shake = std::max(chaseCam.shake, 0.12f);
                    events |= EV_BOOST;
                } else if (!pl.boosting && pl.boostCharge > 0.05f) {
                    // Partial nitro while held with snappy ignition surge
                    pl.boosting = true;
                    pl.bigNitro = false;
                    pl.boostSurgeTimer = 0.28f;
                    pl.boostTime = 0.f;
                    chaseCam.shake = std::max(chaseCam.shake, 0.07f);
                    events |= EV_BOOST;
                }
            }
            if (pl.nitroLatchTimer > 0.f) {
                pl.nitroLatchTimer = std::max(0.f, pl.nitroLatchTimer - dt);
                if (input.brake || pl.boostCharge <= 0.01f) {
                    pl.nitroLatchTimer = 0.f;
                    pl.boosting = false;
                    pl.bigNitro = false;
                } else {
                    pl.boosting = true;
                }
            } else if (!input.boost || input.brake || pl.boostCharge <= 0.01f) {
                pl.boosting = false;
                pl.bigNitro = false;
            }
            pl.throttle = (pl.nitroLatchTimer > 0.f && !input.brake) ? 1.f : input.throttle;
        } else {
            pl.throttle = 0.25f;
            pl.ai = true;
            pl.pace = 0.5f;
            pl.boosting = false;
            pl.bigNitro = false;
            pl.nitroLatchTimer = 0.f;
            pl.boostSurgeTimer = 0.f;
            pl.driftInput = false;
        }

        for (int i = 0; i < NUM_CARS; i++) {
            Car& c = cars[i];
            if (c.out) continue;
            c.padBoostTimer = std::max(0.f, c.padBoostTimer - dt);
            c.padCooldown = std::max(0.f, c.padCooldown - dt);
            c.launchBoostTimer = std::max(0.f, c.launchBoostTimer - dt);
            c.boostSurgeTimer = std::max(0.f, c.boostSurgeTimer - dt);
            if (c.brake > 0.1f) c.launchBoostTimer = 0.f;

            if (c.ai) driveAI(c, dt, false);

            // Step drift, mini-boost & nitro charging via pure mechanics module
            RaceMech::DriftStepOutput driftOut = RaceMech::stepDrift(
                    c.drift, c.driftInput, c.steerInput, c.speed,
                    c.brake > 0.1f, c.boosting, CAR_SPECS[c.spec].chargeRate, dt);
            c.boostCharge = clampf(c.boostCharge + driftOut.chargeGain, 0.f, 1.f);
            if (i == playerIdx && !c.finished) {
                if (c.drift.drifting && c.drift.duration >= 0.25f && !playerDriftCounted) {
                    playerDriftCount++;
                    playerDriftCounted = true;
                } else if (!c.drift.drifting) {
                    playerDriftCounted = false;
                }
            }
            if (driftOut.triggeredMiniBoost) {
                c.boostSurgeTimer = std::max(c.boostSurgeTimer, 0.24f);
                if (i == playerIdx) {
                    playerMiniBoostCount++;
                    chaseCam.shake = std::max(chaseCam.shake, 0.06f);
                    events |= EV_MINI_BOOST;
                }
            }

            integrate(c, dt, false, driftOut);
            c.wheelSpin += (c.speed / 0.33f) * dt;
            if (i == playerIdx && !c.finished) {
                const float spKmh = fabsf(c.speed) * 3.6f;
                if (spKmh > playerMaxSpeedKmh) playerMaxSpeedKmh = spKmh;
                if (c.lapDist > 2.f && track.length > 1.f) {
                    const float curLapSec = (c.lapStart > 0.f) ? (raceTime - c.lapStart) : raceTime;
                    playerSplits.recordProgress(c.s / track.length, curLapSec);
                }
            }

            if (c.boosting) {
                float drain = c.bigNitro ? 0.37f : 0.34f;
                c.boostCharge = std::max(0.f, c.boostCharge - dt * drain);
                c.boostTime += dt;
                if (c.boostCharge <= 0.f) {
                    c.boosting = false;
                    c.bigNitro = false;
                    c.nitroLatchTimer = 0.f;
                }
            }

            // Boost-pad check (applies to both player and AI)
            int padIdx = RaceMech::checkBoostPadTrigger(
                    c.s, c.lat, c.prevS, track.length, boostPads, c.padCooldown);
            if (padIdx >= 0) {
                c.padBoostTimer = 1.25f;
                c.padCooldown = 1.0f;
                c.boostSurgeTimer = std::max(c.boostSurgeTimer, 0.26f);
                c.boostCharge = std::min(1.f, c.boostCharge + 0.10f);
                if (i == playerIdx) {
                    events |= EV_PAD_BOOST;
                    chaseCam.shake = std::max(chaseCam.shake, 0.10f);
                }
            }

            // lap detection: ordered sector checkpoints (Q1 -> Q2 -> Q3) + start/finish crossing.
            float prevWrapped = c.prevS, curWrapped = c.s;
            if (RaceMech::stepCheckpoints(c.checkpoints, prevWrapped, curWrapped, track.length, c.lapDist)) {
                c.lap++;
                float lapT = raceTime - c.lapStart;
                c.lastLap = lapT;
                if (c.bestLap <= 0.f || lapT < c.bestLap) c.bestLap = lapT;
                if (i == playerIdx) {
                    playerLapTimesMs.push_back(int(std::lround(lapT * 1000.f)));
                    playerSplits.commitLap(lapT);
                    events |= EV_LAP;
                }
                c.lapStart = raceTime;
                c.lapDist = 0.f;
                if (c.lap >= totalLaps && !c.finished) {
                    c.finished = true;
                    c.finishTime = raceTime;
                    if (i == playerIdx) {
                        playerFinished = true;
                        finishTimer = 1.25f;
                        events |= EV_FINISH;
                        // Celebratory finish-line spark burst
                        for (int k = 0; k < 24; k++) {
                            float ang = (float(k) / 24.f) * 2.f * PI;
                            uint32_t colHex = (k % 3 == 0) ? 0xFFDF40 : ((k % 3 == 1) ? 0x00F0FF : 0xFF38C4);
                            spawnParticle(PT_SPARK, c.x, 0.9f, c.z,
                                          cosf(ang) * rng.range(5.f, 11.f),
                                          rng.range(4.5f, 9.5f),
                                          sinf(ang) * rng.range(5.f, 11.f),
                                          rng.range(0.55f, 1.05f), rng.range(0.18f, 0.30f), colHex);
                        }
                        LOGI("player finished P%d time %.2f best %.2f maxKmh=%.0f drifts=%d",
                             c.position, c.finishTime, c.bestLap, playerMaxSpeedKmh, playerDriftCount);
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

    void emitCarParticles(Car& c, bool isPlayer, float dt) {
        float dx = c.x - camX, dz = c.z - camZ;
        float distSq = dx * dx + dz * dz;
        if (!isPlayer && distSq > 65.f * 65.f) return;

        const float visYaw = c.heading + c.drift.angle;
        const float fx = sinf(visYaw), fz = cosf(visYaw);
        const float rx = cosf(visYaw), rz = -sinf(visYaw); // car local +X

        // Rear-wheel drift smoke & ground skid marks
        if (c.drift.drifting && c.speed > 10.f) {
            c.smokeEmitAcc += dt * (isPlayer ? 36.f : 16.f);
            while (c.smokeEmitAcc >= 1.f) {
                c.smokeEmitAcc -= 1.f;
                for (int side = -1; side <= 1; side += 2) {
                    float wx = c.x - fx * 1.38f + rx * (float(side) * 0.78f);
                    float wz = c.z - fz * 1.38f + rz * (float(side) * 0.78f);
                    float svx = -fx * rng.range(1.5f, 4.0f) + rx * rng.range(-1.4f, 1.4f);
                    float svz = -fz * rng.range(1.5f, 4.0f) + rz * rng.range(-1.4f, 1.4f);
                    float svy = rng.range(0.6f, 1.6f);
                    uint32_t smokeCol = (c.drift.duration > 1.2f) ? 0xD8ECFF : 0xE6ECF5;
                    spawnParticle(PT_SMOKE, wx, 0.16f, wz, svx, svy, svz,
                                  rng.range(0.38f, 0.65f), rng.range(0.28f, 0.46f), smokeCol);
                }
            }
            c.skidEmitAcc += c.speed * dt;
            if (c.skidEmitAcc >= 1.15f) {
                c.skidEmitAcc = 0.f;
                float segLen = 1.25f;
                float vLen = sqrtf(c.vx * c.vx + c.vz * c.vz) + 1e-4f;
                float dirX = c.vx / vLen, dirZ = c.vz / vLen;
                float perpX = -dirZ, perpZ = dirX;
                for (int side = -1; side <= 1; side += 2) {
                    float wx = c.x - fx * 1.35f + rx * (float(side) * 0.78f);
                    float wz = c.z - fz * 1.35f + rz * (float(side) * 0.78f);
                    spawnSkid(wx - dirX * segLen, wz - dirZ * segLen, wx, wz, perpX, perpZ, 4.5f);
                }
            }
        } else {
            c.smokeEmitAcc = 0.f;
            c.skidEmitAcc = 0.f;
        }

        // Boost / mini-boost / boost-pad / launch-boost energy motes
        const bool anyBoost = c.boosting || c.drift.miniBoostTimer > 0.f || c.padBoostTimer > 0.f || c.launchBoostTimer > 0.f;
        if (anyBoost && c.speed > 12.f) {
            c.boostSparkAcc += dt * (isPlayer ? (c.bigNitro ? 34.f : 22.f) : 10.f);
            while (c.boostSparkAcc >= 1.f) {
                c.boostSparkAcc -= 1.f;
                float side = (rng.f01() < 0.5f) ? -0.44f : 0.44f;
                float wx = c.x - fx * 2.25f + rx * side + rng.range(-0.14f, 0.14f);
                float wz = c.z - fz * 2.25f + rz * side + rng.range(-0.14f, 0.14f);
                float svx = -fx * rng.range(6.f, 14.f) + rx * rng.range(-1.8f, 1.8f);
                float svz = -fz * rng.range(6.f, 14.f) + rz * rng.range(-1.8f, 1.8f);
                float svy = rng.range(0.2f, 1.8f);
                uint32_t colHex = c.padBoostTimer > 0.f ? 0x44FFCC
                                : (c.bigNitro ? 0x40F4FF : (c.boosting ? 0x55CCFF : 0xFFB84D));
                spawnParticle(PT_BOOST_MOTE, wx, 0.28f + rng.range(-0.06f, 0.14f), wz,
                              svx, svy, svz, rng.range(0.18f, 0.34f), rng.range(0.12f, 0.22f), colHex);
            }
        } else {
            c.boostSparkAcc = 0.f;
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
        RaceMech::RaceRankEntry entries[NUM_CARS];
        int positions[NUM_CARS]{};
        for (int i = 0; i < NUM_CARS; i++) {
            entries[i] = { i, cars[i].out, cars[i].finished, cars[i].finishTime, cars[i].progress };
        }
        RaceMech::computeRaceRankings(entries, NUM_CARS, positions);
        for (int i = 0; i < NUM_CARS; i++) {
            if (positions[i] > 0) cars[i].position = positions[i];
        }
    }

    // ---------------------------------------------------------------- physics
    void integrate(Car& c, float dt, bool attract, const RaceMech::DriftStepOutput& driftOut) {
        const float halfW = track.def->halfWidth;
        bool off = fabsf(c.lat) > halfW - 0.15f;
        if (off != c.offTrack) {
            c.offTrack = off;
            if (!c.ai && off) events |= EV_OFFTRACK;
        }
        // Smooth curb/shoulder grip transition (no sudden snap when riding road edges)
        const float surfaceGrip = RaceMech::computeSurfaceGrip(track.def->gripMul, fabsf(c.lat), halfW, handling);

        // --- steering rack & yaw rate (instant press, asymmetric cross-over, speed-decayed yaw) ---
        const float sens = c.ai ? 1.0f : steerSensitivity.load();
        const RaceMech::SteerYawResult steerRes = RaceMech::stepSteerAndYaw(
                c.steer, c.yawRate, c.steerInput, c.speed, surfaceGrip, sens,
                c.drift, driftOut, dt, handling);
        c.steer = steerRes.steer;
        c.yawRate = steerRes.yawRate;
        c.wheelSteer = steerRes.wheelSteerAngle;

        // --- drivetrain (punchy launch/mid torque, decisive brake, reverse gear, explosive boost) ---
        const CarSpec& sp = CAR_SPECS[c.spec];
        const bool hasMini = c.drift.miniBoostTimer > 0.f;
        const bool hasPad = c.padBoostTimer > 0.f;
        const bool hasLaunch = c.launchBoostTimer > 0.f;
        c.prevSpeed = c.speed;
        c.speed = RaceMech::stepLongitudinalSpeed(
                c.speed, c.throttle, c.brake, int(sp.drive),
                sp.power, sp.topSpeed, sp.brakeG, sp.boostMul,
                c.pace, surfaceGrip,
                c.boosting, c.bigNitro, c.boostSurgeTimer,
                hasMini, hasPad, driftOut.dragPenalty, dt, handling, hasLaunch);

        // --- arcade lateral grip & world velocity ---
        float vLat = c.vx * cosf(c.heading) - c.vz * sinf(c.heading);
        vLat = RaceMech::stepLateralVelocity(vLat, c.speed, surfaceGrip * sp.grip, c.drift, driftOut, dt, handling);
        c.heading += c.yawRate * dt;

        const float fx = sinf(c.heading), fz = cosf(c.heading);
        const float lx = cosf(c.heading), lz = -sinf(c.heading);
        c.vx = fx * c.speed + lx * vLat;
        c.vz = fz * c.speed + lz * vLat;
        c.x += c.vx * dt;
        c.z += c.vz * dt;

        const float slipAngle = atan2f(vLat, fabsf(c.speed) + 1.5f);
        c.slip = clampf(std::max(fabsf(slipAngle) * 2.8f, c.drift.intensity), 0.f, 1.f);

        // --- project onto track & arcade wall collision (no bounce-fly, no wall-stick) ---
        track.project(c.x, c.z, c.seg, c.s, c.lat, c.seg);
        const float wallLimit = halfW + 1.55f;
        const SplinePt& segPt = track.pts[c.seg];
        if (!c.ai && !c.finished && !attract) {
            c.wrongWay = RaceMech::stepWrongWay(c.wrongWayTimer, c.heading, segPt.tx, segPt.tz, c.speed, dt);
        } else {
            c.wrongWay = false;
            c.wrongWayTimer = 0.f;
        }
        const RaceMech::WallCollisionResult wall = RaceMech::resolveWallCollision(
                c.x, c.z, c.vx, c.vz, c.speed, c.heading, c.yawRate, c.lat,
                wallLimit, segPt.nx, segPt.nz, segPt.tx, segPt.tz, dt, handling);
        if (wall.hit) {
            c.x = wall.x; c.z = wall.z;
            c.vx = wall.vx; c.vz = wall.vz;
            c.speed = wall.speed;
            c.heading = wall.heading;
            c.yawRate = wall.yawRate;
            c.lat = wall.lat;
            if (wall.hardHit && c.drift.drifting) {
                c.drift.drifting = false;
                c.drift.dir = 0;
                c.drift.duration = 0.f;
            }
            const float sign = c.lat > 0.f ? 1.f : -1.f;
            if (!attract && wall.impactSpeed > 1.8f) {
                float sx = c.x + segPt.nx * sign * 0.95f;
                float sz = c.z + segPt.nz * sign * 0.95f;
                int sparkCount = !c.ai ? (wall.impactSpeed > 6.f ? 18 : 10) : 5;
                spawnWallSparks(sx, 0.45f, sz, segPt.nx * sign, segPt.nz * sign, c.vx, c.vz, sparkCount);
            }
            if (wall.impactSpeed > 2.8f && !c.ai) {
                chaseCam.shake = std::max(chaseCam.shake, clampf(wall.impactSpeed * 0.022f, 0.06f, 0.24f));
                c.crashFlash = clampf(wall.impactSpeed * 0.09f, 0.25f, 0.95f);
                events |= EV_CRASH;
            }
        }

        // --- car-to-car collisions ---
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
                        c.vx += nx * rel * 0.42f; c.vz += nz * rel * 0.42f;
                        o.vx -= nx * rel * 0.42f; o.vz -= nz * rel * 0.42f;
                        c.speed *= 0.98f; o.speed *= 0.98f;
                        if ((&c == &cars[playerIdx] || j == playerIdx) && fabsf(rel) > 2.2f) {
                            spawnWallSparks((c.x + o.x) * 0.5f, 0.5f, (c.z + o.z) * 0.5f, nx, nz, c.vx, c.vz, 9);
                            chaseCam.shake = std::max(chaseCam.shake, clampf(fabsf(rel) * 0.018f, 0.06f, 0.18f));
                            if (!c.ai) events |= EV_CRASH;
                        }
                    }
                }
            }
        }

        // Recompute signed forward speed consistently after car-to-car collisions (preserve wall tangent speed)
        if (!wall.hit) {
            const float nfx = sinf(c.heading), nfz = cosf(c.heading);
            const float projSpeed = c.vx * nfx + c.vz * nfz;
            if (c.speed >= -0.05f && projSpeed < 0.f) {
                c.speed = 0.f;
            } else {
                c.speed = clampf(projSpeed, -handling.maxReverseSpeed, sp.topSpeed * c.pace * handling.maxSpeedMulCap);
            }
        }

        // --- visual chassis suspension sync (smooth curb settle, outward body roll, pitch dive/squat) ---
        const float curbSink = (fabsf(c.lat) > halfW - 0.15f)
                ? -0.015f * clampf((fabsf(c.lat) - (halfW - 0.15f)) / 1.0f, 0.f, 1.f)
                : 0.f;
        const float targetVisY = groundY(c.x, c.z) + curbSink;
        c.visY = lerpf(c.visY, targetVisY, 1.f - expf(-dt * 16.f));

        // Outward roll: +rotZ leans roof toward -X (right) when turning left (+yaw / +steer / +drift.angle)
        const float speedWeight = clampf(fabsf(c.speed) / 16.f, 0.f, 1.f);
        const float targetRoll = clampf(
                (c.yawRate * 0.042f + c.steer * 0.028f + c.drift.angle * 0.16f) * speedWeight,
                -0.16f, 0.16f);
        c.bodyRoll = lerpf(c.bodyRoll, targetRoll, 1.f - expf(-dt * 12.5f));

        const float longAccel = (c.speed - c.prevSpeed) / std::max(dt, 1e-4f);
        const float targetPitch = clampf(-longAccel * 0.0014f, -0.028f, 0.036f);
        c.bodyPitch = lerpf(c.bodyPitch, targetPitch, 1.f - expf(-dt * 10.f));

        // --- gear / rpm for HUD and audio (supports reverse gear 0 = "倒挡") ---
        const CarSpec& gsp = CAR_SPECS[c.spec];
        const float kmh = fabsf(c.speed) * 3.6f;
        const float topKmh = gsp.topSpeed * 3.6f;
        if (c.speed < -0.5f) {
            c.gear = 0;
            c.rpm = clampf(0.18f + 0.65f * (fabsf(c.speed) / handling.maxReverseSpeed), 0.15f, 0.85f);
        } else if (gsp.drive == DRV_EV) {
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
        const float halfW = track.def->halfWidth;
        const float absSpeed = fabsf(c.speed);
        const float steerLook = 7.5f + absSpeed * 0.36f;
        const float brakeLook = 14.f + absSpeed * 0.62f;
        const SplinePt ahead = track.sample(c.s + steerLook);
        const SplinePt farAhead = track.sample(c.s + brakeLook);
        const SplinePt midAhead = track.sample(c.s + (steerLook + brakeLook) * 0.5f);
        const SplinePt behind = track.sample(c.s - 28.f);

        // Peak upcoming curvature across entry & apex so AI slows/drifts BEFORE the hairpin
        const float curvNear = ahead.curvature;
        const float peakCurv = std::max({ fabsf(curvNear), fabsf(midAhead.curvature), fabsf(farAhead.curvature) });
        const float signedPeakCurv = (fabsf(farAhead.curvature) > fabsf(curvNear)) ? farAhead.curvature : curvNear;

        // Racing line: bias toward the inside of upcoming corner (extra inside margin when drifting)
        const float insideBias = c.aiDrifting ? 0.85f : 0.68f;
        const float inside = clampf(-signedPeakCurv * 58.f, -1.f, 1.f) * std::max(1.2f, halfW - 1.8f);
        float targetLat = inside * insideBias + c.lineOffset * (c.aiDrifting ? 0.35f : 0.85f);

        // Avoid cars directly ahead
        bool crowdedAhead = false;
        for (int j = 0; j < NUM_CARS; j++) {
            if (j == (&c - &cars[0]) || cars[j].out) continue;
            Car& o = cars[j];
            float ds = track.sDelta(c.s, o.s);
            if (ds > 0.5f && ds < 15.f && fabsf(o.lat - c.lat) < 2.35f) {
                float side = (c.lat > o.lat) ? 1.f : -1.f;
                if (fabsf(c.lat) > halfW - 2.2f) side = -side;
                targetLat = o.lat + side * 2.5f;
                if (ds < 6.5f) crowdedAhead = true;
            }
        }
        targetLat = clampf(targetLat, -(halfW - 1.3f), halfW - 1.3f);
        c.aiTargetLat = lerpf(c.aiTargetLat, targetLat, 1.f - expf(-dt * 3.8f));

        // Pure pursuit aim at look-ahead point + edge repulsion keep-out
        float tx = ahead.x + ahead.nx * c.aiTargetLat;
        float tz = ahead.z + ahead.nz * c.aiTargetLat;
        float desired = atan2f(tx - c.x, tz - c.z);
        float diff = RaceMech::wrapPi(desired - c.heading);
        float edgePush = 0.f;
        const float edgeSafe = halfW - 1.25f;
        if (fabsf(c.lat) > edgeSafe) {
            const float exc = fabsf(c.lat) - edgeSafe;
            // (nx, nz) = (-tz, tx) is the right normal: lat > 0 is right edge -> push left (+yaw steer)
            edgePush = (c.lat > 0.f ? 1.f : -1.f) * clampf(exc * 0.45f, 0.f, 0.70f);
        }
        c.steerInput = clampf(diff * 2.25f + edgePush, -1.f, 1.f);

        // Corner speed target matched to new high-grip & drift physics
        const float maxLatAccel = ((c.aiDrifting || peakCurv > 0.0125f) ? 38.f : 26.f) * c.skill;
        const float kAbs = peakCurv + 1e-5f;
        float cornerSpeed = sqrtf(maxLatAccel / kAbs);
        cornerSpeed = std::min(cornerSpeed, CAR_SPECS[c.spec].topSpeed * c.pace * 1.04f);
        if (attract) cornerSpeed = 22.f;

        c.throttle = crowdedAhead ? 0.72f : 1.f;
        c.brake = 0.f;
        // Never brake into reverse gear; only brake smoothly when arriving too hot for a hairpin
        if (c.speed > std::max(16.f, cornerSpeed * 1.12f)) {
            c.brake = clampf((c.speed - cornerSpeed) * 0.14f, 0.f, 0.85f);
            c.throttle = 0.f;
        }
        // Recovery safety if AI ever gets bumped near standstill
        if (c.speed < 6.f) {
            c.brake = 0.f;
            c.throttle = 1.f;
        }

        // Hysteretic AI drift: enter on corners, release cleanly on exit to bank mini-boost!
        const bool roomOutside = fabsf(c.lat) < halfW - 0.65f;
        if (attract || c.brake > 0.12f || c.speed < 16.f) {
            c.aiDrifting = false;
        } else if (c.aiDrifting) {
            if (peakCurv < 0.0075f || c.drift.duration > 1.8f || !roomOutside) {
                c.aiDrifting = false;
            }
        } else {
            if (peakCurv > 0.0125f && fabsf(c.steerInput) > 0.18f && c.speed > 20.f && roomOutside) {
                c.aiDrifting = true;
            }
        }
        c.driftInput = c.aiDrifting;

        // AI nitro: probabilistic trigger on corner-exit straights
        if (!attract) {
            if (!c.boosting && RaceMech::shouldAiTriggerBoost(
                    fabsf(behind.curvature), peakCurv, c.speed, c.boostCharge, rng.f01(), dt)) {
                c.boosting = true;
                c.bigNitro = (c.boostCharge >= 0.85f);
                c.nitroLatchTimer = c.bigNitro ? 2.1f : 1.35f;
                c.boostSurgeTimer = c.bigNitro ? 0.36f : 0.22f;
            }
            if (c.boosting) {
                c.nitroLatchTimer = std::max(0.f, c.nitroLatchTimer - dt);
                if (peakCurv > 0.015f || c.boostCharge <= 0.02f || c.nitroLatchTimer <= 0.f) {
                    c.boosting = false;
                    c.bigNitro = false;
                    c.nitroLatchTimer = 0.f;
                }
            }
        }
    }

    // ---------------------------------------------------------------- camera
    void updateCamera(float dt, bool frozen) {
        Car& p = cars[playerIdx];
        float fx = sinf(p.heading), fz = cosf(p.heading);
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
        // Sample road curvature ahead for corner look-ahead framing
        const float upcomingCurv = track.pts.empty()
                ? 0.f
                : (track.sample(p.s + 22.f).curvature * 0.62f + track.sample(p.s + 42.f).curvature * 0.38f);
        const RaceMech::ChaseCameraPose pose = RaceMech::stepChaseCamera(
                chaseCam, p.x, p.visY, p.z, p.heading,
                p.speed, p.steer, p.brake,
                p.drift.angle, p.drift.drifting,
                p.boosting, p.bigNitro, p.boostSurgeTimer,
                p.drift.miniBoostTimer > 0.f, p.padBoostTimer > 0.f || p.launchBoostTimer > 0.f,
                upcomingCurv, dt, frozen);
        camX = pose.camX;
        camY = pose.camY;
        camZ = pose.camZ;
        camYaw = pose.camYaw;
        camPitch = pose.camPitch;
        camFov = pose.camFov;
        camShake = chaseCam.shake;
    }

    // ---------------------------------------------------------------- render
    void render() {
        if (r.W <= 0 || r.H <= 0) return;
        const CarCustom::QualityBudget qBudget = CarCustom::qualityBudget(qualityTier);
        if (appliedAnisoTier != qualityTier && carAsset.ready()) {
            carAsset.setAnisotropy(qBudget.maxAniso);
            appliedAnisoTier = qualityTier;
        }
        if (plateTexDirty && carAsset.ready() && !plateRgba.empty()) {
            carAsset.updatePlateTexture(plateRgba.data(), plateW, plateH);
            plateTexDirty = false;
        }
        if (state == ST_WORKSHOP) {
            renderShowroomScene(true);
            firstFrameRendered.store(true);
            return;
        }
        if (state == ST_MENU) {
            if (qBudget.liveMenuScene || menuLaunching) {
                renderShowroomScene(false);
            } else {
                // Low quality tier uses static menu backdrop; clear fast to dark showroom color
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(0, 0, r.W, r.H);
                glClearColor(0.016f, 0.022f, 0.034f, 1.f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            }
            firstFrameRendered.store(true);
            return;
        }
        float aspect = float(r.W) / float(r.H);
        float shake = clampf(camShake, 0.f, 0.35f);
        float sx = shake > 0.001f ? sinf(time * 58.f) * shake * 0.025f : 0.f;
        float sy = shake > 0.001f ? cosf(time * 49.f) * shake * 0.022f : 0.f;
        float cy = camY + sy;
        float fwdX = sinf(camYaw), fwdZ = cosf(camYaw);
        float pitch = camPitch;
        float tgtX = camX + fwdX * 10.f + sx;
        float tgtZ = camZ + fwdZ * 10.f;
        float tgtY = cy + sinf(pitch) * 10.f;

        // vibrant dusk-to-night sky / light palette (QQ-Speed bright neon night)
        float dusk = 0.5f - 0.5f * cosf(envTime * 2.f * PI);
        Color skyTop = colMix(col(0x182658), col(0x111A44), dusk);
        Color skyMidC = colMix(col(0x463488), col(0x2D2C72), dusk);
        Color skyHor = colMix(col(0xFF7B88), col(0xD85CA8), dusk);
        Color fogC = colMix(col(0x28264E), col(0x20244A), dusk);
        r.sunDir[0] = lerpf(0.44f, 0.32f, dusk);
        r.sunDir[1] = lerpf(0.36f, 0.32f, dusk);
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
        // ---- animated boost-pad chevrons & pooled skids / particles ----
        buildBoostPadFx(r.fxMesh);
        buildSkidMarks(r.alphaFxMesh);
        buildParticles(r.alphaFxMesh, r.fxMesh, rx, ry, rz, ux, uy, uz);

        // ---- cars & dynamic speed/light effects (zero per-frame heap allocations) ----
        const float detailDist2 = qBudget.detailedCarDist * qBudget.detailedCarDist;
        struct CarDraw {
            Mat4 root;
            CarCustom::Config cfg;
            float wheelSpin;
            float wheelSteer;
            bool isPlayer;
            float distance;
        };
        CarDraw detailedCars[NUM_CARS];
        int detailedCount = 0;
        for (int i = 0; i < NUM_CARS; i++) {
            Car& c = cars[i];
            if (c.out) continue;
            if (state == ST_MENU && i != playerIdx && i > 2) continue;
            float y = c.visY;
            float visYaw = c.heading + c.drift.angle;
            Mat4 bodyOrient = Mat4::mul(Mat4::rotY(visYaw), Mat4::mul(Mat4::rotZ(c.bodyRoll), Mat4::rotX(c.bodyPitch)));
            Mat4 root = Mat4::mul(Mat4::translate(c.x, y, c.z), bodyOrient);
            float dx = c.x - camX, dz = c.z - camZ;
            float distance = dx * dx + dz * dz;
            const bool isPl = (i == playerIdx);
            bool useDetailed = carAsset.ready() && (isPl || distance < detailDist2);

            CarCustom::Config drawCfg{};
            if (isPl) {
                drawCfg = playerCustom;
            } else {
                // Mix all 5 realistic vehicles (SU7, Lynk 08, Ferrari 458, Model 3, Model Y) across AI rivals!
                int slot = (i + playerCustom.bodyModel) % CarCustom::BODY_COUNT;
                if (carAsset.hasModel(slot)) {
                    drawCfg.bodyModel = slot;
                } else {
                    drawCfg.bodyModel = CarCustom::BODY_SU7;
                }
                drawCfg.paintRgb = CAR_SPECS[c.spec].paint;
            }

            if (useDetailed) {
                detailedCars[detailedCount++] = { root, drawCfg, c.wheelSpin, c.wheelSteer, isPl, distance };
            } else {
                buildCarMesh(r.mesh, root, c.paint, c.accent, c.style, true);
            }

            // Soft translucent ground shadow ellipse flat on the road (controlled by quality tier)
            if (qBudget.enableShadows) {
                Mat4 shadowRoot = Mat4::mul(Mat4::translate(c.x, y, c.z), Mat4::rotY(visYaw));
                buildCarShadow(r.alphaFxMesh, shadowRoot);
            }

            const CarAsset::ModelKind kind = useDetailed ? carAsset.resolvedKind(drawCfg.bodyModel) : CarAsset::ModelKind::None;
            if (isPl && playerCustom.underglowColor > 0) {
                buildUnderglow(r.fxMesh, root, CarCustom::underglowRgb(playerCustom.underglowColor), time);
            }
            // Drift rear-wheel neon charge arcs for clear visual drift feedback
            if (c.drift.drifting && c.speed > 10.f) {
                buildDriftGlow(r.fxMesh, root, c.drift.intensity, c.drift.duration, time);
            }
            // Nitro / mini-boost / boost-pad flames (bigger & brighter on full-tank big nitro!)
            const bool hasMini = c.drift.miniBoostTimer > 0.f;
            const bool hasPad = c.padBoostTimer > 0.f;
            if (c.boosting || hasMini || hasPad) {
                const int exIdx = isPl ? playerCustom.exhaustColor : CarCustom::EXHAUST_BLUE;
                CarCustom::ExhaustPalette pal = CarCustom::exhaustPalette(exIdx);
                float flameScale = 1.0f;
                if (c.boosting) {
                    flameScale = c.bigNitro ? 1.50f : 1.18f;
                } else if (hasPad) {
                    flameScale = 1.10f;
                    pal = { 0x18F2C4, 0xE6FFF8, 0x44FFCC };
                } else {
                    flameScale = 0.88f;
                    if (!isPl || playerCustom.exhaustColor == CarCustom::EXHAUST_BLUE) {
                        pal = { 0xFF8C24, 0xFFF4CC, 0x38E8FF };
                    }
                }
                buildNitroFlame(r.fxMesh, root, c.speed, time, i, kind, pal, flameScale);
            }
            if (c.brake > 0.1f) {
                buildBrakeGlow(r.fxMesh, root, c.brake, kind);
            }
            // Soft camera-facing headlight & taillight halo billboards on nearby detailed cars in race mode
            if (useDetailed && distance < 52.f * 52.f) {
                buildLampGlowBillboards(r.fxMesh, root, drawCfg.bodyModel, rx, ry, rz, ux, uy, uz, false, 0.72f);
            }
        }
        if (staticMeshDirty) {
            r.uploadStaticMesh(staticMesh);
            staticMeshDirty = false;
        }
        r.uploadMesh();
        r.beginScenePass(qBudget.aaMode);
        r.drawWorld(staticVertCount, Mat4::identity());
        for (int i = 0; i < detailedCount; i++) {
            carAsset.draw(r, detailedCars[i].root, detailedCars[i].cfg, detailedCars[i].wheelSpin,
                          detailedCars[i].isPlayer, false, nullptr, false, qBudget.reflectionQuality,
                          false, 1.f, -100.f, 1.f, 1.f, detailedCars[i].wheelSteer);
        }
        r.drawAlphaFx();
        std::sort(detailedCars, detailedCars + detailedCount, [](const CarDraw& a, const CarDraw& b) { return a.distance > b.distance; });
        for (int i = 0; i < detailedCount; i++) {
            carAsset.draw(r, detailedCars[i].root, detailedCars[i].cfg, detailedCars[i].wheelSpin,
                          detailedCars[i].isPlayer, true, nullptr, false, qBudget.reflectionQuality,
                          false, 1.f, -100.f, 1.f, 1.f, detailedCars[i].wheelSteer);
        }
        r.drawFx();
        r.resolveAaPass(qBudget.aaMode);

        // ---- peripheral radial speed streaks at high speed / nitro / pad / mini-boost ----
        if (state == ST_PLAYING) {
            drawSpeedLines(cars[playerIdx]);
        }
        // ---- HUD overlay drawn by the native side (countdown popups etc.) ----
        if (state == ST_PAUSED || state == ST_RESULT) {
            r.ui.rect(0, 0, float(r.W), float(r.H), { 0.02f, 0.02f, 0.03f, 0.55f });
        }
        drawPopups();
        r.drawUi();
        firstFrameRendered.store(true);
    }

    // ---------------------------------------------------------------- unified 3D tuning shop (Menu + Workshop)
    void renderShowroomScene(bool inWorkshop) {
        if (playerCustom.bodyModel == CarCustom::BODY_FERRARI458 && assetMgr) {
            carAsset.ensureFerrariPreview(assetMgr);
        }

        const CarCustom::QualityBudget qBudget = CarCustom::qualityBudget(qualityTier);
        const CarCustom::WorkshopQuality wsQual = CarCustom::workshopQuality(qualityTier);
        if (showroomBuiltQuality != qualityTier) {
            MeshBatch srOpaque, srFloor, srMirror;
            Workshop::buildShowroomOpaque(srOpaque, wsQual.detailedShowroom);
            Workshop::buildShowroomFloorAndDeck(srFloor, wsQual.detailedShowroom);
            Workshop::buildShowroomMirrorProps(srMirror, wsQual.detailedShowroom);
            r.uploadShowroomMeshes(srOpaque, srFloor, srMirror);
            showroomBuiltQuality = qualityTier;
        }

        const float aspect = float(r.W) / float(r.H);
        const float fov = clampf(wsFov, 36.f, 64.f);
        const float dist = wsDist;
        const float tgtX = wsTgtX, tgtY = wsTgtY, tgtZ = wsTgtZ;
        const float cp = cosf(wsPitch), sp = sinf(wsPitch);
        const float ex = tgtX + sinf(wsYaw) * cp * dist;
        const float ey = tgtY + sp * dist + Workshop::CAM_Y_BIAS;
        const float ez = tgtZ + cosf(wsYaw) * cp * dist;

        r.sunDir[0] = 0.46f; r.sunDir[1] = 0.80f; r.sunDir[2] = 0.44f;
        r.skyZenith = col(0x0A0E16);
        r.skyMid = col(0x121924);
        r.skyHorizon = col(0x1C2838);
        r.fogColor = col(0x0B1018);
        r.fogStart = 35.f;
        r.fogEnd = 90.f;
        r.skyTime = time;

        Mat4 proj = Mat4::perspective(fov, aspect, 0.25f, 44.f);
        // Smooth off-axis horizontal shift: frames car in left ~60% showcase on menu, centered in workshop/launch
        proj.m[8] = wsProjShiftX;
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
        // Subtle damped suspension settle bounce when swapping customization parts in workshop
        float bounceY = 0.f;
        if (wsSwapBounce > 0.001f) {
            bounceY = -0.024f * sinf(wsSwapBounce * PI * 2.5f) * wsSwapBounce;
        }
        const Mat4 carRoot = fabsf(bounceY) > 1e-5f ? Mat4::translate(0.f, bounceY, 0.f) : Mat4::identity();
        const Mat4 mirrorRoot = Mat4::mul(Workshop::mirrorMatrix(Workshop::FLOOR_Y), carRoot);
        const CarAsset::ModelKind kind = carAsset.resolvedKind(playerCustom.bodyModel);
        const bool lightsActive = inWorkshop ? wsInteract.lightsOn : true;
        const bool showLaunchFlame = (!inWorkshop && menuLaunching && menuLaunchT > 0.15f);

        if (!carAsset.ready()) {
            buildCarMesh(r.mesh, carRoot, col(playerCustom.paintRgb), col(0xE8ECEF), 0, lightsActive);
        }

        Workshop::buildWorkshopContactShadow(r.alphaFxMesh, Mat4::identity(), playerCustom.bodyModel);

        // Real car additive FX (underglow, camera-facing billboard lamp halos & beams, exhaust, swap flash)
        if (playerCustom.underglowColor > 0) {
            buildUnderglow(r.fxMesh, carRoot, CarCustom::underglowRgb(playerCustom.underglowColor), time);
        }
        if (lightsActive) {
            float glowStrength = menuLaunching ? (1.0f + menuLaunchT * 0.65f) : 1.0f;
            buildLampGlowBillboards(r.fxMesh, carRoot, playerCustom.bodyModel, rx, ry, rz, ux, uy, uz, true, glowStrength);
        }
        if (wsShowExhaust || showLaunchFlame) {
            buildNitroFlame(r.fxMesh, carRoot, 48.f, time, 0, kind, CarCustom::exhaustPalette(playerCustom.exhaustColor),
                            showLaunchFlame ? 1.40f : 1.25f);
        }
        if (inWorkshop && wsSwapFlash > 0.f) {
            Workshop::buildSwapFlashFx(r.fxMesh, playerCustom.bodyModel, wsSwapTab, wsSwapFlash);
        }

        // Mirrored car additive FX for Pass 1 planar floor reflection
        if (wsQual.enablePlanarReflection) {
            if (playerCustom.underglowColor > 0) {
                buildUnderglow(r.mirrorFxMesh, mirrorRoot, CarCustom::underglowRgb(playerCustom.underglowColor), time);
            }
            if (lightsActive) {
                buildLampGlowBillboards(r.mirrorFxMesh, mirrorRoot, playerCustom.bodyModel, rx, -ry, rz, ux, -uy, uz, true, 0.90f);
            }
            if (wsShowExhaust || showLaunchFlame) {
                buildNitroFlame(r.mirrorFxMesh, mirrorRoot, 48.f, time, 0, kind, CarCustom::exhaustPalette(playerCustom.exhaustColor), 1.25f);
            }
            for (size_t i = 9; i < r.mirrorFxMesh.v.size(); i += 10) {
                r.mirrorFxMesh.v[i] *= 0.55f;
            }
        }

        r.uploadMesh();

        // ---- Bind FXAA offscreen FBO (home/workshop single-car close-up upgrades Medium -> High FXAA+sharpen) ----
        const int srAaMode = (qualityTier >= CarCustom::QUALITY_MEDIUM) ? 2 : qBudget.aaMode;
        r.beginScenePass(srAaMode);

        // ---- Pass 0: Clear enclosed dark tuning-shop framebuffer ----
        r.beginShowroomFrame();

        // ---- Pass 1: Planar Mirror Reflection (Medium & High tiers) ----
        if (wsQual.enablePlanarReflection) {
            glFrontFace(GL_CW);
            r.drawShowroomVbo(r.showroomMirrorVbo, r.showroomMirrorCount, Mat4::identity(),
                              false, wsQual.floorAlphaMin, wsQual.floorAlphaMax, wsQual.deckAlpha,
                              -1.f, Workshop::FLOOR_Y, wsQual.reflectQuality);
            if (carAsset.ready()) {
                const bool panelsAnimating = (wsInteract.doorAnim > 1e-4f ||
                                              wsInteract.hoodAnim > 1e-4f ||
                                              wsInteract.trunkAnim > 1e-4f);
                const bool mirrorHighPoly = wsQual.mirrorUseHighPoly || panelsAnimating;
                carAsset.draw(r, mirrorRoot, playerCustom, 0.f, true, false, &wsInteract,
                              mirrorHighPoly, wsQual.reflectQuality, true, -1.f, Workshop::FLOOR_Y,
                              wsSpoilerPop, wsWheelPop);
                carAsset.draw(r, mirrorRoot, playerCustom, 0.f, true, true, &wsInteract,
                              mirrorHighPoly, wsQual.reflectQuality, true, -1.f, Workshop::FLOOR_Y,
                              wsSpoilerPop, wsWheelPop);
            } else {
                r.drawDynamicMeshOnly(mirrorRoot);
            }
            r.drawMirrorFx();
            glFrontFace(GL_CCW);
            glClear(GL_DEPTH_BUFFER_BIT);
        }

        // ---- Pass 2: Semi-transparent polished tuning-bay floor (with safety lines & oil sheen) + turntable ----
        r.drawShowroomVbo(r.showroomFloorVbo, r.showroomFloorCount, Mat4::identity(),
                          wsQual.enablePlanarReflection,
                          wsQual.floorAlphaMin, wsQual.floorAlphaMax, wsQual.deckAlpha,
                          1.f, Workshop::FLOOR_Y, wsQual.reflectQuality);

        // ---- Pass 3: Opaque 360-deg tuning shop (lift, tools, wheel rack, tires, spoiler rack, neon sign, ducts, fan) ----
        r.drawShowroomVbo(r.showroomOpaqueVbo, r.showroomOpaqueCount, Mat4::identity(),
                          false, wsQual.floorAlphaMin, wsQual.floorAlphaMax, wsQual.deckAlpha,
                          1.f, Workshop::FLOOR_Y, wsQual.reflectQuality);

        // ---- Pass 4: Grounded soft chassis AO & 4 per-tire contact shadows on turntable deck ----
        r.drawAlphaFx();

        // ---- Pass 5 & 6: Real vehicle opaque + glass passes with multi-spotlight PBR ----
        if (carAsset.ready()) {
            carAsset.draw(r, carRoot, playerCustom, 0.f, true, false, &wsInteract,
                          true, wsQual.reflectQuality, true, 1.f, Workshop::FLOOR_Y,
                          wsSpoilerPop, wsWheelPop);
            carAsset.draw(r, carRoot, playerCustom, 0.f, true, true, &wsInteract,
                          true, wsQual.reflectQuality, true, 1.f, Workshop::FLOOR_Y,
                          wsSpoilerPop, wsWheelPop);
        } else {
            r.drawDynamicMeshOnly(carRoot);
        }

        // ---- Pass 7: Real additive showroom FX (underglow, billboard lamp halos, beams, exhaust, swap flash) ----
        r.drawFx();

        // ---- Resolve FXAA onto default framebuffer 0 ----
        r.resolveAaPass(srAaMode);

        // Restore race fog defaults for when user exits workshop
        r.fogStart = 125.f;
        r.fogEnd = 460.f;
    }

    // Soft radial feathered camera-facing billboard disc (bright center -> alpha 0 perimeter, zero boxy edges).
    static void addGlowBillboard(MeshBatch& fx, const float center[3],
                                 float rx, float ry, float rz, float ux, float uy, float uz,
                                 float radX, float radY, Color cCenter, int segs = 12) {
        const Color cEdge = { cCenter.r, cCenter.g, cCenter.b, 0.f };
        for (int s = 0; s < segs; s++) {
            float a0 = 2.f * PI * float(s) / float(segs);
            float a1 = 2.f * PI * float(s + 1) / float(segs);
            float ca0 = cosf(a0) * radX, sa0 = sinf(a0) * radY;
            float ca1 = cosf(a1) * radX, sa1 = sinf(a1) * radY;
            float P0[3] = {
                center[0] + rx * ca0 + ux * sa0,
                center[1] + ry * ca0 + uy * sa0,
                center[2] + rz * ca0 + uz * sa0
            };
            float P1[3] = {
                center[0] + rx * ca1 + ux * sa1,
                center[1] + ry * ca1 + uy * sa1,
                center[2] + rz * ca1 + uz * sa1
            };
            fx.vert(center[0], center[1], center[2], 0.f, 1.f, 0.f, cCenter);
            fx.vert(P0[0], P0[1], P0[2], 0.f, 1.f, 0.f, cEdge);
            fx.vert(P1[0], P1[1], P1[2], 0.f, 1.f, 0.f, cEdge);
        }
    }

    // Camera-facing soft billboard lamp halos (headlights + taillights tailored per vehicle)
    // plus optional volumetric headlight beams & ground light pools in the tuning shop.
    static void buildLampGlowBillboards(MeshBatch& fx, const Mat4& root, int bodyModel,
                                        float rx, float ry, float rz, float ux, float uy, float uz,
                                        bool includeBeamsAndPools, float strength) {
        const CarCustom::VehicleInteract inter = CarCustom::vehicleInteract(bodyModel);
        const float st = clampf(strength, 0.2f, 2.0f);
        const Color headCore = col(0xF6FBFF, 0.56f * st);
        const Color headHalo = col(0x88E2FF, 0.22f * st);
        const Color tailCore = col(0xFF2828, 0.52f * st);
        const Color tailHalo = col(0xFF1422, 0.20f * st);
        const Color beamCol = col(0xC6ECFF, 0.09f * st);
        const Color poolCol = col(0xDCEFFF, 0.14f * st);
        const Color poolOuter = col(0x70D4FF, 0.06f * st);

        for (int s = 0; s < 2; s++) {
            const float lx = inter.headlightPos[s][0];
            const float ly = inter.headlightPos[s][1];
            const float lz = inter.headlightPos[s][2];
            float hc[3];
            transformPoint(root, lx, ly, lz + 0.055f, hc);
            // Dual-layer radial soft billboard bloom for headlights (crisp white core + wide icy halo)
            addGlowBillboard(fx, hc, rx, ry, rz, ux, uy, uz, 0.16f, 0.11f, headCore, 12);
            addGlowBillboard(fx, hc, rx, ry, rz, ux, uy, uz, 0.42f, 0.28f, headHalo, 14);

            // Rear taillight soft billboard glow
            const float tx = inter.taillightPos[s][0];
            const float ty = inter.taillightPos[s][1];
            const float tz = inter.taillightPos[s][2];
            float tc[3];
            transformPoint(root, tx, ty, tz - 0.045f, tc);
            const float trX = inter.fullWidthTaillight ? 0.22f : 0.15f;
            const float trY = inter.fullWidthTaillight ? 0.10f : 0.14f;
            addGlowBillboard(fx, tc, rx, ry, rz, ux, uy, uz, trX, trY, tailCore, 12);
            addGlowBillboard(fx, tc, rx, ry, rz, ux, uy, uz, trX * 2.1f, trY * 2.0f, tailHalo, 14);

            if (!includeBeamsAndPools) continue;

            // Soft feathered volumetric headlight beam projecting forward & downward
            const float zFar = lz + 4.0f;
            const float xSpread = 0.76f;
            float B0[3], B1[3], B2[3], B3[3];
            transformPoint(root, lx - 0.08f, ly, lz + 0.05f, B0);
            transformPoint(root, lx + 0.08f, ly, lz + 0.05f, B1);
            transformPoint(root, lx + xSpread, 0.03f, zFar, B2);
            transformPoint(root, lx - xSpread, 0.03f, zFar, B3);
            const Color beamZero = { beamCol.r, beamCol.g, beamCol.b, 0.f };
            fx.vert(B0[0], B0[1], B0[2], 0.f, 1.f, 0.f, beamCol);
            fx.vert(B1[0], B1[1], B1[2], 0.f, 1.f, 0.f, beamCol);
            fx.vert(B2[0], B2[1], B2[2], 0.f, 1.f, 0.f, beamZero);
            fx.vert(B0[0], B0[1], B0[2], 0.f, 1.f, 0.f, beamCol);
            fx.vert(B2[0], B2[1], B2[2], 0.f, 1.f, 0.f, beamZero);
            fx.vert(B3[0], B3[1], B3[2], 0.f, 1.f, 0.f, beamZero);

            // Feathered ground light pool on turntable & shop floor
            float G0[3], G1[3], G2[3], G3[3];
            transformPoint(root, lx - 0.24f, 0.012f, lz + 0.30f, G0);
            transformPoint(root, lx + 0.24f, 0.012f, lz + 0.30f, G1);
            transformPoint(root, lx + 0.88f, 0.012f, zFar + 0.35f, G2);
            transformPoint(root, lx - 0.88f, 0.012f, zFar + 0.35f, G3);
            const Color poolZero = { poolCol.r, poolCol.g, poolCol.b, 0.f };
            fx.vert(G0[0], G0[1], G0[2], 0.f, 1.f, 0.f, poolCol);
            fx.vert(G1[0], G1[1], G1[2], 0.f, 1.f, 0.f, poolCol);
            fx.vert(G2[0], G2[1], G2[2], 0.f, 1.f, 0.f, poolZero);
            fx.vert(G0[0], G0[1], G0[2], 0.f, 1.f, 0.f, poolCol);
            fx.vert(G2[0], G2[1], G2[2], 0.f, 1.f, 0.f, poolZero);
            fx.vert(G3[0], G3[1], G3[2], 0.f, 1.f, 0.f, poolZero);

            transformPoint(root, lx - 0.42f, 0.010f, lz + 0.18f, G0);
            transformPoint(root, lx + 0.42f, 0.010f, lz + 0.18f, G1);
            transformPoint(root, lx + 1.32f, 0.010f, zFar + 0.95f, G2);
            transformPoint(root, lx - 1.32f, 0.010f, zFar + 0.95f, G3);
            const Color outerZero = { poolOuter.r, poolOuter.g, poolOuter.b, 0.f };
            fx.vert(G0[0], G0[1], G0[2], 0.f, 1.f, 0.f, poolOuter);
            fx.vert(G1[0], G1[1], G1[2], 0.f, 1.f, 0.f, poolOuter);
            fx.vert(G2[0], G2[1], G2[2], 0.f, 1.f, 0.f, outerZero);
            fx.vert(G0[0], G0[1], G0[2], 0.f, 1.f, 0.f, poolOuter);
            fx.vert(G2[0], G2[1], G2[2], 0.f, 1.f, 0.f, outerZero);
            fx.vert(G3[0], G3[1], G3[2], 0.f, 1.f, 0.f, outerZero);
        }

        // Full-width center ribbon soft red glow for SU7 Star-Ring & Lynk & Co 08 light bar
        if (inter.fullWidthTaillight) {
            float mid[3];
            transformPoint(root, 0.f, inter.taillightPos[0][1], inter.taillightPos[0][2] - 0.045f, mid);
            addGlowBillboard(fx, mid, rx, ry, rz, ux, uy, uz, 0.52f, 0.11f, col(0xFF1E28, 0.24f * st), 12);
        }
    }

    static inline void transformPoint(const Mat4& m, float lx, float ly, float lz, float out[3]) {
        out[0] = m.m[0] * lx + m.m[4] * ly + m.m[8] * lz + m.m[12];
        out[1] = m.m[1] * lx + m.m[5] * ly + m.m[9] * lz + m.m[13];
        out[2] = m.m[2] * lx + m.m[6] * ly + m.m[10] * lz + m.m[14];
    }

    // Soft feathered 2-layer grounded contact shadow under each race car (dark core -> zero-alpha penumbra).
    static void buildCarShadow(MeshBatch& alphaFx, const Mat4& root) {
        const int segs = 14;
        const float yOuter = 0.017f;
        const float yInner = 0.021f;
        const Color outerCenter = { 0.008f, 0.012f, 0.024f, 0.42f };
        const Color innerCenter = { 0.006f, 0.010f, 0.020f, 0.68f };
        const Color edgeZero    = { 0.008f, 0.012f, 0.024f, 0.00f };
        float centerOut[3], centerIn[3];
        transformPoint(root, 0.f, yOuter, 0.f, centerOut);
        transformPoint(root, 0.f, yInner, 0.f, centerIn);
        for (int s = 0; s < segs; s++) {
            float a0 = 2.f * PI * float(s) / float(segs);
            float a1 = 2.f * PI * float(s + 1) / float(segs);
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);
            float o0[3], o1[3], i0[3], i1[3];
            transformPoint(root, c0 * 1.38f, yOuter, s0 * 2.66f, o0);
            transformPoint(root, c1 * 1.38f, yOuter, s1 * 2.66f, o1);
            alphaFx.vert(centerOut[0], centerOut[1], centerOut[2], 0.f, 1.f, 0.f, outerCenter);
            alphaFx.vert(o0[0], o0[1], o0[2], 0.f, 1.f, 0.f, edgeZero);
            alphaFx.vert(o1[0], o1[1], o1[2], 0.f, 1.f, 0.f, edgeZero);

            transformPoint(root, c0 * 1.02f, yInner, s0 * 2.18f, i0);
            transformPoint(root, c1 * 1.02f, yInner, s1 * 2.18f, i1);
            alphaFx.vert(centerIn[0], centerIn[1], centerIn[2], 0.f, 1.f, 0.f, innerCenter);
            alphaFx.vert(i0[0], i0[1], i0[2], 0.f, 1.f, 0.f, edgeZero);
            alphaFx.vert(i1[0], i1[1], i1[2], 0.f, 1.f, 0.f, edgeZero);
        }
    }

    // Glowing rear-tire drift charge flare so drift state has unmistakable visual feedback.
    static void buildDriftGlow(MeshBatch& fx, const Mat4& root, float intensity, float duration, float t) {
        const float k = clampf(intensity, 0.2f, 1.f);
        const bool charged = duration >= 0.45f;
        const float pulse = 0.80f + 0.20f * sinf(t * 28.f);
        const Color glowCol = charged ? col(0xFF44D8, 0.52f * k * pulse) : col(0x38D8FF, 0.44f * k * pulse);
        for (int side = -1; side <= 1; side += 2) {
            float cx = float(side) * 0.82f;
            float P[4][3];
            transformPoint(root, cx - 0.22f, 0.045f, -1.72f, P[0]);
            transformPoint(root, cx + 0.22f, 0.045f, -1.72f, P[1]);
            transformPoint(root, cx + 0.22f, 0.045f, -1.05f, P[2]);
            transformPoint(root, cx - 0.22f, 0.045f, -1.05f, P[3]);
            fx.quad3(P[0], P[1], P[2], P[3], glowCol);
        }
    }

    // Animated scrolling neon chevrons on every track boost pad.
    void buildBoostPadFx(MeshBatch& fx) const {
        if (boostPads.empty()) return;
        const float scroll = fmodf(time * 2.8f, 1.f);
        for (const auto& pad : boostPads) {
            // Distance-cull far pads for performance
            float dx = pad.x - camX, dz = pad.z - camZ;
            if (dx * dx + dz * dz > 260.f * 260.f) continue;
            const float hw = pad.halfWidth * 0.78f;
            const int chevrons = 4;
            const float step = pad.length / float(chevrons);
            for (int c = 0; c < chevrons; c++) {
                float u = (float(c) + scroll) / float(chevrons);
                if (u > 1.f) u -= 1.f;
                float sPos = track.wrap(pad.sStart + u * pad.length);
                SplinePt p0 = track.sample(sPos);
                SplinePt pTip = track.sample(sPos + 1.85f);
                SplinePt pBack = track.sample(sPos - 0.75f);
                float fade = sinf(u * PI);
                Color chevCol = colMix(col(0x00F5D4, 0.88f * fade), col(0xFFE84D, 0.92f * fade), u);
                const float y = 0.032f;
                // Left wing of '>' chevron
                float L0[3] = { p0.x + p0.nx * (pad.latCenter - hw), y, p0.z + p0.nz * (pad.latCenter - hw) };
                float L1[3] = { pTip.x + pTip.nx * pad.latCenter, y, pTip.z + pTip.nz * pad.latCenter };
                float L2[3] = { p0.x + p0.nx * pad.latCenter, y, p0.z + p0.nz * pad.latCenter };
                float L3[3] = { pBack.x + pBack.nx * (pad.latCenter - hw), y, pBack.z + pBack.nz * (pad.latCenter - hw) };
                fx.quad3(L0, L1, L2, L3, chevCol);
                // Right wing of '>' chevron
                float R0[3] = { p0.x + p0.nx * (pad.latCenter + hw), y, p0.z + p0.nz * (pad.latCenter + hw) };
                float R1[3] = { pBack.x + pBack.nx * (pad.latCenter + hw), y, pBack.z + pBack.nz * (pad.latCenter + hw) };
                fx.quad3(R0, L1, L2, R1, chevCol);
            }
            (void)step;
        }
    }

    // Pooled translucent ground skid marks laid behind drifting rear tires.
    void buildSkidMarks(MeshBatch& alphaFx) const {
        for (const auto& sk : skids) {
            if (!sk.alive) continue;
            float fade = 1.f - clampf(sk.age / sk.life, 0.f, 1.f);
            Color c = { 0.05f, 0.06f, 0.09f, 0.42f * fade };
            const float w = 0.14f;
            const float y = 0.022f;
            float P0[3] = { sk.x0 - sk.nx * w, y, sk.z0 - sk.nz * w };
            float P1[3] = { sk.x0 + sk.nx * w, y, sk.z0 + sk.nz * w };
            float P2[3] = { sk.x1 + sk.nx * w, y, sk.z1 + sk.nz * w };
            float P3[3] = { sk.x1 - sk.nx * w, y, sk.z1 - sk.nz * w };
            alphaFx.quad3(P0, P1, P2, P3, c);
        }
    }

    // Pooled camera-facing smoke puffs (alpha) and wall/boost sparks (additive).
    void buildParticles(MeshBatch& alphaFx, MeshBatch& addFx,
                        float rx, float ry, float rz,
                        float ux, float uy, float uz) const {
        for (const auto& p : particles) {
            if (!p.alive) continue;
            float k = clampf(p.age / std::max(0.01f, p.life), 0.f, 1.f);
            if (p.kind == PT_SMOKE) {
                float sz = p.size * (0.65f + 1.35f * k);
                float a = (1.f - k) * (1.f - k) * 0.48f;
                Color c = col(p.rgb, a);
                float P0[3] = { p.x - rx * sz - ux * sz, p.y - ry * sz - uy * sz, p.z - rz * sz - uz * sz };
                float P1[3] = { p.x + rx * sz - ux * sz, p.y + ry * sz - uy * sz, p.z + rz * sz - uz * sz };
                float P2[3] = { p.x + rx * sz + ux * sz, p.y + ry * sz + uy * sz, p.z + rz * sz + uz * sz };
                float P3[3] = { p.x - rx * sz + ux * sz, p.y - ry * sz + uy * sz, p.z - rz * sz + uz * sz };
                alphaFx.quad3(P0, P1, P2, P3, c);
            } else {
                // Velocity-stretched additive spark streak (wall sparks & boost motes)
                float a = (1.f - k) * 0.92f;
                Color c = col(p.rgb, a);
                float w = p.size * (1.f - 0.55f * k) * 0.45f;
                float trail = (p.kind == PT_SPARK) ? 0.055f : 0.040f;
                float tx = p.x - p.vx * trail, ty = p.y - p.vy * trail, tz = p.z - p.vz * trail;
                float P0[3] = { p.x - rx * w, p.y - ry * w, p.z - rz * w };
                float P1[3] = { p.x + rx * w, p.y + ry * w, p.z + rz * w };
                float P2[3] = { tx + rx * w * 0.4f, ty + ry * w * 0.4f, tz + rz * w * 0.4f };
                float P3[3] = { tx - rx * w * 0.4f, ty - ry * w * 0.4f, tz - rz * w * 0.4f };
                addFx.quad3(P0, P1, P2, P3, c);
            }
        }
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

    // Flickering dual nitro exhaust cones + glow fins (supports custom exhaust flame color, model nozzles & scale).
    static void buildNitroFlame(MeshBatch& fx, const Mat4& root, float speed, float t, int carIdx,
                                CarAsset::ModelKind kind, CarCustom::ExhaustPalette pal,
                                float flameScale = 1.0f) {
        const float speedK = clampf(speed / 72.f, 0.f, 1.f);
        float nozzleX = 0.46f, nozzleY = 0.26f, nozzleZ = -2.24f;
        if (kind == CarAsset::ModelKind::XiaomiSU7) {
            const auto m = CarCustom::vehicleMounts(CarCustom::BODY_SU7);
            nozzleX = m.exhaustX; nozzleY = m.exhaustY; nozzleZ = m.exhaustZ;
        } else if (kind == CarAsset::ModelKind::LynkCo08) {
            const auto m = CarCustom::vehicleMounts(CarCustom::BODY_LYNK08);
            nozzleX = m.exhaustX; nozzleY = m.exhaustY; nozzleZ = m.exhaustZ;
        } else if (kind == CarAsset::ModelKind::Ferrari458) {
            const auto m = CarCustom::vehicleMounts(CarCustom::BODY_FERRARI458);
            nozzleX = m.exhaustX; nozzleY = m.exhaustY; nozzleZ = m.exhaustZ;
        } else if (kind == CarAsset::ModelKind::TeslaModel3) {
            const auto m = CarCustom::vehicleMounts(CarCustom::BODY_MODEL3);
            nozzleX = m.exhaustX; nozzleY = m.exhaustY; nozzleZ = m.exhaustZ;
        } else if (kind == CarAsset::ModelKind::TeslaModelY) {
            const auto m = CarCustom::vehicleMounts(CarCustom::BODY_MODELY);
            nozzleX = m.exhaustX; nozzleY = m.exhaustY; nozzleZ = m.exhaustZ;
        }
        const int segs = 6;
        for (int side = -1; side <= 1; side += 2) {
            const float nx = float(side) * nozzleX;
            const float phase = float(carIdx) * 2.13f + float(side) * 1.47f;
            const float flick = 0.80f + 0.18f * sinf(t * 58.f + phase) + 0.10f * cosf(t * 97.f + phase * 1.7f);
            const float outerLen = (1.15f + 0.72f * speedK) * flick * flameScale;
            const float innerLen = outerLen * 0.58f;
            const float outerR = 0.155f * (0.90f + 0.15f * flick) * (0.75f + 0.25f * flameScale);
            const float innerR = 0.078f * (0.78f + 0.22f * flameScale);

            const Color outerCol = col(pal.outer, clampf(0.56f * flameScale, 0.45f, 0.78f));
            const Color innerCol = col(pal.inner, 0.92f);
            const Color finCol = col(pal.fin, clampf(0.40f * flameScale, 0.32f, 0.58f));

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
        if (kind == CarAsset::ModelKind::Ferrari458) {
            // Ferrari 458 iconic twin circular LED taillights at (±0.77, 0.82, -2.06)
            float A[3], B[3], C[3], D[3];
            for (int side = -1; side <= 1; side += 2) {
                const float lx = float(side) * 0.77f;
                const float ly = 0.82f;
                const float lz = -2.08f;
                transformPoint(root, lx - 0.085f, ly - 0.085f, lz, A);
                transformPoint(root, lx + 0.085f, ly - 0.085f, lz, B);
                transformPoint(root, lx + 0.085f, ly + 0.085f, lz, C);
                transformPoint(root, lx - 0.085f, ly + 0.085f, lz, D);
                fx.quad3(A, B, C, D, core);

                transformPoint(root, lx - 0.16f, ly - 0.16f, lz - 0.025f, A);
                transformPoint(root, lx + 0.16f, ly - 0.16f, lz - 0.025f, B);
                transformPoint(root, lx + 0.16f, ly + 0.16f, lz - 0.025f, C);
                transformPoint(root, lx - 0.16f, ly + 0.16f, lz - 0.025f, D);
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
        if (kind == CarAsset::ModelKind::TeslaModel3 || kind == CarAsset::ModelKind::TeslaModelY) {
            // Tesla Model 3 & Model Y iconic C-shaped left/right LED taillights
            const bool isY = (kind == CarAsset::ModelKind::TeslaModelY);
            const float ly = isY ? 0.995f : 0.888f;
            const float lz = isY ? -2.145f : -2.125f;
            const float lx = isY ? 0.56f : 0.54f;
            float A[3], B[3], C[3], D[3];
            for (int side = -1; side <= 1; side += 2) {
                const float s = float(side);
                transformPoint(root, s * (lx - 0.16f), ly - 0.055f, lz, A);
                transformPoint(root, s * (lx + 0.14f), ly - 0.055f, lz + 0.09f, B);
                transformPoint(root, s * (lx + 0.14f), ly + 0.055f, lz + 0.09f, C);
                transformPoint(root, s * (lx - 0.16f), ly + 0.055f, lz, D);
                fx.quad3(A, B, C, D, core);

                transformPoint(root, s * (lx - 0.22f), ly - 0.115f, lz - 0.025f, A);
                transformPoint(root, s * (lx + 0.20f), ly - 0.115f, lz + 0.065f, B);
                transformPoint(root, s * (lx + 0.20f), ly + 0.115f, lz + 0.065f, C);
                transformPoint(root, s * (lx - 0.22f), ly + 0.115f, lz - 0.025f, D);
                fx.quad3(A, B, C, D, halo);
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

    // Vivid peripheral radial speed streaks at high velocity / nitro / pad boost / mini-boost.
    void drawSpeedLines(const Car& pl) {
        const bool hasMini = pl.drift.miniBoostTimer > 0.f;
        const bool hasPad = pl.padBoostTimer > 0.f;
        float speedFactor = clampf((pl.speed - 44.f) / 30.f, 0.f, 1.f);
        float boostAdd = (pl.boosting ? (pl.bigNitro ? 0.85f : 0.58f) : 0.f)
                + (hasPad ? 0.55f : 0.f) + (hasMini ? 0.38f : 0.f);
        float intensity = clampf(speedFactor * 0.72f + boostAdd, 0.f, 1.f);
        if (intensity <= 0.02f) return;
        const float cx = float(r.W) * 0.5f;
        const float cy = float(r.H) * 0.5f;
        const float diag = sqrtf(cx * cx + cy * cy);
        const int count = (pl.bigNitro || hasPad) ? 26 : 18;
        const Color lineCol = pl.bigNitro
            ? col(0x3CF4FF, 0.34f * intensity)
            : (hasPad ? col(0x44FFCC, 0.30f * intensity)
                      : (pl.boosting ? col(0x66EEFF, 0.26f * intensity)
                                     : (hasMini ? col(0xFFD266, 0.22f * intensity)
                                                : col(0xDCEBFF, 0.16f * intensity))));
        for (int i = 0; i < count; i++) {
            float angle = (2.f * PI * float(i)) / float(count) + 0.11f * sinf(float(i) * 3.7f);
            float phase = fmodf(time * (pl.boosting || hasPad ? 5.2f : 2.8f) + float(i) * 0.37f, 1.f);
            float rInner = diag * ((pl.bigNitro ? 0.64f : 0.74f) + 0.16f * phase);
            float rOuter = rInner + diag * (0.16f + 0.14f * intensity);
            float ca = cosf(angle), sa = sinf(angle);
            float px = -sa * (pl.bigNitro ? 3.0f : 2.3f), py = ca * (pl.bigNitro ? 3.0f : 2.3f);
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
        Color asphaltA = col(0x363C50), asphaltB = col(0x41485F);
        Color kerbRed = colEmissive(0xFF2855, 0.58f), kerbWhite = colEmissive(0xF0F6FF, 0.55f);
        Color edgeLine = colEmissive(0x7CF4FF, 0.72f);
        Color centerDash = colEmissive(0xFFD858, 0.68f);
        Color sidewalkA = col(0x31374A), sidewalkB = col(0x3D445B);
        for (int i = 0; i < n; i++) {
            const SplinePt& a = track.pts[i];
            const SplinePt& b = track.pts[(i + 1) % n];
            float segT = float(i) / n;
            // crisp urban night asphalt with subtle longitudinal sheen
            Color asph = colMix(asphaltA, asphaltB, 0.5f + 0.5f * sinf(segT * 900.f));
            float A[3] = { a.x - a.nx * hw, 0.f, a.z - a.nz * hw };
            float B[3] = { a.x + a.nx * hw, 0.f, a.z + a.nz * hw };
            float C[3] = { b.x + b.nx * hw, 0.f, b.z + b.nz * hw };
            float D[3] = { b.x - b.nx * hw, 0.f, b.z - b.nz * hw };
            mb.quad3(A, B, C, D, asph);
            // crisp emissive edge lines
            for (int side = -1; side <= 1; side += 2) {
                float e0 = side * (hw - 0.10f), e1 = side * (hw - 0.34f);
                float E0[3] = { a.x + a.nx * e0, 0.01f, a.z + a.nz * e0 };
                float E1[3] = { a.x + a.nx * e1, 0.01f, a.z + a.nz * e1 };
                float E2[3] = { b.x + b.nx * e1, 0.01f, b.z + b.nz * e1 };
                float E3[3] = { b.x + b.nx * e0, 0.01f, b.z + b.nz * e0 };
                mb.quad3(E0, E1, E2, E3, edgeLine);
            }
            // vivid gold night highway centre dashes
            if ((i / 3) % 2 == 0) {
                float c0 = 0.16f;
                float C0[3] = { a.x + a.nx * c0, 0.012f, a.z + a.nz * c0 };
                float C1[3] = { a.x - a.nx * c0, 0.012f, a.z - a.nz * c0 };
                float C2[3] = { b.x - b.nx * c0, 0.012f, b.z - b.nz * c0 };
                float C3[3] = { b.x + b.nx * c0, 0.012f, b.z + b.nz * c0 };
                mb.quad3(C0, C1, C2, C3, centerDash);
            }
            // kerbs + urban concrete sidewalk shoulder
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
                        Color ck = ((cc + rr) % 2) ? col(0x141724) : colEmissive(0xFFFFFF, 0.65f);
                        float Q0[3] = { a.x + a.nx * l0 + a.tx * z0, 0.015f, a.z + a.nz * l0 + a.tz * z0 };
                        float Q1[3] = { a.x + a.nx * l1 + a.tx * z0, 0.015f, a.z + a.nz * l1 + a.tz * z0 };
                        float Q2[3] = { a.x + a.nx * l1 + a.tx * z1, 0.015f, a.z + a.nz * l1 + a.tz * z1 };
                        float Q3[3] = { a.x + a.nx * l0 + a.tx * z1, 0.015f, a.z + a.nz * l0 + a.tz * z1 };
                        mb.quad3(Q0, Q1, Q2, Q3, ck);
                    }
                }
            }
        }

        // Static boost-pad deck & glowing side rails (animated chevrons rendered per-frame in fxMesh)
        const Color padDeck = colEmissive(0x12324A, 0.45f);
        const Color padRail = colEmissive(0x00F5D4, 0.96f);
        for (const auto& pad : boostPads) {
            const int sub = 6;
            const float phw = pad.halfWidth;
            for (int k = 0; k < sub; k++) {
                float s0 = track.wrap(pad.sStart + pad.length * float(k) / float(sub));
                float s1 = track.wrap(pad.sStart + pad.length * float(k + 1) / float(sub));
                SplinePt p0 = track.sample(s0);
                SplinePt p1 = track.sample(s1);
                float l0 = pad.latCenter - phw, l1 = pad.latCenter + phw;
                float A[3] = { p0.x + p0.nx * l0, 0.015f, p0.z + p0.nz * l0 };
                float B[3] = { p0.x + p0.nx * l1, 0.015f, p0.z + p0.nz * l1 };
                float C[3] = { p1.x + p1.nx * l1, 0.015f, p1.z + p1.nz * l1 };
                float D[3] = { p1.x + p1.nx * l0, 0.015f, p1.z + p1.nz * l0 };
                mb.quad3(A, B, C, D, padDeck);
                // Side neon edge rails
                for (int side = -1; side <= 1; side += 2) {
                    float rOut = pad.latCenter + float(side) * phw;
                    float rIn = pad.latCenter + float(side) * (phw - 0.16f);
                    float R0[3] = { p0.x + p0.nx * rIn,  0.020f, p0.z + p0.nz * rIn };
                    float R1[3] = { p0.x + p0.nx * rOut, 0.020f, p0.z + p0.nz * rOut };
                    float R2[3] = { p1.x + p1.nx * rOut, 0.020f, p1.z + p1.nz * rOut };
                    float R3[3] = { p1.x + p1.nx * rIn,  0.020f, p1.z + p1.nz * rIn };
                    mb.quad3(R0, R1, R2, R3, padRail);
                }
            }
        }
    }

    void buildTerrain(MeshBatch& mb) {
        // vibrant deep-indigo urban city ground with crisp city-block variation
        float bx0 = track.minX - 260.f, bx1 = track.maxX + 260.f;
        float bz0 = track.minZ - 260.f, bz1 = track.maxZ + 260.f;
        int NX = 46, NZ = 46;
        Color blockAsphalt = col(0x22273C);
        Color blockConcrete = col(0x2B314A);
        Color blockPlaza = col(0x333A56);
        Color curbZone = col(0x394260);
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
                    // arterial cross-street grid tone
                    c = colMix(c, blockAsphalt, 0.50f);
                }
                if (d < track.def->halfWidth + 14.f) c = colMix(c, curbZone, 0.38f);
                float A[3] = { x0, y00, z0 }, B[3] = { x1, y10, z0 }, C[3] = { x1, y11, z1 }, D[3] = { x0, y01, z1 };
                mb.quad3(A, D, C, B, c);
            }
        }
    }

    static inline Color neonColorFor(NeonPalette pal) {
        switch (pal) {
            case NeonPalette::Cyan:    return colEmissive(0x18F2FF, 0.98f);
            case NeonPalette::Magenta: return colEmissive(0xFF38B8, 0.98f);
            case NeonPalette::Amber:   return colEmissive(0xFFB830, 0.98f);
            default:                   return col(0x2E3552);
        }
    }

    // Procedural stroke-box Chinese glyphs on neon billboards (zero external textures, no brand names).
    // Each stroke is {x0, y0, x1, y1} in normalized glyph box [0..1] x [0..1] (y up).
    static void emitBillboardGlyph(MeshBatch& mb, const Mat4& xf, float gx0, float gy0, float gw, float gh,
                                   float zFace, int glyphId, Color c) {
        struct Stroke { float x0, y0, x1, y1; };
        // 0: 极, 1: 速, 2: 弯, 3: 道, 4: 漂, 5: 移, 6: 狂, 7: 飙
        static const Stroke G_JI[] = { // 极
            {0.05f,0.68f,0.42f,0.78f}, {0.20f,0.06f,0.30f,0.94f}, {0.06f,0.22f,0.22f,0.52f},
            {0.46f,0.76f,0.92f,0.86f}, {0.50f,0.12f,0.60f,0.82f}, {0.52f,0.46f,0.92f,0.56f},
            {0.80f,0.20f,0.90f,0.54f}, {0.54f,0.08f,0.94f,0.20f},
        };
        static const Stroke G_SU[] = { // 速
            {0.34f,0.78f,0.92f,0.88f}, {0.40f,0.48f,0.88f,0.70f}, {0.59f,0.18f,0.69f,0.94f},
            {0.40f,0.24f,0.88f,0.34f}, {0.08f,0.72f,0.22f,0.86f}, {0.06f,0.44f,0.24f,0.56f},
            {0.14f,0.16f,0.24f,0.48f}, {0.06f,0.06f,0.95f,0.16f},
        };
        static const Stroke G_WAN[] = { // 弯
            {0.44f,0.86f,0.56f,0.96f}, {0.10f,0.76f,0.90f,0.85f}, {0.34f,0.52f,0.44f,0.78f},
            {0.56f,0.52f,0.66f,0.78f}, {0.14f,0.54f,0.26f,0.72f}, {0.74f,0.54f,0.86f,0.72f},
            {0.16f,0.40f,0.84f,0.49f}, {0.74f,0.26f,0.84f,0.44f}, {0.18f,0.24f,0.84f,0.33f},
            {0.18f,0.08f,0.86f,0.18f}, {0.74f,0.06f,0.86f,0.24f},
        };
        static const Stroke G_DAO[] = { // 道
            {0.42f,0.82f,0.52f,0.94f}, {0.70f,0.82f,0.80f,0.94f}, {0.34f,0.72f,0.92f,0.81f},
            {0.42f,0.24f,0.86f,0.68f}, {0.48f,0.50f,0.80f,0.57f}, {0.48f,0.36f,0.80f,0.43f},
            {0.08f,0.74f,0.22f,0.88f}, {0.06f,0.44f,0.24f,0.56f}, {0.14f,0.16f,0.24f,0.48f},
            {0.06f,0.06f,0.95f,0.16f},
        };
        static const Stroke G_PIAO[] = { // 漂
            {0.08f,0.76f,0.20f,0.88f}, {0.06f,0.46f,0.18f,0.58f}, {0.08f,0.12f,0.20f,0.34f},
            {0.30f,0.82f,0.92f,0.92f}, {0.34f,0.54f,0.88f,0.76f}, {0.32f,0.36f,0.90f,0.46f},
            {0.56f,0.08f,0.66f,0.42f}, {0.32f,0.14f,0.46f,0.30f}, {0.76f,0.14f,0.90f,0.30f},
        };
        static const Stroke G_YI[] = { // 移
            {0.08f,0.80f,0.40f,0.90f}, {0.06f,0.54f,0.42f,0.64f}, {0.20f,0.08f,0.30f,0.86f},
            {0.06f,0.20f,0.22f,0.50f}, {0.50f,0.74f,0.90f,0.86f}, {0.54f,0.50f,0.88f,0.64f},
            {0.48f,0.32f,0.92f,0.44f}, {0.52f,0.08f,0.90f,0.24f},
        };
        static const Stroke G_KUANG[] = { // 狂
            {0.10f,0.72f,0.36f,0.86f}, {0.20f,0.10f,0.32f,0.82f}, {0.08f,0.26f,0.24f,0.48f},
            {0.44f,0.76f,0.92f,0.86f}, {0.48f,0.44f,0.88f,0.54f}, {0.42f,0.10f,0.94f,0.20f},
            {0.63f,0.14f,0.73f,0.82f},
        };
        static const Stroke G_BIAO[] = { // 飙
            {0.08f,0.72f,0.44f,0.82f}, {0.22f,0.58f,0.32f,0.92f},
            {0.06f,0.30f,0.44f,0.40f}, {0.14f,0.10f,0.38f,0.50f},
            {0.52f,0.76f,0.92f,0.86f}, {0.52f,0.14f,0.62f,0.82f},
            {0.82f,0.16f,0.92f,0.82f}, {0.64f,0.32f,0.80f,0.64f}, {0.52f,0.08f,0.94f,0.18f},
        };

        const Stroke* list = G_JI;
        int count = int(sizeof(G_JI) / sizeof(G_JI[0]));
        switch (glyphId % 8) {
            case 1: list = G_SU;    count = int(sizeof(G_SU) / sizeof(G_SU[0])); break;
            case 2: list = G_WAN;   count = int(sizeof(G_WAN) / sizeof(G_WAN[0])); break;
            case 3: list = G_DAO;   count = int(sizeof(G_DAO) / sizeof(G_DAO[0])); break;
            case 4: list = G_PIAO;  count = int(sizeof(G_PIAO) / sizeof(G_PIAO[0])); break;
            case 5: list = G_YI;    count = int(sizeof(G_YI) / sizeof(G_YI[0])); break;
            case 6: list = G_KUANG; count = int(sizeof(G_KUANG) / sizeof(G_KUANG[0])); break;
            case 7: list = G_BIAO;  count = int(sizeof(G_BIAO) / sizeof(G_BIAO[0])); break;
            default: break;
        }
        for (int i = 0; i < count; i++) {
            float x0 = gx0 + list[i].x0 * gw;
            float x1 = gx0 + list[i].x1 * gw;
            float y0 = gy0 + list[i].y0 * gh;
            float y1 = gy0 + list[i].y1 * gh;
            float P0[3], P1[3], P2[3], P3[3];
            transformPoint(xf, x0, y0, zFace, P0);
            transformPoint(xf, x1, y0, zFace, P1);
            transformPoint(xf, x1, y1, zFace, P2);
            transformPoint(xf, x0, y1, zFace, P3);
            mb.quad3(P0, P1, P2, P3, c);
        }
    }

    // Trackside corner warning chevron boards along outer radius of sharp turns.
    void buildCornerSigns(MeshBatch& mb) const {
        const int n = track.count();
        const float hw = track.def->halfWidth;
        const Color postCol = col(0x2B3348);
        const Color boardCol = col(0x161B2E);
        const Color chevronCol = colEmissive(0xFFD628, 0.96f);
        const Color rimCol = colEmissive(0xFF4878, 0.92f);

        int lastPlaced = -99;
        for (int i = 10; i < n - 10; i += 4) {
            const SplinePt& p = track.pts[i];
            if (fabsf(p.curvature) < 0.0115f) continue;
            if (i - lastPlaced < 6) continue;
            // Place on the outside of the turn: curvature > 0 bends right (-n), so outside is +n.
            int outSide = (p.curvature > 0.f) ? 1 : -1;
            float off = float(outSide) * (hw + 2.95f);
            float sx = p.x + p.nx * off;
            float sz = p.z + p.nz * off;
            float sy = groundY(sx, sz);
            // Face oncoming traffic (angle board slightly toward approaching cars)
            float yaw = atan2f(p.tx, p.tz) - float(outSide) * 0.28f;
            Mat4 xf = Mat4::mul(Mat4::translate(sx, sy, sz), Mat4::rotY(yaw));

            // Support posts
            mb.box(xf, -0.06f, -0.3f, -0.75f, 0.06f, 2.5f, -0.63f, postCol);
            mb.box(xf, -0.06f, -0.3f,  0.63f, 0.06f, 2.5f,  0.75f, postCol);
            // Sign board facing road (local X = -outSide faces the road)
            mb.box(xf, -0.10f, 1.45f, -1.10f, 0.10f, 2.55f, 1.10f, boardCol);
            float faceX = (outSide > 0) ? 0.12f : -0.12f;
            // Top & bottom neon accent strips
            mb.box(xf, faceX - 0.02f, 2.48f, -1.10f, faceX + 0.02f, 2.56f, 1.10f, rimCol);
            mb.box(xf, faceX - 0.02f, 1.44f, -1.10f, faceX + 0.02f, 1.52f, 1.10f, rimCol);
            // Twin glowing chevron bars pointing in the turn direction along board
            float dirZ = (p.curvature > 0.f) ? 1.f : -1.f;
            for (int k = -1; k <= 0; k++) {
                float zc = float(k) * 0.85f + 0.42f;
                float A[3], B[3], C[3], D[3];
                // Upper arm of '>'
                transformPoint(xf, faceX, 2.38f, zc - 0.26f * dirZ, A);
                transformPoint(xf, faceX, 2.38f, zc + 0.06f * dirZ, B);
                transformPoint(xf, faceX, 2.00f, zc + 0.34f * dirZ, C);
                transformPoint(xf, faceX, 2.00f, zc + 0.02f * dirZ, D);
                mb.quad3(A, B, C, D, chevronCol);
                // Lower arm of '>'
                transformPoint(xf, faceX, 2.00f, zc + 0.02f * dirZ, A);
                transformPoint(xf, faceX, 2.00f, zc + 0.34f * dirZ, B);
                transformPoint(xf, faceX, 1.62f, zc + 0.06f * dirZ, C);
                transformPoint(xf, faceX, 1.62f, zc - 0.26f * dirZ, D);
                mb.quad3(A, B, C, D, chevronCol);
            }
            lastPlaced = i;
        }
    }

    // Vibrant roadside neon billboards with geometric blocks & Chinese text (极速/弯道/漂移/狂飙).
    void buildBillboards(MeshBatch& mb, const std::vector<CityTrackPt>& cityPts,
                         const std::vector<CityExclusionZone>& exclusions) const {
        const int n = track.count();
        const float hw = track.def->halfWidth;
        const Color frameCol = col(0x1C2236);
        const Color panelBg = col(0x12182C);

        static const uint32_t BORDER_COLORS[4] = { 0x00F5FF, 0xFF38B8, 0xFFD628, 0x36FF8C };
        static const uint32_t BLOCK_COLORS[4]  = { 0xFF38B8, 0x00F5FF, 0x38D8FF, 0xFFB830 };
        static const int WORD_PAIRS[4][2] = { {0, 1}, {2, 3}, {4, 5}, {6, 7} }; // 极速, 弯道, 漂移, 狂飙

        int placed = 0;
        const int step = std::max(28, n / 9);
        for (int i = 22; i < n - 18 && placed < 8; i += step) {
            const SplinePt& p = track.pts[i];
            int side = (placed % 2 == 0) ? 1 : -1;
            float dist = hw + 5.2f;
            float bx = p.x + p.nx * float(side) * dist;
            float bz = p.z + p.nz * float(side) * dist;
            if (cityMinDistToTrack(bx, bz, cityPts) < hw + 3.6f) {
                side = -side;
                bx = p.x + p.nx * float(side) * dist;
                bz = p.z + p.nz * float(side) * dist;
                if (cityMinDistToTrack(bx, bz, cityPts) < hw + 3.6f) continue;
            }
            bool blocked = false;
            for (const auto& z : exclusions) {
                float dx = bx - z.x, dz = bz - z.z;
                if (dx * dx + dz * dz < (z.radius + 4.5f) * (z.radius + 4.5f)) { blocked = true; break; }
            }
            if (blocked) continue;

            float by = groundY(bx, bz);
            // Angle billboard toward oncoming drivers along the track
            float yaw = atan2f(-p.tx, -p.tz) + float(side) * 0.42f;
            Mat4 xf = Mat4::mul(Mat4::translate(bx, by, bz), Mat4::rotY(yaw));

            const Color neonA = colEmissive(BORDER_COLORS[placed % 4], 0.96f);
            const Color neonB = colEmissive(BLOCK_COLORS[placed % 4], 0.94f);
            const Color textCol = colEmissive(0xFFFFFF, 0.98f);

            // Twin steel legs
            mb.box(xf, -2.6f, -0.6f, -0.22f, -2.2f, 3.2f, 0.22f, frameCol);
            mb.box(xf,  2.2f, -0.6f, -0.22f,  2.6f, 3.2f, 0.22f, frameCol);
            // Main billboard backing box (width 7.6m, height 3.2m, elevated 3.0..6.2m)
            mb.box(xf, -3.8f, 3.0f, -0.24f, 3.8f, 6.2f, 0.24f, panelBg);
            // Neon frame border (front +Z face)
            mb.box(xf, -3.90f, 6.12f, 0.20f, 3.90f, 6.28f, 0.30f, neonA);
            mb.box(xf, -3.90f, 2.92f, 0.20f, 3.90f, 3.08f, 0.30f, neonA);
            mb.box(xf, -3.90f, 3.00f, 0.20f, -3.74f, 6.20f, 0.30f, neonB);
            mb.box(xf,  3.74f, 3.00f, 0.20f,  3.90f, 6.20f, 0.30f, neonB);
            // Geometric decorative accent bars on left & right of Chinese text
            mb.box(xf, -3.50f, 3.45f, 0.24f, -2.75f, 5.75f, 0.29f, neonB);
            mb.box(xf,  2.75f, 4.75f, 0.24f,  3.50f, 5.75f, 0.29f, neonA);
            mb.box(xf,  2.75f, 3.45f, 0.24f,  3.50f, 4.45f, 0.29f, neonB);
            // Crisp glowing Chinese two-character word in center
            int g0 = WORD_PAIRS[placed % 4][0];
            int g1 = WORD_PAIRS[placed % 4][1];
            emitBillboardGlyph(mb, xf, -2.35f, 3.45f, 2.05f, 2.30f, 0.29f, g0, textCol);
            emitBillboardGlyph(mb, xf,  0.30f, 3.45f, 2.05f, 2.30f, 0.29f, g1, neonA);
            placed++;
        }
    }

    // Bake curated Kenney Racing Kit (CC0) 3D props into Track 3 ("霓虹竞技场") static VBO.
    void buildKenneyArenaProps(MeshBatch& mb) const {
        if (!assetMgr || track.pts.empty()) return;
        const int n = track.count();
        const float hw = track.def->halfWidth;

        std::vector<CityTrackPt> cpts;
        cpts.reserve(size_t(n));
        for (int i = 0; i < n; i++) {
            const SplinePt& p = track.pts[i];
            cpts.push_back({ p.x, p.z, p.tx, p.tz, p.nx, p.nz, p.curvature });
        }

        // 1. Kenney overhead start-light arch spanning the start/finish straight
        {
            const SplinePt& p = track.pts[0];
            const float yaw = atan2f(p.tx, p.tz);
            Mat4 gm = Mat4::mul(Mat4::translate(p.x, 0.f, p.z), Mat4::rotY(yaw));
            CarAsset::bakeGlbIntoMeshBatch(assetMgr, "models/kenney/overheadLights.glb", gm, mb, 16.5f, 11.5f, 12.f);
        }

        // 2. Covered Kenney grandstands along the main straight (+n side, facing track)
        for (int k = -1; k <= 1; k++) {
            const float sPos = track.wrap(float(k) * 16.f + 4.f);
            const SplinePt p = track.sample(sPos);
            const float off = hw + 10.5f;
            const float bx = p.x + p.nx * off, bz = p.z + p.nz * off;
            const float yaw = atan2f(p.tx, p.tz) + PI * 0.5f;
            Mat4 xm = Mat4::mul(Mat4::translate(bx, 0.f, bz), Mat4::rotY(yaw));
            CarAsset::bakeGlbIntoMeshBatch(assetMgr, "models/kenney/grandStandCovered.glb", xm, mb, 13.f, 10.5f, 10.f);
        }

        // 3. Kenney Pit Office tower on -n side opposite main grandstand
        {
            const SplinePt p = track.sample(track.wrap(12.f));
            const float off = -(hw + 12.5f);
            const float bx = p.x + p.nx * off, bz = p.z + p.nz * off;
            const float yaw = atan2f(p.tx, p.tz) - PI * 0.5f;
            Mat4 xm = Mat4::mul(Mat4::translate(bx, 0.f, bz), Mat4::rotY(yaw));
            CarAsset::bakeGlbIntoMeshBatch(assetMgr, "models/kenney/pitsOffice.glb", xm, mb, 12.f, 12.f, 12.f);
        }

        // 4. Perimeter Kenney props around the circuit: banner towers, paddock tents, modern floodlights,
        //    stylized racing trees, and alternating red/white safety barriers (all clearance-checked).
        size_t totalTris = 0;
        for (int i = 14; i < n - 12; i += 9) {
            const SplinePt& p = track.pts[i];
            const float yaw = atan2f(p.tx, p.tz);
            const int side = ((i / 9) % 2 == 0) ? 1 : -1;
            const float baseOff = hw + 6.8f;
            const float px = p.x + p.nx * (float(side) * baseOff);
            const float pz = p.z + p.nz * (float(side) * baseOff);
            if (cityMinDistToTrack(px, pz, cpts) < hw + 5.2f) continue;

            const int kind = (i / 9) % 5;
            const float baseY = groundY(px, pz);
            Mat4 xm = Mat4::mul(Mat4::translate(px, baseY, pz), Mat4::rotY(yaw + (side > 0 ? PI * 0.5f : -PI * 0.5f)));
            if (kind == 0) {
                const char* tower = ((i / 9) % 2 == 0) ? "models/kenney/bannerTowerRed.glb" : "models/kenney/bannerTowerGreen.glb";
                totalTris += CarAsset::bakeGlbIntoMeshBatch(assetMgr, tower, xm, mb, 11.f, 12.f, 11.f);
            } else if (kind == 1) {
                totalTris += CarAsset::bakeGlbIntoMeshBatch(assetMgr, "models/kenney/lightPostModern.glb", xm, mb, 12.f, 12.f, 12.f);
            } else if (kind == 2) {
                totalTris += CarAsset::bakeGlbIntoMeshBatch(assetMgr, "models/kenney/tentClosed.glb", xm, mb, 8.5f, 8.5f, 8.5f);
            } else if (kind == 3) {
                totalTris += CarAsset::bakeGlbIntoMeshBatch(assetMgr, "models/kenney/treeLarge.glb", xm, mb, 7.5f, 7.5f, 7.5f);
            } else {
                const char* bar = ((i / 9) % 2 == 0) ? "models/kenney/barrierRed.glb" : "models/kenney/barrierWhite.glb";
                totalTris += CarAsset::bakeGlbIntoMeshBatch(assetMgr, bar, xm, mb, 12.f, 10.f, 10.f);
            }
        }
        LOGI("Kenney Arena Track 3 props baked: +%zu tris", totalTris);
    }

    void buildTrackside(MeshBatch& mb) {
        int n = track.count();
        float hw = track.def->halfWidth;

        // ---- 1. Urban barriers with bright cyan / magenta neon edge strips ----
        Color barrierA = col(0x2F364C), barrierB = col(0x3B445E), barrierPost = col(0x22283A);
        Color neonLeft = colEmissive(0x00F0FF, 0.96f);
        Color neonRight = colEmissive(0xFF2EC4, 0.96f);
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
                float A2[3] = { px, 0.94f, pz }, B2[3] = { qx, 0.94f, qz }, C2[3] = { qx, 1.12f, qz }, D2[3] = { px, 1.12f, pz };
                mb.quad3(A2, B2, C2, D2, stripCol);
                if (i % 8 == 0) {
                    Mat4 m = Mat4::translate(px, 0.f, pz);
                    mb.box(m, -0.09f, 0.f, -0.09f, 0.09f, 1.12f, 0.09f, barrierPost);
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

        // Corner chevron warning signs & vibrant trackside neon billboards
        buildCornerSigns(mb);
        buildBillboards(mb, cityPts, exclusions);

        // ---- 2b. Track 3 ("霓虹竞技场"): bake genuine Kenney Racing Kit CC0 3D stadium props ----
        if (trackIdx == 2 && assetMgr) {
            buildKenneyArenaProps(mb);
        }

        // ---- 3. Procedural city buildings ----
        static const uint32_t FACADE_HEX[5] = { 0x2E3552, 0x353D5E, 0x3C4366, 0x28314D, 0x42476C };
        static const uint32_t ROOF_HEX[5]   = { 0x1E2438, 0x242A42, 0x282E48, 0x1B2134, 0x2C314C };
        const Color winColors[3] = {
            colEmissive(0xFFE088, 0.98f), // warm yellow
            colEmissive(0xFFB454, 0.96f), // warm amber
            colEmissive(0xB8E6FF, 0.98f), // bright cool cyan-white
        };

        for (const auto& b : city.buildings) {
            // Track 3 ("霓虹竞技场") keeps roadside clear for Kenney stadium props and retains distant skyline towers.
            if (trackIdx == 2 && b.tier == 0) continue;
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

        if (trackIdx == 2 && assetMgr) return; // Track 3 uses Kenney Racing Kit overheadLights/grandStand/pitsOffice at pts[0]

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
static jobject gAssetsGlobalRef = nullptr;

extern "C" {

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeInit(JNIEnv* env, jclass, jobject assets) { std::lock_guard<std::mutex> lock(gMutex);
    static bool done = false;
    if (assets) {
        if (gAssetsGlobalRef) env->DeleteGlobalRef(gAssetsGlobalRef);
        gAssetsGlobalRef = env->NewGlobalRef(assets);
        g.assetMgr = AAssetManager_fromJava(env, gAssetsGlobalRef);
    }
    if (!done) { g.init(); done = true; }
    else { g.r.init(); g.staticMeshDirty = true; g.showroomBuiltQuality = -1; g.appliedAnisoTier = -1; } // recreate GPU resources after EGL context loss
    g.carAsset.load(g.assetMgr);
    if (!g.plateRgba.empty()) g.plateTexDirty = true;
    LOGI("nativeInit done, detailed=%d su7=%d lynk08=%d ferrari=%d model3=%d modely=%d",
         g.carAsset.ready(), g.carAsset.hasModel(CarCustom::BODY_SU7),
         g.carAsset.hasModel(CarCustom::BODY_LYNK08), g.carAsset.hasModel(CarCustom::BODY_FERRARI458),
         g.carAsset.hasModel(CarCustom::BODY_MODEL3), g.carAsset.hasModel(CarCustom::BODY_MODELY));
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeResize(JNIEnv*, jclass, jint w, jint h) { std::lock_guard<std::mutex> lock(gMutex);
    g.r.resize(w, h);
    LOGI("resize %dx%d", w, h);
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeFrame(JNIEnv*, jclass, jfloat dt) { std::lock_guard<std::mutex> lock(gMutex);
    if (dt > 0.0005f && dt < 0.25f) {
        float instFps = 1.f / dt;
        g.fpsSmooth = g.fpsSmooth * 0.90f + instFps * 0.10f;
    }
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

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetControls(JNIEnv*, jclass, jfloat steer, jfloat throttle, jboolean brake, jboolean boost, jboolean drift) {
    g.controls.store(RaceInput::pack(steer, throttle, brake, boost, drift));
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetSteerSensitivity(JNIEnv*, jclass, jfloat sensitivity) {
    float s = std::isfinite(sensitivity) ? clampf(sensitivity, 0.60f, 1.50f) : 1.0f;
    g.steerSensitivity.store(s);
}
JNIEXPORT jfloatArray JNICALL Java_com_neonrush_game_MainActivity_nativeControlTelemetry(JNIEnv* env, jclass) {
    RaceInput input = RaceInput::unpack(g.controls.load());
    float values[] = {input.steer, input.throttle, input.brake ? 1.f : 0.f,
        input.boost ? 1.f : 0.f, g.observedHeading.load(), g.observedSteer.load()};
    jfloatArray out = env->NewFloatArray(6);
    if (out) env->SetFloatArrayRegion(out, 0, 6, values);
    return out;
}

JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativeDriftIntensity(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    const Car& pl = g.cars[g.playerIdx];
    return pl.drift.drifting ? pl.drift.intensity : 0.f;
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeBoostState(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    const Car& pl = g.cars[g.playerIdx];
    int bits = 0;
    if (pl.drift.drifting) bits |= 1;
    if (pl.drift.miniBoostTimer > 0.f) bits |= 2;
    if (pl.boosting && pl.bigNitro) bits |= 4;
    else if (pl.boosting) bits |= 8;
    if (pl.padBoostTimer > 0.f) bits |= 16;
    if (pl.launchBoostTimer > 0.f) bits |= 32;
    if (pl.wrongWay) bits |= 64;
    if (g.playerFinished && g.state == ST_PLAYING) bits |= 128;
    return bits;
}

JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativePlayerSteer(JNIEnv*, jclass) {
    // Return UI sign convention: left = -1, right = +1 (negate car heading +left steer)
    return clampf(-g.observedSteer.load(), -1.f, 1.f);
}

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeLapDeltaMs(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    if (g.countdown > 0.f || g.track.length <= 1.f) return RaceMech::LapSplitTracker::NO_DELTA;
    const Car& pl = g.cars[g.playerIdx];
    if (pl.lapDist < 8.f) return RaceMech::LapSplitTracker::NO_DELTA;
    const float curLapSec = (pl.lapStart > 0.f) ? (g.raceTime - pl.lapStart) : g.raceTime;
    return g.playerSplits.computeDeltaMs(pl.s / g.track.length, curLapSec, g.storedBestLapMs);
}

JNIEXPORT jfloatArray JNICALL Java_com_neonrush_game_MainActivity_nativeGhostPos(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    float pos[2] = { -1.f, -1.f };
    if (g.countdown <= 0.f && g.track.length > 1.f && !g.track.pts.empty()) {
        const Car& pl = g.cars[g.playerIdx];
        const float curLapSec = (pl.lapStart > 0.f) ? (g.raceTime - pl.lapStart) : g.raceTime;
        const float normS = g.playerSplits.ghostNormalizedS(curLapSec, g.storedBestLapMs);
        if (normS >= 0.f) {
            const SplinePt pt = g.track.sample(normS * g.track.length);
            const float w = std::max(1.f, g.track.maxX - g.track.minX);
            const float h = std::max(1.f, g.track.maxZ - g.track.minZ);
            pos[0] = (pt.x - g.track.minX) / w;
            pos[1] = (pt.z - g.track.minZ) / h;
        }
    }
    jfloatArray out = env->NewFloatArray(2);
    if (out) env->SetFloatArrayRegion(out, 0, 2, pos);
    return out;
}

JNIEXPORT jfloatArray JNICALL Java_com_neonrush_game_MainActivity_nativeBoostPadMinimap(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    const int n = int(g.boostPads.size());
    std::vector<float> tmp(size_t(n) * 2);
    const float w = std::max(1.f, g.track.maxX - g.track.minX);
    const float h = std::max(1.f, g.track.maxZ - g.track.minZ);
    for (int i = 0; i < n; i++) {
        tmp[size_t(i) * 2 + 0] = (g.boostPads[i].x - g.track.minX) / w;
        tmp[size_t(i) * 2 + 1] = (g.boostPads[i].z - g.track.minZ) / h;
    }
    jfloatArray out = env->NewFloatArray(n * 2);
    if (out && !tmp.empty()) env->SetFloatArrayRegion(out, 0, n * 2, tmp.data());
    return out;
}

JNIEXPORT jintArray JNICALL Java_com_neonrush_game_MainActivity_nativeRaceStats(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    const int lapCount = std::min(16, int(g.playerLapTimesMs.size()));
    std::vector<jint> stats;
    stats.reserve(size_t(5 + lapCount));
    stats.push_back(jint(std::lround(g.playerMaxSpeedKmh)));
    stats.push_back(jint(g.playerDriftCount));
    stats.push_back(jint(g.playerMiniBoostCount));
    stats.push_back(jint(g.playerLaunchGrade));
    stats.push_back(jint(lapCount));
    for (int i = 0; i < lapCount; i++) {
        stats.push_back(jint(g.playerLapTimesMs[i]));
    }
    jintArray out = env->NewIntArray(jint(stats.size()));
    if (out && !stats.empty()) env->SetIntArrayRegion(out, 0, jint(stats.size()), stats.data());
    return out;
}

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeState(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return int(g.state); }
JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativeSpeedKmh(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(gMutex); return fabsf(g.cars[g.playerIdx].speed) * 3.6f; }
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
        tmp.push_back(c.heading); tmp.push_back(0.f);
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
JNIEXPORT jboolean JNICALL Java_com_neonrush_game_MainActivity_nativeFirstFrameReady(JNIEnv*, jclass) {
    return g.firstFrameRendered.load() ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeBeginRaceTransition(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.beginRaceTransition();
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeMenuCameraNudge(JNIEnv*, jclass, jint trackIdx) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.menuCameraNudge(trackIdx);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeWorkshopPartFeedback(JNIEnv*, jclass, jint category) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.workshopPartFeedback(category);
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
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeWorkshopZoom(JNIEnv*, jclass, jfloat delta) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.workshopZoom(delta);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeWorkshopInteract(
        JNIEnv*, jclass, jboolean doors, jboolean hood, jboolean trunk, jboolean lights) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.workshopInteract(doors == JNI_TRUE, hood == JNI_TRUE, trunk == JNI_TRUE, lights == JNI_TRUE);
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetQuality(JNIEnv*, jclass, jint tier) {
    std::lock_guard<std::mutex> lock(gMutex);
    g.setQualityTier(tier);
}
JNIEXPORT jfloat JNICALL Java_com_neonrush_game_MainActivity_nativeFps(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    return g.fpsSmooth;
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
