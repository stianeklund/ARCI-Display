// No gaps go on in the radio's sound after the jitter buffer has been full: the voice alone, fed with frames of
// 12 kHz through a network that stalls and by a sender whose clock is off
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <vector>

#include "board_audio_format.h"
#include "settings_model.h"
#include "unity.h"
#include "voice.h"

extern "C" {
#include "audio/audio_dsp.h"
}

void setUp() {}
void tearDown() {}

namespace {

constexpr uint8_t kCoding = 103;  // A-law at 12 kHz
constexpr size_t kSamples = 160;  // In a frame
constexpr double kPacketUs = kSamples * 1000.0 / 12.0;
constexpr int kMarkerEach = 32;  // Frames. A marker is louder, to measure the delay
constexpr rrc::Ipv4 kUnit{10, 0, 0, 2};
constexpr uint16_t kPort = 13001;

struct Around final : rrc::Network, rrc::AudioLock, rrc::ToneSource, rrc::ClientListener {
    bool open(rrc::SocketKind, uint16_t, uint8_t) override { return true; }
    void close(rrc::SocketKind) override {}
    bool send(rrc::SocketKind, const rrc::Ipv4 &, uint16_t, std::span<const uint8_t>) override { return true; }
    void resolve(const char *) override {}
    void lock() override {}
    void unlock() override {}
    bool render_tone(std::span<rrc::ToneSample>) override { return false; }
    void status(const rrc::ConnectionStatus &) override {}
    void ptt(rrc::PttState) override {}
    void log(const char *) override {}
};

struct Scenario {
    uint32_t seconds;
    uint32_t jitter_ms = 10;     // Added evenly from 0 to this; frames keep their order
    uint32_t stall_ms = 0;       // At 5 s: nothing arrives, then all of it at once
    uint32_t stall_every_s = 0;  // 0: one stall only
    unsigned lost = 0;           // The first frames of each stall
    unsigned loss_permille = 0;  // Frames lost at any time
    int ppm = 0;                 // Of the sender's clock, positive: it is fast
};

struct Result {
    unsigned gaps = 0;    // Silences of 8 ms or more, from 1 s after the first stall
    double delay_ms = 0;  // Mean from sending a frame to its sound, over the last minute
    rrc::ReceiveStats stats, next_call;
};

struct Frame {
    double arrives_us;
    std::array<uint8_t, 16 + kSamples> data;
};

// With the settings that the display starts with
Result play(const Scenario &scenario, uint32_t seed) {
    Around around;
    rrc::ListenFilter listen;
    rrc::Voice voice;
    rrc::ClientSettings settings;
    const rrc::JitterPackets jitter = rrc::jitter_packets(60, settings.packet_ms);
    settings.jitter_size = jitter.size;
    settings.jitter_start = jitter.start;
    TEST_ASSERT_TRUE(voice.init(settings, around, around, around, around, listen));
    voice.enable(kUnit, kPort, kPort);
    voice.send(true, 0, false);  // In a call

    uint32_t random = seed * 2654435761u + scenario.stall_ms;
    const auto chance = [&random] {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        return (random % 10000) / 10000.0;
    };

    const double period_us = kPacketUs / (1 + scenario.ppm * 1e-6);
    const double stall_us = scenario.stall_ms * 1000.0;
    const double judged_from = std::max(6e6, 6e6 + stall_us);
    const double end_us = scenario.seconds * 1e6;

    std::deque<Frame> flying;
    std::vector<double> markers;  // Sent at
    uint32_t next = 0;
    double last_arrival = 0;

    Result result;
    unsigned delays = 0, silent_ms = 0;
    bool loud = false;

    for (uint64_t block = 0; block * 2000.0 < end_us; ++block) {
        const double now = block * 2000.0;
        for (; next * period_us <= now; ++next) {
            const double sent = next * period_us;
            Frame frame{};
            frame.data[0] = 0x80;
            frame.data[1] = kCoding;
            frame.data[2] = static_cast<uint8_t>(next >> 8);
            frame.data[3] = static_cast<uint8_t>(next);
            const uint32_t timestamp = next * kSamples;
            for (int i = 0; i < 4; ++i) {
                frame.data[4 + i] = static_cast<uint8_t>(timestamp >> (24 - 8 * i));
                frame.data[8 + i] = 0x11;
            }
            frame.data[14] = static_cast<uint8_t>(kSamples);
            const bool marker = next % kMarkerEach == kMarkerEach / 2;
            const int amplitude = marker ? 24000 : 4000;
            for (size_t i = 0; i < kSamples; ++i) {  // 1500 Hz, whole periods in a frame
                const double value = amplitude * std::sin(2 * 3.14159265358979 * i / 8.0 + 0.3);
                frame.data[16 + i] = audio_alaw_encode(static_cast<int32_t>(value) * 65536);
            }
            if (marker) {
                markers.push_back(sent);
            }

            const double every_us = scenario.stall_every_s * 1e6;
            const bool first = every_us == 0 || sent < 5e6;
            const double from = first ? 5e6 : 5e6 + std::floor((sent - 5e6) / every_us) * every_us;
            const bool stalled = sent >= from && sent < from + stall_us;
            const double usual = sent + 2000 + chance() * scenario.jitter_ms * 1000.0;
            last_arrival = std::max(stalled ? from + stall_us + 2000 : usual, last_arrival);
            const bool lost = (stalled && sent < from + scenario.lost * period_us) ||
                              chance() * 1000 < scenario.loss_permille;
            if (!lost) {
                frame.arrives_us = last_arrival;
                flying.push_back(frame);
            }
        }
        while (!flying.empty() && flying.front().arrives_us <= now) {
            TEST_ASSERT_TRUE(voice.receive(kUnit, kPort, flying.front().data,
                                           static_cast<uint32_t>(flying.front().arrives_us / 1000)));
            flying.pop_front();
        }

        board_audio::Block microphone{}, speaker{}, radio{}, pc{};
        if (voice.block(microphone, speaker, radio, pc)) {
            voice.send(true, 0, false);
        }
        for (size_t ms = 0; ms < 2; ++ms) {
            const double at = now + ms * 1000.0;
            int peak = 0;
            for (size_t i = ms * 48; i < (ms + 1) * 48; ++i) {
                peak = std::max(peak, std::abs(static_cast<int>(radio[i])));
            }
            if (peak < 600) {
                ++silent_ms;
                continue;
            }
            result.gaps += silent_ms >= 8 && at >= judged_from;
            silent_ms = 0;
            if (peak > 12000 && !loud && at >= end_us - 60e6) {
                const auto after = std::upper_bound(markers.begin(), markers.end(), at - 4000);
                if (after != markers.begin()) {
                    result.delay_ms += (at - *(after - 1)) / 1000;
                    ++delays;
                }
            }
            loud = peak > 12000;
        }
    }
    TEST_ASSERT_GREATER_THAN(0u, delays);
    result.delay_ms /= delays;
    result.stats = voice.counts();
    voice.disable();
    voice.enable(kUnit, kPort, kPort);
    result.next_call = voice.counts();
    return result;
}

void print(const char *what, const Result &result) {
    const rrc::ReceiveStats &stats = result.stats;
    printf("%s: %u gaps, delay %.1f ms; lost %u overflow %u gap_filled %u underrun %u queue %u..%u\n", what,
           result.gaps, result.delay_ms, static_cast<unsigned>(stats.lost), static_cast<unsigned>(stats.overflow),
           static_cast<unsigned>(stats.gap_filled), static_cast<unsigned>(stats.underrun),
           static_cast<unsigned>(stats.queue_min), static_cast<unsigned>(stats.queue_max));
}

// The queue is left as full as it may be, and jitter makes it drop a frame now and then. In which run depends on the
// arrival times
void no_gaps_go_on_after_a_stall() {
    unsigned gaps = 0, dropped = 0;
    for (uint32_t seed = 1; seed <= 8; ++seed) {
        const Result result = play({.seconds = 70, .jitter_ms = 25, .stall_ms = 150, .lost = 3}, seed);
        gaps += result.gaps;
        dropped += result.stats.overflow;
    }
    TEST_ASSERT_EQUAL(0, gaps);
    TEST_ASSERT_GREATER_THAN(0u, dropped);  // The case is there
}

// A sender that is a little fast keeps the queue at its limit: the gaps went on for minutes
void no_gaps_go_on_for_minutes() {
    const Scenario scenarios[] = {
        {.seconds = 300, .jitter_ms = 14, .stall_ms = 200, .lost = 7, .ppm = 5},
        {.seconds = 300, .jitter_ms = 14, .stall_ms = 240, .lost = 7, .ppm = 5},
        {.seconds = 300, .jitter_ms = 20, .stall_ms = 200, .lost = 7, .ppm = 5},
    };
    for (const Scenario &scenario : scenarios) {
        const Result result = play(scenario, 1);
        print("after one stall, sender 5 ppm fast", result);
        TEST_ASSERT_EQUAL(0, result.gaps);
    }
}

void a_fast_sender_makes_no_gaps() {
    const Result result = play({.seconds = 600, .jitter_ms = 10, .ppm = 200}, 1);
    print("sender 200 ppm fast", result);
    TEST_ASSERT_EQUAL(0, result.gaps);
    TEST_ASSERT_GREATER_THAN(0u, result.stats.overflow);
    TEST_ASSERT_LESS_THAN(100.0, result.delay_ms);
}

void stall_after_stall_leaves_only_their_own_gaps() {
    const Result result = play({.seconds = 305, .jitter_ms = 15, .stall_ms = 200, .stall_every_s = 30, .lost = 2}, 1);
    print("a stall of 200 ms every 30 s", result);
    TEST_ASSERT_LESS_OR_EQUAL(11, result.gaps);  // One for each of the 11 stalls
    TEST_ASSERT_LESS_THAN(95.0, result.delay_ms);
}

// Only what the queue dropped is skipped. A frame that the network lost is silence, which keeps the delay
void a_lost_frame_is_still_silence() {
    const Result steady = play({.seconds = 120}, 1);
    const Result lossy = play({.seconds = 120, .loss_permille = 10}, 1);
    print("steady", steady);
    print("1 % lost", lossy);
    TEST_ASSERT_EQUAL(0, steady.gaps);
    TEST_ASSERT_LESS_THAN(65.0, steady.delay_ms);
    TEST_ASSERT_EQUAL(0, lossy.stats.overflow);
    TEST_ASSERT_GREATER_THAN(0u, lossy.stats.gap_filled);
    TEST_ASSERT_UINT_WITHIN(2, lossy.stats.lost, lossy.stats.gap_filled);
    TEST_ASSERT_TRUE(std::fabs(lossy.delay_ms - steady.delay_ms) < 3);
}

void the_counts_of_the_jitter_buffer_hold_over_calls() {
    const Result result = play({.seconds = 70, .stall_ms = 400, .lost = 7}, 1);
    print("stall of 400 ms", result);
    const rrc::ReceiveStats &stats = result.stats, &next = result.next_call;
    TEST_ASSERT_GREATER_THAN(0u, stats.overflow);
    TEST_ASSERT_GREATER_THAN(0u, stats.underrun);
    TEST_ASSERT_GREATER_THAN(0u, stats.queue_min);
    TEST_ASSERT_EQUAL(7, stats.queue_max);
    TEST_ASSERT_EQUAL(stats.overflow, next.overflow);
    TEST_ASSERT_EQUAL(stats.underrun, next.underrun);
    TEST_ASSERT_EQUAL(stats.gap_filled, next.gap_filled);
    TEST_ASSERT_EQUAL(stats.queue_min, next.queue_min);
    TEST_ASSERT_EQUAL(stats.queue_max, next.queue_max);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(no_gaps_go_on_after_a_stall);
    RUN_TEST(no_gaps_go_on_for_minutes);
    RUN_TEST(a_fast_sender_makes_no_gaps);
    RUN_TEST(stall_after_stall_leaves_only_their_own_gaps);
    RUN_TEST(a_lost_frame_is_still_silence);
    RUN_TEST(the_counts_of_the_jitter_buffer_hold_over_calls);
    return UNITY_END();
}
