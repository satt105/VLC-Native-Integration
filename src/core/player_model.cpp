#include "core/player_model.h"

#include <utility>

namespace vni
{
namespace
{
constexpr auto kStopGrace = std::chrono::milliseconds{ 300 };

constexpr auto kEndTolerance = std::chrono::seconds{ 1 };
}

PlayerModel::PlayerModel(StatePublisher& publisher, NowFn now)
    : publisher_{ publisher }
    , now_{ std::move(now) }
{
}

// Publishing under the lock keeps snapshots in order.
template <typename Fn>
void PlayerModel::Update(Fn&& fn)
{
    std::lock_guard lock{ mutex_ };
    const auto now = now_();
    std::forward<Fn>(fn)(now);

    PlayerState snapshot = state_;
    snapshot.timeline = PublishedTimeline();
    const auto not_before = state_.playback == PlaybackState::Stopped ? stop_deadline_ : now;
    publisher_.Publish(snapshot, not_before);
}

template <typename Fn>
void PlayerModel::UpdateTimeline(Fn&& fn)
{
    Update([&](Clock::time_point now)
    {
        if (state_.playback != PlaybackState::Stopped)
            fn(now);
    });
}

Timeline PlayerModel::PublishedTimeline() const
{
    Timeline timeline = state_.timeline;
    if (state_.playback != PlaybackState::Playing)
        timeline.rate = 0.0;
    return timeline;
}

void PlayerModel::ResetTimeline(Clock::time_point now)
{
    state_.timeline = { .rate = 1.0, .anchor = now };
}

void PlayerModel::FreezePosition(Clock::time_point now)
{
    state_.timeline.position = PublishedTimeline().ExtrapolatePosition(now);
    state_.timeline.anchor = now;
}

void PlayerModel::CloseMedia()
{
    Update([&](Clock::time_point now)
    {
        state_.playback = PlaybackState::Closed;
        state_.metadata = {};
        state_.has_video = false;
        ResetTimeline(now);
    });
}

void PlayerModel::OpenMedia(TrackMetadata metadata)
{
    Update([&](Clock::time_point now)
    {
        state_.playback = PlaybackState::Opening;
        state_.metadata = std::move(metadata);
        state_.has_video = false;
        ResetTimeline(now);
    });
}

void PlayerModel::SetPlaybackState(PlaybackState playback)
{
    Update([&](Clock::time_point now)
    {
        FreezePosition(now);
        if (playback == PlaybackState::Opening)
            state_.timeline.position = {};
        state_.playback = playback;
    });
}

void PlayerModel::SetStopped(StopReason reason)
{
    Update([&](Clock::time_point now)
    {
        if (state_.playback == PlaybackState::Closed)
            return;

        Timeline& timeline = state_.timeline;
        const bool finished = reason == StopReason::Finished
            || (reason == StopReason::Unknown && timeline.HasDuration()
                && PublishedTimeline().ExtrapolatePosition(now) >= timeline.duration - kEndTolerance);

        state_.playback = PlaybackState::Stopped;
        timeline.position = finished ? timeline.duration : microseconds::zero();
        timeline.anchor = now;
        stop_deadline_ = now + kStopGrace;
    });
}

void PlayerModel::SetMetadata(TrackMetadata metadata)
{
    Update([&](Clock::time_point) { state_.metadata = std::move(metadata); });
}

void PlayerModel::SetLength(microseconds length)
{
    UpdateTimeline([&](Clock::time_point) { state_.timeline.duration = length; });
}

void PlayerModel::SetPosition(microseconds position)
{
    UpdateTimeline([&](Clock::time_point now)
    {
        state_.timeline.position = position;
        state_.timeline.anchor = now;
    });
}

void PlayerModel::SetRate(double rate)
{
    UpdateTimeline([&](Clock::time_point now)
    {
        FreezePosition(now);
        state_.timeline.rate = rate;
    });
}

void PlayerModel::SetCanSeek(bool can_seek)
{
    Update([&](Clock::time_point) { state_.can_seek = can_seek; });
}

void PlayerModel::SetNavigation(bool can_previous, bool can_next)
{
    Update([&](Clock::time_point)
    {
        state_.can_previous = can_previous;
        state_.can_next = can_next;
    });
}

void PlayerModel::SetHasVideo(bool has_video)
{
    Update([&](Clock::time_point) { state_.has_video = has_video; });
}
}
