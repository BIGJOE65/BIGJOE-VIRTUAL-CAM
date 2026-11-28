#pragma once

#include "frame_worker.h"
#include <mfidl.h>
#include <string>

namespace bigjoe {
// One feed per active media source. Call sample methods from the stream.
class MfFrameFeed {
public:
    explicit MfFrameFeed(const std::wstring& sessionToken);
    explicit MfFrameFeed(FrameWorker::FetchFrame fetch);
    static HRESULT CreateMediaType(IMFMediaType** type);
    HRESULT CreateSample(LONGLONG time, IUnknown* requestToken, IMFSample** sample) const;

private:
    FrameWorker worker_;
};
}
