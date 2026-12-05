#include <chrono>
#include <memory>
#include <stdexcept>

#include "core/player_model.h"
#include "plugin_info.h"
#include "vlc/msvc_shims.h"
#include "windows/integration_host.h"

#define MODULE_STRING PLUGIN_SHORTNAME
#define VLC_DYNAMIC_PLUGIN

#include <vlc_common.h>
#include <vlc_plugin.h>
#include <vlc_interface.h>
#include <vlc_player.h>
#include <vlc_playlist.h>
#include <vlc_url.h>
#include <libvlc.h>

#include "vlc/vlc_glue.h"

namespace
{
using vni::PlaybackState;
using vni::StopReason;

std::chrono::microseconds ToMicroseconds(vlc_tick_t tick)
{
    return std::chrono::microseconds{ US_FROM_VLC_TICK(tick) };
}

class VlcInterface final : public vni::PlaybackCommands
{
public:
    explicit VlcInterface(intf_thread_t* intf)
        : playlist_{ vlc_intf_GetMainPlaylist(intf) }
        , player_{ vlc_playlist_GetPlayer(playlist_) }
        , settings_{ ReadSettings(intf) }
        , host_{ vni::StartIntegrationHost(*this, settings_, MakeLogger(intf)) }
        , model_{ *host_ }
    {
        WithPlaylistLock([this]
        {
            player_listener_ = vlc_player_AddListener(player_, &kPlayerCallbacks, this);
            playlist_listener_ = vlc_playlist_AddListener(playlist_, &kPlaylistCallbacks, this, true);
            if (player_listener_ && playlist_listener_)
                ReadInitialState();
            else
                RemoveListeners();
        });
        if (!player_listener_ || !playlist_listener_)
            throw std::runtime_error{ "adding the player listeners failed" };
    }

    ~VlcInterface()
    {
        WithPlaylistLock([this] { RemoveListeners(); });
    }

    VlcInterface(const VlcInterface&) = delete;
    VlcInterface& operator=(const VlcInterface&) = delete;

private:
    static VlcInterface& From(void* data) { return *static_cast<VlcInterface*>(data); }

    void RemoveListeners()
    {
        if (playlist_listener_)
            vlc_playlist_RemoveListener(playlist_, playlist_listener_);
        if (player_listener_)
            vlc_player_RemoveListener(player_, player_listener_);
        playlist_listener_ = nullptr;
        player_listener_ = nullptr;
    }

    void ReadInitialState()
    {
        input_item_t* media = vlc_player_GetCurrentMedia(player_);
        if (!media)
            return;

        model_.OpenMedia(ReadMetadata(media));
        model_.SetCanSeek((vlc_player_GetCapabilities(player_) & VLC_PLAYER_CAP_SEEK) != 0);
        model_.SetLength(ToMicroseconds(vlc_player_GetLength(player_)));
        model_.SetPosition(ToMicroseconds(vlc_player_GetTime(player_)));
        model_.SetRate(vlc_player_GetRate(player_));
        model_.SetHasVideo(vlc_player_GetVideoTrackCount(player_) > 0);
        ForwardState(vlc_player_GetState(player_));
    }

    void ForwardState(vlc_player_state state)
    {
        switch (state)
        {
        case VLC_PLAYER_STATE_STARTED:  model_.SetPlaybackState(PlaybackState::Opening); break;
        case VLC_PLAYER_STATE_PLAYING:  model_.SetPlaybackState(PlaybackState::Playing); break;
        case VLC_PLAYER_STATE_PAUSED:   model_.SetPlaybackState(PlaybackState::Paused); break;
        case VLC_PLAYER_STATE_STOPPED:  model_.SetStopped(stop_reason_); break;
        case VLC_PLAYER_STATE_STOPPING: break;
        }
    }

    static void OnMediaChanged(vlc_player_t* player, input_item_t* media, void* data)
    {
        auto& self = From(data);
        if (!media)
        {
            self.model_.CloseMedia();
            return;
        }

        // Between items the player stays PLAYING and sends no state event.
        self.model_.OpenMedia(ReadMetadata(media));
        self.ForwardState(vlc_player_GetState(player));
    }

    static void OnStateChanged(vlc_player_t*, vlc_player_state state, void* data)
    {
        From(data).ForwardState(state);
    }

    static void OnStopping(vlc_player_t*, input_item_t*, vlc_player_media_stopping_reason reason, void* data)
    {
        From(data).stop_reason_ = reason == VLC_PLAYER_MEDIA_STOPPING_EOS ? StopReason::Finished : StopReason::Interrupted;
    }

    static void OnRateChanged(vlc_player_t*, float rate, void* data)
    {
        From(data).model_.SetRate(rate);
    }

    static void OnCapabilitiesChanged(vlc_player_t*, int, int capabilities, void* data)
    {
        From(data).model_.SetCanSeek((capabilities & VLC_PLAYER_CAP_SEEK) != 0);
    }

    static void OnPositionChanged(vlc_player_t*, vlc_tick_t time, double, void* data)
    {
        From(data).model_.SetPosition(ToMicroseconds(time));
    }

    static void OnTrackListChanged(vlc_player_t* player, vlc_player_list_action, const vlc_player_track*, void* data)
    {
        From(data).model_.SetHasVideo(vlc_player_GetVideoTrackCount(player) > 0);
    }

