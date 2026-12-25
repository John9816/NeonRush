#pragma once

#include <android/log.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <string>

#include "glrender.h"
#include "renderquality.h"
#include "carmodel.h"
#include "carcustom.h"
#include "carasset.h"
#include "raceinput.h"
#include "racemechanics.h"
#include "dynamics.h"
#include "font.h"
#include "citylayout.h"
#include "workshop.h"
#include "track.h"
#include "vehiclecatalog.h"
#include "fixedstep.h"
#include "challenge.h"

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
    EV_HARD_HIT = 2048,
    EV_CHECKPOINT = 4096,
    EV_LANDING = 8192,
};

inline constexpr float PI = 3.14159265358979f;

struct Rng {
    uint32_t s = 0x1234567u;
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float f01() { return float(next() & 0xffffff) / 16777216.f; }
    inline float range(float a, float b) { return a + (b - a) * f01(); }
};

// ---------------------------------------------------------------------------
// Track
// ---------------------------------------------------------------------------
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
    float reverseHold = 0.f, crashCooldown = 0.f;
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
    float wheelTravel = 0; // signed metres, converted to radians per model
    float wheelSteer = 0.f;  // visual front wheel yaw (rad)
    float bodyRoll = 0.f;    // damped outward chassis roll (rad)
    float bodyPitch = 0.f;   // damped longitudinal pitch dive/squat (rad)
    float visY = 0.f;        // smoothed suspension vertical offset
    float prevSpeed = 0.f;
    RaceMech::Dynamics dynamics{};
    RaceMech::LaunchArc launchArc{};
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
    int difficulty = 1;
    int weather = 1;
    std::array<int, 6> finalRanks{};
    Track track;

    Car cars[8];                 // fixed array: UI thread may read before GL init
    std::atomic<bool> ready{false}; // set true after cars/track are initialized
    int playerIdx = 0;

    // race control
    Challenge::Run challenge;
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
    FixedStep raceStep;
    RaceMech::ChaseCameraState chaseCam{};

    std::vector<Popup> popups;
    Rng rng;
    Rng effectsRng;

    // boost pads (built once per track) & fixed-capacity FX pools (zero per-frame heap alloc)
    std::vector<RaceMech::BoostPad> boostPads;
    static constexpr int MAX_PARTICLES = 192;
    Particle particles[MAX_PARTICLES]{};
    int particleCursor = 0;
    static constexpr int MAX_SKIDS = 96;
    SkidMark skids[MAX_SKIDS]{};
    int skidCursor = 0;

    // controls (UI thread)
    RaceControls controls;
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
    RenderQuality renderQuality;
    int qualityTier = CarCustom::QUALITY_HIGH;
    int appliedAnisoTier = -1;
    int showroomBuiltQuality = -1;
    float fpsSmooth = 60.f;
    std::atomic<bool> firstFrameRendered{false};

    void clearPools();

    void spawnParticle(ParticleKind kind, float x, float y, float z,
                       float vx, float vy, float vz, float life, float size, uint32_t rgb);

    void spawnSkid(float x0, float z0, float x1, float z1, float nx, float nz, float life);

    void spawnWallSparks(float x, float y, float z, float wallNx, float wallNz,
                         float carVx, float carVz, int count);

    void updatePools(float dt);

    void init();
    void onSurfaceCreated();
    void frame(float dt);

    void buildTrack(int idx);

    // ---------------------------------------------------------------- JNI API
    void start(int m, int t, int difficultyLevel = 1, int weatherChoice = -1);
    void pause();
    void resume();
    void toMenu();
    void beginRaceTransition();
    void menuCameraNudge(int trackIndex);
    void enterWorkshop();
    void exitWorkshop();
    void workshopDrag(float dxRad, float dyRad);
    void workshopZoom(float delta);
    void workshopInteract(bool doors, bool hood, bool trunk, bool lights);
    void setQualityTier(int tier);
    void workshopFocus(int tabIndex);
    void workshopPartFeedback(int category);
    void setPlayerCustom(const CarCustom::Config& cfg);
    void setPlateTexture(const uint8_t* rgba, int w, int h);
    int consumeEvents();

    // --------------------------------------------------------------- grid
    static const int NUM_CARS = 6;

    int playerSpec = 4; // PETROL P3 by default

    void setupGrid();

    // ---------------------------------------------------------------- update
    void update(float dt);

    void updateShowroomCamera(float dt, bool inWorkshop);

    void updateWorkshop(float dt);

    void updateMenu(float dt);

    void updateRace(float dt);

    void stepRacePhysics(float dt);

    void emitCarParticles(Car& c, bool isPlayer, float dt);

    void eliminateLast();

    void updatePositions();

    // ---------------------------------------------------------------- physics
    void integrate(Car& c, float dt, bool attract, const RaceMech::DriftStepOutput& driftOut);

    // ---------------------------------------------------------------- AI
    void driveAI(Car& c, float dt, bool attract);

    // ---------------------------------------------------------------- camera
    void updateCamera(float dt, bool frozen);

    // ---------------------------------------------------------------- render
    void render();

    // ---------------------------------------------------------------- unified 3D tuning shop (Menu + Workshop)
    void renderShowroomScene(bool inWorkshop);

    // Soft radial feathered camera-facing billboard disc (bright center -> alpha 0 perimeter, zero boxy edges).
    static void addGlowBillboard(MeshBatch& fx, const float center[3],
                                 float rx, float ry, float rz, float ux, float uy, float uz,
                                 float radX, float radY, Color cCenter, int segs = 12);

    // Camera-facing soft billboard lamp halos (headlights + taillights tailored per vehicle)
    // plus optional volumetric headlight beams & ground light pools in the tuning shop.
    static void buildLampGlowBillboards(MeshBatch& fx, const Mat4& root, int bodyModel,
                                        float rx, float ry, float rz, float ux, float uy, float uz,
                                        bool includeBeamsAndPools, float strength, float brake = 0.f);

    static void transformPoint(const Mat4& m, float lx, float ly, float lz, float out[3]);

    // Soft feathered 2-layer grounded contact shadow under each race car (dark core -> zero-alpha penumbra).
    static void buildCarShadow(MeshBatch& alphaFx, const Mat4& root);

    // Glowing rear-tire drift charge flare so drift state has unmistakable visual feedback.
    static void buildDriftGlow(MeshBatch& fx, const Mat4& root, float intensity, float duration, float t);

    // Animated scrolling neon chevrons on every track boost pad.
    void buildBoostPadFx(MeshBatch& fx) const;

    // Pooled translucent ground skid marks laid behind drifting rear tires.
    void buildSkidMarks(MeshBatch& alphaFx) const;

    // Pooled camera-facing smoke puffs (alpha) and wall/boost sparks (additive).
    void buildParticles(MeshBatch& alphaFx, MeshBatch& addFx,
                        float rx, float ry, float rz,
                        float ux, float uy, float uz) const;

    // Soft layered additive neon underglow pool + under-sill light strips.
    static void buildUnderglow(MeshBatch& fx, const Mat4& root, uint32_t rgb, float t);

    // Flickering dual nitro exhaust cones + glow fins (supports custom exhaust flame color, model nozzles & scale).
    static void buildNitroFlame(MeshBatch& fx, const Mat4& root, float speed, float t, int carIdx,
                                CarAsset::ModelKind kind, CarCustom::ExhaustPalette pal,
                                float flameScale = 1.0f);

    // Additive crimson taillight flare while braking (aligned per vehicle model).
    static void buildProxyBrakeGlow(MeshBatch& fx, const Mat4& root, float brake);

    // Vivid peripheral radial speed streaks at high velocity / nitro / pad boost / mini-boost.
    void drawSpeedLines(const Car& pl);

    // ground height at a world position: track is flat at y=0, urban ground gently slopes outside the corridor
    float groundY(float x, float z) const;
    float trackDistToCentre(float x, float z) const;

    // ---------------------------------------------------------------- popups
    void popup(const char* txt, float x, float y, float life, Color c, float cell);
    void drawPopups();

    // ---------------------------------------------------------------- static world builder
    void buildStaticWorld();

    void buildRoad(MeshBatch& mb);

    void buildTerrain(MeshBatch& mb);

    static Color neonColorFor(NeonPalette pal);

    // Procedural stroke-box Chinese glyphs on neon billboards (zero external textures, no brand names).
    // Each stroke is {x0, y0, x1, y1} in normalized glyph box [0..1] x [0..1] (y up).
    static void emitBillboardGlyph(MeshBatch& mb, const Mat4& xf, float gx0, float gy0, float gw, float gh,
                                   float zFace, int glyphId, Color c);

    // Trackside corner warning chevron boards along outer radius of sharp turns.
    void buildCornerSigns(MeshBatch& mb) const;

    // Vibrant roadside neon billboards with geometric blocks & Chinese text (极速/弯道/漂移/狂飙).
    void buildBillboards(MeshBatch& mb, const std::vector<CityTrackPt>& cityPts,
                         const std::vector<CityExclusionZone>& exclusions) const;

    // Bake curated Kenney Racing Kit (CC0) 3D props into Track 3 ("霓虹竞技场") static VBO.
    void buildKenneyArenaProps(MeshBatch& mb) const;

    void buildTrackside(MeshBatch& mb);
};
