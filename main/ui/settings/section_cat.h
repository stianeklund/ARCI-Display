// Settings > CAT & transverter
#pragma once

#include <array>
#include <optional>

#include "settings/radio_access.h"

namespace ui {

enum class CatRow : uint8_t { RadioLink, AutoInformation, Polling, ArciUpdates, Transverter };

// The options of CatRow::AutoInformation: AI0, AI2 and AI4
enum class AutoInformation : uint8_t { Off, On, OnWithBackup };

// The options of CatRow::Transverter. One choice for two settings, because only one of the two may add the offset
enum class TransverterFrequency : uint8_t {
    Off,
    AddedByDisplay,
    AddedByArci,  // So the PC gets it too
};

struct CatValues {
    std::optional<AutoInformation> auto_information;  // Empty: not known yet
    bool polling = false;
    std::optional<bool> arci_updates;
    std::optional<TransverterFrequency> transverter;
    RadioAccess radio = {};
};

std::span<const RowSpec> cat_specs();
std::array<RowValue, 5> cat_rows(const CatValues &values);

}  // namespace ui
