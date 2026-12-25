#pragma once

#include <cstdint>
#include <utility>
#include <vector>

// Static track content. Keep gameplay tuning values stable across refactors.
struct TrackDef {
    const char* name;
    float halfWidth;     // road half width (m)
    float gripMul;       // surface grip
    std::vector<std::pair<float, float>> ctrl; // control points
    int boostPadCount;
    float environmentTime;
    uint32_t fogRgb;
    float fogStart, fogEnd;
    float menuYaw;
    bool kenneyArena;
};

inline const TrackDef TRACK_DEFS[] = {
    {"落日山谷", 5.6f, 1.0f, {
        { -160, -100 }, { -20, -120 }, { 120, -110 }, { 205, -60 }, { 225, 10 }, { 180, 70 },
        { 110, 70 }, { 70, 115 }, { 15, 140 }, { -55, 125 }, { -85, 75 }, { -130, 55 },
        { -190, 70 }, { -230, 10 }, { -215, -55 }
    }, 5, 0.22f, 0x18262D, 125.f, 460.f, 0.56f, false},
    {"盘山公路", 5.0f, 0.96f, {
        { -140, -120 }, { 0, -130 }, { 130, -105 }, { 190, -45 }, { 165, 20 }, { 95, 40 },
        { 75, 100 }, { 20, 150 }, { -45, 135 }, { -70, 80 }, { -125, 65 }, { -175, 100 },
        { -225, 60 }, { -215, -10 }, { -185, -80 }
    }, 5, 0.58f, 0x17242B, 115.f, 430.f, 0.92f, false},
    {"霓虹竞技场", 6.2f, 1.04f, {
        { -170, -115 }, { 10, -118 }, { 170, -110 }, { 245, -55 }, { 245, 35 }, { 175, 95 },
        { 95, 75 }, { 35, 125 }, { -40, 145 }, { -120, 115 }, { -145, 50 }, { -215, 35 },
        { -245, -30 }, { -220, -90 }
    }, 6, 0.14f, 0x2A3268, 140.f, 520.f, 0.34f, true},
};
inline constexpr int TRACK_COUNT = sizeof(TRACK_DEFS) / sizeof(TRACK_DEFS[0]);
