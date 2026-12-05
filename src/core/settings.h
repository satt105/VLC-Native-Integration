#pragma once

#include <chrono>

namespace vni
{
struct Settings
{
    bool media_controls = true;
    bool taskbar_progress = true;
    bool default_artwork = true;
    std::chrono::seconds skip_step{ 10 };

    [[nodiscard]] bool AnyEnabled() const { return media_controls || taskbar_progress; }
};
}
