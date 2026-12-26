#include "settings/macros_page.h"

#include <cstdio>

namespace ui {

void MacrosPage::open(lv_obj_t *screen, const MacrosActions &actions) {
    close();
    screen_ = screen;
    actions_ = actions;
    data_ = {};
    change_view(MacrosView::Keys);
}

void MacrosPage::close() {
    question_.reset();
    editor_.reset();
    list_.reset();
    keys_.reset();
    bar_.reset();
    screen_ = nullptr;
}

void MacrosPage::change_view(MacrosView view, int place) {
    if (view == MacrosView::Choose || view_ == MacrosView::Choose) bar_.reset();
    if (view != MacrosView::Keys) keys_.reset();
    if (view != MacrosView::All) list_.reset();
    view_ = view;
    place_ = place;
    page_ = 0;
    pause_.start();
    refresh();
}

void MacrosPage::show(const MacrosData &data) {
    data_ = data;
    if (screen_ == nullptr) return;
    // Deleted on the PC, or here
    if (editor_ != nullptr && editor_->draft().id != 0 && data_.find(editor_->draft().id) == nullptr) {
        close_editor();
        return;
    }
    refresh();
}

// Creates what is missing and shows the data
void MacrosPage::refresh() {
    if (editor_ != nullptr) {
        editor_->show(data_);
        return;
    }
    if (bar_ == nullptr) {
        bar_ = std::make_unique<MacrosBar>();
        bar_->create(screen_, view_, place_, {on_bar, this});
    }
    if (view_ == MacrosView::Keys && keys_ == nullptr) {
        keys_ = std::make_unique<MacroKeys>();
        keys_->create(screen_, {on_place, this});
    }
    if (view_ != MacrosView::Keys && list_ == nullptr) {
        list_ = std::make_unique<MacroList>();
        list_->create(screen_, view_ == MacrosView::Choose, {on_list, this});
    }
    bar_->show(view_, data_);
    if (keys_ != nullptr) keys_->show(data_);
    if (list_ != nullptr) {
        const MacroItem *there = view_ == MacrosView::Choose ? data_.on_place(place_) : nullptr;
        list_->show(data_, there != nullptr ? there->id : 0, page_);
    }
}

template <typename Page>
void MacrosPage::show_head(Page *page) {
    if (page == nullptr) return;
    page->show_mark(mark_);
    page->show_message(message_);
}

void MacrosPage::show_mark(StateMark mark) {
    mark_ = mark;
    show_head(editor_.get());
    show_head(question_.get());
}

void MacrosPage::show_message(const char *message) {
    std::snprintf(message_, sizeof message_, "%s", message);
    show_head(editor_.get());
    show_head(question_.get());
}

void MacrosPage::edit(const MacroDraft &draft) {
    bar_.reset();
    list_.reset();
    keys_.reset();
    editor_ = std::make_unique<MacroEditor>();
    editor_->create(screen_, draft, {on_editor, this});
    show_head(editor_.get());
    pause_.start();
    refresh();
}

void MacrosPage::close_editor() {
    question_.reset();
    editor_.reset();
    pause_.start();
    refresh();
}

void MacrosPage::ask_to_delete() {
    const MacroItem *macro = data_.find(editor_->draft().id);
    if (macro == nullptr) return;
    char title[64], note[48] = "";
    std::snprintf(title, sizeof title, "Delete macro \"%s\"?", quoted_name(macro->name).text);
    if (macro->place != 0) std::snprintf(note, sizeof note, "%s will then be empty", place_name(macro->place));
    question_ = std::make_unique<Question>();
    question_->create(screen_, {.title = title, .note = note, .yes = "DELETE"}, {on_yes, this}, {on_no, this});
    show_head(question_.get());
}

void MacrosPage::save() {
    const MacroDraft draft = editor_->draft();  // The editor goes away first
    const uint8_t id = draft.id != 0 ? draft.id : data_.free_id;
    if (id == 0) return;  // The PC took the last number: the texts stay
    const bool new_texts = editor_->has_new_texts(), moved = editor_->is_moved();
    if (view_ == MacrosView::Choose) view_ = MacrosView::Keys;
    close_editor();
    if (new_texts) actions_.save({id, draft.name, draft.command});  // Before the move: that needs the macro
    if (moved) actions_.move(id, draft.place);
}

void MacrosPage::on_bar(void *context, MacrosBar::Press press) {
    MacrosPage &page = *static_cast<MacrosPage *>(context);
    if (page.pause_.active()) return;
    switch (press) {
        case MacrosBar::Press::New: {
            MacroDraft draft;
            draft.place = static_cast<uint8_t>(page.place_);
            page.edit(draft);
            break;
        }
        case MacrosBar::Press::Refresh: page.actions_.refresh(); break;
        case MacrosBar::Press::Keys:
        case MacrosBar::Press::Cancel: page.change_view(MacrosView::Keys); break;
        case MacrosBar::Press::All: page.change_view(MacrosView::All); break;
        case MacrosBar::Press::Refused: page.actions_.refused(); break;
    }
}

void MacrosPage::on_place(void *context, int place) {
    MacrosPage &page = *static_cast<MacrosPage *>(context);
    if (!page.pause_.active()) page.change_view(MacrosView::Choose, place);
}

void MacrosPage::on_list(void *context, MacroList::Press press, int number) {
    MacrosPage &page = *static_cast<MacrosPage *>(context);
    if (page.pause_.active()) return;
    const auto id = static_cast<uint8_t>(number);
    switch (press) {
        case MacroList::Press::Page:
            page.page_ = number;
            page.refresh();
            break;
        case MacroList::Press::Edit: {
            const MacroItem *macro = page.data_.find(id);
            if (macro != nullptr) page.edit(draft_of(*macro));
            break;
        }
        case MacroList::Press::Refused: page.actions_.refused(); break;
        case MacroList::Press::NoMacro: {
            page.change_view(MacrosView::Keys);
            if (id != 0) page.actions_.move(id, 0);
            break;
        }
        case MacroList::Press::Macro: {
            const MacroItem *macro = page.data_.find(id);
            if (macro == nullptr) break;
            if (page.view_ == MacrosView::All) {
                page.edit(draft_of(*macro));
            } else if (!page.data_.link) {
                page.actions_.refused();
            } else {
                const int place = page.place_;
                const bool there = page.data_.places[place - 1] == id;
                page.change_view(MacrosView::Keys);
                if (!there) page.actions_.move(id, place);
            }
            break;
        }
    }
}

void MacrosPage::on_editor(void *context, MacroEditor::Press press) {
    MacrosPage &page = *static_cast<MacrosPage *>(context);
    if (page.pause_.active()) return;
    switch (press) {
        case MacroEditor::Press::Save: page.save(); break;
        case MacroEditor::Press::Cancel: page.close_editor(); break;
        case MacroEditor::Press::Delete: page.ask_to_delete(); break;
        case MacroEditor::Press::Refused: page.actions_.refused(); break;
    }
}

void MacrosPage::on_yes(void *context) {
    MacrosPage &page = *static_cast<MacrosPage *>(context);
    if (!page.data_.link) {
        page.actions_.refused();
        return;
    }
    const uint8_t id = page.editor_->draft().id;
    page.close_editor();
    page.actions_.erase(id);
}

void MacrosPage::on_no(void *context) {
    MacrosPage &page = *static_cast<MacrosPage *>(context);
    page.question_.reset();
    page.pause_.start();
}

}  // namespace ui
