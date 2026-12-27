// PTT and keying, from our contacts to the radio unit's outputs
#include <algorithm>
#include <cstdlib>
#include <vector>

#include "client_test.h"

using rig::contains;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint16_t kSipPort = 13000;
constexpr uint16_t kRtpPort = 13001;
constexpr uint16_t kDataPort = 13002;

struct Times {
    int low = 1 << 30, high = 0, sum = 0, n = 0;
    void add(int ms) {
        low = std::min(low, ms);
        high = std::max(high, ms);
        sum += ms;
        ++n;
    }
    void print(const char *what) const { printf("%s: %d to %d ms, average %d\n", what, low, high, sum / n); }
};

// 20 transmissions at different moments of the 100 ms. `sampled` reads the contact only every 100 ms, as OpenRRC does
void measure(bool sampled, Times &on, Times &off) {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    for (int i = 0; i < 20; ++i) {
        for (const bool closed : {true, false}) {
            rig.run(2100 - rig.now % 100 + i * 5 + 1);
            const uint32_t at = rig.now;
            if (sampled) {
                rig.run((100 - rig.now % 100) % 100);
            }
            rig.ptt(closed);
            const int rest = rig.run_until([&] { return rig.unit_ptt() == closed; }, 3000);
            TEST_ASSERT_TRUE(rest >= 0);
            (closed ? on : off).add(static_cast<int>(rig.now - at));
        }
    }
}

void ptt_on_and_off_times() {
    Times on, off, sampled_on, sampled_off;
    measure(false, on, off);
    measure(true, sampled_on, sampled_off);
    on.print("PTT on, contact to radio");
    off.print("PTT off, contact to radio");
    sampled_on.print("PTT on, contact sampled each 100 ms");
    sampled_off.print("PTT off, contact sampled each 100 ms");
    TEST_ASSERT_LESS_OR_EQUAL(20, on.high);
    TEST_ASSERT_GREATER_THAN(on.sum, sampled_on.sum);
    TEST_ASSERT_LESS_OR_EQUAL(250, off.high);
}

// PTT travels twice: as SIP INFO and as a flag in the audio frames. Each alone keys and unkeys
void each_ptt_path_alone_works() {
    for (const uint16_t lost : {kSipPort, kRtpPort}) {
        Rig rig;
        TEST_ASSERT_TRUE(rig.connect_and_wait());
        std::string sip;
        rig.to_unit.drop = [&](const sim::Packet &packet) {
            if (packet.port == kSipPort) {
                sip.append(packet.data.begin(), packet.data.end());
            }
            return packet.port == lost;
        };
        uint32_t at = rig.now;
        rig.ptt(true);
        ASSERT_WITHIN_MS(rig, 1500, rig.unit_ptt());
        printf("PTT on without %s: %u ms\n", lost == kSipPort ? "SIP" : "audio", rig.now - at);
        TEST_ASSERT_TRUE(contains(sip, "8VOn"));
        rig.run(1000);
        at = rig.now;
        rig.ptt(false);
        ASSERT_WITHIN_MS(rig, 2500, !rig.unit_ptt());
        printf("PTT off without %s: %u ms\n", lost == kSipPort ? "SIP" : "audio", rig.now - at);
        TEST_ASSERT_TRUE(contains(sip, "8VOff"));
        rig.run(2000);
        TEST_ASSERT_FALSE(rig.unit_ptt());
    }
}

void a_contact_closed_at_the_start_does_not_key() {
    Rig rig;
    rig.ptt(true);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.run(3000);
    TEST_ASSERT_FALSE(rig.unit_ptt());
    rig.ptt(false);
    rig.run(200);
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 200, rig.unit_ptt());
}

// The times the key output of the radio unit stays down
struct KeyLog {
    std::vector<int> lengths;
    int down = 0;

    void run(Rig &rig, uint32_t ms) {
        while (ms-- != 0) {
            rig.step();
            if (rig.unit_key()) {
                ++down;
            } else if (down != 0) {
                lengths.push_back(down);
                down = 0;
            }
        }
    }
};

std::vector<int> own_elements(const Rig &rig) {
    std::vector<int> lengths;
    uint32_t since = 0;
    for (const auto &[at, down] : rig.key_events) {
        if (down) {
            since = at;
        } else if (since != 0) {
            lengths.push_back(static_cast<int>(at - since));
            since = 0;
        }
    }
    return lengths;
}

