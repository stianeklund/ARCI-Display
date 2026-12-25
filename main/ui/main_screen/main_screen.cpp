#include "main_screen/main_screen.h"

namespace ui {
namespace {
constexpr uint32_t kMessageMs = 1400;
}  // namespace

MainScreen::~MainScreen() {
    if (message_end_ != nullptr) lv_timer_delete(message_end_);
    if (screen_ != nullptr) lv_obj_delete(screen_);
}

lv_obj_t *MainScreen::create(const Actions &actions) {
    screen_ = create_screen();
    top_.create(screen_, {.open_filter = actions.open_filter, .open_settings = actions.open_settings});
    field_.create(screen_, actions.open_bands);
    functions_.create(screen_, actions.function_key);  // On top of the panel and the field: its touch areas reach into both
    bottom_.create(screen_, actions.bottom_key);
    key_names_.create(screen_);
    strip_.create(screen_, actions.choose, actions.close_strip);
    LargeFilter::Actions filter_actions = actions.large_filter;
    filter_actions.ignore_touch = {[](void *strip) { static_cast<Strip *>(strip)->ignore_touch(); }, &strip_};
    large_filter_.create(screen_, filter_actions);

    show_top({});
    show_field({});
    show_functions({});
    show_bottom({});
    show_key_names({});

    message_end_ = lv_timer_create(
        [](lv_timer_t *timer) {
            static_cast<MainScreen *>(lv_timer_get_user_data(timer))->field_.show_message("");
            lv_timer_pause(timer);
        },
        kMessageMs, this);
    lv_timer_pause(message_end_);
    return screen_;
}

void MainScreen::show_message(const char *text) {
    field_.show_message(text);
    lv_timer_reset(message_end_);
    lv_timer_resume(message_end_);
}

}  // namespace ui
