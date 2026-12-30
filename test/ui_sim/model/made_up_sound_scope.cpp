#include "made_up_sound_scope.h"

MadeUpSoundScope scope;

namespace sound_scope {

bool open(const Area &area) {
    scope.opens++;
    scope.area = area;
    scope.open = scope.has_memory;
    scope.drawing = false;
    return scope.open;
}

void tick(const Look &look) {
    scope.ticks++;
    if (!scope.open) scope.ticks_not_open++;
    scope.drawing = true;
    scope.look = look;
}

void pause() {
    scope.pauses++;
    scope.drawing = false;
}

void close() {
    scope.closes++;
    scope.open = scope.drawing = false;
}

}  // namespace sound_scope
