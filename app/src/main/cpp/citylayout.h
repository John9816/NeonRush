// Procedural night-city layout generator (header-only, no GL/Android deps).
// Produces deterministic, collision-checked city buildings, lit window quads,
// and alternating streetlamps around any closed Catmull-Rom circuit.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct CityTrackPt {
    float x = 0.f;
    float z = 0.f;
    float tx = 0.f;
    float tz = 1.f;
    float nx = -1.f;
    float nz = 0.f;
    float curvature = 0.f;
};

struct CityExclusionZone {
    float x = 0.f;
    float z = 0.f;
    float radius = 0.f;
};

enum class NeonPalette : uint8_t {
    None = 0,
    Cyan = 1,
    Magenta = 2,
    Amber = 3,
};

struct CityBuilding {
    float cx = 0.f;
    float cz = 0.f;
    float yaw = 0.f;         // radians; local +Z aligns with (tx, tz), local +X aligns with (-nx, -nz)
    float halfW = 5.f;       // half depth along local X
    float halfL = 7.f;       // half frontage along local Z
    float height = 18.f;     // main roof height above ground (m)
    float crownHeight = 0.f; // optional rooftop penthouse height (0 = none)
    int side = 1;            // +1 on +n side of source segment, -1 on -n side
    uint8_t facadeStyle = 0; // 0..4 dark architectural color variant
    uint8_t tier = 0;        // 0 = roadside mid-rise, 1 = outer skyline high-rise
    NeonPalette neon = NeonPalette::None;
    bool verticalNeon = false;
    int windowOffset = 0;    // start index in CityLayout::windows
    int windowCount = 0;     // number of lit window quads for this building
};

struct CityWindow {
    int face = 0;            // 0 = +X, 1 = -X, 2 = +Z, 3 = -Z (in building local coords)
    float u0 = 0.f;          // horizontal start along face
    float u1 = 0.f;          // horizontal end along face
    float y0 = 0.f;          // vertical bottom above ground
    float y1 = 0.f;          // vertical top above ground
    uint8_t colorKind = 0;   // 0 = warm yellow, 1 = warm amber, 2 = cool white
};

struct CityLamp {
    float x = 0.f;
    float z = 0.f;
    float yaw = 0.f;         // aligns with local track tangent
    float armLen = 2.6f;     // cantilever arm length toward road
    float height = 7.6f;     // pole height (m)
    int side = 1;            // +1 on +n side (local +X points to road), -1 on -n side (local -X points to road)
};

struct CityLayoutConfig {
    float roadHalfWidth = 5.6f;
    float minRoadMargin = 5.4f;     // min clearance from road edge to ANY building corner (barrier is at +2.3m)
    float buildingGap = 1.6f;       // min gap between building bounding circles
    int maxRow1Buildings = 86;      // roadside mid-rise cap
    int maxRow2Buildings = 54;      // outer skyline tower cap
    int maxTotalWindowQuads = 2200; // hard global cap on lit window quads
    int maxWindowsPerBuilding = 24; // hard per-building cap on lit window quads
    uint32_t seed = 0x4E454F4Eu;    // deterministic seed ("NEON")
};

struct CityLayout {
    std::vector<CityBuilding> buildings;
    std::vector<CityWindow> windows;
    std::vector<CityLamp> lamps;
    int row1Count = 0;
    int row2Count = 0;
    int neonBuildingCount = 0;
};

struct CityRng {
    uint32_t s = 0x4E454F4Eu;
    explicit CityRng(uint32_t seed) : s(seed ? seed : 0x6D2B79F5u) {}
    inline uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    inline float f01() { return float(next() & 0xFFFFFFu) / 16777216.f; }
    inline float range(float a, float b) { return a + (b - a) * f01(); }
    inline int rangeInt(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + int(next() % uint32_t(hi - lo + 1));
    }
};

