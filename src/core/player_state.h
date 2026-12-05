#pragma once

#include <chrono>
#include <functional>
#include <string>

namespace vni
{
using Clock = std::chrono::steady_clock;
using std::chrono::microseconds;

enum class PlaybackState { Closed, Opening, Playing, Paused, Stopped };

struct TrackMetadata
{
    std::string title;
    std::string artist;
    std::string album;
    std::string artwork_url;
    std::string artwork_path;
    std::string media_path;   // the local file playing, if any

    bool operator==(const TrackMetadata&) const = default;
};

struct Timeline
{
    microseconds duration{ 0 };
    microseconds position{ 0 };
    double rate = 0.0;
    Clock::time_point anchor{};

    [[nodiscard]] microseconds ExtrapolatePosition(Clock::time_point now) const;
    [[nodiscard]] bool HasDuration() const { return duration > microseconds::zero(); }

    bool operator==(const Timeline&) const = default;
};

struct PlayerState
{
    PlaybackState playback = PlaybackState::Closed;
    bool can_seek = false;
    bool can_previous = false;
    bool can_next = false;
    bool has_video = false;
    TrackMetadata metadata;
    Timeline timeline;

    bool operator==(const PlayerState&) const = default;
};

enum class LogLevel { Debug, Warning, Error };
using Logger = std::function<void(LogLevel, const std::string&)>;

inline microseconds Timeline::ExtrapolatePosition(Clock::time_point now) const
{
    const auto elapsed = now > anchor ? now - anchor : Clock::duration::zero();

    auto advanced = position + std::chrono::duration_cast<microseconds>(elapsed * rate);
    if (advanced < microseconds::zero())
        advanced = microseconds::zero();
    if (HasDuration() && advanced > duration)
        advanced = duration;
    return advanced;
}
}
