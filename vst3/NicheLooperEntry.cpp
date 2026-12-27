#include "NicheLooperIds.h"
#include "NicheLooperPlugin.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "public.sdk/source/main/pluginfactory.h"

bool InitModule() {
    return true;
}

bool DeinitModule() {
    return true;
}

BEGIN_FACTORY_DEF(
    "NicheLooper",
    "https://github.com/TheBigSchabowski/NicheLooper",
    "")

DEF_CLASS2(
    INLINE_UID_FROM_FUID(nichelooper::kNicheLooperProcessorUID),
    Steinberg::PClassInfo::kManyInstances,
    kVstAudioEffectClass,
    "NicheLooper",
    0,
    Steinberg::Vst::PlugType::kFx,
    "1.4.0",
    kVstVersionString,
    nichelooper::NicheLooperPlugin::createInstance)

END_FACTORY
