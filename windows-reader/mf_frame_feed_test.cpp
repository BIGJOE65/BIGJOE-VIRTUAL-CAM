#include "mf_frame_feed.h"
#include "mf_camera_source.h"
#include "mf_stream_delivery.h"
#include <mferror.h>
#include <mfapi.h>
#include <wrl/client.h>
#include <atomic>
#include <cstdio>
#include <thread>

using Microsoft::WRL::ComPtr;
using namespace std::chrono_literals;

namespace {
bool CheckSample(bigjoe::MfFrameFeed& feed, IMFMediaType* token, bool& isRed) {
    ComPtr<IMFSample> sample;
    constexpr LONGLONG timestamp = 3'200'000;
    if (FAILED(feed.CreateSample(timestamp, token, sample.GetAddressOf()))) return false;

    LONGLONG time = 0, duration = 0;
    ComPtr<IUnknown> actualToken;
    if (FAILED(sample->GetSampleTime(&time)) || time != timestamp ||
        FAILED(sample->GetSampleDuration(&duration)) || duration != 1'000'000 ||
        FAILED(sample->GetUnknown(MFSampleExtension_Token, IID_PPV_ARGS(actualToken.GetAddressOf()))) ||
        actualToken.Get() != static_cast<IUnknown*>(token)) return false;

    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(sample->ConvertToContiguousBuffer(buffer.GetAddressOf()))) return false;
    BYTE* data = nullptr;
    DWORD size = 0;
    if (FAILED(buffer->Lock(&data, nullptr, &size))) return false;
    const bool fullFrame = size == bigjoe::stride * bigjoe::height;
    const auto banner = (static_cast<std::size_t>(bigjoe::height - 28) * bigjoe::width + 8) * 4;
    const auto disclosure = (static_cast<std::size_t>(bigjoe::height - 23) * bigjoe::width + 16) * 4;
    const bool labeled = fullFrame && data[banner] == 24 && data[banner + 1] == 31 &&
        data[banner + 2] == 40 && data[disclosure] == 255 && data[disclosure + 1] == 255 &&
        data[disclosure + 2] == 255;
    const bool black = fullFrame && data[0] == 0 && data[1] == 0 && data[2] == 0 && data[3] == 255;
    isRed = fullFrame && data[0] == 0 && data[1] == 0 && data[2] == 255 && data[3] == 255;
    return SUCCEEDED(buffer->Unlock()) && labeled && (black || isRed);
}

bool VerifyDelivery() {
    bigjoe::MfFrameFeed feed([](bigjoe::Pixels&) { return false; });
    bigjoe::MfStreamDelivery delivery(feed);
    ComPtr<IMFMediaEventQueue> events;
    if (FAILED(MFCreateEventQueue(events.GetAddressOf()))) return false;
    ComPtr<IMFMediaType> token;
    if (FAILED(MFCreateMediaType(token.GetAddressOf()))) return false;
    if (delivery.RequestSample(token.Get()) != MF_E_INVALIDREQUEST ||
        FAILED(delivery.Start(events.Get())) ||
        delivery.DeliverNext(0) != S_FALSE ||
        FAILED(delivery.RequestSample(token.Get())) ||
        FAILED(delivery.DeliverNext(1'000'000))) return false;
    ComPtr<IMFMediaEvent> event;
    MediaEventType eventType{};
    if (FAILED(events->GetEvent(MF_EVENT_FLAG_NO_WAIT, event.GetAddressOf())) ||
        FAILED(event->GetType(&eventType)) || eventType != MEMediaSample) return false;
    PROPVARIANT payload{};
    const HRESULT valueResult = event->GetValue(&payload);
    ComPtr<IMFSample> sample;
    if (SUCCEEDED(valueResult) && payload.vt == VT_UNKNOWN && payload.punkVal) {
        payload.punkVal->QueryInterface(IID_PPV_ARGS(sample.GetAddressOf()));
    }
    PropVariantClear(&payload);
    LONGLONG time = 0;
    ComPtr<IUnknown> actualToken;
    if (!sample || FAILED(sample->GetSampleTime(&time)) || time != 1'000'000 ||
        FAILED(sample->GetUnknown(MFSampleExtension_Token, IID_PPV_ARGS(actualToken.GetAddressOf()))) ||
        actualToken.Get() != static_cast<IUnknown*>(token.Get())) return false;
    for (int i = 0; i < 8; ++i) {
        if (FAILED(delivery.RequestSample(nullptr))) return false;
    }
    if (delivery.RequestSample(nullptr) != MF_E_NOTACCEPTING ||
        delivery.DeliverNext(1'000'000) != E_INVALIDARG) return false;
    delivery.Stop();
    if (FAILED(delivery.Start(events.Get())) || delivery.DeliverNext(0) != S_FALSE) return false;
    delivery.Stop();
    return SUCCEEDED(events->Shutdown());
}

