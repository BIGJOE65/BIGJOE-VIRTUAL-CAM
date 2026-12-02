#pragma once

#include "frame_format.h"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <memory>
#include <thread>

namespace bigjoe {
class FrameWorker {
public:
    using FetchFrame = std::function<bool(Pixels&)>;
    explicit FrameWorker(FetchFrame fetch);
    ~FrameWorker();

    FrameWorker(const FrameWorker&) = delete;
    FrameWorker& operator=(const FrameWorker&) = delete;

    // Copies the last fresh frame or opaque black. Never waits on the receiver.
    bool CopyLatest(Pixels& destination) const;

private:
    void Run(const FetchFrame& fetch);
    using Clock = std::chrono::steady_clock;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
    Clock::time_point expiry_{};
    std::unique_ptr<Pixels> latest_ = std::make_unique<Pixels>();
    std::thread thread_;
};
}
