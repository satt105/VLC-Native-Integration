#include "windows/host_icon.h"

#include <algorithm>
#include <array>
#include <span>

#include <windows.h>

namespace vni
{
namespace
{
constexpr std::array kPngSignature{ std::byte{ 0x89 }, std::byte{ 'P' }, std::byte{ 'N' }, std::byte{ 'G' },
                                    std::byte{ 0x0D }, std::byte{ 0x0A }, std::byte{ 0x1A }, std::byte{ 0x0A } };

std::span<const std::byte> LoadResourceBytes(HMODULE module, HRSRC resource)
{
    if (!resource)
        return {};
    const auto* data = static_cast<const std::byte*>(LockResource(LoadResource(module, resource)));
    if (!data)
        return {};
    return { data, SizeofResource(module, resource) };
}

std::vector<std::byte> ReadLargestImage(HMODULE module, LPCWSTR group_name)
{
    const auto directory = LoadResourceBytes(module, FindResourceW(module, group_name, RT_GROUP_ICON));
    if (directory.empty())
        return {};

    const int id = LookupIconIdFromDirectoryEx(reinterpret_cast<PBYTE>(const_cast<std::byte*>(directory.data())),
                                               TRUE, 1024, 1024, LR_DEFAULTCOLOR);
    const auto image = LoadResourceBytes(module, FindResourceW(module, MAKEINTRESOURCEW(id), RT_ICON));

    if (!std::ranges::starts_with(image, kPngSignature))
        return {};
    return { image.begin(), image.end() };
}

BOOL CALLBACK ReadFirstGroup(HMODULE module, LPCWSTR, LPWSTR name, LONG_PTR param)
{
    *reinterpret_cast<std::vector<std::byte>*>(param) = ReadLargestImage(module, name);
    return FALSE;
}
}

std::vector<std::byte> ReadHostIcon()
{
    std::vector<std::byte> icon;
    EnumResourceNamesW(GetModuleHandleW(nullptr), RT_GROUP_ICON, ReadFirstGroup, reinterpret_cast<LONG_PTR>(&icon));
    return icon;
}
}
