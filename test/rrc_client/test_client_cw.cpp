// The CW test's sequence on the contacts, through our keyer and the network to the key output of the radio unit
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

#include "client_test.h"
#include "cw_sequence.h"

using rig::Rig;
using rrc::CwContact;
using rrc::CwEdge;
using rrc::CwSequence;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint32_t kWpm = 20;
constexpr uint32_t kTailMs = 2000;

struct Played {
    std::vector<CwEdge> sent;  // By our keyer
    std::vector<CwEdge> unit;  // At the key output of the radio unit
    uint32_t longest_down_ms = 0;
    bool down_at_end = false;
};

void set(Rig &rig, rrc::KeyLine line, bool closed) {
    switch (line) {
    case rrc::KeyLine::kDot:
        rig.contacts.dot = closed;
        break;
    case rrc::KeyLine::kDash:
        rig.contacts.dash = closed;
        break;
    default:
        rig.contacts.straight = closed;
        break;
    }
}

// As the CW test does on the pins. `each` may act after each ms and end the playing of the contacts by returning false
Played play(Rig &rig, const CwSequence &sequence, const std::function<bool(uint32_t)> &each = {}) {
    Played played;
    const size_t first = rig.key_events.size();
    const uint32_t start = rig.now;
    const uint32_t length = sequence.key().back().ms + kTailMs;
    size_t next = 0;
    bool playing = true;
    bool down = false;
    uint32_t down_since = 0;
    for (uint32_t at = 0; at < length; ++at) {
        while (playing && next < sequence.contacts().size() && sequence.contacts()[next].ms <= at) {
            set(rig, sequence.contacts()[next].line, sequence.contacts()[next].closed);
            ++next;
        }
        rig.step();
        if (rig.unit_key() != down) {
            down = !down;
            played.unit.push_back({rig.now - start, down});
            if (down) {
                down_since = rig.now;
            }
        }
        if (down) {
            played.longest_down_ms = std::max(played.longest_down_ms, rig.now - down_since);
        }
        if (playing && each && !each(at)) {
            playing = false;
        }
    }
    for (size_t i = first; i < rig.key_events.size(); ++i) {
        played.sent.push_back({rig.key_events[i].first, rig.key_events[i].second});
    }
    played.down_at_end = down;
    return played;
}

size_t elements(const std::vector<CwEdge> &edges) {
    return static_cast<size_t>(std::count_if(edges.begin(), edges.end(), [](const CwEdge &e) { return e.down; }));
}

// The largest difference of an element's length from any ideal one: what a lost packet does to single elements
uint32_t worst_length_error(const std::vector<CwEdge> &edges) {
    constexpr uint32_t kDit = 1200 / kWpm;
    uint32_t worst = 0;
    for (size_t i = 0; i + 1 < edges.size(); i += 2) {
        const uint32_t length = edges[i + 1].ms - edges[i].ms;
        const auto off = [length](uint32_t ideal) { return length > ideal ? length - ideal : ideal - length; };
        worst = std::max(worst, std::min(off(kDit), off(3 * kDit)));
    }
    return worst;
}

// Of the spaces between elements, with all of them there
uint32_t worst_space_error(std::span<const CwEdge> ideal, std::span<const CwEdge> edges) {
    uint32_t worst = 0;
    for (size_t i = 1; i + 1 < edges.size(); i += 2) {
        const auto off = static_cast<int32_t>((edges[i + 1].ms - edges[i].ms) - (ideal[i + 1].ms - ideal[i].ms));
        worst = std::max(worst, static_cast<uint32_t>(std::abs(off)));
    }
    return worst;
}

void connect(Rig &rig) {
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.run(500);
}

// The schedule makes the real keyer send exactly the sequence
void the_keyer_sends_it() {
    Rig rig({.keyer_wpm = kWpm});
    connect(rig);
    const CwSequence sequence(kWpm);
    const Played played = play(rig, sequence);
    const rrc::CwTiming timing = rrc::cw_timing(sequence.key(), played.sent);
    TEST_ASSERT_EQUAL_UINT32(sequence.key().size(), played.sent.size());
    TEST_ASSERT_TRUE(timing.in_order);
    printf("keyer: %zu key events, largest timing error %u ms\n", played.sent.size(), timing.largest_ms);
    TEST_ASSERT_TRUE(timing.largest_ms <= 1);
}

