#include "game.h"
#include "racesnapshot.h"

#include <jni.h>
#include <android/asset_manager_jni.h>
#include <mutex>

namespace {
struct NativeSession {
    Game game;
    std::mutex mutex;
    jobject assets = nullptr;
};

NativeSession& runtime() {
    static NativeSession session;
    return session;
}
}

extern "C" {

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeWorkshopCommand(JNIEnv*, jclass, jint command, jint a, jfloat x, jfloat y) {
    std::lock_guard<std::mutex> lock(runtime().mutex);
    auto& g = runtime().game;
    switch (command) {
        case 0: g.enterWorkshop(); break; // EnterWorkshop
        case 1: g.exitWorkshop(); break; // ExitWorkshop
        case 2: g.workshopDrag(x, y); break; // WorkshopDrag
        case 3: g.workshopZoom(x); break; // WorkshopZoom
        case 4: g.workshopInteract(a & 1, a & 2, a & 4, a & 8); break; // WorkshopInteract
        case 5: g.workshopFocus(a); break; // WorkshopFocus
        case 6: g.wsShowExhaust = a != 0; break; // WorkshopShowExhaust
        case 7: g.workshopPartFeedback(a); break; // WorkshopPartFeedback
    }
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeGameCommand(JNIEnv*, jclass, jint command, jint a, jint b) {
    std::lock_guard<std::mutex> lock(runtime().mutex);
    auto& g = runtime().game;
    switch (command) {
        case 0: g.start(a, b); break; // Start
        case 1: g.pause(); break; // Pause
        case 2: g.resume(); break; // Resume
        case 3: g.toMenu(); break; // ToMenu
        case 4: g.beginRaceTransition(); break; // BeginRaceTransition
        case 5: g.menuCameraNudge(a); break; // MenuCameraNudge
        case 6: g.storedBestLapMs = a; break; // SetBest
        case 7: g.setQualityTier(a); break; // SetQuality
        case 8: if (a >= 0 && a < NUM_SPECS) g.playerSpec = a; break; // SelectCar
    }
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeStartConfigured(JNIEnv*, jclass, jint mode, jint track, jint difficulty, jint weather) {
    std::lock_guard<std::mutex> lock(runtime().mutex);
    runtime().game.start(mode, track, difficulty, weather);
}

JNIEXPORT jintArray JNICALL Java_com_neonrush_game_MainActivity_nativeFinalRanks(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(runtime().mutex);
    const auto& ranks = runtime().game.finalRanks;
    jintArray out = env->NewIntArray(ranks.size());
    if (out) env->SetIntArrayRegion(out, 0, ranks.size(), ranks.data());
    return out;
}

JNIEXPORT void JNICALL Java_com_neonrush_game_RaceSnapshot_read(JNIEnv* env, jclass, jfloatArray out) {
    auto& g = runtime().game;
    RaceSnapshot snapshot;
    {
        std::lock_guard<std::mutex> lock(runtime().mutex);
        snapshot = captureRaceSnapshot(g);
    }
    if (out && env->GetArrayLength(out) >= jsize(snapshot.size())) {
        env->SetFloatArrayRegion(out, 0, snapshot.size(), snapshot.data());
    }
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeInit(JNIEnv* env, jclass, jobject assets) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
    if (assets) {
        jobject ref = env->NewGlobalRef(assets);
        if (!ref) return;
        if (runtime().assets) env->DeleteGlobalRef(runtime().assets);
        runtime().assets = ref;
        g.assetMgr = AAssetManager_fromJava(env, ref);
    }
    g.onSurfaceCreated();
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeResize(JNIEnv*, jclass, jint w, jint h) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
    g.r.resize(w, h);
    LOGI("resize %dx%d", w, h);
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeFrame(JNIEnv*, jclass, jfloat dt) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
    g.frame(dt);
}

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetControls(JNIEnv*, jclass, jfloat steer, jfloat throttle, jboolean brake, jboolean boost, jboolean drift, jboolean automatic, jboolean reset) {
    auto& g = runtime().game;
    if (reset) g.controls.store(0);
    else g.controls.publish(RaceInput::pack(steer, throttle, brake, boost, drift, automatic));
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetSteerSensitivity(JNIEnv*, jclass, jfloat sensitivity) {
    auto& g = runtime().game;
    float s = std::isfinite(sensitivity) ? clampf(sensitivity, 0.60f, 1.50f) : 1.0f;
    g.steerSensitivity.store(s);
}
JNIEXPORT jfloatArray JNICALL Java_com_neonrush_game_MainActivity_nativeControlTelemetry(JNIEnv* env, jclass) {
    auto& g = runtime().game;
    RaceInput input = RaceInput::unpack(g.controls.load());
    float values[] = {input.steer, input.throttle, input.brake ? 1.f : 0.f,
        input.boost ? 1.f : 0.f, g.observedHeading.load(), g.observedSteer.load()};
    jfloatArray out = env->NewFloatArray(6);
    if (out) env->SetFloatArrayRegion(out, 0, 6, values);
    return out;
}

JNIEXPORT jfloatArray JNICALL Java_com_neonrush_game_MainActivity_nativeGhostPos(JNIEnv* env, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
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
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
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
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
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

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeState(JNIEnv*, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex); return int(g.state); }

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeConsumeEvents(JNIEnv*, jclass) {
    auto& g = runtime().game;
     return g.consumeEvents(); }
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeBest(JNIEnv*, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex); return g.storedBestLapMs; }

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeMinimapCount(JNIEnv*, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex); return g.track.count() / 4; }
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeGetMinimap(JNIEnv* env, jclass, jfloatArray out) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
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

JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarCount(JNIEnv*, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
    int n = 0; for (int i = 0; i < Game::NUM_CARS; i++) if (!g.cars[i].out) n++; return n;
}
JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeGetCars(JNIEnv* env, jclass, jfloatArray out) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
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
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarModelCount(JNIEnv*, jclass) { std::lock_guard<std::mutex> lock(runtime().mutex);
    return NUM_SPECS;
}
// fields separated by '|': name, tagline, driveName, priceK, topKmh, grip
JNIEXPORT jstring JNICALL Java_com_neonrush_game_MainActivity_nativeCarModelInfo(JNIEnv* env, jclass, jint idx) { std::lock_guard<std::mutex> lock(runtime().mutex);
    if (idx < 0 || idx >= NUM_SPECS) return env->NewStringUTF("");
    const CarSpec& sp = CAR_SPECS[idx];
    const char* drive = sp.drive == DRV_EV ? "纯电" : (sp.drive == DRV_HYBRID ? "混动" : "燃油");
    char buf[256];
    snprintf(buf, sizeof(buf), "%s|%s|%s|%d|%d|%d",
             sp.name, sp.tagline, drive, sp.priceK, int(sp.topSpeed * 3.6f), int(sp.grip * 100.f));
    return env->NewStringUTF(buf);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarDrive(JNIEnv*, jclass, jint idx) { std::lock_guard<std::mutex> lock(runtime().mutex);
    if (idx < 0 || idx >= NUM_SPECS) return 0;
    return int(CAR_SPECS[idx].drive);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeSelectedCar(JNIEnv*, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
    return g.playerSpec;
}
JNIEXPORT jstring JNICALL Java_com_neonrush_game_MainActivity_nativeCarName(JNIEnv* env, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
    return env->NewStringUTF(CAR_SPECS[g.playerSpec].name);
}
JNIEXPORT jint JNICALL Java_com_neonrush_game_MainActivity_nativeCarDriveType(JNIEnv*, jclass) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
    return int(CAR_SPECS[g.playerSpec].drive);
}
JNIEXPORT jboolean JNICALL Java_com_neonrush_game_MainActivity_nativeReady(JNIEnv*, jclass) {
    auto& g = runtime().game;
    return g.ready.load() ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT jboolean JNICALL Java_com_neonrush_game_MainActivity_nativeFirstFrameReady(JNIEnv*, jclass) {
    auto& g = runtime().game;
    return g.firstFrameRendered.load() ? JNI_TRUE : JNI_FALSE;
}

// ---- workshop customization & 3D showcase ----

JNIEXPORT void JNICALL Java_com_neonrush_game_MainActivity_nativeSetWorkshopConfig(
        JNIEnv*, jclass, jint bodyModel, jint paintRgb, jint wrapStyle, jint spoilerStyle,
        jint wheelStyle, jint wheelColor, jint underglowColor, jint exhaustColor) {
    auto& g = runtime().game;
    std::lock_guard<std::mutex> lock(runtime().mutex);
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
    auto& g = runtime().game;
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
    std::lock_guard<std::mutex> lock(runtime().mutex);
    g.setPlateTexture(rgba.data(), w, h);
}

} // extern "C"
