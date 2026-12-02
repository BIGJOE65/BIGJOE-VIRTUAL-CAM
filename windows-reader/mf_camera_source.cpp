#include "mf_camera_source.h"
#include "mf_stream_delivery.h"
#include "frame_reader.h"
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <ks.h>
#include <ksproxy.h>
#include <wrl/implements.h>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <new>
#include <utility>

namespace bigjoe {
namespace {
using namespace std::chrono_literals;
using namespace Microsoft::WRL;
using Flags = RuntimeClassFlags<ClassicCom>;

struct ComThread {
    HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~ComThread() { if (SUCCEEDED(status)) CoUninitialize(); }
};

struct SecureToken {
    explicit SecureToken(const std::wstring& token) : value(token) {}
    ~SecureToken() {
        if (!value.empty()) SecureZeroMemory(value.data(), value.size() * sizeof(wchar_t));
    }
    std::wstring value;
};

class CameraStream final : public RuntimeClass<Flags, ChainInterfaces<IMFMediaStream2, IMFMediaStream, IMFMediaEventGenerator>, FtmBase> {
public:
    HRESULT Initialize(IMFMediaSource* source, FrameWorker::FetchFrame fetch) {
        source_ = source;
        HRESULT hr = MFCreateEventQueue(events_.GetAddressOf());
        ComPtr<IMFMediaType> type;
        if (SUCCEEDED(hr)) hr = MfFrameFeed::CreateMediaType(type.GetAddressOf());
        if (SUCCEEDED(hr)) {
            IMFMediaType* types[] = {type.Get()};
            hr = MFCreateStreamDescriptor(0, 1, types, descriptor_.GetAddressOf());
        }
        ComPtr<IMFMediaTypeHandler> handler;
        if (SUCCEEDED(hr)) hr = descriptor_->GetMediaTypeHandler(handler.GetAddressOf());
        if (SUCCEEDED(hr)) hr = handler->SetCurrentMediaType(type.Get());
        if (FAILED(hr)) return hr;
        try {
            feed_ = std::make_unique<MfFrameFeed>(std::move(fetch));
            delivery_ = std::make_unique<MfStreamDelivery>(*feed_);
            scheduler_ = std::thread([this] { Run(); });
        } catch (...) {
            return E_OUTOFMEMORY;
        }
        return S_OK;
    }

    ~CameraStream() { Close(); }

    HRESULT Start(const PROPVARIANT* position) {
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        if (active_) return MF_E_INVALIDREQUEST;
        HRESULT hr = delivery_->Start(events_.Get());
        if (FAILED(hr)) return hr;
        hr = events_->QueueEventParamVar(MEStreamStarted, GUID_NULL, S_OK, position);
        if (FAILED(hr)) {
            delivery_->Stop();
            return hr;
        }
        started_ = Clock::now();
        ++generation_;
        active_ = true;
        wake_.notify_one();
        return S_OK;
    }

    HRESULT Stop() {
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        if (!active_) return MF_E_INVALIDREQUEST;
        active_ = false;
        ++generation_;
        delivery_->Stop();
        wake_.notify_one();
        return events_->QueueEventParamVar(MEStreamStopped, GUID_NULL, S_OK, nullptr);
    }

    void Close() {
        {
            const std::lock_guard lock(mutex_);
            if (closed_) return;
            closed_ = true;
            active_ = false;
            if (delivery_) delivery_->Stop();
            if (events_) events_->Shutdown();
            source_ = nullptr;
        }
        wake_.notify_one();
        if (scheduler_.joinable()) scheduler_.join();
        delivery_.reset();
        feed_.reset();
    }

    STDMETHODIMP GetStreamState(MF_STREAM_STATE* state) override {
        if (!state) return E_POINTER;
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        *state = active_ ? MF_STREAM_STATE_RUNNING : MF_STREAM_STATE_STOPPED;
        return S_OK;
    }

    STDMETHODIMP SetStreamState(MF_STREAM_STATE state) override {
        MF_STREAM_STATE current{};
        const HRESULT hr = GetStreamState(&current);
        if (FAILED(hr) || state == current) return hr;
        if (state == MF_STREAM_STATE_STOPPED) return Stop();
        if (state == MF_STREAM_STATE_RUNNING) return Start(nullptr);
        return MF_E_INVALID_STATE_TRANSITION;
    }

