#pragma once
#include "frame_format.h"
#include <string>

namespace bigjoe {
enum class ReadResult { frame, blank, unauthorized };

// Call from a COM-initialized worker thread with caller-owned pixel storage.
ReadResult ReadFrame(const std::wstring& token, Pixels& pixels);
}