inline float cityPointToSegDistSq(float px, float pz, float ax, float az, float bx, float bz) {
    float abx = bx - ax;
    float abz = bz - az;
    float len2 = abx * abx + abz * abz;
    float t = (len2 > 1e-8f) ? ((px - ax) * abx + (pz - az) * abz) / len2 : 0.f;
    if (t < 0.f) t = 0.f;
    else if (t > 1.f) t = 1.f;
    float dx = px - (ax + abx * t);
    float dz = pz - (az + abz * t);
    return dx * dx + dz * dz;
}

// Exact minimum distance from world XZ point (px, pz) to the closed track centerline polyline.
inline float cityMinDistToTrack(float px, float pz, const std::vector<CityTrackPt>& pts) {
    const size_t n = pts.size();
    if (n == 0) return 1e9f;
    if (n == 1) {
        float dx = px - pts[0].x, dz = pz - pts[0].z;
        return std::sqrt(dx * dx + dz * dz);
    }
    float bestSq = 1e30f;
    for (size_t i = 0; i < n; ++i) {
        const CityTrackPt& a = pts[i];
        const CityTrackPt& b = pts[(i + 1) % n];
        float d2 = cityPointToSegDistSq(px, pz, a.x, a.z, b.x, b.z);
        if (d2 < bestSq) bestSq = d2;
    }
    return std::sqrt(bestSq);
}

inline float cityBuildingRadius(float halfW, float halfL) {
    return std::sqrt(halfW * halfW + halfL * halfL);
}

// Compute the 4 world-space XZ corners of a building footprint.
inline void cityBuildingCorners(const CityBuilding& b, float outXZ[4][2]) {
    float c = std::cos(b.yaw);
    float s = std::sin(b.yaw);
    // Matches Mat4::rotY(yaw): local +X -> (c, -s), local +Z -> (s, c)
    const float sx[4] = { -1.f,  1.f,  1.f, -1.f };
    const float sz[4] = { -1.f, -1.f,  1.f,  1.f };
    for (int i = 0; i < 4; ++i) {
        float lx = sx[i] * b.halfW;
        float lz = sz[i] * b.halfL;
        outXZ[i][0] = b.cx + c * lx + s * lz;
        outXZ[i][1] = b.cz - s * lx + c * lz;
    }
}

// Exclusion zones around the start/finish straight (grandstand on +n, pit garage on -n).
inline std::vector<CityExclusionZone> cityStartAreaExclusions(const CityTrackPt& startPt, float roadHalfWidth) {
    std::vector<CityExclusionZone> zones;
    zones.reserve(7);
    // Grandstand on +n side (hw + 6.5 .. hw + 16, z in [-23, 23])
    for (float along : { -18.f, 0.f, 18.f }) {
        float off = roadHalfWidth + 12.f;
        zones.push_back({
            startPt.x + startPt.nx * off + startPt.tx * along,
            startPt.z + startPt.nz * off + startPt.tz * along,
            13.5f
        });
    }
    // Pit garage on -n side (hw + 13 .. hw + 24, z in [-27, 27])
    for (float along : { -20.f, 0.f, 20.f }) {
        float off = -(roadHalfWidth + 18.f);
        zones.push_back({
            startPt.x + startPt.nx * off + startPt.tx * along,
            startPt.z + startPt.nz * off + startPt.tz * along,
            14.0f
        });
    }
    // Start gantry tower clearance directly beside pts[0]
    zones.push_back({ startPt.x, startPt.z, roadHalfWidth + 9.0f });
    return zones;
}

