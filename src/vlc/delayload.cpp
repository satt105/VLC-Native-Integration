// libvlccore is delay-loaded so one DLL serves VLC 3 and VLC 4. A missing import means an
// unsupported VLC build, which this hook reports instead of crashing.

#include <cstddef>
#include <format>
#include <string>
#include <vector>

#include <windows.h>
#include <delayimp.h>

#include "plugin_info.h"

namespace
{
std::string ReadModuleVersion(HMODULE module)
{
    wchar_t path[MAX_PATH];
    if (!module || !GetModuleFileNameW(module, path, MAX_PATH))
        return "unknown";

    const DWORD size = GetFileVersionInfoSizeW(path, nullptr);
    if (!size)
        return "unknown";

    std::vector<std::byte> block(size);
    VS_FIXEDFILEINFO* fixed = nullptr;
    UINT fixed_size = 0;
    if (!GetFileVersionInfoW(path, 0, size, block.data())
        || !VerQueryValueW(block.data(), L"\\", reinterpret_cast<void**>(&fixed), &fixed_size))
        return "unknown";

    return std::format("{}.{}.{}", HIWORD(fixed->dwFileVersionMS), LOWORD(fixed->dwFileVersionMS),
                       HIWORD(fixed->dwFileVersionLS));
}

FARPROC WINAPI OnDelayLoadFailure(unsigned notify, PDelayLoadInfo info) noexcept
{
    if (notify != dliFailLoadLib && notify != dliFailGetProc)
        return nullptr;

    try
    {
        const std::string missing = info->dlp.fImportByName ? info->dlp.szProcName
                                                            : std::format("ordinal {}", info->dlp.dwOrdinal);

        const std::string message = std::format(
            "{} {} ({}) could not find {} in {} {} (error {}).\n\n"
            "This plugin does not support this VLC build. Update or remove {}.\n"
            "VLC will now close.",
            PLUGIN_SHORTNAME, PLUGIN_VERSION_STR, PLUGIN_BUILD_ID, missing, info->szDll,
            ReadModuleVersion(info->hmodCur), info->dwLastError, PLUGIN_FILENAME);

        MessageBoxA(nullptr, message.c_str(), PLUGIN_FILE_DESCRIPTION, MB_ICONERROR | MB_OK | MB_SETFOREGROUND);
    }
    catch (...)
    {
    }

    TerminateProcess(GetCurrentProcess(), VcppException(ERROR_SEVERITY_ERROR, ERROR_PROC_NOT_FOUND));
    return nullptr;
}
}

extern "C" const PfnDliHook __pfnDliFailureHook2 = OnDelayLoadFailure;
