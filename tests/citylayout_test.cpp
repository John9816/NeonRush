#include "../app/src/main/cpp/citylayout.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979f;

float catmull(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.f * p1) + (-p0 + p2) * t +
                   (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 +
                   (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3);
}

// Mirrors Track::build in app/src/main/cpp/game.cpp
std::vector<CityTrackPt> buildSpline(const std::vector<std::pair<float, float>>& ctrl) {
    const int n = int(ctrl.size());
    const int SUB = 26;
    std::vector<CityTrackPt> pts;
    pts.reserve(size_t(n * SUB));
    for (int i = 0; i < n; ++i) {
        auto p0 = ctrl[(i - 1 + n) % n];
        auto p1 = ctrl[i];
        auto p2 = ctrl[(i + 1) % n];
        auto p3 = ctrl[(i + 2) % n];
        for (int k = 0; k < SUB; ++k) {
            float t = float(k) / float(SUB);
            CityTrackPt s{};
            s.x = catmull(p0.first, p1.first, p2.first, p3.first, t);
            s.z = catmull(p0.second, p1.second, p2.second, p3.second, t);
            pts.push_back(s);
        }
    }
    const int m = int(pts.size());
    for (int i = 0; i < m; ++i) {
        CityTrackPt& a = pts[i];
        const CityTrackPt& b = pts[(i + 1) % m];
        float dx = b.x - a.x, dz = b.z - a.z;
        float len = std::sqrt(dx * dx + dz * dz);
        a.tx = dx / (len + 1e-6f);
        a.tz = dz / (len + 1e-6f);
        a.nx = -a.tz;
        a.nz = a.tx;
    }
    for (int i = 0; i < m; ++i) {
        CityTrackPt& b = pts[i];
        const CityTrackPt& c = pts[(i + 1) % m];
        float h0 = std::atan2(b.tx, b.tz);
        float h1 = std::atan2(c.tx, c.tz);
        float dh = h1 - h0;
        while (dh > kPi) dh -= 2.f * kPi;
        while (dh < -kPi) dh += 2.f * kPi;
        float seg = std::sqrt((c.x - b.x) * (c.x - b.x) + (c.z - b.z) * (c.z - b.z)) + 1e-4f;
        b.curvature = dh / seg;
    }
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<float> tmp(static_cast<size_t>(m));
        for (int i = 0; i < m; ++i) {
            tmp[i] = (pts[(i - 1 + m) % m].curvature + pts[i].curvature * 2.f + pts[(i + 1) % m].curvature) * 0.25f;
        }
        for (int i = 0; i < m; ++i) pts[i].curvature = tmp[i];
    }
    return pts;
}

