#include "frame_splitter.h"

#include <array>
#include <string>
#include <vector>

#include "unity.h"

using namespace radio;

namespace {

constexpr size_t kSize = 8;  // Seven characters and the zero at the end

struct Received {
    std::vector<std::string> frames;
    int too_long = 0;
};

// Keeps its state between the calls, as the read loop does between two reads
class Reader {
public:
    void read(const std::string &characters) {
        for (const char c : characters) {
            switch (splitter_.add(c)) {
                case FrameStep::Reading: break;
                case FrameStep::Complete: received.frames.emplace_back(buffer_.data()); break;
                case FrameStep::TooLong: received.too_long++; break;
            }
        }
    }
    Received received;

private:
    std::array<char, kSize> buffer_ = {};
    FrameSplitter splitter_{buffer_};
};

void expect_frames(const std::vector<std::string> &expected, const Received &received) {
    TEST_ASSERT_EQUAL_INT(expected.size(), received.frames.size());
    for (size_t i = 0; i < expected.size(); i++) {
        TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), received.frames[i].c_str());
    }
}

void test_gives_each_frame_without_its_end() {
    Reader reader;
    reader.read("PS1;MD2;FA");
    expect_frames({"PS1", "MD2"}, reader.received);
}

void test_a_frame_can_come_in_parts() {
    Reader reader;
    reader.read("M");
    reader.read("D");
    expect_frames({}, reader.received);
    reader.read("2;P");
    reader.read("S1;");
    expect_frames({"MD2", "PS1"}, reader.received);
}

void test_a_line_end_also_ends_a_frame() {
    Reader reader;
    reader.read("PS1\r\nMD2\n;;\r");
    expect_frames({"PS1", "MD2"}, reader.received);
    TEST_ASSERT_EQUAL_INT(0, reader.received.too_long);
}

void test_a_short_frame_keeps_nothing_of_a_longer_one() {
    Reader reader;
    reader.read("SM00012;TX;");
    expect_frames({"SM00012", "TX"}, reader.received);
}

void test_a_frame_that_just_fits_is_kept() {
    Reader reader;
    reader.read("1234567;");
    expect_frames({"1234567"}, reader.received);
    TEST_ASSERT_EQUAL_INT(0, reader.received.too_long);
}

// The rest of a cut macro can look like a command: "...|TX" must not come out as "TX"
void test_a_frame_that_does_not_fit_is_dropped_as_a_whole() {
    Reader reader;
    reader.read("12345678;MD2;");
    reader.read("1234567TX;PS1;");
    reader.read("a much longer text than the buffer can hold");
    reader.read(" in two reads;TX;");
    expect_frames({"MD2", "PS1", "TX"}, reader.received);
    TEST_ASSERT_EQUAL_INT(3, reader.received.too_long);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_gives_each_frame_without_its_end);
    RUN_TEST(test_a_frame_can_come_in_parts);
    RUN_TEST(test_a_line_end_also_ends_a_frame);
    RUN_TEST(test_a_short_frame_keeps_nothing_of_a_longer_one);
    RUN_TEST(test_a_frame_that_just_fits_is_kept);
    RUN_TEST(test_a_frame_that_does_not_fit_is_dropped_as_a_whole);
    return UNITY_END();
}