    STDMETHODIMP GetMediaSource(IMFMediaSource** source) override {
        if (!source) return E_POINTER;
        *source = nullptr;
        const std::lock_guard lock(mutex_);
        return closed_ ? MF_E_SHUTDOWN : source_.CopyTo(source);
    }
    STDMETHODIMP GetStreamDescriptor(IMFStreamDescriptor** descriptor) override {
        if (!descriptor) return E_POINTER;
        *descriptor = nullptr;
        const std::lock_guard lock(mutex_);
        return closed_ ? MF_E_SHUTDOWN : descriptor_.CopyTo(descriptor);
    }
    STDMETHODIMP RequestSample(IUnknown* token) override {
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        return active_ ? delivery_->RequestSample(token) : MF_E_INVALIDREQUEST;
    }
    STDMETHODIMP GetEvent(DWORD flags, IMFMediaEvent** event) override { return events_->GetEvent(flags, event); }
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* callback, IUnknown* state) override { return events_->BeginGetEvent(callback, state); }
    STDMETHODIMP EndGetEvent(IMFAsyncResult* result, IMFMediaEvent** event) override { return events_->EndGetEvent(result, event); }
    STDMETHODIMP QueueEvent(MediaEventType type, REFGUID extended, HRESULT status, const PROPVARIANT* value) override {
        return events_->QueueEventParamVar(type, extended, status, value);
    }

private:
    using Clock = std::chrono::steady_clock;
    void Run() {
        ComThread apartment;
        std::unique_lock lock(mutex_);
        if (FAILED(apartment.status)) {
            events_->QueueEventParamVar(MEError, GUID_NULL, apartment.status, nullptr);
            return;
        }
        while (!closed_) {
            wake_.wait(lock, [this] { return closed_ || active_; });
            if (closed_) return;
            const auto generation = generation_;
            const auto origin = started_;
            auto next = origin + 100ms;
            while (!wake_.wait_until(lock, next, [this, generation] { return closed_ || generation != generation_; })) {
                const auto now = Clock::now();
                const auto time = std::chrono::duration_cast<std::chrono::nanoseconds>(now - origin).count() / 100;
                const HRESULT hr = delivery_->DeliverNext(time);
                if (FAILED(hr)) {
                    events_->QueueEventParamVar(MEError, GUID_NULL, hr, nullptr);
                    active_ = false;
                    delivery_->Stop();
                    break;
                }
                next = now + 100ms;
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    bool active_ = false;
    bool closed_ = false;
    unsigned generation_ = 0;
    Clock::time_point started_;
    ComPtr<IMFMediaSource> source_;
    ComPtr<IMFMediaEventQueue> events_;
    ComPtr<IMFStreamDescriptor> descriptor_;
    std::unique_ptr<MfFrameFeed> feed_;
    std::unique_ptr<MfStreamDelivery> delivery_;
    std::thread scheduler_;
};

class CameraSource final : public RuntimeClass<Flags, ChainInterfaces<IMFMediaSourceEx, IMFMediaSource, IMFMediaEventGenerator>, IKsControl, IMFGetService, FtmBase> {
public:
    HRESULT Initialize(FrameWorker::FetchFrame fetch) {
        HRESULT hr = MFCreateEventQueue(events_.GetAddressOf());
        if (FAILED(hr)) return hr;
        hr = MFCreateAttributes(attributes_.GetAddressOf(), 1);
        if (SUCCEEDED(hr)) hr = attributes_->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        if (FAILED(hr)) return hr;
        stream_ = Make<CameraStream>();
        if (!stream_) return E_OUTOFMEMORY;
        hr = stream_->Initialize(this, std::move(fetch));
        ComPtr<IMFStreamDescriptor> descriptor;
        if (SUCCEEDED(hr)) hr = stream_->GetStreamDescriptor(descriptor.GetAddressOf());
        if (SUCCEEDED(hr)) {
            IMFStreamDescriptor* descriptors[] = {descriptor.Get()};
            hr = MFCreatePresentationDescriptor(1, descriptors, presentation_.GetAddressOf());
        }
        if (SUCCEEDED(hr)) hr = presentation_->SelectStream(0);
        if (FAILED(hr)) Shutdown();
        return hr;
    }

    STDMETHODIMP GetSourceAttributes(IMFAttributes** attributes) override {
        if (!attributes) return E_POINTER;
        *attributes = nullptr;
        const std::lock_guard lock(mutex_);
        return closed_ ? MF_E_SHUTDOWN : attributes_.CopyTo(attributes);
    }

    STDMETHODIMP GetStreamAttributes(DWORD id, IMFAttributes** attributes) override {
        if (!attributes) return E_POINTER;
        *attributes = nullptr;
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
        ComPtr<IMFStreamDescriptor> descriptor;
        const HRESULT hr = stream_->GetStreamDescriptor(descriptor.GetAddressOf());
        return FAILED(hr) ? hr : descriptor.CopyTo(__uuidof(IMFAttributes), reinterpret_cast<void**>(attributes));
    }

    STDMETHODIMP SetD3DManager(IUnknown*) override {
        const std::lock_guard lock(mutex_);
        return closed_ ? MF_E_SHUTDOWN : E_NOTIMPL;
    }

    STDMETHODIMP GetService(REFGUID, REFIID, LPVOID* object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        return MF_E_UNSUPPORTED_SERVICE;
    }

    STDMETHODIMP KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG* bytes) override {
        if (bytes) *bytes = 0;
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }
    STDMETHODIMP KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG* bytes) override {
        if (bytes) *bytes = 0;
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }
    STDMETHODIMP KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG* bytes) override {
        if (bytes) *bytes = 0;
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }

