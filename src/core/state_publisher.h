#pragma once

#include "core/player_state.h"

namespace vni
{
class StatePublisher
{
public:
    virtual ~StatePublisher() = default;

    // Called with VLC locks held: must return quickly and never call back into VLC.
    virtual void Publish(const PlayerState& state, Clock::time_point not_before) = 0;
};
}
