#include "filter_commands.h"

#include <cstdio>

namespace radio {

FilterMessage set_command(FilterCommand command, int value) {
    const auto format = [command] {
        switch (command) {
            case FilterCommand::SH: return "SH%02d;";
            case FilterCommand::SL: return "SL%02d;";
            case FilterCommand::FW: return "FW%04d;";
            case FilterCommand::IS: return "IS %04d;";  // The space belongs to the command
            case FilterCommand::BP: break;
        }
        return "BP%03d;";
    }();
    FilterMessage message = {};
    std::snprintf(message.data(), message.size(), format, value);
    return message;
}

const char *question(FilterCommand command) {
    switch (command) {
        case FilterCommand::SH: return "SH;";
        case FilterCommand::SL: return "SL;";
        case FilterCommand::FW: return "FW;";
        case FilterCommand::IS: return "IS;";
        case FilterCommand::BP: break;
    }
    return "BP;";
}

}  // namespace radio
