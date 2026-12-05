#include "windows/smtc_sink.h"

#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <new>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <objidl.h>
#include <shcore.h>
#include <shlwapi.h>
#include <systemmediatransportcontrolsinterop.h>

#include "windows/exception_message.h"
#include "windows/host_icon.h"
#include "windows/video_thumbnail.h"

using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Media;
using namespace winrt::Windows::Storage::Streams;

namespace vni
{
namespace
{
constexpr auto kPositionTolerance = std::chrono::milliseconds{ 100 };

MediaPlaybackStatus ToSmtcStatus(PlaybackState state)
{
    switch (state)
    {
    case PlaybackState::Opening: return MediaPlaybackStatus::Changing;
    case PlaybackState::Playing: return MediaPlaybackStatus::Playing;
    case PlaybackState::Paused:  return MediaPlaybackStatus::Paused;
    case PlaybackState::Stopped: return MediaPlaybackStatus::Stopped;
    case PlaybackState::Closed:  return MediaPlaybackStatus::Closed;
    }
    std::unreachable();
}

std::string_view ToLogName(PlaybackState state)
{
    switch (state)
    {
    case PlaybackState::Opening: return "opening";
    case PlaybackState::Playing: return "playing";
    case PlaybackState::Paused:  return "paused";
    case PlaybackState::Stopped: return "stopped";
    case PlaybackState::Closed:  return "closed";
    }
    std::unreachable();
}

bool NeedsTimelinePush(const Timeline& pushed, const Timeline& next)
{
    if (pushed.duration != next.duration || pushed.rate != next.rate)
        return true;

    const auto now = Clock::now();
    return std::chrono::abs(pushed.ExtrapolatePosition(now) - next.ExtrapolatePosition(now)) > kPositionTolerance;
}

RandomAccessStreamReference MakeArtworkStream(std::span<const std::byte> bytes)
{
    winrt::com_ptr<IStream> memory;
    memory.attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()), static_cast<UINT>(bytes.size())));
    if (!memory)
        throw std::bad_alloc{};

    IRandomAccessStream stream{ nullptr };
    winrt::check_hresult(CreateRandomAccessStreamOverStream(memory.get(), BSOS_DEFAULT,
                                                             winrt::guid_of<IRandomAccessStream>(), winrt::put_abi(stream)));
    return RandomAccessStreamReference::CreateFromStream(stream);
}

std::vector<std::byte> ReadFileBytes(const std::string& utf8_path)
{
    const std::filesystem::path path{ std::u8string_view{ reinterpret_cast<const char8_t*>(utf8_path.data()), utf8_path.size() } };
    std::ifstream file{ path, std::ios::binary };
    if (!file)
        throw std::runtime_error{ "cannot open " + utf8_path };

    std::vector<std::byte> bytes(static_cast<std::size_t>(std::filesystem::file_size(path)));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file)
        throw std::runtime_error{ "cannot read " + utf8_path };
    return bytes;
}
}

SmtcSink::SmtcSink(PlaybackCommands& commands, Logger log, bool default_artwork)
    : commands_{ commands }
    , log_{ std::move(log) }
{
    const auto interop = winrt::get_activation_factory<SystemMediaTransportControls, ISystemMediaTransportControlsInterop>();
    winrt::check_hresult(interop->GetForWindow(window_.Handle(), winrt::guid_of<SystemMediaTransportControls>(),
                                               winrt::put_abi(smtc_)));
    display_ = smtc_.DisplayUpdater();

    button_token_ = smtc_.ButtonPressed([this](auto&&, const SystemMediaTransportControlsButtonPressedEventArgs& args)
    {
        switch (args.Button())
        {
        case SystemMediaTransportControlsButton::Play:        commands_.Play(); break;
        case SystemMediaTransportControlsButton::Pause:       commands_.Pause(); break;
        case SystemMediaTransportControlsButton::Stop:        commands_.Stop(); break;
        case SystemMediaTransportControlsButton::Next:        commands_.Next(); break;
        case SystemMediaTransportControlsButton::Previous:    commands_.Previous(); break;
        case SystemMediaTransportControlsButton::FastForward: commands_.SkipForward(); break;
        case SystemMediaTransportControlsButton::Rewind:      commands_.SkipBackward(); break;
        default: break;
        }
    });

    position_token_ = smtc_.PlaybackPositionChangeRequested([this](auto&&, const PlaybackPositionChangeRequestedEventArgs& args)
    {
        commands_.SeekTo(std::chrono::duration_cast<microseconds>(args.RequestedPlaybackPosition()));
    });

    smtc_.IsPlayEnabled(true);
    smtc_.IsPauseEnabled(true);
    smtc_.IsStopEnabled(true);
    Hide();

    if (default_artwork)
    {
        if (const std::vector<std::byte> icon = ReadHostIcon(); !icon.empty())
        {
            default_art_ = MakeArtworkStream(icon);
            log_(LogLevel::Debug, std::format("media controls: default artwork {} bytes", icon.size()));
        }
    }
}

