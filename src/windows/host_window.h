#pragma once

#include <windows.h>

namespace vni
{
class HostWindow
{
public:
    HostWindow();
    ~HostWindow();

    HostWindow(const HostWindow&) = delete;
    HostWindow& operator=(const HostWindow&) = delete;

    [[nodiscard]] HWND Handle() const { return window_; }

private:
    HMODULE module_;
    HWND window_ = nullptr;
};

[[nodiscard]] HMODULE CurrentModule();
}
