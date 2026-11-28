#pragma once
#include "mf_frame_feed.h"
#include <string>

namespace bigjoe {
// An in-process live Media Foundation source. The caller owns MFStartup and
// calls Shutdown before releasing it.
HRESULT CreateCameraSource(FrameWorker::FetchFrame fetch, IMFMediaSource** source);
HRESULT CreateCameraSource(const std::wstring& sessionToken, IMFMediaSource** source);
}
