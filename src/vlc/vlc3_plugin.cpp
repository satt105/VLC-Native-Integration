#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>
#include <utility>
#include <vector>

#include "core/player_model.h"
#include "plugin_info.h"
#include "vlc/msvc_shims.h"
#include "windows/integration_host.h"

#define MODULE_STRING PLUGIN_SHORTNAME
#define __PLUGIN__

#include <vlc_common.h>
#include <vlc_plugin.h>
#include <vlc_interface.h>
#include <vlc_playlist.h>
#include <vlc_input.h>
#include <vlc_url.h>
#include <libvlc.h>

#include "vlc/vlc_glue.h"

namespace
{
using vni::PlaybackState;
using vni::StopReason;

class VlcInterface final : public vni::PlaybackCommands
{
public:
    explicit VlcInterface(intf_thread_t* intf)
        : playlist_{ pl_Get(intf) }
        , settings_{ ReadSettings(intf) }
        , host_{ vni::StartIntegrationHost(*this, settings_, MakeLogger(intf)) }
        , model_{ *host_ }
    {
        var_AddCallback(playlist_, "input-current", OnCurrentInputChanged, this);
        var_AddCallback(playlist_, "item-change", OnItemChanged, this);
        var_AddCallback(playlist_, "playlist-item-deleted", OnItemDeleted, this);
        for (const char* name : kPlayOrderVariables)
            var_AddCallback(playlist_, name, OnPlayOrderChanged, this);

        WithCurrentInput([this](input_thread_t* input) { ReplaceInput(input); });
    }

    ~VlcInterface()
    {
        for (const char* name : kPlayOrderVariables)
            var_DelCallback(playlist_, name, OnPlayOrderChanged, this);
        var_DelCallback(playlist_, "playlist-item-deleted", OnItemDeleted, this);
        var_DelCallback(playlist_, "item-change", OnItemChanged, this);
        var_DelCallback(playlist_, "input-current", OnCurrentInputChanged, this);
        ReplaceInput(nullptr);
    }

    VlcInterface(const VlcInterface&) = delete;
    VlcInterface& operator=(const VlcInterface&) = delete;

private:
    struct Current
    {
        input_thread_t* input = nullptr;
        input_item_t* item = nullptr;
    };

    static constexpr const char* kPlayOrderVariables[] = { "playlist-item-append", "loop", "random" };

    static VlcInterface& From(void* data) { return *static_cast<VlcInterface*>(data); }

    static int OnCurrentInputChanged(vlc_object_t*, const char*, vlc_value_t, vlc_value_t newval, void* data)
    {
        From(data).ReplaceInput(static_cast<input_thread_t*>(newval.p_address));
        return VLC_SUCCESS;
    }

    static int OnPlayOrderChanged(vlc_object_t*, const char*, vlc_value_t, vlc_value_t, void* data)
    {
        From(data).RequestNavigation();
        return VLC_SUCCESS;
    }

    static int OnItemDeleted(vlc_object_t*, const char*, vlc_value_t, vlc_value_t newval, void* data)
    {
        auto& self = From(data);
        self.RequestNavigation();
        if (newval.p_address == playlist_CurrentPlayingItem(self.playlist_))
            self.model_.CloseMedia();
        return VLC_SUCCESS;
    }

    static int OnInputEvent(vlc_object_t* object, const char*, vlc_value_t, vlc_value_t newval, void* data)
    {
        From(data).HandleInputEvent(reinterpret_cast<input_thread_t*>(object), static_cast<int>(newval.i_int));
        return VLC_SUCCESS;
    }

    static int OnItemChanged(vlc_object_t*, const char*, vlc_value_t, vlc_value_t newval, void* data)
    {
        From(data).RefreshMetadata(static_cast<input_item_t*>(newval.p_address));
        return VLC_SUCCESS;
    }

    // Runs outside the playlist lock: removing the input callback from inside it deadlocks.
    void ReplaceInput(input_thread_t* next)
    {
        std::lock_guard serialize{ replace_mutex_ };

        Current previous;
        {
            std::lock_guard lock{ current_mutex_ };
            previous = std::exchange(current_, Current{});
        }
        if (previous.input)
        {
            var_DelCallback(previous.input, "intf-event", OnInputEvent, this);
            input_item_Release(previous.item);
            vlc_object_release(previous.input);
        }

        if (!next)
            return;

        input_item_t* item = input_item_Hold(input_GetItem(next));
        {
            std::lock_guard lock{ current_mutex_ };
            current_ = { static_cast<input_thread_t*>(vlc_object_hold(next)), item };
        }
        model_.OpenMedia(ReadMetadata(item));
        RequestNavigation();
        var_AddCallback(next, "intf-event", OnInputEvent, this);

        for (int event : { INPUT_EVENT_LENGTH, INPUT_EVENT_RATE, INPUT_EVENT_POSITION, INPUT_EVENT_ES, INPUT_EVENT_STATE })
            HandleInputEvent(next, event);
    }

    void RefreshMetadata(input_item_t* item)
    {
        std::lock_guard lock{ current_mutex_ };
        if (item == current_.item)
            model_.SetMetadata(ReadMetadata(item));
    }

    bool IsCurrent(input_thread_t* input)
    {
        std::lock_guard lock{ current_mutex_ };
        return input == current_.input;
    }

    // Some callbacks that change the play order already hold the playlist lock, so navigation is
    // worked out on a thread of its own.
    void RequestNavigation()
    {
        {
            std::lock_guard lock{ navigation_mutex_ };
            navigation_dirty_ = true;
        }
        navigation_wake_.notify_one();
    }