bool VerifyCameraSource() {
    ComPtr<IMFMediaSource> source;
    if (FAILED(bigjoe::CreateCameraSource([](bigjoe::Pixels&) { return false; }, source.GetAddressOf()))) return false;
    const auto test = [&] {
        ComPtr<IMFPresentationDescriptor> descriptor;
        if (FAILED(source->CreatePresentationDescriptor(descriptor.GetAddressOf()))) return false;
        PROPVARIANT position{};
        if (FAILED(source->Start(descriptor.Get(), nullptr, &position))) return false;

        ComPtr<IMFMediaEvent> announcement;
        MediaEventType type{};
        if (FAILED(source->GetEvent(MF_EVENT_FLAG_NO_WAIT, announcement.GetAddressOf())) ||
            FAILED(announcement->GetType(&type)) || type != MENewStream) return false;
        PROPVARIANT payload{};
        const HRESULT valueResult = announcement->GetValue(&payload);
        ComPtr<IMFMediaStream> stream;
        if (SUCCEEDED(valueResult) && payload.vt == VT_UNKNOWN && payload.punkVal) {
            payload.punkVal->QueryInterface(IID_PPV_ARGS(stream.GetAddressOf()));
        }
        PropVariantClear(&payload);
        if (!stream || FAILED(stream->RequestSample(nullptr))) return false;

        const auto deadline = std::chrono::steady_clock::now() + 2s;
        do {
            ComPtr<IMFMediaEvent> event;
            const HRESULT hr = stream->GetEvent(MF_EVENT_FLAG_NO_WAIT, event.GetAddressOf());
            if (hr == MF_E_NO_EVENTS_AVAILABLE) {
                std::this_thread::sleep_for(10ms);
                continue;
            }
            if (FAILED(hr) || FAILED(event->GetType(&type)) || type == MEError) return false;
            if (type == MEMediaSample) {
                return SUCCEEDED(source->Stop()) && stream->RequestSample(nullptr) == MF_E_INVALIDREQUEST;
            }
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    };
    const bool passed = test();
    return SUCCEEDED(source->Shutdown()) && passed;
}

bool Verify() {
    ComPtr<IMFMediaType> type;
    if (FAILED(bigjoe::MfFrameFeed::CreateMediaType(type.GetAddressOf()))) return false;
    GUID subtype{};
    UINT32 width = 0, height = 0, numerator = 0, denominator = 0, stride = 0;
    if (FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) || subtype != MFVideoFormat_ARGB32 ||
        FAILED(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width, &height)) ||
        width != 640 || height != 360 ||
        FAILED(MFGetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, &numerator, &denominator)) ||
        numerator != 10 || denominator != 1 ||
        FAILED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride)) || stride != 2560) return false;

    std::atomic<bool> sendRed{true};
    bigjoe::MfFrameFeed feed([&](bigjoe::Pixels& pixels) {
        if (!sendRed.load()) return false;
        bigjoe::Blank(pixels);
        for (std::size_t i = 2; i < pixels.size(); i += 4) pixels[i] = 255;
        return true;
    });
    bool red = false;
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    do {
        if (!CheckSample(feed, type.Get(), red)) return false;
        if (red) break;
        std::this_thread::sleep_for(20ms);
    } while (std::chrono::steady_clock::now() < deadline);
    if (!red) return false;

    sendRed.store(false);
    const auto blankDeadline = std::chrono::steady_clock::now() + 2s;
    do {
        if (!CheckSample(feed, type.Get(), red)) return false;
        if (!red) return true;
        std::this_thread::sleep_for(20ms);
    } while (std::chrono::steady_clock::now() < blankDeadline);
    return false;
}
}

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    const HRESULT startup = MFStartup(MF_VERSION);
    const bool passed = SUCCEEDED(startup) && Verify() && VerifyDelivery() && VerifyCameraSource();
    if (SUCCEEDED(startup)) MFShutdown();
    CoUninitialize();
    std::puts(passed ? "Media Foundation sample smoke test passed." : "Media Foundation sample smoke test failed.");
    return passed ? 0 : 1;
}
