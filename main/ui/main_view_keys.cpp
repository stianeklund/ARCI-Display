#include "main_view_keys.h"

radio::Touch touch_of(ui::FunctionKey key) {
    using ui::FunctionKey;
    using radio::Touch;
    switch (key) {
        case FunctionKey::Vox: return Touch::Vox;
        case FunctionKey::Xvtr: return Touch::Xvtr;
        case FunctionKey::Tuner: return Touch::Tuner;
        case FunctionKey::Proc: return Touch::Processor;
        case FunctionKey::Preamp: return Touch::Preamp;
        case FunctionKey::Attenuator: return Touch::Attenuator;
        case FunctionKey::Notch: return Touch::Notch;
        case FunctionKey::NoiseReduction: return Touch::NoiseReduction;
        case FunctionKey::NoiseBlanker: break;
    }
    return Touch::NoiseBlanker;
}

radio::Touch touch_of(ui::BottomKey key) {
    using ui::BottomKey;
    using radio::Touch;
    switch (key) {
        case BottomKey::Mode: return Touch::Mode;
        case BottomKey::Data: return Touch::Data;
        case BottomKey::Band: return Touch::Band;
        case BottomKey::Agc: return Touch::Agc;
        case BottomKey::Split: return Touch::Split;
        case BottomKey::Rit: return Touch::Rit;
        case BottomKey::Antenna: return Touch::Antenna;
        case BottomKey::Xit: break;
    }
    return Touch::Xit;
}
