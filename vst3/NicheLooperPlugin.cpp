#include "NicheLooperPlugin.h"

#include "DrumSamplesData.h"
#include "NicheLooperView.h"
#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <cmath>

namespace nichelooper {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr int32_t kMaxLoopSeconds = 240;
constexpr uint32_t kStateMagic = 0x54534C4Eu; // "NLST"
constexpr int32_t kStateVersion = 2;

constexpr ParamID kSavedParamIds[] = {
    kParamLoopGain,
    kParamDryThru,
    kParamLoopMute,
    kParamAutoLoopBars,
    kParamHostSync,
    kParamBpm,
    kParamTimeSig,
    kParamGroove,
    kParamMetronome,
    kParamDrums,
    kParamDrumsMute,
    kParamRhythmVol,
    kParamCountIn,
    kParamCountInBars,
};

int32_t denormInt(double norm, int32_t minVal, int32_t maxVal) {
    const double clamped = std::clamp(norm, 0.0, 1.0);
    return static_cast<int32_t>(std::lround(minVal + clamped * (maxVal - minVal)));
}

} // namespace

NicheLooperPlugin::NicheLooperPlugin() {
    processContextRequirements.needTempo();
}

tresult PLUGIN_API NicheLooperPlugin::initialize(FUnknown* context) {
    tresult res = SingleComponentEffect::initialize(context);
    if (res != kResultOk) {
        return res;
    }

    addAudioInput(STR16("Audio In"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Audio Out"), SpeakerArr::kStereo);

    parameters.addParameter(
        new RangeParameter(STR16("Loop Gain"), kParamLoopGain, STR16(""), 0.0, 1.0, 1.0));
    parameters.addParameter(
        new RangeParameter(STR16("Dry Thru"), kParamDryThru, STR16(""), 0.0, 1.0, 1.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Loop Mute"), kParamLoopMute, STR16(""), 0.0, 1.0, 0.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Takte"), kParamAutoLoopBars, STR16(""), 0.0,
                           static_cast<double>(LooperEngine::kMaxBars), 4.0,
                           LooperEngine::kMaxBars));
    parameters.addParameter(
        new RangeParameter(STR16("Host Sync"), kParamHostSync, STR16(""), 0.0, 1.0, 1.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("BPM"), kParamBpm, STR16("BPM"),
                           static_cast<double>(RhythmSection::kMinBpm),
                           static_cast<double>(RhythmSection::kMaxBpm), 120.0,
                           RhythmSection::kMaxBpm - RhythmSection::kMinBpm));
    parameters.addParameter(
        new RangeParameter(STR16("Taktart"), kParamTimeSig, STR16(""), 0.0,
                           static_cast<double>(RhythmSection::kNumTimeSignatures - 1), 0.0,
                           RhythmSection::kNumTimeSignatures - 1));
    parameters.addParameter(
        new RangeParameter(STR16("Groove"), kParamGroove, STR16(""), 0.0,
                           static_cast<double>(RhythmSection::kNumGrooves - 1), 0.0,
                           RhythmSection::kNumGrooves - 1));
    parameters.addParameter(
        new RangeParameter(STR16("Metronome"), kParamMetronome, STR16(""), 0.0, 1.0, 0.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Drums"), kParamDrums, STR16(""), 0.0, 1.0, 0.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Drums Mute"), kParamDrumsMute, STR16(""), 0.0, 1.0, 0.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Rhythm Vol"), kParamRhythmVol, STR16(""), 0.0, 1.0, 0.7));
    parameters.addParameter(
        new RangeParameter(STR16("Count-In"), kParamCountIn, STR16(""), 0.0, 1.0, 1.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Count-In Takte"), kParamCountInBars, STR16(""),
                           static_cast<double>(LooperEngine::kMinCountInBars),
                           static_cast<double>(LooperEngine::kMaxCountInBars), 1.0,
                           LooperEngine::kMaxCountInBars - LooperEngine::kMinCountInBars));
    parameters.addParameter(
        new RangeParameter(STR16("Record"), kParamRecordTrigger, STR16(""), 0.0, 1.0, 0.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Overdub"), kParamOverdubTrigger, STR16(""), 0.0, 1.0, 0.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Play/Stop"), kParamPlayStopTrigger, STR16(""), 0.0, 1.0, 0.0, 1));
    parameters.addParameter(
        new RangeParameter(STR16("Clear"), kParamClearTrigger, STR16(""), 0.0, 1.0, 0.0, 1));

    // Stage embedded real drum one-shots (48 kHz mono float32).
    std::vector<float> kick(drums::kDrumKick, drums::kDrumKick + drums::kDrumKickCount);
    std::vector<float> snare(drums::kDrumSnare, drums::kDrumSnare + drums::kDrumSnareCount);
    std::vector<float> hat(drums::kDrumHat, drums::kDrumHat + drums::kDrumHatCount);
    mLooper.rhythm().setDrumSamples(std::move(kick), std::move(snare), std::move(hat),
                                    drums::kDrumSampleRate);

    mLooper.prepare(48000, kMaxLoopSeconds, false);
    mMonoIn.assign(4096, 0.0f);
    mMonoOut.assign(4096, 0.0f);

    for (ParamID id : kSavedParamIds) {
        if (Parameter* p = parameters.getParameter(id)) {
            applyParamToAtomics(id, p->getNormalized());
        }
    }
    return kResultOk;
}

tresult PLUGIN_API NicheLooperPlugin::terminate() {
    return SingleComponentEffect::terminate();
}

tresult PLUGIN_API NicheLooperPlugin::setBusArrangements(SpeakerArrangement* inputs, int32 numIns,
                                                         SpeakerArrangement* outputs,
                                                         int32 numOuts) {
    if (numIns != 1 || numOuts != 1 || inputs == nullptr || outputs == nullptr) {
        return kResultFalse;
    }
    const SpeakerArrangement inArr = inputs[0];
    const SpeakerArrangement outArr = outputs[0];
    const bool validPair =
        (inArr == SpeakerArr::kMono && outArr == SpeakerArr::kMono) ||
        (inArr == SpeakerArr::kMono && outArr == SpeakerArr::kStereo) ||
        (inArr == SpeakerArr::kStereo && outArr == SpeakerArr::kStereo);
    if (!validPair) {
        return kResultFalse;
    }
    return SingleComponentEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API NicheLooperPlugin::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API NicheLooperPlugin::setupProcessing(ProcessSetup& setup) {
    tresult res = SingleComponentEffect::setupProcessing(setup);
    if (res != kResultOk) {
        return res;
    }
    const int32_t sr = std::max(8000, static_cast<int32_t>(std::lround(setup.sampleRate)));
    mLooper.prepare(sr, kMaxLoopSeconds, false);
    const size_t blockCap = static_cast<size_t>(std::max<int32>(setup.maxSamplesPerBlock, 4096));
    mMonoIn.assign(blockCap, 0.0f);
    mMonoOut.assign(blockCap, 0.0f);
    mPrevRecTrig = false;
    mPrevOverdubTrig = false;
    mPrevPlayStopTrig = false;
    mPrevClearTrig = false;
    return kResultOk;
}

void NicheLooperPlugin::applyParamToAtomics(ParamID tag, double norm) {
    const double v = std::clamp(norm, 0.0, 1.0);
    switch (tag) {
        case kParamLoopGain:
            mLoopGain.store(static_cast<float>(v), std::memory_order_relaxed);
            break;
        case kParamDryThru:
            mDryThru.store(v >= 0.5, std::memory_order_relaxed);
            break;
        case kParamLoopMute:
            mLoopMute.store(v >= 0.5, std::memory_order_relaxed);
            break;
        case kParamAutoLoopBars:
            mAutoLoopBars.store(denormInt(v, 0, LooperEngine::kMaxBars), std::memory_order_relaxed);
            break;
        case kParamHostSync:
            mHostSync.store(v >= 0.5, std::memory_order_relaxed);
            break;
        case kParamBpm:
            mManualBpm.store(denormInt(v, RhythmSection::kMinBpm, RhythmSection::kMaxBpm),
                             std::memory_order_relaxed);
            break;
        case kParamTimeSig:
            mTimeSig.store(denormInt(v, 0, RhythmSection::kNumTimeSignatures - 1),
                           std::memory_order_relaxed);
            break;
        case kParamGroove:
            mGroove.store(denormInt(v, 0, RhythmSection::kNumGrooves - 1),
                          std::memory_order_relaxed);
            break;
        case kParamMetronome:
            mMetronome.store(v >= 0.5, std::memory_order_relaxed);
            break;
        case kParamDrums:
            mDrums.store(v >= 0.5, std::memory_order_relaxed);
            break;
        case kParamDrumsMute:
            mDrumsMute.store(v >= 0.5, std::memory_order_relaxed);
            break;
        case kParamRhythmVol:
            mRhythmVol.store(static_cast<float>(v), std::memory_order_relaxed);
            break;
        case kParamCountIn:
            mCountIn.store(v >= 0.5, std::memory_order_relaxed);
            break;
        case kParamCountInBars:
            mCountInBars.store(denormInt(v, LooperEngine::kMinCountInBars,
                                         LooperEngine::kMaxCountInBars),
                               std::memory_order_relaxed);
            break;
        default:
            break;
    }
}

tresult PLUGIN_API NicheLooperPlugin::setParamNormalized(ParamID tag, ParamValue value) {
    tresult res = SingleComponentEffect::setParamNormalized(tag, value);
    applyParamToAtomics(tag, value);
    return res;
}

double NicheLooperPlugin::getParamNorm(ParamID id) const {
    if (Parameter* p = parameters.getParameter(id)) {
        return p->getNormalized();
    }
    return 0.0;
}

void NicheLooperPlugin::setParamFromUi(ParamID id, double norm) {
    const double clamped = std::clamp(norm, 0.0, 1.0);
    setParamNormalized(id, clamped);
    if (componentHandler != nullptr) {
        beginEdit(id);
        performEdit(id, clamped);
        endEdit(id);
    }
}

void NicheLooperPlugin::triggerCommandFromUi(LooperCommand cmd) {
    mLooper.sendCommand(cmd);
}

tresult PLUGIN_API NicheLooperPlugin::process(ProcessData& data) {
    if (data.inputParameterChanges != nullptr) {
        const int32 count = data.inputParameterChanges->getParameterCount();
        for (int32 i = 0; i < count; ++i) {
            IParamValueQueue* queue = data.inputParameterChanges->getParameterData(i);
            if (queue == nullptr) {
                continue;
            }
            const int32 points = queue->getPointCount();
            if (points <= 0) {
                continue;
            }
            int32 sampleOffset = 0;
            ParamValue value = 0.0;
            if (queue->getPoint(points - 1, sampleOffset, value) != kResultOk) {
                continue;
            }
            const ParamID id = queue->getParameterId();
            applyParamToAtomics(id, value);

            if (id == kParamRecordTrigger) {
                const bool hi = value >= 0.5;
                if (hi && !mPrevRecTrig) {
                    mLooper.sendCommand(LooperCommand::Record);
                }
                mPrevRecTrig = hi;
            } else if (id == kParamOverdubTrigger) {
                const bool hi = value >= 0.5;
                if (hi && !mPrevOverdubTrig) {
                    mLooper.sendCommand(LooperCommand::Overdub);
                }
                mPrevOverdubTrig = hi;
            } else if (id == kParamPlayStopTrigger) {
                const bool hi = value >= 0.5;
                if (hi && !mPrevPlayStopTrig) {
                    const LooperState s = mLooper.state();
                    if (s == LooperState::Playing || s == LooperState::Overdubbing ||
                        s == LooperState::Recording || s == LooperState::CountIn) {
                        mLooper.sendCommand(LooperCommand::Stop);
                    } else {
                        mLooper.sendCommand(LooperCommand::Play);
                    }
                }
                mPrevPlayStopTrig = hi;
            } else if (id == kParamClearTrigger) {
                const bool hi = value >= 0.5;
                if (hi && !mPrevClearTrig) {
                    mLooper.sendCommand(LooperCommand::Clear);
                }
                mPrevClearTrig = hi;
            }
        }
    }

    int32_t bpm = mManualBpm.load(std::memory_order_relaxed);
    if (mHostSync.load(std::memory_order_relaxed) && data.processContext != nullptr &&
        (data.processContext->state & ProcessContext::kTempoValid) != 0) {
        bpm = std::clamp(static_cast<int32_t>(std::lround(data.processContext->tempo)),
                         RhythmSection::kMinBpm, RhythmSection::kMaxBpm);
    }
    mEffectiveBpm.store(bpm, std::memory_order_relaxed);

    const float loopGain = mLoopMute.load(std::memory_order_relaxed)
                               ? 0.0f
                               : mLoopGain.load(std::memory_order_relaxed);
    mLooper.setLoopGain(loopGain);
    mLooper.setAutoLoopBars(mAutoLoopBars.load(std::memory_order_relaxed));
    mLooper.setCountInEnabled(mCountIn.load(std::memory_order_relaxed));
    mLooper.setCountInBars(mCountInBars.load(std::memory_order_relaxed));
    mLooper.setPostCloseFoldEnabled(true);

    RhythmSection& r = mLooper.rhythm();
    r.setBpm(bpm);
    r.setTimeSignature(mTimeSig.load(std::memory_order_relaxed));
    r.setGroove(mGroove.load(std::memory_order_relaxed));
    r.setMetronomeEnabled(mMetronome.load(std::memory_order_relaxed));
    r.setDrumsEnabled(mDrums.load(std::memory_order_relaxed));
    r.setDrumsMuted(mDrumsMute.load(std::memory_order_relaxed));
    r.setVolume(mRhythmVol.load(std::memory_order_relaxed));

    const int32 numSamples = data.numSamples;
    if (numSamples <= 0 || data.numOutputs <= 0 || data.outputs == nullptr) {
        return kResultOk;
    }

    AudioBusBuffers& outBus = data.outputs[0];
    if (outBus.numChannels <= 0 || outBus.channelBuffers32 == nullptr) {
        return kResultOk;
    }

    if (static_cast<size_t>(numSamples) > mMonoIn.size()) {
        // Fallback safety guard (setupProcessing allocates >= maxSamplesPerBlock).
        return kResultOk;
    }

    const bool hasIn = data.numInputs > 0 && data.inputs != nullptr &&
                       data.inputs[0].numChannels > 0 &&
                       data.inputs[0].channelBuffers32 != nullptr;
    float blockInPeak = 0.0f;
    if (hasIn) {
        const AudioBusBuffers& inBus = data.inputs[0];
        const int32 inCh = inBus.numChannels;
        const float* ch0 = inBus.channelBuffers32[0];
        const float* ch1 = (inCh >= 2) ? inBus.channelBuffers32[1] : nullptr;
        for (int32 i = 0; i < numSamples; ++i) {
            const float s0 = ch0 != nullptr ? ch0[i] : 0.0f;
            const float mono = (ch1 != nullptr) ? 0.5f * (s0 + ch1[i]) : s0;
            mMonoIn[i] = mono;
            const float a = std::fabs(mono);
            if (a > blockInPeak) {
                blockInPeak = a;
            }
        }
    } else {
        std::fill_n(mMonoIn.begin(), static_cast<size_t>(numSamples), 0.0f);
    }

    mLooper.process(mMonoIn.data(), mMonoOut.data(), numSamples);

    const bool dryThru = mDryThru.load(std::memory_order_relaxed);
    float blockOutPeak = 0.0f;
    for (int32 i = 0; i < numSamples; ++i) {
        const float dry = dryThru ? mMonoIn[i] : 0.0f;
        const float mixed = std::clamp(dry + mMonoOut[i], -1.0f, 1.0f);
        mMonoOut[i] = mixed;
        const float a = std::fabs(mixed);
        if (a > blockOutPeak) {
            blockOutPeak = a;
        }
    }

    for (int32 ch = 0; ch < outBus.numChannels; ++ch) {
        if (outBus.channelBuffers32[ch] != nullptr) {
            std::copy_n(mMonoOut.data(), numSamples, outBus.channelBuffers32[ch]);
        }
    }
    outBus.silenceFlags = 0;

    const float prevIn = mInPeak.load(std::memory_order_relaxed);
    const float prevOut = mOutPeak.load(std::memory_order_relaxed);
    mInPeak.store(std::max(blockInPeak, prevIn * 0.85f), std::memory_order_relaxed);
    mOutPeak.store(std::max(blockOutPeak, prevOut * 0.85f), std::memory_order_relaxed);

    return kResultOk;
}

tresult PLUGIN_API NicheLooperPlugin::getState(IBStream* state) {
    if (state == nullptr) {
        return kInvalidArgument;
    }
    IBStreamer streamer(state, kLittleEndian);
    streamer.writeInt32u(kStateMagic);
    streamer.writeInt32(kStateVersion);

    const int32 paramCount = static_cast<int32>(sizeof(kSavedParamIds) / sizeof(kSavedParamIds[0]));
    streamer.writeInt32(paramCount);
    for (ParamID id : kSavedParamIds) {
        streamer.writeInt32u(id);
        streamer.writeDouble(getParamNorm(id));
    }

    const int32_t arrLen = mLooper.arrangementLength();
    streamer.writeInt32(arrLen);
    for (int32_t i = 0; i < LooperEngine::kMaxArrangementSteps; ++i) {
        streamer.writeInt32u(mLooper.arrangementStepMask(i));
    }
    return kResultOk;
}

tresult PLUGIN_API NicheLooperPlugin::setState(IBStream* state) {
    if (state == nullptr) {
        return kInvalidArgument;
    }
    IBStreamer streamer(state, kLittleEndian);
    uint32 magic = 0;
    int32 version = 0;
    if (!streamer.readInt32u(magic) || magic != kStateMagic ||
        !streamer.readInt32(version) || (version != 1 && version != kStateVersion)) {
        return kResultFalse;
    }

    int32 paramCount = 0;
    if (!streamer.readInt32(paramCount) || paramCount < 0 || paramCount > 64) {
        return kResultFalse;
    }
    for (int32 i = 0; i < paramCount; ++i) {
        uint32 id = 0;
        double val = 0.0;
        if (!streamer.readInt32u(id) || !streamer.readDouble(val)) {
            return kResultFalse;
        }
        setParamNormalized(id, std::clamp(val, 0.0, 1.0));
    }

    int32 arrLen = 0;
    if (streamer.readInt32(arrLen)) {
        uint32_t masks[LooperEngine::kMaxArrangementSteps]{};
        bool ok = true;
        if (version == 1) {
            for (int32_t i = 0; i < LooperEngine::kMaxArrangementSteps; ++i) {
                Steinberg::int8 s = 0;
                if (!streamer.readInt8(s)) {
                    ok = false;
                    break;
                }
                masks[i] = LooperEngine::barBit(static_cast<int32_t>(s));
            }
        } else {
            for (int32_t i = 0; i < LooperEngine::kMaxArrangementSteps; ++i) {
                uint32 m = 0;
                if (!streamer.readInt32u(m)) {
                    ok = false;
                    break;
                }
                masks[i] = static_cast<uint32_t>(m);
            }
        }
        if (ok && mLooper.recordedBars() > 0 && arrLen > 0) {
            mLooper.setArrangementLength(arrLen);
            for (int32_t i = 0; i < std::min<int32_t>(arrLen, LooperEngine::kMaxArrangementSteps);
                 ++i) {
                mLooper.setArrangementStepMask(i, masks[i]);
            }
        }
    }
    return kResultOk;
}

IPlugView* PLUGIN_API NicheLooperPlugin::createView(FIDString name) {
    if (FIDStringsEqual(name, ViewType::kEditor)) {
        return new NicheLooperView(this);
    }
    return nullptr;
}

} // namespace nichelooper
