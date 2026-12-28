#include "start_check.h"

#include <algorithm>

namespace rrc {

StartCheck::Result StartCheck::start(int64_t now_us, bool straight_key) {
    if (passed_) {
        return {};
    }
    if (!started_) {
        started_ = true;
        report_us_ = now_us + kReportUs;
    }
    watched_ = kAllLines | kPttContactBit;
    if (straight_key) {
        watched_ &= static_cast<uint8_t>(~line_bit(KeyLine::kDash));
    }
    disturbed_ &= watched_;
    settle(now_us);
    return result(now_us);
}

StartCheck::Result StartCheck::wake(int64_t now_us, uint8_t edges) {
    if (!started_ || passed_) {
        return {};
    }
    edges &= watched_;
    disturbed_ |= edges;
    if (settling_) {
        if (now_us >= settled_us_) {
            settling_ = false;
            pins_.arm(watched_);  // Before the read, so that no change falls between them
            const uint8_t closed = pins_.closed() & watched_;
            disturbed_ |= closed;
            open_ = closed == 0;
            open_since_us_ = now_us;
        }
    } else if (edges != 0) {
        settle(now_us);  // A break, however short. A held contact gives no more until it moves
    } else if (open_ && now_us - open_since_us_ >= kOpenUs) {
        if ((pins_.closed() & watched_) == 0) {
            passed_ = true;
        } else {
            settle(now_us);
        }
    }
    return result(now_us);
}

void StartCheck::settle(int64_t now_us) {
    settling_ = true;
    open_ = false;
    settled_us_ = now_us + kSettleUs;
}

StartCheck::Result StartCheck::result(int64_t now_us) {
    Result result;
    if (passed_) {
        return result;
    }
    if (settling_) {
        result.wait_us = settled_us_ - now_us;
    } else if (open_) {
        result.wait_us = open_since_us_ + kOpenUs - now_us;
    }
    if (!reported_) {
        if (now_us >= report_us_) {
            reported_ = true;
            const uint8_t closed = pins_.closed() & watched_;
            result.blocked = closed != 0 ? closed : disturbed_;
        } else {
            const int64_t left = report_us_ - now_us;
            result.wait_us = result.wait_us == 0 ? left : std::min(result.wait_us, left);
        }
    }
    return result;
}

}  // namespace rrc
