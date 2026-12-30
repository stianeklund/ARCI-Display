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
    field_area_ = create_group(screen_, {0, 0, kWidth, kHeight});
    make_lower();
    functions_.create(screen_, actions.function_key);  // On top of the panel and the field: its touch areas reach into both
    strip_.create(screen_, actions.choose, actions.close_strip);
    sound_strip_.create(strip_.obj(), actions.choose);
    LargeFilter::Actions filter_actions = actions.large_filter;
    filter_actions.ignore_touch = {[](void *strip) { static_cast<Strip *>(strip)->ignore_touch(); }, &strip_};
    large_filter_.create(screen_, filter_actions);

    show_top({});
    show_functions({});

    message_end_ = lv_timer_create(
        [](lv_timer_t *timer) {
            auto &screen = *static_cast<MainScreen *>(lv_timer_get_user_data(timer));
            screen.lower_->field.show_message("");
            screen.share_top();
            lv_timer_pause(timer);
        },
        kMessageMs, this);
    lv_timer_pause(message_end_);
    return screen_;
}

void MainScreen::make_lower() {
    lv_obj_clean(lower_area_);  // The parts notice that their objects are gone
    lv_obj_clean(field_area_);
    Lower &lower = lower_.emplace();
    lower.field.create(waterfall_ == Waterfall::Large ? field_area_ : lower_area_, names_, waterfall_, meters_,
                       {.open_bands = actions_.open_bands, .open_filter = actions_.open_filter,
                        .open_sound = actions_.open_waterfall, .shift_key = actions_.bottom_key},
                       deck_);
    lower.field.set_value_shown(value_shown_);
    if (has_bottom_line(names_, waterfall_, deck_)) {
        const bool shifts = !has_shift_words(names_, waterfall_);
        lower.bottom.emplace<BottomLine>().create(lower_area_, main_layout::line_top(names_), shifts, actions_.bottom_key);
    } else {
        lower.bottom.emplace<BottomRow>().create(lower_area_, names_at_bottom(names_), actions_.bottom_key);
    }
    if (names_at_bottom(names_)) lower.key_names.create(lower_area_, names_);
    show_field({});
    show_bottom({});
    show_key_names({});
}

void MainScreen::arrange(KeyNamesShown names, Waterfall waterfall, MetersAtTop meters, DeckSize deck) {
    const bool moves = waterfall == Waterfall::Large && meters != meters_;
    meters_ = meters;
    if (names == names_ && waterfall == waterfall_ && deck == deck_ && !moves) return;
    names_ = names;
    waterfall_ = waterfall;
    deck_ = deck;
    top_.set_frequency_at_top(waterfall == Waterfall::Large);
    make_lower();
}

void MainScreen::show_top(const TopPanelData &data) {
    top_.set(data);
    value_shown_ = data.turned != nullptr && data.radio != RadioState::Off && data.radio != RadioState::NoLink;
    lower_->field.set_value_shown(value_shown_);
}

void MainScreen::show_field(const FieldData &data) {
    lower_->field.show(data);
    share_top();
}

void MainScreen::share_top() { top_.set_taken(lower_->field.takes()); }

void MainScreen::show_bottom(const BottomValues &values) {
    if (auto *row = std::get_if<BottomRow>(&lower_->bottom)) row->show(values);
    if (auto *line = std::get_if<BottomLine>(&lower_->bottom)) line->show(values);
}

void MainScreen::show_message(const char *text) {
    lower_->field.show_message(text);
    share_top();
    lv_timer_reset(message_end_);
    lv_timer_resume(message_end_);
}

}  // namespace ui
