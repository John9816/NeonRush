#pragma once

#include <array>

struct Game;
using RaceSnapshot = std::array<float, 20>;
RaceSnapshot captureRaceSnapshot(const Game& game);
