#include "windows/video_thumbnail.h"

#include <memory>
#include <new>
#include <type_traits>

#include <windows.h>
#include <shlwapi.h>
#include <shobjidl_core.h>
#include <wincodec.h>
#include <winrt/base.h>

namespace vni
{
namespace
{
std::wstring Widen(const std::string& utf8)
{
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
    return wide;
}

std::vector<std::byte> EncodePng(HBITMAP bitmap)
{
    const auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
    winrt::com_ptr<IWICBitmap> source;
    winrt::check_hresult(factory->CreateBitmapFromHBITMAP(bitmap, nullptr, WICBitmapIgnoreAlpha, source.put()));

    winrt::com_ptr<IStream> stream;
    stream.attach(SHCreateMemStream(nullptr, 0));
    if (!stream)
        throw std::bad_alloc{};

    winrt::com_ptr<IWICBitmapEncoder> encoder;
    winrt::check_hresult(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()));
    winrt::check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
    winrt::com_ptr<IWICBitmapFrameEncode> frame;
    winrt::check_hresult(encoder->CreateNewFrame(frame.put(), nullptr));
    winrt::check_hresult(frame->Initialize(nullptr));
    winrt::check_hresult(frame->WriteSource(source.get(), nullptr));
    winrt::check_hresult(frame->Commit());
    winrt::check_hresult(encoder->Commit());

    STATSTG stat{};
    winrt::check_hresult(stream->Stat(&stat, STATFLAG_NONAME));
    std::vector<std::byte> png(static_cast<size_t>(stat.cbSize.QuadPart));
    winrt::check_hresult(stream->Seek({}, STREAM_SEEK_SET, nullptr));
    ULONG read = 0;
    winrt::check_hresult(stream->Read(png.data(), static_cast<ULONG>(png.size()), &read));
    png.resize(read);
    return png;
}
}

std::vector<std::byte> ReadShellThumbnail(const std::string& utf8_path, int size)
{
    // Network files can take seconds to thumbnail, and this runs on the integration thread.
    const std::wstring path = Widen(utf8_path);
    if (path.empty() || PathIsNetworkPathW(path.c_str()))
        return {};

    winrt::com_ptr<IShellItemImageFactory> item;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(item.put()))))
        return {};

    HBITMAP bitmap = nullptr;
    if (FAILED(item->GetImage({ size, size }, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &bitmap)))
        return {};

    const std::unique_ptr<std::remove_pointer_t<HBITMAP>, decltype(&DeleteObject)> owned{ bitmap, &DeleteObject };
    return EncodePng(bitmap);
}
}
