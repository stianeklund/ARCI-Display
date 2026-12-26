#pragma once
/**
 * @file cat_state.hpp
 * @brief Consolidated radio state with thread-safe atomic access
 *
 * This module provides a centralized RadioState structure that consolidates
 * previously scattered global variables from cat_parser.cpp. All fields use
 * std::atomic for lock-free thread-safe access between the CAT parser task
 * (Core 0) and LVGL task (Core 1).
 */

#include <cstdint>
#include <atomic>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Consolidated radio state with atomic fields for thread safety
 *
 * ESP32-S3 natively supports atomic operations on 32-bit values.
 * Using std::atomic provides lock-free access without mutex overhead.
 */
struct RadioState {
    // === Transverter ===
    std::atomic<bool> transverter_enabled{false};      // UIXD: ARCI adds the offset to the frequencies it sends
    std::atomic<bool> xvtr_offset_mix_enabled{false};  // Setting: the display adds the offset itself

    // === Display communication control ===
    std::atomic<bool> display_communication_enabled{true}; // UIDE command: enable/disable display comms
};

/**
 * @brief Get the singleton RadioState instance
 * @return Reference to the global RadioState
 */
RadioState& radio_state();

// === C-compatible getter functions ===
// These maintain API compatibility with existing code

bool radio_get_transverter_enabled(void);
bool radio_get_xvtr_offset_mix_enabled(void);

// === C-compatible setter functions ===
void radio_set_transverter_enabled(bool enabled);
void radio_set_xvtr_offset_mix_enabled(bool enabled);

#ifdef __cplusplus
}
#endif
