#pragma once

#include "LooperEngine.h"
#include "NicheLooperIds.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"

#include <atomic>
#include <cstdint>
#include <vector>

namespace nichelooper {

class NicheLooperPlugin final : public Steinberg::Vst::SingleComponentEffect {
public:
    NicheLooperPlugin();
    ~NicheLooperPlugin() override = default;

    static Steinberg::FUnknown* createInstance(void* /*context*/) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new NicheLooperPlugin());
    }

    // IPluginBase
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API terminate() SMTG_OVERRIDE;

    // IAudioProcessor
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(
        Steinberg::int32 symbolicSampleSize) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setupProcessing(
        Steinberg::Vst::ProcessSetup& setup) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API process(
        Steinberg::Vst::ProcessData& data) SMTG_OVERRIDE;
    Steinberg::uint32 PLUGIN_API getTailSamples() SMTG_OVERRIDE {
        return Steinberg::Vst::kInfiniteTail;
    }

    // IComponent state
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) SMTG_OVERRIDE;

    // IEditController
    Steinberg::tresult PLUGIN_API setParamNormalized(
        Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) SMTG_OVERRIDE;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) SMTG_OVERRIDE;

    // Direct accessors for the plugin editor view
    LooperEngine& looper() { return mLooper; }
    const LooperEngine& looper() const { return mLooper; }
    float inPeak() const { return mInPeak.load(std::memory_order_relaxed); }
    float outPeak() const { return mOutPeak.load(std::memory_order_relaxed); }
    int32_t effectiveBpm() const { return mEffectiveBpm.load(std::memory_order_relaxed); }
    double getParamNorm(Steinberg::Vst::ParamID id) const;
    void setParamFromUi(Steinberg::Vst::ParamID id, double norm);
    void triggerCommandFromUi(LooperCommand cmd);

private:
    void applyParamToAtomics(Steinberg::Vst::ParamID tag, double norm);

    LooperEngine mLooper;
    std::vector<float> mMonoIn;
    std::vector<float> mMonoOut;

    std::atomic<float> mLoopGain{1.0f};
    std::atomic<bool> mDryThru{true};
    std::atomic<bool> mLoopMute{false};
    std::atomic<int32_t> mAutoLoopBars{4};
    std::atomic<bool> mHostSync{true};
    std::atomic<int32_t> mManualBpm{120};
    std::atomic<int32_t> mEffectiveBpm{120};
    std::atomic<int32_t> mTimeSig{0};
    std::atomic<int32_t> mGroove{0};
    std::atomic<bool> mMetronome{false};
    std::atomic<bool> mDrums{false};
    std::atomic<bool> mDrumsMute{false};
    std::atomic<float> mRhythmVol{0.7f};
    std::atomic<bool> mCountIn{true};
    std::atomic<int32_t> mCountInBars{1};

    std::atomic<float> mInPeak{0.0f};
    std::atomic<float> mOutPeak{0.0f};

    bool mPrevRecTrig = false;
    bool mPrevOverdubTrig = false;
    bool mPrevPlayStopTrig = false;
    bool mPrevClearTrig = false;
};

} // namespace nichelooper
