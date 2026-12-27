#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace nichelooper {

// Unique VST3 Processor/SingleComponentEffect Class ID:
// 4E494348454C4F4F5045525653543331 ("NICHELOOPERVST31")
static const Steinberg::FUID kNicheLooperProcessorUID(
    0x4E494348, 0x454C4F4F, 0x50455256, 0x53543331);

enum ParamIds : Steinberg::Vst::ParamID {
    kParamLoopGain = 100,
    kParamDryThru = 101,
    kParamLoopMute = 102,
    kParamAutoLoopBars = 103,
    kParamHostSync = 104,
    kParamBpm = 105,
    kParamTimeSig = 106,
    kParamGroove = 107,
    kParamMetronome = 108,
    kParamDrums = 109,
    kParamDrumsMute = 110,
    kParamRhythmVol = 111,
    kParamCountIn = 112,
    kParamRecordTrigger = 113,
    kParamOverdubTrigger = 114,
    kParamPlayStopTrigger = 115,
    kParamClearTrigger = 116,
    kParamCountInBars = 117,
};

} // namespace nichelooper
