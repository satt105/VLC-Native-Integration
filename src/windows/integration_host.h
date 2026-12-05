#pragma once

#include <memory>

#include "core/playback_commands.h"
#include "core/player_state.h"
#include "core/settings.h"
#include "core/state_publisher.h"

namespace vni
{
[[nodiscard]] std::unique_ptr<StatePublisher> StartIntegrationHost(PlaybackCommands& commands,
                                                                   const Settings& settings, Logger log);
}
