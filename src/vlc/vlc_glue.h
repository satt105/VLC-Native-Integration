#pragma once

// Shared by both adapters. Include after the VLC headers.

#include <chrono>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "core/player_state.h"
#include "core/settings.h"
#include "vlc/plugin_options.h"

namespace
{
struct VlcFree
{
    void operator()(char* p) const noexcept { libvlc_free(p); }
};

using VlcString = std::unique_ptr<char, VlcFree>;

std::string TakeString(VlcString value)
{
    return value ? std::string{ value.get() } : std::string{};
}

bool IsHttpUrl(const char* url)
{
    return _strnicmp(url, "http://", 7) == 0 || _strnicmp(url, "https://", 8) == 0;
}

vni::TrackMetadata ReadMetadata(input_item_t* item)
{
    vni::TrackMetadata meta;
    std::string name = TakeString(VlcString{ input_item_GetTitleFbName(item) });
    std::string now_playing = TakeString(VlcString{ input_item_GetNowPlayingFb(item) });
    meta.artist = TakeString(VlcString{ input_item_GetArtist(item) });
    meta.album = TakeString(VlcString{ input_item_GetAlbum(item) });

    if (now_playing.empty())
        meta.title = std::move(name);
    else
    {
        meta.title = std::move(now_playing);
        if (meta.artist.empty())
            meta.artist = std::move(name);
    }

    if (VlcString uri{ input_item_GetURI(item) })
    {
        if (VlcString path{ vlc_uri2path(uri.get()) })
            meta.media_path = path.get();
    }

    if (VlcString url{ input_item_GetArtworkURL(item) })
    {
        if (VlcString path{ vlc_uri2path(url.get()) })
            meta.artwork_path = path.get();
        else if (IsHttpUrl(url.get()))
            meta.artwork_url = url.get();
    }
    return meta;
}

vni::Logger MakeLogger(intf_thread_t* intf)
{
    return [intf](vni::LogLevel level, const std::string& message)
    {
        switch (level)
        {
        case vni::LogLevel::Error:   msg_Err(intf, "%s", message.c_str()); break;
        case vni::LogLevel::Warning: msg_Warn(intf, "%s", message.c_str()); break;
        case vni::LogLevel::Debug:   msg_Dbg(intf, "%s", message.c_str()); break;
        }
    };
}

vni::Settings ReadSettings(intf_thread_t* intf)
{
    namespace opt = vni::options;

    vni::Settings settings{
        .media_controls = var_InheritBool(intf, opt::kMediaControls),
        .taskbar_progress = var_InheritBool(intf, opt::kTaskbarProgress),
        .default_artwork = var_InheritBool(intf, opt::kDefaultArtwork),
    };

    auto step = var_InheritInteger(intf, opt::kSkipStep);
    if (step <= 0)
        step = var_InheritInteger(intf, "extrashort-jump-size");
    settings.skip_step = std::chrono::seconds{ step > 0 ? step : 10 };

    if (!settings.AnyEnabled())
        throw std::runtime_error{ "every integration is disabled in the preferences" };
    return settings;
}

template <typename Interface>
int OpenInterface(vlc_object_t* object)
{
    auto* intf = reinterpret_cast<intf_thread_t*>(object);
    try
    {
        intf->p_sys = reinterpret_cast<intf_sys_t*>(new Interface(intf));
        msg_Dbg(intf, "version %s (%s) started", PLUGIN_VERSION_STR, PLUGIN_BUILD_ID);
        return VLC_SUCCESS;
    }
    catch (const std::exception& ex)
    {
        msg_Err(intf, "not started: %s", ex.what());
    }
    catch (...)
    {
        msg_Err(intf, "not started");
    }
    return VLC_EGENERIC;
}

template <typename Interface>
void CloseInterface(vlc_object_t* object)
{
    auto* intf = reinterpret_cast<intf_thread_t*>(object);
    delete reinterpret_cast<Interface*>(intf->p_sys);
    intf->p_sys = nullptr;
}
}
