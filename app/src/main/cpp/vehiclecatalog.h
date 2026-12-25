#pragma once

#include <cstdint>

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

inline constexpr CarSpec CAR_SPECS[] = {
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
inline constexpr int NUM_SPECS = sizeof(CAR_SPECS) / sizeof(CAR_SPECS[0]);

