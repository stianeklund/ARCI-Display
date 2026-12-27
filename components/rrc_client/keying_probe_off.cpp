#include "keying_probe.h"

namespace rrc {

esp_err_t KeyingProbe::start() { return ESP_OK; }
void KeyingProbe::contact_closed(uint32_t) {}
void KeyingProbe::engine_ticked(const TickSchedule::Due &) {}
void KeyingProbe::engine_rested() {}
void KeyingProbe::element_started(uint32_t, int64_t) {}
void KeyingProbe::speaker_block(int64_t, const board_audio::Block &) {}
void KeyingProbe::mic_block(int64_t, const board_audio::Block &) {}
void KeyingProbe::report(const ClientStatus &) {}

}  // namespace rrc
