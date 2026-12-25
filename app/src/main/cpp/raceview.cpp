#include "game.h"

void Game::clearPools() {
    for (auto& p : particles) p.alive = false;
    particleCursor = 0;
    for (auto& s : skids) s.alive = false;
    skidCursor = 0;
}

void Game::spawnParticle(ParticleKind kind, float x, float y, float z,
                   float vx, float vy, float vz, float life, float size, uint32_t rgb) {
    const int cap = std::min(MAX_PARTICLES, CarCustom::qualityBudget(qualityTier).maxParticles);
    Particle& p = particles[particleCursor % cap];
    particleCursor = (particleCursor + 1) % cap;
    p.x = x; p.y = y; p.z = z;
    p.vx = vx; p.vy = vy; p.vz = vz;
    p.age = 0.f; p.life = life; p.size = size;
    p.rgb = rgb; p.kind = kind; p.alive = true;
}

void Game::spawnSkid(float x0, float z0, float x1, float z1, float nx, float nz, float life) {
    const int cap = std::min(MAX_SKIDS, CarCustom::qualityBudget(qualityTier).maxSkids);
    SkidMark& sk = skids[skidCursor % cap];
    skidCursor = (skidCursor + 1) % cap;
    sk.x0 = x0; sk.z0 = z0; sk.x1 = x1; sk.z1 = z1;
    sk.nx = nx; sk.nz = nz;
    sk.age = 0.f; sk.life = life; sk.alive = true;
}

void Game::spawnWallSparks(float x, float y, float z, float wallNx, float wallNz,
                     float carVx, float carVz, int count) {
    for (int k = 0; k < count; k++) {
        float spread = effectsRng.range(-0.9f, 0.9f);
        float bounce = effectsRng.range(3.5f, 11.f);
        float svx = -wallNx * bounce + carVx * effectsRng.range(0.15f, 0.45f) + spread * 4.5f;
        float svz = -wallNz * bounce + carVz * effectsRng.range(0.15f, 0.45f) - spread * 4.5f;
        float svy = effectsRng.range(2.0f, 6.8f);
        uint32_t colHex = (k % 3 == 0) ? 0xFFF2B2 : ((k % 3 == 1) ? 0xFFAE24 : 0xFF5A18);
        spawnParticle(PT_SPARK, x, y + effectsRng.range(0.05f, 0.45f), z,
                      svx, svy, svz, effectsRng.range(0.22f, 0.48f), effectsRng.range(0.14f, 0.26f), colHex);
    }
}

void Game::updatePools(float dt) {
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

void Game::emitCarParticles(Car& c, bool isPlayer, float dt) {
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
                float svx = -fx * effectsRng.range(1.5f, 4.0f) + rx * effectsRng.range(-1.4f, 1.4f);
                float svz = -fz * effectsRng.range(1.5f, 4.0f) + rz * effectsRng.range(-1.4f, 1.4f);
                float svy = effectsRng.range(0.6f, 1.6f);
                uint32_t smokeCol = (c.drift.duration > 1.2f) ? 0xD8ECFF : 0xE6ECF5;
                spawnParticle(PT_SMOKE, wx, 0.16f, wz, svx, svy, svz,
                              effectsRng.range(0.38f, 0.65f), effectsRng.range(0.28f, 0.46f), smokeCol);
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
            float side = (effectsRng.f01() < 0.5f) ? -0.44f : 0.44f;
            float wx = c.x - fx * 2.25f + rx * side + effectsRng.range(-0.14f, 0.14f);
            float wz = c.z - fz * 2.25f + rz * side + effectsRng.range(-0.14f, 0.14f);
            float svx = -fx * effectsRng.range(6.f, 14.f) + rx * effectsRng.range(-1.8f, 1.8f);
            float svz = -fz * effectsRng.range(6.f, 14.f) + rz * effectsRng.range(-1.8f, 1.8f);
            float svy = effectsRng.range(0.2f, 1.8f);
            uint32_t colHex = c.padBoostTimer > 0.f ? 0x72D9D2
                            : (c.bigNitro ? 0x72D9D2 : (c.boosting ? 0x72D9D2 : 0xE0AD69));
            spawnParticle(PT_BOOST_MOTE, wx, 0.28f + effectsRng.range(-0.06f, 0.14f), wz,
                          svx, svy, svz, effectsRng.range(0.18f, 0.34f), effectsRng.range(0.12f, 0.22f), colHex);
        }
    } else {
        c.boostSparkAcc = 0.f;
    }
}

