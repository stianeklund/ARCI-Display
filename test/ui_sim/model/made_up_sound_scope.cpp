#include "made_up_sound_scope.h"

MadeUpSoundScope scope;

namespace sound_scope {

bool open(const Places &places) {
    scope.opens++;
    scope.places = places;
    scope.open = scope.has_memory;
    scope.drawing_spectrum = scope.drawing_wave = false;
    return scope.open;
}

void tick(const Look &look) {
    scope.ticks++;
    if (!scope.open) scope.ticks_not_open++;
    scope.look = look;
    scope.drawing_spectrum = scope.places.spectrum.width > 0;
    scope.drawing_wave = look.wave && scope.places.wave.width > 0;
    if (look.wave != scope.drawing_wave || (!scope.drawing_spectrum && !scope.drawing_wave)) scope.ticks_for_nothing++;
    if (scope.drew == nullptr) return;
    if (scope.drawing_spectrum) scope.drew(scope.places.spectrum);
    if (scope.drawing_wave) scope.drew(scope.places.wave);
}

void pause() {
    scope.pauses++;
    scope.drawing_spectrum = scope.drawing_wave = false;
}

void close() {
    scope.closes++;
    scope.open = scope.drawing_spectrum = scope.drawing_wave = false;
}

}  // namespace sound_scope
