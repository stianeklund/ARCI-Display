// What to ask when a section of the settings opens, and again when the link is back or ARCI's updates are switched on.
// The questions of one section go out as one message.
#pragma once

#include <cstddef>

namespace radio {

inline constexpr char kCwQuestions[] = "EX0060000;EX0400000;UIFF;";
// The page of a build with the client has the keying speed too. cat_polling asks that one after all_questions.h
inline constexpr char kCwClientQuestions[] = "EX0060000;EX0400000;UIFF;KS;";
inline constexpr char kAudioQuestions[] = "EX0710000;EX0720000;EX0730000;EX0740000;EX0530000;";
inline constexpr char kCatQuestions[] = "UIDE;AI;UIXD;XO;EX0560000;";
inline constexpr char kAntennaQuestions[] = "AN;";

inline constexpr size_t kLongestMessage = 61;  // Of uart_write_message()
static_assert(sizeof kCwClientQuestions <= kLongestMessage + 1 && sizeof kAudioQuestions <= kLongestMessage + 1 &&
              sizeof kCatQuestions <= kLongestMessage + 1);

}  // namespace radio
