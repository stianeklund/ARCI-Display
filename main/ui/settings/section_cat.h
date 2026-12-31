// Settings > CAT & system
#pragma once

#include <array>
#include <optional>

#include "settings/radio_access.h"

namespace ui {

enum class CatRow : uint8_t { RadioLink, AutoInformation, Polling, ArciUpdates, Transverter, Restart };

// The options of CatRow::AutoInformation: AI0, AI2 and AI4
enum class AutoInformation : uint8_t { Off, On, OnWithBackup };

// The options of CatRow::Transverter. One choice for two settings, because only one of the two may add the offset
enum class TransverterOffset : uint8_t {
    Off,
    AddedByDisplay,
    AddedByArci,  // So the PC gets it too
};

struct CatValues {
    std::optional<AutoInformation> auto_information;  // Empty: not known yet
    bool polling = false;
    std::optional<bool> arci_updates;
    std::optional<TransverterOffset> transverter;
    RadioAccess radio = {};
};

inline constexpr size_t kCatRows = static_cast<size_t>(CatRow::Restart) + 1;

PageSpec cat_page();
std::array<RowValue, kCatRows> cat_rows(const CatValues &values);

}  // namespace ui
