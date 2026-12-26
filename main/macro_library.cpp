#include "macro_library.h"

#include <cstdio>
#include <new>
#include <type_traits>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "radio/macro_questions.h"
#include "radio/radio_subject_updater.h"
#include "uart.h"

static const char *TAG = "MACRO_LIBRARY";

static constexpr uint32_t FIRST_ASK_MS = 1000;      // Leaves the line to the questions about the radio
static constexpr uint32_t MESSAGE_PERIOD_MS = 300;  // Ten long answers take 180 ms at 57600 baud
static constexpr uint32_t NO_ANSWER_MS = 2000;
static constexpr uint32_t ASK_AGAIN_MS = 10000;
static constexpr uint32_t CHECK_PERIOD_MS = 50;

enum class Asking : uint8_t {
    Nothing,
    Keys,    // Until ARCI answers: it can start later than the display
    Macros,
};

static radio::MacroStore *s_store = nullptr;
static radio::MacroQuestions s_questions;
static radio::MacroReply s_reply;
static lv_subject_t s_reply_subject;
static lv_subject_t s_changed_subject;
static lv_timer_t *s_ask_timer = nullptr;
static Asking s_asking = Asking::Nothing;
static bool s_keys_asked = false;
static MacroAnswers s_answers = MacroAnswers::Waiting;
static radio::FKeyCheck s_f_key_check;
static lv_timer_t *s_check_timer = nullptr;  // Runs during the check
static radio::FKeyCheck::Answers s_f_key_answers_told = radio::FKeyCheck::Answers::Waiting;

static_assert(std::is_trivially_copyable_v<radio::MacroReply>, "It goes through the queue as bytes");

static void start_asking(Asking what, uint32_t first_ms)
{
    s_asking = what;
    s_keys_asked = false;
    s_answers = MacroAnswers::Waiting;
    lv_timer_set_period(s_ask_timer, first_ms);
    lv_timer_reset(s_ask_timer);
    lv_timer_resume(s_ask_timer);
}

static void ask_timer_cb(lv_timer_t *timer)
{
    if (s_asking == Asking::Keys) {
        if (s_keys_asked) {
            s_answers = MacroAnswers::Missing;
        }
        uart_write_message("MXA;");
        lv_timer_set_period(timer, s_keys_asked ? ASK_AGAIN_MS : NO_ANSWER_MS);
        s_keys_asked = true;
        return;
    }

    const radio::MacroFrame message = s_questions.next();
    if (message.text[0] == '\0') {
        s_asking = Asking::Nothing;
        s_answers = s_questions.complete() ? MacroAnswers::All : MacroAnswers::Missing;
        lv_timer_pause(timer);
        return;
    }
    (void) uart_write_message(message.text);  // What is not sent gets no answer, and is asked again
}

static void ask_about_f_keys(void)
{
    const radio::MacroFrame message = s_f_key_check.next(lv_tick_get());
    if (message.text[0] != '\0') {
        (void) uart_write_message(message.text);  // What is not sent gets no answer, and is asked again
    }
}

static void check_timer_cb(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    ask_about_f_keys();
    const radio::FKeyCheck::Answers answers = macro_library_f_key_answers();
    if (answers != s_f_key_answers_told) {
        s_f_key_answers_told = answers;
        lv_subject_notify(&s_changed_subject);
    }
}

static void send(const char *frame)
{
    if (uart_write_message(frame) != ESP_OK) {
        ESP_LOGW(TAG, "Not sent, asking ARCI for its macros: %s", frame);
        macro_library_ask();
    }
}

static void ask_about_macro(uint8_t id)
{
    char question[sizeof("MXR01;")];
    snprintf(question, sizeof(question), "MXR%02u;", id % 100u);
    send(question);
}

