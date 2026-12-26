// What ARCI answers when it is asked for its macros, see MXCommandHandler.cpp there. It tells a change only to the port
// that made it, so the display hears nothing of a macro that is changed at a PC until it asks.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>

#include "radio/macro_store.h"

// question: MXA; or MXR01;
inline std::string arci_macro_answer(const radio::MacroStore &macros, const std::string &question) {
    char text[128];
    if (question == "MXA;") {
        std::string places = "MXA";
        for (int place = 1; place <= radio::kKeyPlaceCount; place++) {
            const radio::Macro *macro = macros.on_place(place);
            std::snprintf(text, sizeof text, place > 1 ? ",%02d" : "%02d", macro != nullptr ? macro->id : 0);
            places += text;
        }
        return places + ";";
    }
    const int id = std::atoi(question.c_str() + 3);
    const radio::Macro *macro = macros.find(static_cast<uint8_t>(id));
    std::snprintf(text, sizeof text, "MXR%02d,%s,%s;", id, macro != nullptr ? macro->name : "", macro != nullptr ? macro->command : "");
    return text;
}
