#include "main_screen/main_screen.h"

#include "main_screen/layout.h"

namespace ui {
namespace {
constexpr uint32_t kMessageMs = 1400;
constexpr float kTop = main_layout::kTopPanelHeight;
}  // namespace

MainScreen::~MainScreen() {
    if (message_end_ != nullptr) lv_timer_delete(message_end_);
    if (screen_ != nullptr) lv_obj_delete(screen_);
}

lv_obj_t *MainScreen::create(const Actions &actions) {
    actions_ = actions;
    screen_ = create_screen();
    top_.create(screen_, {.open_filter = actions.open_filter, .open_settings = actions.open_settings, .open_macros = actions.open_macros});
    lower_area_ = create_panel(screen_, {0, kTop, kWidth, kHeight - kTop}, color::kBackground);
    make_lower();
    functions_.create(screen_, actions.function_key);  // On top of the panel and the field: its touch areas reach into both
    strip_.create(screen_, actions.choose, actions.close_strip);
    LargeFilter::Actions filter_actions = actions.large_filter;
    filter_actions.ignore_touch = {[](void *strip) { static_cast<Strip *>(strip)->ignore_touch(); }, &strip_};
    large_filter_.create(screen_, filter_actions);

    show_top({});
    show_functions({});

    message_end_ = lv_timer_create(
        [](lv_timer_t *timer) {
            static_cast<MainScreen *>(lv_timer_get_user_data(timer))->lower_->field.show_message("");
            lv_timer_pause(timer);
        },
        kMessageMs, this);
    lv_timer_pause(message_end_);
    return screen_;
}

void MainScreen::make_lower() {
    lv_obj_clean(lower_area_);  // The parts notice that their objects are gone
    Lower &lower = lower_.emplace();
    lower.field.create(lower_area_, names_, {.open_bands = actions_.open_bands, .shift_key = actions_.bottom_key},
                       sound_below_);
    if (names_ == KeyNamesShown::PressAndHold) {
        lower.bottom.emplace<BottomLine>().create(lower_area_, actions_.bottom_key);
    } else {
        lower.bottom.emplace<BottomRow>().create(lower_area_, names_ != KeyNamesShown::Off, actions_.bottom_key);
    }
    if (names_ != KeyNamesShown::Off) lower.key_names.create(lower_area_, names_);
    show_field({});
    show_bottom({});
    show_key_names({});
}

void MainScreen::arrange(KeyNamesShown names, bool sound_below) {
    if (names == names_ && sound_below == sound_below_) return;
    names_ = names;
    sound_below_ = sound_below;
    make_lower();
}

void MainScreen::show_bottom(const BottomValues &values) {
    if (auto *row = std::get_if<BottomRow>(&lower_->bottom)) row->show(values);
    if (auto *line = std::get_if<BottomLine>(&lower_->bottom)) line->show(values);
}

void MainScreen::show_message(const char *text) {
    lower_->field.show_message(text);
    lv_timer_reset(message_end_);
    lv_timer_resume(message_end_);
}

}  // namespace ui
