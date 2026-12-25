// The notch in one number: the two digits of NT. The subjects, the rules and the strip count in the same way.
#pragma once

typedef enum {
    NOTCH_OFF = 0,
    NOTCH_AUTO = 1,
    NOTCH_MANUAL_NORMAL = 2,
    NOTCH_MANUAL_WIDE = 3
} notch_mode_t;

static inline bool is_manual_notch(int notch) { return notch == NOTCH_MANUAL_NORMAL || notch == NOTCH_MANUAL_WIDE; }
