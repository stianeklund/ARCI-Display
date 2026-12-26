// The macros of ARCI: keeps the one store in use, and tells ARCI what is changed here.
// LVGL task only, except macro_library_post_reply().
#pragma once

#include <cstdint>
#include <string_view>

#include "esp_err.h"
#include "lvgl.h"
#include "radio/cat_replies.h"
#include "radio/f_key_check.h"
#include "radio/macro_store.h"

// Call it once, before a screen uses the macros. The macros are asked a moment later
esp_err_t macro_library_init(void);

const radio::MacroStore &macro_library_store(void);

// Notified after each change in the store, also after those made here, and when the answers about the F-keys change
lv_subject_t *macro_library_changed_subject(void);

// Asks ARCI for all keys and macros again. What is known stays until the answers come
void macro_library_ask(void);
// The same, but the questions about the radio go first
void macro_library_ask_later(void);
// How far that is. Without any answer it is asked again now and then, so Missing can become Waiting by itself
enum class MacroAnswers : uint8_t { Waiting, All, Missing };
MacroAnswers macro_library_answers(void);

// Asks only what F1 to F6 run now, and again until all is answered. What was known before may be wrong: not every ARCI
// tells what is changed at a PC. Ends with macro_library_stop_f_key_check()
void macro_library_check_f_keys(void);
void macro_library_stop_f_key_check(void);
radio::FKeyCheck::Answers macro_library_f_key_answers(void);

// These count at once. If ARCI cannot be told, it is asked for what it has
radio::MacroError macro_library_save(uint8_t id, std::string_view name, std::string_view typed_command);
void macro_library_move(uint8_t id, int place);  // Place 0: on no key
void macro_library_erase(uint8_t id);

// From any task: hands an answer of ARCI to the LVGL task
void macro_library_post_reply(const radio::MacroReply &reply);
