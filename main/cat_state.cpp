#include "cat_state.hpp"

/**
 * @brief Singleton accessor for RadioState
 *
 * Uses static local variable for thread-safe initialization (C++11 magic statics).
 * The RadioState is allocated in internal SRAM for fast atomic access.
 */
RadioState& radio_state() {
    static RadioState state;
    return state;
}

// === C-compatible getter implementations ===

bool radio_get_transverter_enabled(void) {
    return radio_state().transverter_enabled.load(std::memory_order_acquire);
}

bool radio_get_xvtr_offset_mix_enabled(void) {
    return radio_state().xvtr_offset_mix_enabled.load(std::memory_order_acquire);
}

// === C-compatible setter implementations ===

void radio_set_transverter_enabled(bool enabled) {
    radio_state().transverter_enabled.store(enabled, std::memory_order_release);
}

void radio_set_xvtr_offset_mix_enabled(bool enabled) {
    radio_state().xvtr_offset_mix_enabled.store(enabled, std::memory_order_release);
}
