#pragma once

#include <cstdint>

#include "core/player_state.h"

namespace vni
{
struct TaskbarProgress
{
    enum class Kind { None, Normal, Paused };

    Kind kind = Kind::None;
    std::uint64_t completed = 0;
    std::uint64_t total = 0;

    bool operator==(const TaskbarProgress&) const = default;
};

[[nodiscard]] TaskbarProgress ComputeTaskbarProgress(const PlayerState& state, Clock::time_point now);
}
