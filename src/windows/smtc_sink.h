#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include "core/playback_commands.h"
#include "core/player_state.h"
#include "windows/host_window.h"
#include "windows/sink.h"

namespace vni
{
class SmtcSink final : public Sink
{
public:
    SmtcSink(PlaybackCommands& commands, Logger log, bool default_artwork);
    ~SmtcSink() override;

    SmtcSink(const SmtcSink&) = delete;
    SmtcSink& operator=(const SmtcSink&) = delete;

    void Apply(const PlayerState& next) override;

private:
    void Hide();
    void PushMetadata(const TrackMetadata& metadata, bool has_video);
    void PushTimeline(const Timeline& timeline);
    winrt::Windows::Storage::Streams::RandomAccessStreamReference MakeThumbnail(const TrackMetadata& metadata, bool has_video);

    PlaybackCommands& commands_;
    Logger log_;

    HostWindow window_;
    winrt::Windows::Media::SystemMediaTransportControls smtc_{ nullptr };
    winrt::Windows::Media::SystemMediaTransportControlsDisplayUpdater display_{ nullptr };
    winrt::Windows::Storage::Streams::RandomAccessStreamReference default_art_{ nullptr };
    std::string thumbnail_path_;
    std::vector<std::byte> thumbnail_;
    winrt::event_token button_token_{};
    winrt::event_token position_token_{};

    std::optional<PlayerState> pushed_;
};
}
