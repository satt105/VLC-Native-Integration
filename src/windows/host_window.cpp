#include "windows/host_window.h"

#include <system_error>

#include "plugin_info.h"

namespace vni
{
namespace
{
constexpr wchar_t kClassName[] = L"" PLUGIN_SHORTNAME;
constexpr wchar_t kTitle[] = L"" PLUGIN_DESCRIPTION;

[[noreturn]] void ThrowLastError(const char* what)
{
    throw std::system_error{ static_cast<int>(GetLastError()), std::system_category(), what };
}
}

HMODULE CurrentModule()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&CurrentModule), &module);
    return module;
}

HostWindow::HostWindow()
    : module_{ CurrentModule() }
{
    const WNDCLASSEXW cls{ .cbSize = sizeof cls, .lpfnWndProc = DefWindowProcW, .hInstance = module_, .lpszClassName = kClassName };
    if (!RegisterClassExW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        ThrowLastError("RegisterClassEx");

    window_ = CreateWindowExW(0, kClassName, kTitle, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, module_, nullptr);
    if (!window_)
        ThrowLastError("CreateWindowEx");
}

HostWindow::~HostWindow()
{
    DestroyWindow(window_);
    UnregisterClassW(kClassName, module_);
}
}