void verifyLayoutInvariants(const char* name,
                            const std::vector<CityTrackPt>& pts,
                            float halfWidth,
                            uint32_t seed) {
    CityLayoutConfig cfg{};
    cfg.roadHalfWidth = halfWidth;
    cfg.seed = seed;

    auto exclusions = cityStartAreaExclusions(pts[0], halfWidth);
    CityLayout layout = buildCityLayout(pts, exclusions, cfg);

    // Must generate substantial city skyline on both sides
    assert(layout.row1Count >= 35);
    assert(layout.row2Count >= 20);
    assert(layout.buildings.size() == size_t(layout.row1Count + layout.row2Count));
    assert(layout.neonBuildingCount >= 15);
    assert(layout.lamps.size() >= 25);

    // Verify determinism: identical inputs -> bit-for-bit identical output
    CityLayout repeat = buildCityLayout(pts, exclusions, cfg);
    assert(repeat.buildings.size() == layout.buildings.size());
    assert(repeat.windows.size() == layout.windows.size());
    assert(repeat.lamps.size() == layout.lamps.size());
    for (size_t i = 0; i < layout.buildings.size(); ++i) {
        assert(layout.buildings[i].cx == repeat.buildings[i].cx);
        assert(layout.buildings[i].cz == repeat.buildings[i].cz);
        assert(layout.buildings[i].height == repeat.buildings[i].height);
        assert(layout.buildings[i].windowOffset == repeat.buildings[i].windowOffset);
        assert(layout.buildings[i].windowCount == repeat.buildings[i].windowCount);
        assert(layout.buildings[i].neon == repeat.buildings[i].neon);
    }
    for (size_t i = 0; i < layout.windows.size(); ++i) {
        assert(layout.windows[i].face == repeat.windows[i].face);
        assert(layout.windows[i].u0 == repeat.windows[i].u0);
        assert(layout.windows[i].y0 == repeat.windows[i].y0);
        assert(layout.windows[i].colorKind == repeat.windows[i].colorKind);
    }

    // Verify building road clearance (center, all 4 corners, and all 4 edge midpoints)
    const float requiredClearance = cfg.roadHalfWidth + cfg.minRoadMargin - 1e-3f;
    float observedMinCornerClearance = 1e9f;
    int warmWindows = 0, coolWindows = 0;
    int sidePos = 0, sideNeg = 0;

    for (size_t bi = 0; bi < layout.buildings.size(); ++bi) {
        const CityBuilding& b = layout.buildings[bi];
        assert(b.halfW > 0.f && b.halfL > 0.f && b.height >= 9.f);
        assert(b.windowCount >= 0 && b.windowCount <= cfg.maxWindowsPerBuilding);
        assert(b.windowOffset >= 0 && b.windowOffset + b.windowCount <= int(layout.windows.size()));
        if (b.side > 0) sidePos++; else sideNeg++;

        float corners[4][2];
        cityBuildingCorners(b, corners);
        for (int c = 0; c < 4; ++c) {
            float d = cityMinDistToTrack(corners[c][0], corners[c][1], pts);
            assert(d >= requiredClearance);
            if (d < observedMinCornerClearance) observedMinCornerClearance = d;

            int next = (c + 1) % 4;
            float mx = 0.5f * (corners[c][0] + corners[next][0]);
            float mz = 0.5f * (corners[c][1] + corners[next][1]);
            float dm = cityMinDistToTrack(mx, mz, pts);
            assert(dm >= requiredClearance);
        }

        // Verify exclusion zones (grandstand, pit garage, start gantry)
        float rad = cityBuildingRadius(b.halfW, b.halfL);
        for (const auto& z : exclusions) {
            float dx = b.cx - z.x, dz = b.cz - z.z;
            float dist = std::sqrt(dx * dx + dz * dz);
            assert(dist >= z.radius + rad - 1e-3f);
        }

        // Verify pairwise non-overlap
        for (size_t bj = bi + 1; bj < layout.buildings.size(); ++bj) {
            const CityBuilding& o = layout.buildings[bj];
            float dx = b.cx - o.cx, dz = b.cz - o.cz;
            float dist = std::sqrt(dx * dx + dz * dz);
            float minSep = rad + cityBuildingRadius(o.halfW, o.halfL) + cfg.buildingGap - 1e-3f;
            assert(dist >= minSep);
        }

        // Verify window coordinates stay strictly inside facade bounds
        for (int wi = 0; wi < b.windowCount; ++wi) {
            const CityWindow& w = layout.windows[size_t(b.windowOffset + wi)];
            assert(w.face >= 0 && w.face <= 3);
            float span = (w.face <= 1) ? b.halfL : b.halfW;
            assert(w.u0 >= -span && w.u1 <= span && w.u1 > w.u0);
            assert(w.y0 >= 2.0f && w.y1 <= b.height && w.y1 > w.y0);
            if (w.colorKind == 2) coolWindows++; else warmWindows++;
        }
    }

    assert(sidePos >= 20 && sideNeg >= 20);
    assert(int(layout.windows.size()) <= cfg.maxTotalWindowQuads);
    assert(warmWindows > 0 && coolWindows > 0);

    // Verify streetlamps: both sides present, safely outside barriers
    int lampLeft = 0, lampRight = 0;
    float minLampDist = 1e9f;
    for (const auto& l : layout.lamps) {
        float d = cityMinDistToTrack(l.x, l.z, pts);
        assert(d >= cfg.roadHalfWidth + 2.6f - 1e-3f);
        if (d < minLampDist) minLampDist = d;
        if (l.side > 0) lampLeft++; else lampRight++;
    }
    assert(lampLeft >= 10 && lampRight >= 10);

    std::printf("PASS [%s]: row1=%d row2=%d neon=%d windows=%zu (warm=%d cool=%d) lamps=%zu "
                "minCornerDist=%.2fm (req>=%.2fm) minLampDist=%.2fm\n",
                name, layout.row1Count, layout.row2Count, layout.neonBuildingCount,
                layout.windows.size(), warmWindows, coolWindows, layout.lamps.size(),
                observedMinCornerClearance, requiredClearance, minLampDist);
}