    static void OnLengthChanged(vlc_player_t*, vlc_tick_t length, void* data)
    {
        From(data).model_.SetLength(ToMicroseconds(length));
    }

    static void OnItemsUpdated(vlc_playlist_t*, size_t, vlc_playlist_item_t* const items[], size_t count, void* data)
    {
        auto& self = From(data);
        input_item_t* current = vlc_player_GetCurrentMedia(self.player_);
        if (!current)
            return;

        for (size_t i = 0; i < count; ++i)
        {
            if (vlc_playlist_item_GetMedia(items[i]) == current)
            {
                self.model_.SetMetadata(ReadMetadata(current));
                return;
            }
        }
    }

    static void OnHasPrevChanged(vlc_playlist_t*, bool has_prev, void* data)
    {
        auto& self = From(data);
        self.can_previous_ = has_prev;
        self.model_.SetNavigation(self.can_previous_, self.can_next_);
    }

    static void OnHasNextChanged(vlc_playlist_t*, bool has_next, void* data)
    {
        auto& self = From(data);
        self.can_next_ = has_next;
        self.model_.SetNavigation(self.can_previous_, self.can_next_);
    }

    static constexpr vlc_player_cbs kPlayerCallbacks{
        .on_current_media_changed = OnMediaChanged,
        .on_state_changed = OnStateChanged,
        .on_rate_changed = OnRateChanged,
        .on_capabilities_changed = OnCapabilitiesChanged,
        .on_position_changed = OnPositionChanged,
        .on_length_changed = OnLengthChanged,
        .on_track_list_changed = OnTrackListChanged,
        .on_stopping_current_media = OnStopping,
    };

    static constexpr vlc_playlist_callbacks kPlaylistCallbacks{
        .on_items_updated = OnItemsUpdated,
        .on_has_prev_changed = OnHasPrevChanged,
        .on_has_next_changed = OnHasNextChanged,
    };

    template <typename Fn>
    void WithPlaylistLock(Fn&& fn)
    {
        vlc_playlist_Lock(playlist_);
        fn();
        vlc_playlist_Unlock(playlist_);
    }

    void Play() override
    {
        WithPlaylistLock([this]
        {
            if (vlc_player_GetState(player_) == VLC_PLAYER_STATE_PAUSED)
                vlc_playlist_Resume(playlist_);
            else
                vlc_playlist_Start(playlist_);
        });
    }

    void Pause() override    { WithPlaylistLock([this] { vlc_playlist_Pause(playlist_); }); }
    void Stop() override     { WithPlaylistLock([this] { vlc_playlist_Stop(playlist_); }); }
    void Next() override     { WithPlaylistLock([this] { vlc_playlist_Next(playlist_); }); }
    void Previous() override { WithPlaylistLock([this] { vlc_playlist_Prev(playlist_); }); }

    void SkipForward() override  { SeekBy(settings_.skip_step); }
    void SkipBackward() override { SeekBy(-settings_.skip_step); }

    void SeekTo(std::chrono::microseconds position) override
    {
        WithPlaylistLock([this, position] { vlc_player_SetTime(player_, VLC_TICK_FROM_US(position.count())); });
    }

    void SeekBy(std::chrono::microseconds delta)
    {
        WithPlaylistLock([this, delta] { vlc_player_JumpTime(player_, VLC_TICK_FROM_US(delta.count())); });
    }

    vlc_playlist_t* const playlist_;
    vlc_player_t* const player_;
    const vni::Settings settings_;
    vlc_player_listener_id* player_listener_ = nullptr;
    vlc_playlist_listener_id* playlist_listener_ = nullptr;

    StopReason stop_reason_ = StopReason::Interrupted;
    bool can_previous_ = false;
    bool can_next_ = false;

    // Destroyed before the members above, which the host thread uses until it joins.
    std::unique_ptr<vni::StatePublisher> host_;
    vni::PlayerModel model_;
};
}

vlc_module_begin()
    set_subcategory(SUBCAT_INTERFACE_CONTROL)
    set_shortname(PLUGIN_SHORTNAME)
    set_description(vni::options::Tr(vni::options::kDescription))
    set_help(vni::options::Tr(vni::options::kHelp))
    set_capability("interface", 0)
    set_callbacks(OpenInterface<VlcInterface>, CloseInterface<VlcInterface>)

    set_section(vni::options::Tr(vni::options::kSectionIntegrations), nullptr)
    add_bool(vni::options::kMediaControls, true, vni::options::Tr(vni::options::kMediaControlsText), vni::options::Tr(vni::options::kMediaControlsLong))
    add_bool(vni::options::kTaskbarProgress, true, vni::options::Tr(vni::options::kTaskbarProgressText), vni::options::Tr(vni::options::kTaskbarProgressLong))

    set_section(vni::options::Tr(vni::options::kSectionMediaControls), nullptr)
    add_bool(vni::options::kDefaultArtwork, true, vni::options::Tr(vni::options::kDefaultArtworkText), vni::options::Tr(vni::options::kDefaultArtworkLong))
    add_integer_with_range(vni::options::kSkipStep, 0, 0, vni::options::kSkipStepMax,
                           vni::options::Tr(vni::options::kSkipStepText), vni::options::Tr(vni::options::kSkipStepLong))
vlc_module_end()
