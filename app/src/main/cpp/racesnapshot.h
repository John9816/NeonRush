#pragma once

#include <array>

struct Game;
using RaceSnapshot = std::array<float, 23>;
RaceSnapshot captureRaceSnapshot(const Game& game);
