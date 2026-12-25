#include "frame_splitter.h"

namespace radio {

FrameStep FrameSplitter::add(char c) {
    if (c != ';' && c != '\r' && c != '\n') {
        if (length_ + 1 < buffer_.size()) {
            buffer_[length_++] = c;
        } else {
            too_long_ = true;
        }
        return FrameStep::Reading;
    }

    const bool empty = length_ == 0;
    const bool too_long = too_long_;
    buffer_[length_] = '\0';
    length_ = 0;
    too_long_ = false;
    if (too_long) return FrameStep::TooLong;
    return empty ? FrameStep::Reading : FrameStep::Complete;
}

}  // namespace radio
