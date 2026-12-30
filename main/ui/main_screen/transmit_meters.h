// ALC, COMP and SWR in the right half of the top panel, beside the large power meter. With the frequency at the top of
// that half they are all short: ALC with COMP above it at the left, SWR at the right of the row below
#pragma once

#include "main_screen/meter_block.h"
#include "main_screen/turned_value.h"

namespace ui {

class TransmitMeters {
public:
    enum class Mode : uint8_t {
        Hidden,
        Alc,                // ALC above SWR
        AlcAndCompression,  // Both above SWR
        // While a value is turned it has the upper line. The meter that judges it stands below, beside SWR
        BelowValue,
        AlcBelowValue,
        CompressionBelowValue,
        SwrOnly,  // Something else has the place of ALC. Only with the frequency at the top
    };
    static Mode beside(TurnedValue::Judge judge);

    void create(lv_obj_t *parent, bool below_frequency = false);
    void set(Mode mode, const MeterBlock::Values &values);

private:
    SegmentMeter alc_, short_alc_, compression_;
    SegmentMeter lower_alc_, lower_compression_;
    SegmentMeter swr_, short_swr_;
    MeterScale swr_scale_, short_swr_scale_;
    bool below_frequency_ = false;
};

}  // namespace ui
