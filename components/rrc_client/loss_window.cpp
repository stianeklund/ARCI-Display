#include "loss_window.h"

#include <algorithm>

namespace rrc {

std::optional<uint16_t> LossWindow::update(const ReceiveStats &counts, bool in_call, uint32_t now_ms) {
    if (!in_call) {
        size_ = 0;
        return std::nullopt;
    }
    if (size_ == 0 || now_ms - newest().at_ms >= kStepMs) {
        if (size_ == kSteps) {
            drop_oldest();
        }
        marks_[(first_ + size_) % kSteps] = {now_ms, counts.frames, counts.lost, counts.late};
        ++size_;
    }
    // After a pause of the calls of this
    while (size_ > 1 && now_ms - oldest().at_ms > kSteps * kStepMs) {
        drop_oldest();
    }

    // Differences that hold over a wrap of the counters. Lost goes down when a frame comes late
    const auto since = [](uint32_t now, uint32_t then) { return static_cast<int64_t>(static_cast<int32_t>(now - then)); };
    const Mark &base = oldest();
    const int64_t lost = since(counts.lost, base.lost);
    const int64_t sent = since(counts.frames, base.frames) + lost;
    if (sent < kEnoughSent) {
        return std::nullopt;
    }
    const int64_t missing = std::clamp<int64_t>(lost + since(counts.late, base.late), 0, sent);
    const int64_t permille = (missing * 1000 + sent / 2) / sent;
    return static_cast<uint16_t>(missing > 0 ? std::max<int64_t>(permille, 1) : 0);
}

void LossWindow::drop_oldest() {
    first_ = (first_ + 1) % kSteps;
    --size_;
}

}  // namespace rrc