void Game::render() {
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
    Color skyTop = colMix(col(0x0B141B), col(0x101B23), dusk);
    Color skyMidC = colMix(col(0x1B3035), col(0x1A2B32), dusk);
    Color skyHor = colMix(col(0x475D61), col(0x3B4A50), dusk);
    Color fogC = colMix(col(0x18262D), col(0x17242B), dusk);
    r.sunDir[0] = lerpf(0.44f, 0.32f, dusk);
    r.sunDir[1] = lerpf(0.36f, 0.32f, dusk);
    r.sunDir[2] = lerpf(0.52f, 0.54f, dusk);
    if (weather == 0) {
        skyTop = col(0x292648); skyMidC = col(0x885478); skyHor = col(0xFFAA6B);
        fogC = col(0x905965);
        r.sunDir[1] = 0.12f;
    } else if (weather == 2) {
        skyTop = col(0x09111F); skyMidC = col(0x172737); skyHor = col(0x35495E);
        fogC = col(0x263951);
    }
    r.fogStart = track.def->fogStart * (weather == 2 ? 0.45f : 1.f);
    r.fogEnd = track.def->fogEnd * (weather == 2 ? 0.68f : 1.f);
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
    if (weather == 2) {
        // Broken reflections of roadside strips, fading toward the camera.
        for (int i = 0; i < track.count(); ++i) {
            const auto& p = track.pts[i];
            float dx = p.x - camX, dz = p.z - camZ;
            float distance = sqrtf(dx * dx + dz * dz);
            if (distance >= 95.f) continue;
            float fade = std::min(1.f, distance / 14.f) * (1.f - distance / 95.f);
            if (fade <= 0.005f) continue;
            for (int side : {-1, 1}) {
                float offset = side * track.def->halfWidth * (0.62f + 0.14f * sinf(i * 0.83f));
                float x = p.x + p.nx * offset, z = p.z + p.nz * offset;
                float width = 0.35f + 0.24f * sinf(i * 1.1f + side);
                float extent = track.ds() * (0.7f + 0.25f * cosf(i * 0.41f));
                float a[] = {x - p.nx * width, 0.025f, z - p.nz * width};
                float b[] = {x + p.nx * width, 0.025f, z + p.nz * width};
                float c[] = {b[0] + p.tx * extent, 0.025f, b[2] + p.tz * extent};
                float d[] = {a[0] + p.tx * extent, 0.025f, a[2] + p.tz * extent};
                r.fxMesh.quad3(a, b, c, d, col(side > 0 ? 0x70DAD8 : 0xFFB176, fade * 0.21f));
            }
        }
    }
    if (mode == Challenge::SPRINT && !challenge.done) {
        const auto gate = track.sample(challenge.nextGate(track.length));
        const float width = track.def->halfWidth;
        const bool finalGate = challenge.gates == Challenge::GATES - 1;
        const Color neon = col(finalGate ? 0xFFD276 : 0x72F5EC, 0.92f);
        const float x = gate.x, z = gate.z, nx = gate.nx * width, nz = gate.nz * width;
        float a[3] = {x - nx, 0.04f, z - nz}, b[3] = {x + nx, 0.04f, z + nz};
        float c[3] = {b[0] + gate.tx, 0.04f, b[2] + gate.tz};
        float d[3] = {a[0] + gate.tx, 0.04f, a[2] + gate.tz};
        r.fxMesh.quad3(a, b, c, d, neon);
        for (int side : {-1, 1}) {
            float lx = x + side * nx, lz = z + side * nz;
            float p0[3] = {lx, 0.f, lz}, p1[3] = {lx + 0.3f * gate.nx, 0.f, lz + 0.3f * gate.nz};
            float p2[3] = {p1[0], 3.f, p1[2]}, p3[3] = {lx, 3.f, lz};
            r.fxMesh.quad3(p0, p1, p2, p3, neon);
        }
    }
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
                pal = { 0x72D9D2, 0xEAF0EE, 0x72D9D2 };
            } else {
                flameScale = 0.88f;
                if (!isPl || playerCustom.exhaustColor == CarCustom::EXHAUST_BLUE) {
                    pal = { 0xC99761, 0xF0E4C7, 0x72D9D2 };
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
        if (weather == 2) {
            const float speed = std::min(85.f, fabsf(cars[playerIdx].speed));
            const int count = qualityTier == 0 ? 65 : 145;
            for (int i = 0; i < count; ++i) {
                const float depth = 0.5f + float(i % 17) / 17.f;
                float y = fmodf(raceTime * depth * 1.4f + i * 0.618f, 1.f);
                float x = fmodf(i * 0.371f + 1.f - y * 0.09f, 1.f);
                float h = r.H * depth * (0.019f + speed * 0.00024f);
                r.ui.line(x * r.W, y * r.H, x * r.W - h * 0.18f, y * r.H + h,
                          std::max(1.f, r.H * 0.001f), {0.68f, 0.84f, 1.f, 0.10f * depth});
            }
        }
    }
    // ---- HUD overlay drawn by the native side (countdown popups etc.) ----
    if (state == ST_PAUSED || state == ST_RESULT) {
        r.ui.rect(0, 0, float(r.W), float(r.H), { 0.02f, 0.02f, 0.03f, 0.55f });
    }
    drawPopups();
    r.drawUi();
    firstFrameRendered.store(true);
}

