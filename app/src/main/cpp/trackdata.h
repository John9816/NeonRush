#pragma once

#include <cstdint>
#include <utility>
#include <vector>

// Static track content. Keep gameplay tuning values stable across refactors.
enum class Surface { Asphalt, Gravel, Dirt };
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
    Surface surface = Surface::Asphalt;
    float sprintSeconds = 24.f;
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
    }, 5, 0.58f, 0x17242B, 115.f, 430.f, 0.92f, false, Surface::Asphalt, 26.f},
    {"霓虹竞技场", 6.2f, 1.04f, {
        { -170, -115 }, { 10, -118 }, { 170, -110 }, { 245, -55 }, { 245, 35 }, { 175, 95 },
        { 95, 75 }, { 35, 125 }, { -40, 145 }, { -120, 115 }, { -145, 50 }, { -215, 35 },
        { -245, -30 }, { -220, -90 }
    }, 6, 0.14f, 0x2A3268, 140.f, 520.f, 0.34f, true},
    {"赤峡拉力", 5.3f, 0.89f, {
        {-145,-130}, {-30,-146}, {85,-134}, {172,-85}, {222,-20}, {188,38},
        {119,15}, {64,41}, {94,110}, {40,158}, {-44,140}, {-106,86},
        {-175,107}, {-232,66}, {-210,1}, {-240,-65}, {-207,-112}
    }, 5, 0.30f, 0x57352A, 110.f, 415.f, 0.73f, false, Surface::Gravel, 32.f},
    {"松岭拉力", 4.9f, 0.84f, {
        {-120,-165}, {-25,-166}, {48,-113}, {128,-141}, {195,-103}, {175,-28},
        {220,42}, {194,115}, {126,145}, {64,99}, {-8,124}, {-74,171},
        {-144,133}, {-134,67}, {-66,14}, {-116,-32}, {-194,-9}, {-225,-80}, {-193,-143}
    }, 5, 0.48f, 0x173934, 95.f, 380.f, 1.10f, false, Surface::Dirt, 38.f},
};
inline constexpr int TRACK_COUNT = sizeof(TRACK_DEFS) / sizeof(TRACK_DEFS[0]);
