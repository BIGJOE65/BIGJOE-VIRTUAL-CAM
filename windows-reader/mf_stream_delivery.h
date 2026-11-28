#pragma once

#include "mf_frame_feed.h"
#include <wrl/client.h>
#include <mutex>
#include <deque>

namespace bigjoe {
// The media stream calls RequestSample. Its 10 Hz scheduler calls DeliverNext
// with a monotonic presentation timestamp in 100 ns units.
class MfStreamDelivery {
public:
    explicit MfStreamDelivery(MfFrameFeed& feed) : feed_(feed) {}
    HRESULT Start(IMFMediaEventQueue* queue);
    HRESULT RequestSample(IUnknown* requestToken);
    HRESULT DeliverNext(LONGLONG timestamp);
    void Stop();

private:
    MfFrameFeed& feed_;
    std::mutex mutex_;
    Microsoft::WRL::ComPtr<IMFMediaEventQueue> events_;
    std::deque<Microsoft::WRL::ComPtr<IUnknown>> requests_;
    LONGLONG lastTimestamp_ = -1;
};
}