// Over `seeds` networks: what arrives at the unit's key output
void over_the_network(const char *what, uint32_t jitter_ms, unsigned loss_permille, uint32_t seeds) {
    const CwSequence sequence(kWpm);
    size_t complete = 0;
    size_t fewest = SIZE_MAX;
    size_t most = 0;
    uint32_t largest_timing = 0;
    uint32_t largest_length = 0;
    uint32_t largest_space = 0;
    uint32_t longest_down = 0;
    for (uint32_t seed = 1; seed <= seeds; ++seed) {
        Rig rig({.seed = seed, .keyer_wpm = kWpm});
        connect(rig);
        rig.to_unit.link.jitter_ms = rig.to_client.link.jitter_ms = jitter_ms;
        rig.to_unit.link.loss_permille = rig.to_client.link.loss_permille = loss_permille;
        const Played played = play(rig, sequence);
        TEST_ASSERT_EQUAL_UINT32(sequence.key().size(), played.sent.size());
        TEST_ASSERT_FALSE_MESSAGE(played.down_at_end, "the key stayed down");
        fewest = std::min(fewest, elements(played.unit));
        most = std::max(most, elements(played.unit));
        longest_down = std::max(longest_down, played.longest_down_ms);
        largest_length = std::max(largest_length, worst_length_error(played.unit));
        const rrc::CwTiming timing = rrc::cw_timing(sequence.key(), played.unit);
        if (timing.in_order && played.unit.size() == sequence.key().size()) {
            ++complete;
            largest_timing = std::max(largest_timing, timing.largest_ms);
            largest_space = std::max(largest_space, worst_space_error(sequence.key(), played.unit));
        }
    }
    printf("%s: %zu of %u runs with all %zu elements, %zu to %zu elements; largest timing error of the complete runs "
           "%u ms, of their spaces %u ms; worst element length off by %u ms; longest key-down %u ms\n",
           what, complete, seeds, sequence.key().size() / 2, fewest, most, largest_timing, largest_space, largest_length,
           longest_down);
    TEST_ASSERT_TRUE_MESSAGE(longest_down <= 1100, "an element longer than the unit's limit");
    if (loss_permille == 0) {
        TEST_ASSERT_EQUAL_UINT32(seeds, complete);
        TEST_ASSERT_TRUE(largest_timing <= jitter_ms + 3);
    }
}

void a_clean_link() {
    over_the_network("clean link", 0, 0, 1);
}

void jitter() {
    over_the_network("jitter 0..30 ms", 30, 0, 20);
}

void jitter_and_loss() {
    over_the_network("jitter 0..30 ms, 2 % lost", 30, 20, 50);
    over_the_network("jitter 0..30 ms, 5 % lost", 30, 50, 50);
}

// The link goes while the unit's key is down in the first dash
void cut_in_a_dash(const char *what, bool to_unit, bool to_client) {
    Rig rig({.keyer_wpm = kWpm});
    connect(rig);
    const CwSequence sequence(kWpm);
    uint32_t down_for = 0;
    uint32_t cut_at = 0;
    uint32_t up_at = 0;
    bool keyed_again = false;
    play(rig, sequence, [&](uint32_t) {
        down_for = rig.unit_key() ? down_for + 1 : 0;
        if (cut_at == 0 && down_for == 90) {  // Longer than a dot
            cut_at = rig.now;
            rig.to_unit.link.cut = to_unit;
            rig.to_client.link.cut = to_client;
        } else if (cut_at != 0 && up_at == 0 && !rig.unit_key()) {
            up_at = rig.now;
        } else if (up_at != 0) {
            keyed_again = keyed_again || rig.unit_key();
        }
        return true;  // The contacts go on, as long as the CW test still sees its call
    });
    TEST_ASSERT_TRUE_MESSAGE(cut_at != 0, "no dash");
    TEST_ASSERT_TRUE_MESSAGE(up_at != 0, "the key stayed down");
    printf("cut %s in a dash: key up at the unit after %u ms%s\n", what, up_at - cut_at,
           keyed_again ? ", later elements still key it" : "");
    TEST_ASSERT_TRUE(up_at - cut_at <= 1100);
    if (to_unit) {
        TEST_ASSERT_FALSE(keyed_again);
    }
}

void link_cut_both_ways() {
    cut_in_a_dash("both ways", true, true);
}

void link_cut_towards_the_unit() {
    cut_in_a_dash("towards the unit", true, false);
}

// The unit still hears the key events, so it goes on until our 5 s of silence end it
void link_cut_towards_us() {
    cut_in_a_dash("towards us", false, true);
}

