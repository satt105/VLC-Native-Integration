#pragma once

#include <functional>
#include <mutex>

#include "core/player_state.h"
#include "core/state_publisher.h"

namespace vni
{
enum class StopReason
{
    Interrupted,
    Finished,
    Unknown,   // decided from the position
};

class PlayerModel
{
public:
    using NowFn = std::function<Clock::time_point()>;

    explicit PlayerModel(StatePublisher& publisher, NowFn now = &Clock::now);

    PlayerModel(const PlayerModel&) = delete;
    PlayerModel& operator=(const PlayerModel&) = delete;

    void CloseMedia();

    void OpenMedia(TrackMetadata metadata);

    void SetPlaybackState(PlaybackState playback);

    // Published after a short delay so that moving to the next item does not flash "stopped".
    void SetStopped(StopReason reason);

    void SetMetadata(TrackMetadata metadata);
    void SetLength(microseconds length);
    void SetPosition(microseconds position);
    void SetRate(double rate);
    void SetCanSeek(bool can_seek);
    void SetNavigation(bool can_previous, bool can_next);
    void SetHasVideo(bool has_video);

private:
    template <typename Fn>
    void Update(Fn&& fn);

    template <typename Fn>
    void UpdateTimeline(Fn&& fn);

    [[nodiscard]] Timeline PublishedTimeline() const;
    void ResetTimeline(Clock::time_point now);
    void FreezePosition(Clock::time_point now);

    StatePublisher& publisher_;
    NowFn now_;

    std::mutex mutex_;
    PlayerState state_;
    Clock::time_point stop_deadline_{};
};
}
