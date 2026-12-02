#include "mf_frame_feed.h"
#include "frame_reader.h"
#include <mfapi.h>
#include <wrl/client.h>
#include <cstring>
#include <memory>
#include <new>
#include <utility>

namespace bigjoe {
namespace {
using Microsoft::WRL::ComPtr;
constexpr UINT32 frameRate = 10;
constexpr LONGLONG frameDuration = 10'000'000 / frameRate;

struct ComSession {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~ComSession() { if (SUCCEEDED(result)) CoUninitialize(); }
};
}

MfFrameFeed::MfFrameFeed(const std::wstring& sessionToken)
    : MfFrameFeed([sessionToken](Pixels& pixels) {
        thread_local ComSession com;
        return SUCCEEDED(com.result) && ReadFrame(sessionToken, pixels) == ReadResult::frame;
    }) {}

MfFrameFeed::MfFrameFeed(FrameWorker::FetchFrame fetch) : worker_(std::move(fetch)) {}

HRESULT MfFrameFeed::CreateMediaType(IMFMediaType** type) {
    if (!type) return E_POINTER;
    *type = nullptr;
    ComPtr<IMFMediaType> media;
    HRESULT hr = MFCreateMediaType(media.GetAddressOf());
    if (SUCCEEDED(hr)) hr = media->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = media->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_ARGB32);
    if (SUCCEEDED(hr)) hr = MFSetAttributeSize(media.Get(), MF_MT_FRAME_SIZE, width, height);
    if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(media.Get(), MF_MT_FRAME_RATE, frameRate, 1);
    if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(media.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    if (SUCCEEDED(hr)) hr = media->SetUINT32(MF_MT_DEFAULT_STRIDE, stride);
    if (SUCCEEDED(hr)) hr = media->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (SUCCEEDED(hr)) hr = media->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES, TRUE);
    if (SUCCEEDED(hr)) hr = media->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
    if (SUCCEEDED(hr)) hr = media->SetUINT32(MF_MT_SAMPLE_SIZE, stride * height);
    if (SUCCEEDED(hr)) *type = media.Detach();
    return hr;
}

HRESULT MfFrameFeed::CreateSample(LONGLONG time, IUnknown* requestToken, IMFSample** sample) const {
    if (!sample) return E_POINTER;
    *sample = nullptr;
    const auto pixels = std::unique_ptr<Pixels>(new (std::nothrow) Pixels);
    if (!pixels) return E_OUTOFMEMORY;
    worker_.CopyLatest(*pixels);
    DiscloseAiOutput(*pixels);

    constexpr DWORD size = stride * height;
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(size, buffer.GetAddressOf());
    if (FAILED(hr)) return hr;
    BYTE* bytes = nullptr;
    hr = buffer->Lock(&bytes, nullptr, nullptr);
    if (FAILED(hr)) return hr;
    std::memcpy(bytes, pixels->data(), size);
    hr = buffer->Unlock();
    if (SUCCEEDED(hr)) hr = buffer->SetCurrentLength(size);

    ComPtr<IMFSample> output;
    if (SUCCEEDED(hr)) hr = MFCreateSample(output.GetAddressOf());
    if (SUCCEEDED(hr)) hr = output->AddBuffer(buffer.Get());
    if (SUCCEEDED(hr)) hr = output->SetSampleTime(time);
    if (SUCCEEDED(hr)) hr = output->SetSampleDuration(frameDuration);
    if (SUCCEEDED(hr) && requestToken) hr = output->SetUnknown(MFSampleExtension_Token, requestToken);
    if (SUCCEEDED(hr)) *sample = output.Detach();
    return hr;
}
}
