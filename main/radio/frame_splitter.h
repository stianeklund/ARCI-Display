// Cuts the received characters into frames.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace radio {

enum class FrameStep : uint8_t {
    Reading,   // No frame ended
    Complete,  // The buffer holds a whole frame, without its end character and with a zero behind it
    TooLong,   // A frame ended that did not fit. All of it is dropped: its rest could look like another command
};

class FrameSplitter {
public:
    // The buffer must stay as it is between two calls, except after Complete
    explicit FrameSplitter(std::span<char> buffer) : buffer_(buffer) {}

    // A frame ends with ';', and also with a line end. Empty frames are skipped
    FrameStep add(char c);

private:
    std::span<char> buffer_;
    size_t length_ = 0;
    bool too_long_ = false;
};

}  // namespace radio