inline bool cityCanPlaceBuilding(float cx, float cz, float halfW, float halfL,
                                 const std::vector<CityTrackPt>& pts,
                                 const std::vector<CityExclusionZone>& exclusions,
                                 const std::vector<CityBuilding>& existing,
                                 const CityLayoutConfig& cfg) {
    const float radius = cityBuildingRadius(halfW, halfL);
    // Conservative triangle-inequality guarantee: every point inside the oriented box
    // is at least (roadHalfWidth + minRoadMargin) away from every point on the entire closed track.
    const float minCenterDist = cfg.roadHalfWidth + cfg.minRoadMargin + radius;
    if (cityMinDistToTrack(cx, cz, pts) < minCenterDist) return false;

    for (const auto& z : exclusions) {
        float dx = cx - z.x;
        float dz = cz - z.z;
        float minD = z.radius + radius;
        if (dx * dx + dz * dz < minD * minD) return false;
    }

    for (const auto& other : existing) {
        float dx = cx - other.cx;
        float dz = cz - other.cz;
        float minD = radius + cityBuildingRadius(other.halfW, other.halfL) + cfg.buildingGap;
        if (dx * dx + dz * dz < minD * minD) return false;
    }
    return true;
}

inline void cityEmitBuildingWindows(CityBuilding& b, int budget, CityRng& rng, std::vector<CityWindow>& out) {
    b.windowOffset = int(out.size());
    b.windowCount = 0;
    if (budget <= 0) return;

    const float lobbyH = 2.8f;
    const float topPad = 1.6f;
    const float floorStep = 3.2f;
    const float winH = 1.32f;
    if (b.height <= lobbyH + topPad + winH) return;

    const int maxFloors = std::max(1, int((b.height - lobbyH - topPad) / floorStep));
    // Order faces so the street-facing wall and oncoming/receding end walls get priority.
    // Remember: local +X = -n (faces road when side == +1), local -X = +n (faces road when side == -1).
    const int streetFace = (b.side >= 0) ? 0 : 1;
    const int backFace = (b.side >= 0) ? 1 : 0;
    const int faceOrder[4] = { streetFace, 2, 3, backFace };

    // Choose a stride through floors so tall skyscrapers have glowing windows all the way up
    // instead of lighting only the bottom floors and exhausting the per-building budget.
    const int maxRows = (b.tier == 1) ? 7 : 5;
    const int floorStride = std::max(1, (maxFloors + maxRows - 1) / maxRows);

    int emitted = 0;
    for (int fi = 0; fi < 4 && emitted < budget; ++fi) {
        const int face = faceOrder[fi];
        const bool isBack = (fi == 3);
        // Back face only gets sparse windows on tall skyline towers (visible across the circuit).
        if (isBack && b.tier == 0 && budget - emitted < 4) continue;

        const float faceHalfSpan = (face <= 1) ? b.halfL : b.halfW;
        const float edgePad = 1.1f;
        const float usable = 2.f * (faceHalfSpan - edgePad);
        if (usable < 1.6f) continue;

        const float colStep = (b.tier == 1) ? 3.4f : 3.0f;
        const int cols = std::max(1, std::min(5, int(usable / colStep)));
        const float cellW = usable / float(cols);
        const float litChance = isBack ? 0.24f : (fi == 0 ? 0.48f : 0.36f);

        for (int fl = 0; fl < maxFloors && emitted < budget; fl += floorStride) {
            float y0 = lobbyH + float(fl) * floorStep;
            float y1 = y0 + winH;
            if (y1 > b.height - topPad) break;

            for (int c = 0; c < cols && emitted < budget; ++c) {
                if (rng.f01() > litChance) continue;

                // Occasionally merge two adjacent lit bays into one horizontal window band
                // for architectural variety and lower triangle count.
                int spanCols = 1;
                if (c + 1 < cols && rng.f01() < 0.35f) {
                    spanCols = 2;
                }
                float pad = std::min(0.32f, cellW * 0.16f);
                float u0 = -faceHalfSpan + edgePad + float(c) * cellW + pad;
                float u1 = -faceHalfSpan + edgePad + float(c + spanCols) * cellW - pad;
                if (u1 - u0 < 0.45f) continue;

                float colorRoll = rng.f01();
                uint8_t colorKind = (colorRoll < 0.50f) ? 0 : (colorRoll < 0.72f ? 1 : 2);
                out.push_back({ face, u0, u1, y0, y1, colorKind });
                ++emitted;
                if (spanCols == 2) ++c;
            }
        }
    }
    b.windowCount = emitted;
}