    STDMETHODIMP GetCharacteristics(DWORD* characteristics) override {
        if (!characteristics) return E_POINTER;
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        *characteristics = MFMEDIASOURCE_IS_LIVE;
        return S_OK;
    }
    STDMETHODIMP CreatePresentationDescriptor(IMFPresentationDescriptor** descriptor) override {
        if (!descriptor) return E_POINTER;
        *descriptor = nullptr;
        const std::lock_guard lock(mutex_);
        return closed_ ? MF_E_SHUTDOWN : presentation_->Clone(descriptor);
    }

    STDMETHODIMP Start(IMFPresentationDescriptor* descriptor, const GUID* format, const PROPVARIANT* position) override {
        if (!descriptor || !position) return E_POINTER;
        if (format && *format != GUID_NULL) return MF_E_UNSUPPORTED_TIME_FORMAT;
        if (position->vt != VT_EMPTY && (position->vt != VT_I8 || position->hVal.QuadPart != 0)) return MF_E_INVALIDREQUEST;
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        if (active_) return MF_E_INVALIDREQUEST;
        BOOL selected = FALSE;
        ComPtr<IMFStreamDescriptor> streamDescriptor;
        HRESULT hr = descriptor->GetStreamDescriptorByIndex(0, &selected, streamDescriptor.GetAddressOf());
        if (FAILED(hr)) return hr;
        DWORD streamId = 0;
        hr = streamDescriptor->GetStreamIdentifier(&streamId);
        if (FAILED(hr)) return hr;
        if (!selected || streamId != 0) return MF_E_INVALIDREQUEST;

        hr = events_->QueueEventParamUnk(announced_ ? MEUpdatedStream : MENewStream, GUID_NULL, S_OK, static_cast<IMFMediaStream*>(stream_.Get()));
        if (FAILED(hr)) return hr;
        announced_ = true;
        hr = stream_->Start(position);
        if (FAILED(hr)) return hr;
        hr = events_->QueueEventParamVar(MESourceStarted, GUID_NULL, S_OK, position);
        if (FAILED(hr)) {
            stream_->Stop();
            return hr;
        }
        active_ = true;
        return S_OK;
    }

    STDMETHODIMP Stop() override {
        const std::lock_guard lock(mutex_);
        if (closed_) return MF_E_SHUTDOWN;
        if (!active_) return MF_E_INVALIDREQUEST;
        active_ = false;
        const HRESULT hr = stream_->Stop();
        const HRESULT queued = events_->QueueEventParamVar(MESourceStopped, GUID_NULL, hr, nullptr);
        return FAILED(hr) ? hr : queued;
    }

    STDMETHODIMP Pause() override {
        const std::lock_guard lock(mutex_);
        return closed_ ? MF_E_SHUTDOWN : MF_E_INVALID_STATE_TRANSITION;
    }

    STDMETHODIMP Shutdown() override {
        ComPtr<CameraStream> stream;
        {
            const std::lock_guard lock(mutex_);
            if (closed_) return S_OK;
            closed_ = true;
            active_ = false;
            stream.Swap(stream_);
            if (events_) events_->Shutdown();
        }
        if (stream) stream->Close();
        return S_OK;
    }

    STDMETHODIMP GetEvent(DWORD flags, IMFMediaEvent** event) override { return events_->GetEvent(flags, event); }
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* callback, IUnknown* state) override { return events_->BeginGetEvent(callback, state); }
    STDMETHODIMP EndGetEvent(IMFAsyncResult* result, IMFMediaEvent** event) override { return events_->EndGetEvent(result, event); }
    STDMETHODIMP QueueEvent(MediaEventType type, REFGUID extended, HRESULT status, const PROPVARIANT* value) override {
        return events_->QueueEventParamVar(type, extended, status, value);
    }

private:
    std::mutex mutex_;
    bool active_ = false;
    bool announced_ = false;
    bool closed_ = false;
    ComPtr<IMFMediaEventQueue> events_;
    ComPtr<IMFAttributes> attributes_;
    ComPtr<CameraStream> stream_;
    ComPtr<IMFPresentationDescriptor> presentation_;
};
}

HRESULT CreateCameraSource(FrameWorker::FetchFrame fetch, IMFMediaSource** source) {
    if (!source) return E_POINTER;
    *source = nullptr;
    if (!fetch) return E_INVALIDARG;
    auto native = Make<CameraSource>();
    if (!native) return E_OUTOFMEMORY;
    const HRESULT hr = native->Initialize(std::move(fetch));
    if (SUCCEEDED(hr)) *source = native.Detach();
    return hr;
}

HRESULT CreateCameraSource(const std::wstring& sessionToken, IMFMediaSource** source) {
    if (!source) return E_POINTER;
    *source = nullptr;
    if (!ValidToken(sessionToken)) return E_INVALIDARG;
    try {
        const auto secureToken = std::make_shared<SecureToken>(sessionToken);
        return CreateCameraSource([secureToken](Pixels& pixels) {
            thread_local ComThread apartment;
            return SUCCEEDED(apartment.status) &&
                ReadFrame(secureToken->value, pixels) == ReadResult::frame;
        }, source);
    } catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
}
}
