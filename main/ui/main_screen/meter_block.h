// The three rows of meters: S on receive, or power on transmit, then ALC (with COMP beside it) and SWR.
#pragma once

#include "main_screen/meter_scale.h"
#include "widgets/segment_meter.h"

namespace ui {

class MeterBlock {
public:
    enum class Mode : uint8_t { NoLink, Receive, Transmit, TransmitWithProcessor };
    // Fractions of each bar, on the scale printed beside it. A peak of 0 is not shown
    struct Values {
        float signal = 0, signal_peak = 0;
        float power = 0, power_peak = 0;
        float alc = 0, compression = 0, swr = 0;
        bool high_swr = false;
    };

    void create(lv_obj_t *parent);
    void set(Mode mode, const Values &values);
    void set_meters(const Values &values);

private:
    SegmentMeter signal_, power_, alc_, short_alc_, compression_, swr_;
    MeterScale signal_scale_, power_scale_, swr_scale_;
    Mode mode_ = Mode::NoLink;
    bool has_mode_ = false;
};

}  // namespace ui