void testTightHairpinNoIntrusion() {
    // Synthetic narrow hairpin: opposite parallel legs separated by only 22m
    // (too narrow for a building between them, so buildings must only appear outside!)
    std::vector<std::pair<float, float>> hairpin = {
        { -100.f, -11.f }, { 0.f, -11.f }, { 100.f, -11.f },
        { 130.f, 0.f },
        { 100.f, 11.f }, { 0.f, 11.f }, { -100.f, 11.f },
        { -130.f, 0.f }
    };
    auto pts = buildSpline(hairpin);
    CityLayoutConfig cfg{};
    cfg.roadHalfWidth = 5.6f;
    cfg.minRoadMargin = 5.4f;
    cfg.seed = 0x13579BDFu;
    CityLayout layout = buildCityLayout(pts, {}, cfg);

    assert(!layout.buildings.empty());
    for (const auto& b : layout.buildings) {
        float corners[4][2];
        cityBuildingCorners(b, corners);
        for (int c = 0; c < 4; ++c) {
            float d = cityMinDistToTrack(corners[c][0], corners[c][1], pts);
            assert(d >= cfg.roadHalfWidth + cfg.minRoadMargin - 1e-3f);
        }
        // Specifically verify no building landed in the narrow median (|z| < 11, |x| < 90)
        assert(!(std::fabs(b.cx) < 90.f && std::fabs(b.cz) < 11.f));
    }
    std::printf("PASS [hairpin]: %zu buildings placed safely outside tight 22m hairpin median\n",
                layout.buildings.size());
}

void testWindowCapEnforcement() {
    std::vector<std::pair<float, float>> track0 = {
        { -160, -100 }, { -20, -120 }, { 120, -110 }, { 205, -60 }, { 225, 10 }, { 180, 70 },
        { 110, 70 }, { 70, 115 }, { 15, 140 }, { -55, 125 }, { -85, 75 }, { -130, 55 },
        { -190, 70 }, { -230, 10 }, { -215, -55 }
    };
    auto pts = buildSpline(track0);
    CityLayoutConfig cfg{};
    cfg.roadHalfWidth = 5.6f;
    cfg.maxTotalWindowQuads = 120;
    cfg.maxWindowsPerBuilding = 4;
    CityLayout layout = buildCityLayout(pts, cityStartAreaExclusions(pts[0], 5.6f), cfg);
    assert(int(layout.windows.size()) <= 120);
    for (const auto& b : layout.buildings) {
        assert(b.windowCount <= 4);
    }
    std::printf("PASS [window-cap]: tight cap 120 enforced (actual=%zu)\n", layout.windows.size());
}

} // namespace

int main() {
    std::vector<std::pair<float, float>> track0 = {
        { -160, -100 }, { -20, -120 }, { 120, -110 }, { 205, -60 }, { 225, 10 }, { 180, 70 },
        { 110, 70 }, { 70, 115 }, { 15, 140 }, { -55, 125 }, { -85, 75 }, { -130, 55 },
        { -190, 70 }, { -230, 10 }, { -215, -55 }
    };
    std::vector<std::pair<float, float>> track1 = {
        { -140, -120 }, { 0, -130 }, { 130, -105 }, { 190, -45 }, { 165, 20 }, { 95, 40 },
        { 75, 100 }, { 20, 150 }, { -45, 135 }, { -70, 80 }, { -125, 65 }, { -175, 100 },
        { -225, 60 }, { -215, -10 }, { -185, -80 }
    };

    std::vector<std::pair<float, float>> track2 = {
        { -170, -115 }, { 10, -118 }, { 170, -110 }, { 245, -55 }, { 245, 35 }, { 175, 95 },
        { 95, 75 }, { 35, 125 }, { -40, 145 }, { -120, 115 }, { -145, 50 }, { -215, 35 },
        { -245, -30 }, { -220, -90 }
    };

    verifyLayoutInvariants("track0-sunset-valley", buildSpline(track0), 5.6f, 0x4E454F4Eu);
    verifyLayoutInvariants("track1-mountain-pass", buildSpline(track1), 5.0f, 0x4E454F4Eu ^ 0x9E3779B9u);
    verifyLayoutInvariants("track2-neon-arena", buildSpline(track2), 6.2f, 0x4E454F4Eu ^ (2u * 0x9E3779B9u));
    testTightHairpinNoIntrusion();
    testWindowCapEnforcement();
    std::puts("PASS: all city layout invariants verified");
    return 0;
}