// PTT and the radio's audio while the sequence is keyed, with the unit's "Keyer operates PTT" off and on
void ptt_of_the_unit() {
    for (const bool keyer_ptt : {false, true}) {
        Rig rig({.keyer_wpm = kWpm});
        radio_unit_set_keyer_ptt(rig.unit, keyer_ptt);
        connect(rig);
        radio_unit_set_tone(rig.unit, 1000, 8000);
        rig.run(1000);
        const CwSequence sequence(kWpm);
        uint32_t with_key = 0;
        uint32_t with_ptt = 0;
        uint32_t heard = 0;
        uint32_t looked = 0;
        bool ptt = false;
        unsigned overs = 0;
        uint32_t last_up = 0;
        uint32_t tail = 0;
        play(rig, sequence, [&](uint32_t at) {
            with_key += rig.unit_key() ? 1 : 0;
            with_ptt += rig.unit_key() && rig.unit_ptt() ? 1 : 0;
            if (rig.unit_key()) {
                last_up = rig.now;
            }
            if (rig.unit_ptt() != ptt) {
                ptt = !ptt;
                overs += ptt ? 1 : 0;
                tail = ptt ? tail : rig.now - last_up;
            }
            if (at % 100 == 0 && at > 500 && at < sequence.key().back().ms) {
                ++looked;
                heard += rig.speaker_tone(50).rms > 1000 ? 1 : 0;
            }
            return true;
        });
        printf("keyer PTT %s: PTT on for %u of %u ms of key-down, %u overs, off %u ms after the last element, radio audio "
               "heard in %u of %u looks\n",
               keyer_ptt ? "on" : "off", with_ptt, with_key, overs, tail, heard, looked);
        TEST_ASSERT_FALSE(rig.unit_ptt());
        TEST_ASSERT_EQUAL_UINT32(keyer_ptt ? with_key : 0, with_ptt);
    }
}

void link_cut_with_keyer_ptt() {
    Rig rig({.keyer_wpm = kWpm});
    radio_unit_set_keyer_ptt(rig.unit, true);
    connect(rig);
    rig.contacts.straight = true;
    ASSERT_WITHIN_MS(rig, 300, rig.unit_key() && rig.unit_ptt());
    rig.to_unit.link.cut = rig.to_client.link.cut = true;
    const uint32_t at = rig.now;
    ASSERT_WITHIN_MS(rig, 1100, !rig.unit_key());
    ASSERT_WITHIN_MS(rig, 2000, !rig.unit_ptt());
    printf("keyer PTT on, link cut with the key down: PTT off at the unit after %u ms\n", rig.now - at);
}

// What a second press of BOOT does: the contacts open and the keyer is released
void stopped_at(const char *what, uint32_t stop_ms) {
    Rig rig({.keyer_wpm = kWpm});
    connect(rig);
    const CwSequence sequence(kWpm);
    uint32_t stopped = 0;
    uint32_t last_up = 0;
    bool down = false;
    size_t after = 0;
    play(rig, sequence, [&](uint32_t at) {
        if (at < stop_ms) {
            return true;
        }
        rig.contacts = {};
        rig.keyer.release();
        stopped = rig.now;
        down = rig.unit_key();
        for (int i = 0; i < 3000; ++i) {
            rig.step();
            if (rig.unit_key() != down) {
                down = !down;
                after += down ? 1 : 0;
                if (!down) {
                    last_up = rig.now;
                }
            }
        }
        return false;
    });
    TEST_ASSERT_FALSE(rig.unit_key());
    const uint32_t took = last_up > stopped ? last_up - stopped : 0;
    printf("stopped %s: key up at the unit after %u ms, %zu elements started after\n", what, took, after);
    TEST_ASSERT_TRUE(took <= 60);  // The unit plays each element 50 ms late
    TEST_ASSERT_TRUE(after <= 1);  // One that was under way to it
}

void stop_in_an_element() {
    stopped_at("in the first dash", 6 * 60 + 90);
    stopped_at("10 ms into an element", 10);
    stopped_at("with the dash remembered", 5 * 60 - 10);  // The third dot, the dash paddle already closed
    stopped_at("in the straight key's T", 61 * 60 + CwSequence::kPauseMs + 90);
}

void the_unit_hangs_up_in_a_dash() {
    Rig rig({.keyer_wpm = kWpm});
    connect(rig);
    const CwSequence sequence(kWpm);
    uint32_t hung_up = 0;
    play(rig, sequence, [&](uint32_t) {
        if (rig.unit_key() && hung_up == 0) {
            radio_unit_hang_up(rig.unit);
            hung_up = rig.now;
        }
        if (rig.in_call()) {
            return true;
        }
        rig.contacts = {};  // As the CW test does when its call is gone
        rig.keyer.release();
        return false;
    });
    TEST_ASSERT_TRUE(hung_up != 0);
    TEST_ASSERT_FALSE(rig.unit_key());
    TEST_ASSERT_FALSE(rig.contacts.dot || rig.contacts.dash);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_keyer_sends_it);
    RUN_TEST(a_clean_link);
    RUN_TEST(jitter);
    RUN_TEST(jitter_and_loss);
    RUN_TEST(link_cut_both_ways);
    RUN_TEST(link_cut_towards_the_unit);
    RUN_TEST(link_cut_towards_us);
    RUN_TEST(ptt_of_the_unit);
    RUN_TEST(link_cut_with_keyer_ptt);
    RUN_TEST(stop_in_an_element);
    RUN_TEST(the_unit_hangs_up_in_a_dash);
    return UNITY_END();
}