// Dits, then dahs, then both paddles
std::vector<int> send_elements(Rig &rig) {
    KeyLog heard;
    rig.contacts.dot = true;
    heard.run(rig, 1500);
    rig.contacts.dot = false;
    heard.run(rig, 500);
    rig.contacts.dash = true;
    heard.run(rig, 1500);
    rig.contacts.dash = false;
    heard.run(rig, 500);
    rig.contacts.dot = rig.contacts.dash = true;
    heard.run(rig, 1500);
    rig.contacts.dot = rig.contacts.dash = false;
    heard.run(rig, 2000);
    return heard.lengths;
}

void element_lengths_with_jitter(uint32_t jitter, int tolerance, uint8_t key_delay_ms = 50) {
    Rig rig({.key_delay_ms = key_delay_ms});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.to_unit.link.delay_ms = 20;
    rig.to_unit.link.jitter_ms = jitter;
    rig.run(1000);
    rig.key_events.clear();
    const std::vector<int> heard = send_elements(rig);
    const std::vector<int> sent = own_elements(rig);
    TEST_ASSERT_GREATER_THAN(20, sent.size());
    int worst = 0;
    unsigned off = 0;
    for (size_t i = 0; i < std::min(sent.size(), heard.size()); ++i) {
        const int error = std::abs(heard[i] - sent[i]);
        worst = std::max(worst, error);
        off += error > 2;
        if (error > 2) {
            printf("  element %zu: sent %d ms, at the radio %d ms\n", i, sent[i], heard[i]);
        }
    }
    printf("jitter %u ms: %zu elements sent, %zu at the radio, %u off by more than 2 ms, worst %d ms\n", jitter,
           sent.size(), heard.size(), off, worst);
    TEST_ASSERT_EQUAL(sent.size(), heard.size());
    TEST_ASSERT_LESS_OR_EQUAL(tolerance, worst);
    TEST_ASSERT_FALSE(rig.unit_key());
    TEST_ASSERT_FALSE(rig.unit_ptt());
}

void element_lengths_no_jitter() { element_lengths_with_jitter(0, 2); }
void element_lengths_jitter_30() { element_lengths_with_jitter(30, 2); }
// More jitter than the key delay of 50 ms: an element that comes too late is longer or shorter at the radio
void element_lengths_jitter_60() { element_lengths_with_jitter(60, 10); }
void element_lengths_jitter_60_with_more_delay() { element_lengths_with_jitter(60, 2, 80); }

// The straight key goes down and the datagram that lifts it is lost
void a_lost_key_up_does_not_stick() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.contacts.straight = true;
    ASSERT_WITHIN_MS(rig, 300, rig.unit_key());
    const uint32_t down = rig.now;
    rig.to_unit.drop = [](const sim::Packet &packet) { return packet.port == kDataPort; };
    rig.run(100);
    rig.contacts.straight = false;
    ASSERT_WITHIN_MS(rig, 3000, !rig.unit_key());
    printf("lost key-up: the radio unit lifts the key %u ms after it went down\n", rig.now - down);
    TEST_ASSERT_LESS_OR_EQUAL(1100, rig.now - down);
    rig.run(3000);
    TEST_ASSERT_FALSE(rig.unit_key());
    TEST_ASSERT_FALSE(rig.unit_ptt());
}

void a_straight_key_held_for_long() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.contacts.straight = true;
    KeyLog heard;
    heard.run(rig, 3500);
    rig.contacts.straight = false;
    heard.run(rig, 1500);
    for (const int length : heard.lengths) {
        printf("straight key held 3500 ms: element of %d ms at the radio\n", length);
    }
    TEST_ASSERT_FALSE(rig.unit_key());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(ptt_on_and_off_times);
    RUN_TEST(each_ptt_path_alone_works);
    RUN_TEST(a_contact_closed_at_the_start_does_not_key);
    RUN_TEST(element_lengths_no_jitter);
    RUN_TEST(element_lengths_jitter_30);
    RUN_TEST(element_lengths_jitter_60);
    RUN_TEST(element_lengths_jitter_60_with_more_delay);
    RUN_TEST(a_lost_key_up_does_not_stick);
    RUN_TEST(a_straight_key_held_for_long);
    return UNITY_END();
}
