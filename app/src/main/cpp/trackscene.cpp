#include "game.h"

void Game::buildStaticWorld() {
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

void Game::buildRoad(MeshBatch& mb) {
    int n = track.count();
    float hw = track.def->halfWidth;
    Color asphaltA = col(0x202A33), asphaltB = col(0x27333D);
    Color kerbRed = colEmissive(0xB85A62, 0.58f), kerbWhite = colEmissive(0xD9E2E2, 0.55f);
    Color edgeLine = colEmissive(0x72D9D2, 0.72f);
    Color centerDash = colEmissive(0xE0AD69, 0.68f);
    Color sidewalkA = col(0x1B252D), sidewalkB = col(0x222E37);
    const bool rally = track.def->surface != Surface::Asphalt;
    if (rally) {
        const bool gravel = track.def->surface == Surface::Gravel;
        asphaltA = col(gravel ? 0x774332 : 0x544536);
        asphaltB = col(gravel ? 0x995F3B : 0x776348);
        sidewalkA = col(gravel ? 0x4F3027 : 0x22382E);
        sidewalkB = col(gravel ? 0x62382A : 0x284635);
        edgeLine = colEmissive(gravel ? 0xFFC46B : 0xADFFCE, 0.65f);
    }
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
        if (!rally && (i / 3) % 2 == 0) {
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
                    Color ck = ((cc + rr) % 2) ? col(0x10171D) : colEmissive(0xEAF0EE, 0.65f);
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
    const Color padDeck = colEmissive(0x132A31, 0.45f);
    const Color padRail = colEmissive(0x72D9D2, 0.96f);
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

void Game::buildTerrain(MeshBatch& mb) {
    // vibrant deep-indigo urban city ground with crisp city-block variation
    float bx0 = track.minX - 260.f, bx1 = track.maxX + 260.f;
    float bz0 = track.minZ - 260.f, bz1 = track.maxZ + 260.f;
    int NX = 46, NZ = 46;
    Color blockAsphalt = col(0x182129);
    Color blockConcrete = col(0x202C34);
    Color blockPlaza = col(0x27343B);
    Color curbZone = col(0x2B3840);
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

Color Game::neonColorFor(NeonPalette pal) {
    switch (pal) {
        case NeonPalette::Cyan:    return colEmissive(0x72D9D2, 0.98f);
        case NeonPalette::Magenta: return colEmissive(0xB86D70, 0.98f);
        case NeonPalette::Amber:   return colEmissive(0xE0AD69, 0.98f);
        default:                   return col(0x26333B);
    }
}

void Game::emitBillboardGlyph(MeshBatch& mb, const Mat4& xf, float gx0, float gy0, float gw, float gh,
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

void Game::buildCornerSigns(MeshBatch& mb) const {
    const int n = track.count();
    const float hw = track.def->halfWidth;
    const Color postCol = col(0x26333B);
    const Color boardCol = col(0x121A21);
    const Color chevronCol = colEmissive(0xE0AD69, 0.96f);
    const Color rimCol = colEmissive(0xB86D70, 0.92f);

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

void Game::buildBillboards(MeshBatch& mb, const std::vector<CityTrackPt>& cityPts,
                     const std::vector<CityExclusionZone>& exclusions) const {
    const int n = track.count();
    const float hw = track.def->halfWidth;
    const Color frameCol = col(0x182129);
    const Color panelBg = col(0x111A21);

    static const uint32_t BORDER_COLORS[4] = { 0x72D9D2, 0xB86D70, 0xE0AD69, 0x72D9D2 };
    static const uint32_t BLOCK_COLORS[4]  = { 0xB86D70, 0x72D9D2, 0x72D9D2, 0xE0AD69 };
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
        const Color textCol = colEmissive(0xEAF0EE, 0.98f);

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

void Game::buildKenneyArenaProps(MeshBatch& mb) const {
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

void Game::buildTrackside(MeshBatch& mb) {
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
    if (track.def->surface == Surface::Asphalt) buildBillboards(mb, cityPts, exclusions);

    // ---- 2b. Track 3 ("霓虹竞技场"): bake genuine Kenney Racing Kit CC0 3D stadium props ----
    if (track.def->kenneyArena && assetMgr) {
        buildKenneyArenaProps(mb);
    }

    // ---- 3. Procedural city buildings ----
    static const uint32_t FACADE_HEX[5] = { 0x26333B, 0x2B3840, 0x304049, 0x222E36, 0x35434A };
    static const uint32_t ROOF_HEX[5]   = { 0x151F26, 0x1A252D, 0x1E2A32, 0x141E25, 0x232F37 };
    const Color winColors[3] = {
        colEmissive(0xE0AD69, 0.98f), // warm yellow
        colEmissive(0xC99761, 0.96f), // warm amber
        colEmissive(0xC8D9D8, 0.98f), // bright cool cyan-white
    };

    for (const auto& b : city.buildings) {
        // Track 3 ("霓虹竞技场") keeps roadside clear for Kenney stadium props and retains distant skyline towers.
        if (track.def->kenneyArena && b.tier == 0) continue;
        float baseY = groundY(b.cx, b.cz);
        Mat4 xf = Mat4::mul(Mat4::translate(b.cx, baseY, b.cz), Mat4::rotY(b.yaw));
        if (track.def->surface != Surface::Asphalt) {
            float h = std::min(32.f, b.height);
            if (track.def->surface == Surface::Gravel) {
                mb.boxNoBottom(xf, -b.halfW, -3, -b.halfL, b.halfW, h * .55f, b.halfL, col(0x733A2C), col(0xAD6944));
                mb.boxNoBottom(xf, -b.halfW*.7f, 0, -b.halfL*.8f, b.halfW*.7f, h, b.halfL*.8f, col(0x944C31), col(0xCB8255));
            } else {
                for (int k = -1; k <= 1; ++k) {
                    float x = k * b.halfW * .6f, z = k * b.halfL * .55f;
                    float top = h * (k == 0 ? .65f : .45f);
                    mb.boxNoBottom(xf, x-.35f, -2, z-.35f, x+.35f, top, z+.35f, col(0x503C30), col(0x503C30));
                    for (int tier = 0; tier < 3; ++tier) {
                        float w = std::min(2.5f, top * .22f) * (1.f - .28f*tier);
                        float y = top * (.20f + .24f*tier);
                        mb.boxNoBottom(xf, x-w, y, z-w, x+w, y+top*.32f, z+w, col(0x185144), col(0x387863));
                    }
                }
            }
            continue;
        }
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

    if (track.def->kenneyArena && assetMgr) return; // Track 3 uses Kenney Racing Kit overheadLights/grandStand/pitsOffice at pts[0]

    // ---- 4. Start / Finish neon gantry spanning pts[0] ----
    {
        const SplinePt& p = track.pts[0];
        float yaw = atan2f(p.tx, p.tz);
        Mat4 gm = Mat4::mul(Mat4::translate(p.x, 0.f, p.z), Mat4::rotY(yaw));
        float spanX = hw + 3.0f;
        Color steel = col(0x182129), fascia = col(0x121A21);
        Color gCyan = colEmissive(0x72D9D2, 0.95f);
        Color gMag  = colEmissive(0xB86D70, 0.95f);
        Color gAmb  = colEmissive(0xE0AD69, 0.95f);
        Color gRed  = colEmissive(0xB85A62, 0.98f);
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
        Color stand = col(0x1A252D), seatA = col(0x26333B), seatB = col(0x3B282F), roof = col(0x141E25);
        Color canopyNeon = colEmissive(0x22D8F2, 0.94f);
        Color sideNeon = colEmissive(0xB86D70, 0.92f);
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
        Color body = col(0x1A252D), plinth = col(0x121A21), roofCap = col(0x151F26);
        Color bayGlow = colEmissive(0xD0A36A, 0.88f);
        Color ctrlCool = colEmissive(0xCBE4FF, 0.94f);
        Color ctrlWarm = colEmissive(0xE0AD69, 0.94f);
        Color pitCyan = colEmissive(0x72D9D2, 0.94f);
        Color pitAmber = colEmissive(0xE0AD69, 0.94f);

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