void Game::renderShowroomScene(bool inWorkshop) {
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
    r.skyZenith = col(0x080D12);
    r.skyMid = col(0x0E171E);
    r.skyHorizon = col(0x18262D);
    r.fogColor = col(0x0A1319);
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

void Game::addGlowBillboard(MeshBatch& fx, const float center[3],
                             float rx, float ry, float rz, float ux, float uy, float uz,
                             float radX, float radY, Color cCenter, int segs) {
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

void Game::buildLampGlowBillboards(MeshBatch& fx, const Mat4& root, int bodyModel,
                                    float rx, float ry, float rz, float ux, float uy, float uz,
                                    bool includeBeamsAndPools, float strength) {
    const CarCustom::VehicleInteract inter = CarCustom::vehicleInteract(bodyModel);
    const float st = clampf(strength, 0.2f, 2.0f);
    const Color headCore = col(0xF6FBFF, 0.56f * st);
    const Color headHalo = col(0x72D9D2, 0.22f * st);
    const Color tailCore = col(0xB85A62, 0.52f * st);
    const Color tailHalo = col(0x7D3D45, 0.20f * st);
    const Color beamCol = col(0xC8D9D8, 0.09f * st);
    const Color poolCol = col(0xC8D9D8, 0.14f * st);
    const Color poolOuter = col(0x72D9D2, 0.06f * st);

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
        addGlowBillboard(fx, mid, rx, ry, rz, ux, uy, uz, 0.52f, 0.11f, col(0xB85A62, 0.24f * st), 12);
    }
}

void Game::transformPoint(const Mat4& m, float lx, float ly, float lz, float out[3]) {
    out[0] = m.m[0] * lx + m.m[4] * ly + m.m[8] * lz + m.m[12];
    out[1] = m.m[1] * lx + m.m[5] * ly + m.m[9] * lz + m.m[13];
    out[2] = m.m[2] * lx + m.m[6] * ly + m.m[10] * lz + m.m[14];
}

void Game::buildCarShadow(MeshBatch& alphaFx, const Mat4& root) {
    const int segs = 20;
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

void Game::buildDriftGlow(MeshBatch& fx, const Mat4& root, float intensity, float duration, float t) {
    const float k = clampf(intensity, 0.2f, 1.f);
    const bool charged = duration >= 0.45f;
    const float pulse = 0.80f + 0.20f * sinf(t * 28.f);
    const Color glowCol = charged ? col(0x72D9D2, 0.52f * k * pulse) : col(0x72D9D2, 0.44f * k * pulse);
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

void Game::buildBoostPadFx(MeshBatch& fx) const {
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
            Color chevCol = pad.ramp
                    ? colMix(col(0xFFB347, 0.95f * fade), col(0xFFF1A8, 0.98f * fade), u)
                    : colMix(col(0x72D9D2, 0.88f * fade), col(0xE0AD69, 0.92f * fade), u);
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

void Game::buildSkidMarks(MeshBatch& alphaFx) const {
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

void Game::buildParticles(MeshBatch& alphaFx, MeshBatch& addFx,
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

void Game::buildUnderglow(MeshBatch& fx, const Mat4& root, uint32_t rgb, float t) {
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

void Game::buildNitroFlame(MeshBatch& fx, const Mat4& root, float speed, float t, int carIdx,
                            CarAsset::ModelKind kind, CarCustom::ExhaustPalette pal,
                            float flameScale) {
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

void Game::buildBrakeGlow(MeshBatch& fx, const Mat4& root, float brake, CarAsset::ModelKind kind) {
    const float k = clampf(brake, 0.f, 1.f);
    const Color core = col(0xB85A62, 0.72f * k);
    const Color halo = col(0x7D3D45, 0.28f * k);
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

void Game::drawSpeedLines(const Car& pl) {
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
        ? col(0x72D9D2, 0.34f * intensity)
        : (hasPad ? col(0x72D9D2, 0.30f * intensity)
                  : (pl.boosting ? col(0x72D9D2, 0.26f * intensity)
                                 : (hasMini ? col(0xE0AD69, 0.22f * intensity)
                                            : col(0xC8D9D8, 0.16f * intensity))));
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

float Game::groundY(float x, float z) const {
    float d = trackDistToCentre(x, z);
    float undul = 0.18f * sinf(x * 0.045f) * cosf(z * 0.052f) + 0.12f * sinf((x + z) * 0.031f);
    return undul * smoothstepf(track.def->halfWidth + 4.f, track.def->halfWidth + 30.f, d) - 0.06f * (1.f - smoothstepf(track.def->halfWidth + 1.f, track.def->halfWidth + 6.f, d));
}

float Game::trackDistToCentre(float x, float z) const {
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

void Game::popup(const char* txt, float x, float y, float life, Color c, float cell) {
    if (popups.size() >= 14) popups.erase(popups.begin());
    Popup p; p.x = x; p.y = y; p.t = 0; p.life = life; p.c = c; p.cell = cell;
    snprintf(p.txt, sizeof(p.txt), "%s", txt);
    popups.push_back(p);
}

void Game::drawPopups() {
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
