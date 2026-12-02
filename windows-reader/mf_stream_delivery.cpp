#include "mf_stream_delivery.h"
#include <mferror.h>
#include <new>

namespace bigjoe {
HRESULT MfStreamDelivery::Start(IMFMediaEventQueue* queue) {
    if (!queue) return E_POINTER;
    const std::lock_guard lock(mutex_);
    if (events_) return MF_E_INVALIDREQUEST;
    events_ = queue;
    lastTimestamp_ = -1;
    return S_OK;
}

HRESULT MfStreamDelivery::RequestSample(IUnknown* requestToken) {
    const std::lock_guard lock(mutex_);
    if (!events_) return MF_E_INVALIDREQUEST;
    if (requests_.size() >= 8) return MF_E_NOTACCEPTING;
    try {
        requests_.emplace_back(requestToken);
    } catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

HRESULT MfStreamDelivery::DeliverNext(LONGLONG timestamp) {
    const std::lock_guard lock(mutex_);
    if (!events_) return MF_E_INVALIDREQUEST;
    if (requests_.empty()) return S_FALSE;
    if (timestamp <= lastTimestamp_) return E_INVALIDARG;

    Microsoft::WRL::ComPtr<IMFSample> sample;
    HRESULT result = feed_.CreateSample(timestamp, requests_.front().Get(), sample.GetAddressOf());
    if (SUCCEEDED(result)) {
        result = events_->QueueEventParamUnk(MEMediaSample, GUID_NULL, S_OK, sample.Get());
    }
    if (FAILED(result)) return result;
    requests_.pop_front();
    lastTimestamp_ = timestamp;
    return S_OK;
}

void MfStreamDelivery::Stop() {
    std::deque<Microsoft::WRL::ComPtr<IUnknown>> discarded;
    Microsoft::WRL::ComPtr<IMFMediaEventQueue> detached;
    {
        const std::lock_guard lock(mutex_);
        requests_.swap(discarded);
        detached.Swap(events_);
    }
}
}
