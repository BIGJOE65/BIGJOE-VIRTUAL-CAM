#include "frame_reader.h"
#include <windows.h>
#include <winhttp.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <memory>
#include <vector>

namespace bigjoe {
namespace {
using Microsoft::WRL::ComPtr;
struct CloseHttp {
    void operator()(void* handle) const { WinHttpCloseHandle(handle); }
};
using HttpHandle = std::unique_ptr<void, CloseHttp>;

bool Decode(std::vector<BYTE>& jpeg, Pixels& pixels) {
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(factory.GetAddressOf())))) return false;
    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(stream.GetAddressOf())) ||
        FAILED(stream->InitializeFromMemory(jpeg.data(), static_cast<DWORD>(jpeg.size())))) return false;
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoder(GUID_ContainerFormatJpeg, nullptr, decoder.GetAddressOf())) ||
        FAILED(decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand))) return false;
    ComPtr<IWICBitmapFrameDecode> image;
    UINT imageWidth = 0, imageHeight = 0;
    if (FAILED(decoder->GetFrame(0, image.GetAddressOf())) ||
        FAILED(image->GetSize(&imageWidth, &imageHeight)) ||
        imageWidth != width || imageHeight != height) return false;
    ComPtr<IWICFormatConverter> converter;
    return SUCCEEDED(factory->CreateFormatConverter(converter.GetAddressOf())) &&
           SUCCEEDED(converter->Initialize(image.Get(), GUID_WICPixelFormat32bppBGRA,
               WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
           SUCCEEDED(converter->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data()));
}
}

ReadResult ReadFrame(const std::wstring& token, Pixels& pixels) {
    Blank(pixels);
    if (!ValidToken(token)) return ReadResult::unauthorized;
    const auto deadline = std::chrono::steady_clock::now() + maxRequestAge;
    HttpHandle session(WinHttpOpen(L"BIGJOE Frame Reader/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session || !WinHttpSetTimeouts(session.get(), 300, 300, 300, 300)) return ReadResult::blank;
    HttpHandle connection(WinHttpConnect(session.get(), L"127.0.0.1", 47981, 0));
    if (!connection) return ReadResult::blank;
    HttpHandle request(WinHttpOpenRequest(connection.get(), L"GET", L"/frame", nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0));
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))) {
        return ReadResult::blank;
    }
    std::wstring authorization = L"Authorization: Bearer " + token;
    const BOOL sent = WinHttpSendRequest(request.get(), authorization.c_str(),
        static_cast<DWORD>(authorization.size()), WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    SecureZeroMemory(authorization.data(), authorization.size() * sizeof(wchar_t));
    if (!sent || !WinHttpReceiveResponse(request.get(), nullptr)) return ReadResult::blank;
    if (std::chrono::steady_clock::now() >= deadline) return ReadResult::blank;
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) {
        return ReadResult::blank;
    }
    if (status == 401) return ReadResult::unauthorized;
    if (status != 200) return ReadResult::blank;

    std::array<wchar_t, 64> contentType{};
    size = static_cast<DWORD>(contentType.size() * sizeof(wchar_t));
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX,
            contentType.data(), &size, WINHTTP_NO_HEADER_INDEX) ||
        CompareStringOrdinal(contentType.data(), -1, L"image/jpeg", -1, TRUE) != CSTR_EQUAL) {
        return ReadResult::blank;
    }

    DWORD length = 0;
    size = sizeof(length);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &length, &size, WINHTTP_NO_HEADER_INDEX) ||
        length < 4 || length > maxJpegBytes) return ReadResult::blank;

    std::vector<BYTE> jpeg(length);
    DWORD offset = 0;
    while (offset < length) {
        DWORD count = 0;
        if (std::chrono::steady_clock::now() >= deadline ||
            !WinHttpReadData(request.get(), jpeg.data() + offset, length - offset, &count) || count == 0) {
            return ReadResult::blank;
        }
        offset += count;
    }
    if (jpeg[0] == 0xff && jpeg[1] == 0xd8 &&
        jpeg[length - 2] == 0xff && jpeg[length - 1] == 0xd9 &&
        Decode(jpeg, pixels) && std::chrono::steady_clock::now() < deadline) {
        return ReadResult::frame;
    }
    Blank(pixels);
    return ReadResult::blank;
}
}