static void reply_observer_cb(lv_observer_t *observer, lv_subject_t *subject)
{
    LV_UNUSED(observer);
    const auto &reply = *static_cast<const radio::MacroReply *>(lv_subject_get_pointer(subject));

    switch (reply.kind) {
        case radio::MacroReplyKind::NotValid:
            return;  // The first call, when the observer is added
        case radio::MacroReplyKind::Macro:
            s_store->set(reply.macro);
            s_questions.answered(reply.macro.id);
            s_f_key_check.macro(reply.macro.id);
            break;
        case radio::MacroReplyKind::Deleted:
            // For an own delete there is nothing left to do. Otherwise it was the PC, or a new macro has
            // this number by now: only ARCI knows
            if (s_store->find(reply.macro.id) != nullptr) {
                ask_about_macro(reply.macro.id);
                send("MXA;");  // It took the macro off its keys too
            }
            return;
        case radio::MacroReplyKind::AllPlaces:
            s_store->set_places(reply.places);
            s_f_key_check.places(reply.places, lv_tick_get());
            ask_about_f_keys();
            if (s_asking == Asking::Keys) {
                s_questions.ask_all();
                start_asking(Asking::Macros, MESSAGE_PERIOD_MS);
            }
            break;
        case radio::MacroReplyKind::OnePlace:
            s_store->set_place(reply.place, reply.macro.id);
            break;
    }
    lv_subject_notify(&s_changed_subject);
}

esp_err_t macro_library_init(void)
{
    void *memory = heap_caps_malloc(sizeof(radio::MacroStore), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (memory == nullptr) {
        ESP_LOGE(TAG, "No memory for the macros");
        return ESP_ERR_NO_MEM;
    }
    s_store = new (memory) radio::MacroStore();

    lv_subject_init_pointer(&s_changed_subject, nullptr);
    lv_subject_init_pointer(&s_reply_subject, &s_reply);
    lv_subject_add_observer(&s_reply_subject, reply_observer_cb, nullptr);

    s_ask_timer = lv_timer_create(ask_timer_cb, FIRST_ASK_MS, nullptr);
    macro_library_ask_later();

    s_check_timer = lv_timer_create(check_timer_cb, CHECK_PERIOD_MS, nullptr);
    lv_timer_pause(s_check_timer);
    return ESP_OK;
}

const radio::MacroStore &macro_library_store(void)
{
    return *s_store;
}

lv_subject_t *macro_library_changed_subject(void)
{
    return &s_changed_subject;
}

void macro_library_ask(void)
{
    start_asking(Asking::Keys, MESSAGE_PERIOD_MS);
}

void macro_library_ask_later(void)
{
    start_asking(Asking::Keys, FIRST_ASK_MS);
}

MacroAnswers macro_library_answers(void)
{
    return s_answers;
}

void macro_library_check_f_keys(void)
{
    s_f_key_check.start(lv_tick_get());
    s_f_key_answers_told = radio::FKeyCheck::Answers::Waiting;
    lv_timer_resume(s_check_timer);
    ask_about_f_keys();
}

void macro_library_stop_f_key_check(void)
{
    s_f_key_check.stop();
    lv_timer_pause(s_check_timer);
}

radio::FKeyCheck::Answers macro_library_f_key_answers(void)
{
    return s_f_key_check.answers(lv_tick_get());
}

radio::MacroError macro_library_save(uint8_t id, std::string_view name, std::string_view typed_command)
{
    radio::MacroFrame frame;
    const radio::MacroError error = s_store->save(id, name, typed_command, frame);
    if (error == radio::MacroError::None) {
        send(frame.text);
        ask_about_macro(id);  // An older answer can still be on its way and put the old texts back. This one comes last
        lv_subject_notify(&s_changed_subject);
    }
    return error;
}

void macro_library_move(uint8_t id, int place)
{
    const radio::KeyFrames frames = s_store->move(id, place);
    for (int i = 0; i < frames.count; i++) {
        send(frames.text[i]);
    }
    if (frames.count > 0) {
        lv_subject_notify(&s_changed_subject);
    }
}

void macro_library_erase(uint8_t id)
{
    if (s_store->find(id) == nullptr) {
        return;
    }
    send(s_store->erase(id).text);
    lv_subject_notify(&s_changed_subject);
}

void macro_library_post_reply(const radio::MacroReply &reply)
{
    if (!radio_subject_set_pointer_async(&s_reply_subject, &reply, sizeof(reply))) {
        ESP_LOGW(TAG, "An answer about the macros is lost: the queue is full");
    }
}