inline CityLayout buildCityLayout(const std::vector<CityTrackPt>& pts,
                                  const std::vector<CityExclusionZone>& exclusions,
                                  const CityLayoutConfig& cfg) {
    CityLayout layout;
    const int n = int(pts.size());
    if (n < 4) return layout;

    CityRng rng(cfg.seed);
    layout.buildings.reserve(size_t(cfg.maxRow1Buildings + cfg.maxRow2Buildings));

    // ---- Pass 1: Roadside mid-rise urban blocks (both sides of the circuit) ----
    const int row1Step = 8;
    for (int i = 0; i < n && layout.row1Count < cfg.maxRow1Buildings; i += row1Step) {
        for (int side = -1; side <= 1; side += 2) {
            if (layout.row1Count >= cfg.maxRow1Buildings) break;
            // Small deterministic jitter along the spline for organic urban rhythm
            int idx = (i + rng.rangeInt(0, 3)) % n;
            const CityTrackPt& p = pts[idx];

            // Inside of a sharp corner: side * curvature < 0
            const bool sharpInnerCorner = (float(side) * p.curvature < -0.011f);
            float halfW = rng.range(4.2f, 7.2f);
            float halfL = rng.range(5.4f, 10.0f);
            float radius = cityBuildingRadius(halfW, halfL);

            float extraSetback = rng.range(0.6f, 4.4f) + (sharpInnerCorner ? 3.8f : 0.f);
            float dist = cfg.roadHalfWidth + cfg.minRoadMargin + radius + extraSetback;
            float cx = p.x + p.nx * float(side) * dist;
            float cz = p.z + p.nz * float(side) * dist;

            if (!cityCanPlaceBuilding(cx, cz, halfW, halfL, pts, exclusions, layout.buildings, cfg)) {
                // Retry once slightly further back if a bend crowded the first candidate
                dist += 4.5f;
                cx = p.x + p.nx * float(side) * dist;
                cz = p.z + p.nz * float(side) * dist;
                if (!cityCanPlaceBuilding(cx, cz, halfW, halfL, pts, exclusions, layout.buildings, cfg)) {
                    continue;
                }
            }

            CityBuilding b{};
            b.cx = cx;
            b.cz = cz;
            b.yaw = std::atan2(p.tx, p.tz);
            b.halfW = halfW;
            b.halfL = halfL;
            b.height = sharpInnerCorner ? rng.range(9.5f, 15.0f) : rng.range(11.5f, 26.5f);
            b.crownHeight = (rng.f01() < 0.45f) ? rng.range(1.6f, 3.4f) : 0.f;
            b.side = side;
            b.facadeStyle = uint8_t(rng.rangeInt(0, 4));
            b.tier = 0;

            float neonRoll = rng.f01();
            if (neonRoll < 0.42f) {
                float pal = rng.f01();
                b.neon = (pal < 0.44f) ? NeonPalette::Cyan
                       : (pal < 0.78f) ? NeonPalette::Magenta
                                       : NeonPalette::Amber;
                b.verticalNeon = (rng.f01() < 0.35f);
                layout.neonBuildingCount++;
            }

            layout.buildings.push_back(b);
            layout.row1Count++;
        }
    }

    // ---- Pass 2: Outer skyline high-rises framing the dusk horizon ----
    const int row2Step = 10;
    for (int i = 0; i < n && layout.row2Count < cfg.maxRow2Buildings; i += row2Step) {
        for (int side = -1; side <= 1; side += 2) {
            if (layout.row2Count >= cfg.maxRow2Buildings) break;
            int idx = (i + rng.rangeInt(0, 5)) % n;
            const CityTrackPt& p = pts[idx];

            float halfW = rng.range(6.4f, 11.2f);
            float halfL = rng.range(6.8f, 12.2f);
            float radius = cityBuildingRadius(halfW, halfL);

            float dist = cfg.roadHalfWidth + 24.f + radius + rng.range(0.f, 34.f);
            float cx = p.x + p.nx * float(side) * dist;
            float cz = p.z + p.nz * float(side) * dist;

            if (!cityCanPlaceBuilding(cx, cz, halfW, halfL, pts, exclusions, layout.buildings, cfg)) {
                continue;
            }

            CityBuilding b{};
            b.cx = cx;
            b.cz = cz;
            // Align outer towers to either local street or 90-degree city blocks
            b.yaw = (rng.f01() < 0.55f) ? std::atan2(p.tx, p.tz) : (float(rng.rangeInt(0, 3)) * 1.5707963f);
            b.halfW = halfW;
            b.halfL = halfL;
            b.height = rng.range(28.f, 64.f);
            b.crownHeight = (rng.f01() < 0.65f) ? rng.range(2.6f, 6.2f) : 0.f;
            b.side = side;
            b.facadeStyle = uint8_t(rng.rangeInt(0, 4));
            b.tier = 1;

            float neonRoll = rng.f01();
            if (neonRoll < 0.50f) {
                float pal = rng.f01();
                b.neon = (pal < 0.45f) ? NeonPalette::Cyan
                       : (pal < 0.78f) ? NeonPalette::Magenta
                                       : NeonPalette::Amber;
                b.verticalNeon = (rng.f01() < 0.45f);
                layout.neonBuildingCount++;
            }

            layout.buildings.push_back(b);
            layout.row2Count++;
        }
    }

    // ---- Pass 3: Distribute lit window quads fairly under the hard global cap ----
    const int totalBldgs = int(layout.buildings.size());
    if (totalBldgs > 0 && cfg.maxTotalWindowQuads > 0) {
        layout.windows.reserve(size_t(cfg.maxTotalWindowQuads));
        const int baseQuota = std::min(cfg.maxWindowsPerBuilding,
                                       std::max(1, cfg.maxTotalWindowQuads / totalBldgs));
        for (int bi = 0; bi < totalBldgs; ++bi) {
            int remainingGlobal = cfg.maxTotalWindowQuads - int(layout.windows.size());
            if (remainingGlobal <= 0) break;
            int remainingBldgs = totalBldgs - bi;
            // Share any leftover budget from shorter buildings with subsequent taller buildings
            int fairShare = std::max(baseQuota, remainingGlobal / remainingBldgs);
            int budget = std::min({ cfg.maxWindowsPerBuilding, fairShare, remainingGlobal });
            cityEmitBuildingWindows(layout.buildings[bi], budget, rng, layout.windows);
        }
    }

    // ---- Pass 4: Alternating streetlamps along both sides of the circuit ----
    const int lampStep = 11;
    int lampToggle = 0;
    const float lampOffset = cfg.roadHalfWidth + 3.4f;
    const float lampMinSafe = cfg.roadHalfWidth + 2.6f; // stays behind barrier (+2.3m) everywhere
    for (int i = 5; i < n - 4; i += lampStep) {
        const CityTrackPt& p = pts[i];
        int side = (lampToggle % 2 == 0) ? 1 : -1;
        lampToggle++;

        float lx = p.x + p.nx * float(side) * lampOffset;
        float lz = p.z + p.nz * float(side) * lampOffset;
        if (cityMinDistToTrack(lx, lz, pts) < lampMinSafe) {
            // Try the opposite side if an inner hairpin squeezed this side
            side = -side;
            lx = p.x + p.nx * float(side) * lampOffset;
            lz = p.z + p.nz * float(side) * lampOffset;
            if (cityMinDistToTrack(lx, lz, pts) < lampMinSafe) continue;
        }

        CityLamp lamp{};
        lamp.x = lx;
        lamp.z = lz;
        lamp.yaw = std::atan2(p.tx, p.tz);
        lamp.armLen = 2.6f;
        lamp.height = 7.6f;
        lamp.side = side;
        layout.lamps.push_back(lamp);
    }

    return layout;
}
