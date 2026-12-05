#include "core/taskbar_progress.h"

#include <algorithm>

namespace vni
{
TaskbarProgress ComputeTaskbarProgress(const PlayerState& state, Clock::time_point now)
{
    using std::chrono::duration_cast;
    using std::chrono::milliseconds;

    TaskbarProgress progress;
    switch (state.playback)
    {
    case PlaybackState::Playing: progress.kind = TaskbarProgress::Kind::Normal; break;
    case PlaybackState::Paused:  progress.kind = TaskbarProgress::Kind::Paused; break;
    case PlaybackState::Closed:
    case PlaybackState::Opening:
    case PlaybackState::Stopped: return progress;
    }

    const auto total = duration_cast<milliseconds>(state.timeline.duration).count();
    if (total <= 0)
        return {};

    const auto completed = duration_cast<milliseconds>(state.timeline.ExtrapolatePosition(now)).count();
    progress.total = static_cast<std::uint64_t>(total);
    progress.completed = static_cast<std::uint64_t>(std::clamp<long long>(completed, 0, total));
    return progress;
}
}