SmtcSink::~SmtcSink()
{
    try
    {
        smtc_.ButtonPressed(button_token_);
        smtc_.PlaybackPositionChangeRequested(position_token_);
        Hide();
    }
    catch (...)
    {
    }
}

void SmtcSink::Hide()
{
    display_.ClearAll();
    smtc_.PlaybackStatus(MediaPlaybackStatus::Closed);
    smtc_.IsEnabled(false);
}

void SmtcSink::Apply(const PlayerState& next)
{
    const bool was_closed = !pushed_ || pushed_->playback == PlaybackState::Closed;

    if (next.playback == PlaybackState::Closed)
    {
        if (!was_closed)
        {
            Hide();
            log_(LogLevel::Debug, "media controls: closed");
        }
        pushed_ = next;
        return;
    }

    if (was_closed || pushed_->can_seek != next.can_seek)
    {
        smtc_.IsFastForwardEnabled(next.can_seek);
        smtc_.IsRewindEnabled(next.can_seek);
    }
    if (was_closed || pushed_->can_previous != next.can_previous || pushed_->can_next != next.can_next)
    {
        smtc_.IsPreviousEnabled(next.can_previous);
        smtc_.IsNextEnabled(next.can_next);
    }

    if (was_closed || pushed_->metadata != next.metadata || pushed_->has_video != next.has_video)
        PushMetadata(next.metadata, next.has_video);

    if (was_closed || NeedsTimelinePush(pushed_->timeline, next.timeline))
        PushTimeline(next.timeline);

    if (was_closed || pushed_->playback != next.playback)
    {
        smtc_.PlaybackStatus(ToSmtcStatus(next.playback));
        log_(LogLevel::Debug, std::format("media controls: {}", ToLogName(next.playback)));
    }

    if (was_closed)
        smtc_.IsEnabled(true);

    pushed_ = next;
}

void SmtcSink::PushMetadata(const TrackMetadata& metadata, bool has_video)
{
    // Each type has its own properties, and ClearAll() resets the type.
    display_.ClearAll();
    if (has_video)
    {
        display_.Type(MediaPlaybackType::Video);
        auto video = display_.VideoProperties();
        video.Title(winrt::to_hstring(metadata.title));
        video.Subtitle(winrt::to_hstring(metadata.artist.empty() ? metadata.album : metadata.artist));
    }
    else
    {
        display_.Type(MediaPlaybackType::Music);
        auto music = display_.MusicProperties();
        music.Title(winrt::to_hstring(metadata.title));
        music.Artist(winrt::to_hstring(metadata.artist));
        music.AlbumTitle(winrt::to_hstring(metadata.album));
    }
    display_.Thumbnail(MakeThumbnail(metadata, has_video));
    display_.Update();

    log_(LogLevel::Debug, std::format("media controls: now showing {} \"{}\" by \"{}\"",
                                      has_video ? "video" : "music", metadata.title, metadata.artist));
}

void SmtcSink::PushTimeline(const Timeline& timeline)
{
    SystemMediaTransportControlsTimelineProperties props;
    if (timeline.HasDuration())
    {
        const TimeSpan length = timeline.duration;
        props.StartTime(TimeSpan::zero());
        props.MinSeekTime(TimeSpan::zero());
        props.Position(TimeSpan{ timeline.ExtrapolatePosition(Clock::now()) });
        props.EndTime(length);
        props.MaxSeekTime(length);
    }

    smtc_.UpdateTimelineProperties(props);
    smtc_.PlaybackRate(timeline.HasDuration() ? timeline.rate : 1.0);
}

RandomAccessStreamReference SmtcSink::MakeThumbnail(const TrackMetadata& metadata, bool has_video)
{
    try
    {
        if (!metadata.artwork_url.empty())
            return RandomAccessStreamReference::CreateFromUri(Uri{ winrt::to_hstring(metadata.artwork_url) });

        if (!metadata.artwork_path.empty())
            return MakeArtworkStream(ReadFileBytes(metadata.artwork_path));

        if (has_video && !metadata.media_path.empty())
        {
            if (thumbnail_path_ != metadata.media_path)
            {
                thumbnail_path_ = metadata.media_path;
                thumbnail_ = ReadShellThumbnail(metadata.media_path);
                log_(LogLevel::Debug, std::format("media controls: video thumbnail {} bytes", thumbnail_.size()));
            }
            if (!thumbnail_.empty())
                return MakeArtworkStream(thumbnail_);
        }
    }
    catch (...)
    {
        log_(LogLevel::Warning, "media controls: artwork unavailable: " + DescribeCurrentException());
    }
    return default_art_;
}
}
