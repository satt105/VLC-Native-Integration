#include "windows/player_window.h"

#include <array>
#include <string_view>

namespace vni
{
namespace
{
bool HasTaskbarButton(HWND window)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(window))
        return false;

    const auto ex_style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (ex_style & WS_EX_APPWINDOW)
        return true;
    return !(ex_style & WS_EX_TOOLWINDOW) && !GetWindow(window, GW_OWNER);
}

bool IsQtWindow(HWND window)
{
    std::array<wchar_t, 64> name{};
    const int length = GetClassNameW(window, name.data(), static_cast<int>(name.size()));
    return std::wstring_view{ name.data(), static_cast<size_t>(length) }.starts_with(L"Qt");
}

struct Search
{
    HWND qt = nullptr;
    HWND other = nullptr;
};

BOOL CALLBACK Visit(HWND window, LPARAM param)
{
    auto& search = *reinterpret_cast<Search*>(param);
    if (!HasTaskbarButton(window))
        return TRUE;

    if (IsQtWindow(window))
    {
        search.qt = window;
        return FALSE;
    }
    if (!search.other)
        search.other = window;
    return TRUE;
}
}

HWND FindPlayerWindow(HWND hint)
{
    if (hint && IsWindow(hint) && HasTaskbarButton(hint))
        return hint;

    Search search;
    EnumWindows(Visit, reinterpret_cast<LPARAM>(&search));
    return search.qt ? search.qt : search.other;
}
}
