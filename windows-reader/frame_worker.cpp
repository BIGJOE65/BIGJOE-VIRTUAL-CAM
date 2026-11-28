#include "frame_worker.h"
#include <memory>
#include <utility>

namespace bigjoe {
using namespace std::chrono_literals;

FrameWorker::FrameWorker(FetchFrame fetch)
    : thread_([this, fetch = std::move(fetch)] { Run(fetch); }) {}

FrameWorker::~FrameWorker() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

bool FrameWorker::CopyLatest(Pixels& destination) const {
    {
        const std::lock_guard lock(mutex_);
        if (Clock::now() < expiry_) {
            destination = *latest_;
            return true;
        }
    }
    Blank(destination);
    return false;
}

void FrameWorker::Run(const FetchFrame& fetch) {
    auto pending = std::make_unique<Pixels>();
    for (;;) {
        const auto started = Clock::now();
        bool valid = false;
        try {
            valid = fetch(*pending);
        } catch (...) {
            // A failed reader must invalidate the feed without killing the capture process.
        }

        std::unique_lock lock(mutex_);
        if (stopping_) return;
        const auto expires = started + 350ms;
        if (valid && Clock::now() < expires) {
            latest_.swap(pending);
            expiry_ = expires;
        } else {
            expiry_ = {};
        }
        if (wake_.wait_for(lock, 100ms, [this] { return stopping_; })) return;
    }
}
}
