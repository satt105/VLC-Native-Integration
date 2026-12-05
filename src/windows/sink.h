#pragma once

#include "core/player_state.h"

namespace vni
{
class Sink
{
public:
    virtual ~Sink() = default;

    virtual void Apply(const PlayerState& state) = 0;
};
}