    void RunNavigation(std::stop_token stop)
    {
        std::unique_lock lock{ navigation_mutex_ };
        while (navigation_wake_.wait(lock, stop, [this] { return navigation_dirty_; }))
        {
            navigation_dirty_ = false;
            lock.unlock();
            RefreshNavigation();
            lock.lock();
        }
    }

    static void CollectItems(playlist_item_t* node, std::vector<playlist_item_t*>& items)
    {
        for (int i = 0; i < node->i_children; ++i)
        {
            playlist_item_t* child = node->pp_children[i];
            if (child->i_children >= 0)
                CollectItems(child, items);
            else
                items.push_back(child);
        }
    }

    void RefreshNavigation()
    {
        std::vector<playlist_item_t*> items;
        playlist_Lock(playlist_);
        if (playlist_->p_playing)
            CollectItems(playlist_->p_playing, items);
        const auto index = static_cast<size_t>(std::ranges::find(items, playlist_CurrentPlayingItem(playlist_)) - items.begin());
        playlist_Unlock(playlist_);

        const size_t count = items.size();
        if (var_GetBool(playlist_, "random"))
            model_.SetNavigation(count > 1, count > 1);
        else if (var_GetBool(playlist_, "loop"))
            model_.SetNavigation(count > 0, count > 0);
        else
            model_.SetNavigation(index < count && index > 0, index + 1 < count);
    }

    void HandleInputEvent(input_thread_t* input, int event)
    {
        if (!IsCurrent(input))
            return;

        switch (event)
        {
        case INPUT_EVENT_STATE:
            model_.SetCanSeek(var_GetBool(input, "can-seek"));
            switch (static_cast<input_state_e>(var_GetInteger(input, "state")))
            {
            case OPENING_S: model_.SetPlaybackState(PlaybackState::Opening); break;
            case PLAYING_S: model_.SetPlaybackState(PlaybackState::Playing); break;
            case PAUSE_S:   model_.SetPlaybackState(PlaybackState::Paused); break;
            case END_S:     model_.SetStopped(StopReason::Unknown); break;
            case ERROR_S:   model_.SetStopped(StopReason::Interrupted); break;
            case INIT_S:    break;
            }
            break;
        case INPUT_EVENT_LENGTH:
            model_.SetLength(std::chrono::microseconds{ var_GetInteger(input, "length") });
            break;
        case INPUT_EVENT_POSITION:
            model_.SetPosition(std::chrono::microseconds{ var_GetInteger(input, "time") });
            break;
        case INPUT_EVENT_RATE:
            model_.SetRate(var_GetFloat(input, "rate"));
            break;
        case INPUT_EVENT_ES:
            model_.SetHasVideo(var_CountChoices(input, "video-es") > 1);
            break;
        default:
            break;
        }
    }

    template <typename Fn>
    void WithCurrentInput(Fn&& fn)
    {
        if (input_thread_t* input = playlist_CurrentInput(playlist_))
        {
            fn(input);
            vlc_object_release(input);
        }
    }

    void Play() override     { playlist_Play(playlist_); }
    void Pause() override    { playlist_Pause(playlist_); }
    void Stop() override     { playlist_Stop(playlist_); }
    void Next() override     { playlist_Next(playlist_); }
    void Previous() override { playlist_Prev(playlist_); }

    void SkipForward() override  { SeekBy(settings_.skip_step); }
    void SkipBackward() override { SeekBy(-settings_.skip_step); }

    void SeekTo(std::chrono::microseconds position) override
    {
        WithCurrentInput([&](input_thread_t* input) { var_SetInteger(input, "time", position.count()); });
    }

    void SeekBy(std::chrono::microseconds delta)
    {
        WithCurrentInput([&](input_thread_t* input) { var_SetInteger(input, "time-offset", delta.count()); });
    }

    playlist_t* const playlist_;
    const vni::Settings settings_;

    std::mutex replace_mutex_;
    std::mutex current_mutex_;
    Current current_;

    // Destroyed before the members above, which the host thread uses until it joins.
    std::unique_ptr<vni::StatePublisher> host_;
    vni::PlayerModel model_;

    std::mutex navigation_mutex_;
    std::condition_variable_any navigation_wake_;
    bool navigation_dirty_ = false;
    std::jthread navigation_thread_{ [this](std::stop_token stop) { RunNavigation(stop); } };
};
}

vlc_module_begin()
    set_category(CAT_INTERFACE)
    set_subcategory(SUBCAT_INTERFACE_CONTROL)
    set_shortname(PLUGIN_SHORTNAME)
    set_description(vni::options::Tr(vni::options::kDescription))
    set_help(vni::options::Tr(vni::options::kHelp))
    set_capability("interface", 0)
    set_callbacks(OpenInterface<VlcInterface>, CloseInterface<VlcInterface>)

    set_section(vni::options::Tr(vni::options::kSectionIntegrations), nullptr)
    add_bool(vni::options::kMediaControls, true, vni::options::Tr(vni::options::kMediaControlsText), vni::options::Tr(vni::options::kMediaControlsLong), false)
    add_bool(vni::options::kTaskbarProgress, true, vni::options::Tr(vni::options::kTaskbarProgressText), vni::options::Tr(vni::options::kTaskbarProgressLong), false)

    set_section(vni::options::Tr(vni::options::kSectionMediaControls), nullptr)
    add_bool(vni::options::kDefaultArtwork, true, vni::options::Tr(vni::options::kDefaultArtworkText), vni::options::Tr(vni::options::kDefaultArtworkLong), false)
    add_integer_with_range(vni::options::kSkipStep, 0, 0, vni::options::kSkipStepMax,
                           vni::options::Tr(vni::options::kSkipStepText), vni::options::Tr(vni::options::kSkipStepLong), false)
vlc_module_end()
