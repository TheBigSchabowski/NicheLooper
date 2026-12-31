#include "MacAudioEngine.h"

#include <CoreAudio/CoreAudio.h>
#include <mach/mach_time.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
// Duplex period: 256 frames @ 48 kHz ≈ 5.3 ms per direction — low enough for
// live monitoring, high enough to stay glitch-free across the duplex ring
// buffer even when capture and playback sit on different devices.
constexpr int32_t kPeriodFrames = 256;
constexpr int32_t kMaxBlockFrames = 8192;
// Capture only, there is no second device to keep in step.
constexpr int32_t kRoutingPeriodFrames = 128;
constexpr const char* kPhonesName = "Handy-Lautsprecher (WLAN)";

double hostSeconds() {
    static const double scale = [] {
        mach_timebase_info_data_t info;
        mach_timebase_info(&info);
        return 1e-9 * info.numer / info.denom;
    }();
    return static_cast<double>(mach_absolute_time()) * scale;
}

UInt32 inputProperty(AudioObjectID object, AudioObjectPropertySelector selector) {
    const AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeInput, 0};
    UInt32 value = 0, size = sizeof value;
    return AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value) == noErr ? value : 0;
}
}  // namespace

bool MacAudioEngine::ensureContextLocked() {
    if (mContextReady) {
        return true;
    }
    ma_context_config config = ma_context_config_init();
    if (ma_context_init(nullptr, 0, &config, &mContext) != MA_SUCCESS) {
        std::fprintf(stderr, "NicheLooper: failed to init audio context\n");
        return false;
    }
    mContextReady = true;
    return true;
}

bool MacAudioEngine::refreshDevices() {
    std::lock_guard<std::mutex> lock(mLock);
    if (!ensureContextLocked()) {
        return false;
    }

    ma_device_info* playbackInfos = nullptr;
    ma_uint32 playbackCount = 0;
    ma_device_info* captureInfos = nullptr;
    ma_uint32 captureCount = 0;
    if (ma_context_get_devices(&mContext, &playbackInfos, &playbackCount,
                               &captureInfos, &captureCount) != MA_SUCCESS) {
        return false;
    }

    mInputIds.clear();
    mInputNames.clear();
    mDefaultInput = -1;
    for (ma_uint32 i = 0; i < captureCount; ++i) {
        mInputIds.push_back(captureInfos[i].id);
        mInputNames.emplace_back(captureInfos[i].name);
        if (captureInfos[i].isDefault) {
            mDefaultInput = static_cast<int32_t>(i);
        }
    }

    mOutputIds.clear();
    mOutputNames.clear();
    mDefaultOutput = -1;
    for (ma_uint32 i = 0; i < playbackCount; ++i) {
        mOutputIds.push_back(playbackInfos[i].id);
        mOutputNames.emplace_back(playbackInfos[i].name);
        if (playbackInfos[i].isDefault) {
            mDefaultOutput = static_cast<int32_t>(i);
        }
    }
    mOutputNames.emplace_back(kPhonesName);  // no id: start() tells it by the index

    bool playing = mUsePhones;
    bool lost = false;
    for (Speaker& speaker : mSpeakers) {
        const bool gone = speaker.output->lost();
        lost = lost || gone;
        playing = playing || !gone;
    }
    mLostOutput.store(lost, std::memory_order_relaxed);
    if (!mSpeakers.empty() && !playing) {
        mDisconnected.store(true, std::memory_order_relaxed);
    }
    return true;
}

std::vector<std::string> MacAudioEngine::inputDeviceNames() {
    std::lock_guard<std::mutex> lock(mLock);
    return mInputNames;
}

std::vector<std::string> MacAudioEngine::outputDeviceNames() {
    std::lock_guard<std::mutex> lock(mLock);
    return mOutputNames;
}

int32_t MacAudioEngine::defaultInputIndex() {
    std::lock_guard<std::mutex> lock(mLock);
    return mDefaultInput;
}

int32_t MacAudioEngine::defaultOutputIndex() {
    std::lock_guard<std::mutex> lock(mLock);
    return mDefaultOutput;
}

bool MacAudioEngine::start(int32_t inputIndex, const std::vector<int32_t>& outputs, bool keepLoop) {
    std::lock_guard<std::mutex> lock(mLock);
    stopLocked();
    mDisconnected.store(false, std::memory_order_relaxed);
    mLostOutput.store(false, std::memory_order_relaxed);

    if (!ensureContextLocked()) {
        return false;
    }
    keepLoop = keepLoop && mSampleRate > 0;

    ma_device_id* inputId = nullptr;
    if (inputIndex >= 0 && inputIndex < static_cast<int32_t>(mInputIds.size())) {
        inputId = &mInputIds[static_cast<size_t>(inputIndex)];
    }
    const auto phonesIndex = static_cast<int32_t>(mOutputIds.size());
    const auto isPhones = [&](int32_t index) { return index == phonesIndex; };
    mUsePhones = std::any_of(outputs.begin(), outputs.end(), isPhones);
    mRouting = mUsePhones || outputs.size() > 1;
    ma_device_id* outputId = nullptr;
    if (!mRouting && !outputs.empty() && outputs[0] >= 0 && outputs[0] < phonesIndex) {
        outputId = &mOutputIds[static_cast<size_t>(outputs[0])];
    }

    ma_device_config config = ma_device_config_init(mRouting ? ma_device_type_capture : ma_device_type_duplex);
    // 0 = native rate (of the playback device with duplex). A kept loop keeps its rate.
    config.sampleRate = keepLoop ? static_cast<ma_uint32>(mSampleRate) : 0;
    config.periodSizeInFrames = mRouting ? kRoutingPeriodFrames : kPeriodFrames;
    config.performanceProfile = ma_performance_profile_low_latency;
    config.capture.pDeviceID = inputId;
    config.capture.format = ma_format_f32;
    config.capture.channels = 0;  // native channel count
    config.capture.shareMode = ma_share_mode_shared;
    config.playback.pDeviceID = outputId;
    config.playback.format = ma_format_f32;
    config.playback.channels = 0;
    config.playback.shareMode = ma_share_mode_shared;
    config.dataCallback = &MacAudioEngine::dataTrampoline;
    config.notificationCallback = &MacAudioEngine::notificationTrampoline;
    config.pUserData = this;

    mDevice = std::make_unique<ma_device>();
    if (ma_device_init(&mContext, &config, mDevice.get()) != MA_SUCCESS) {
        std::fprintf(stderr, "NicheLooper: failed to open the audio devices (in=%d, %zu outputs)\n",
                     inputIndex, outputs.size());
        mDevice.reset();
        return false;
    }

    mSampleRate = static_cast<int32_t>(mDevice->sampleRate);
    mInputChannels = static_cast<int32_t>(mDevice->capture.channels);
    mOutputChannels = mRouting ? 0 : static_cast<int32_t>(mDevice->playback.channels);
    mFramesPerBurst = static_cast<int32_t>(mRouting ? mDevice->capture.internalPeriodSizeInFrames
                                                    : mDevice->playback.internalPeriodSizeInFrames);

    if (!keepLoop) {
        mLooper.setUndoEnabled(true);
        mLooper.prepare(mSampleRate, kMaxLoopSeconds);
    }
    mPlugins.prepare(mSampleRate, kMaxBlockFrames);

    mMaxBlockFrames = kMaxBlockFrames;
    for (auto* buffer : {&mMonoIn, &mMonoOut, &mMonoRhythm, &mMonoLoopWet, &mLive, &mLoopMix, &mSpeakerMix}) {
        buffer->assign(static_cast<size_t>(mMaxBlockFrames), 0.0f);
    }

    // The outputs exist before the capture callback runs, and they stay silent until it has.
    const AudioObjectID input = mDevice->coreaudio.deviceObjectIDCapture;
    if (mRouting) {
        const double inputRate = mDevice->capture.internalSampleRate;
        mInputLatency = static_cast<double>(inputProperty(input, kAudioDevicePropertyLatency) +
                                            inputProperty(input, kAudioDevicePropertySafetyOffset)) / inputRate;
        mFrame = 0;
        mFrameTime = 0.0;
        mClock.reset();
        mAligner.prepare();
        mPhonesLane = {};
        if (mUsePhones && !mPhones.start(mSampleRate)) {
            std::fprintf(stderr, "NicheLooper: UDP port %d is busy\n", net::kPort);
            mUsePhones = false;
        }
        for (const int32_t index : outputs) {
            if (index < 0 || index >= phonesIndex) {
                mByOrder.push_back(nullptr);
                continue;
            }
            const auto at = static_cast<size_t>(index);
            mSpeakers.push_back({std::make_unique<MacOutput>(mOutputNames[at], mOutputIds[at].coreaudio)});
            mByOrder.push_back(mSpeakers.back().output.get());
        }
    }
    bool anySpeaker = mUsePhones || !mRouting;
    for (Speaker& speaker : mSpeakers) {
        const int captureFrames = static_cast<int>(
                std::lround(static_cast<double>(mFramesPerBurst) * mSampleRate / mDevice->capture.internalSampleRate));
        if (speaker.output->start(&mClock, mSampleRate, captureFrames, input)) {
            anySpeaker = true;
        } else {
            std::fprintf(stderr, "NicheLooper: cannot open %s\n", speaker.output->name().c_str());
            mLostOutput.store(true, std::memory_order_relaxed);
        }
    }

    if (!anySpeaker || ma_device_start(mDevice.get()) != MA_SUCCESS) {
        std::fprintf(stderr, "NicheLooper: failed to start the audio devices\n");
        stopLocked();
        return false;
    }

    mRunning.store(true, std::memory_order_relaxed);
    std::fprintf(stderr, "NicheLooper: engine started (rate=%d burst=%d inCh=%d outCh=%d speakers=%zu phones=%d)\n",
                 mSampleRate, mFramesPerBurst, mInputChannels, mOutputChannels, mSpeakers.size(), mUsePhones ? 1 : 0);
    return true;
}

void MacAudioEngine::stop() {
    std::lock_guard<std::mutex> lock(mLock);
    stopLocked();
}

void MacAudioEngine::stopLocked() {
    // Clear the running flag BEFORE uninit so the "stopped" notification of
    // a deliberate stop is not misread as a disconnect.
    mRunning.store(false, std::memory_order_relaxed);
    if (mDevice) {
        ma_device_uninit(mDevice.get());
        mDevice.reset();
    }
    // The callback has finished for good, nobody writes to the outputs any more.
    mPhones.stop();
    mByOrder.clear();
    mSpeakers.clear();
}

void MacAudioEngine::dataTrampoline(ma_device* device, void* output,
                                    const void* input, ma_uint32 frameCount) {
    auto* self = static_cast<MacAudioEngine*>(device->pUserData);
    self->onAudio(static_cast<float*>(output), static_cast<const float*>(input),
                  static_cast<int32_t>(frameCount));
}

void MacAudioEngine::notificationTrampoline(const ma_device_notification* notification) {
    auto* self = static_cast<MacAudioEngine*>(notification->pDevice->pUserData);
    if (notification->type == ma_device_notification_type_stopped) {
        // A stop while we still believe we are running = the backend killed
        // the stream (device unplugged, format change, …). The app layer
        // polls isDisconnected() and shuts the engine down.
        if (self->mRunning.load(std::memory_order_relaxed)) {
            self->mDisconnected.store(true, std::memory_order_relaxed);
            self->mRunning.store(false, std::memory_order_relaxed);
        }
    }
}

void MacAudioEngine::onAudio(float* output, const float* input, int32_t numFrames) {
    // frameCount is not bounded by the period size, so process in chunks of
    // the pre-allocated block size.
    int32_t offset = 0;
    while (offset < numFrames) {
        const int32_t chunk = std::min(numFrames - offset, mMaxBlockFrames);
        processChunk(output + static_cast<size_t>(offset) * mOutputChannels,
                     input != nullptr
                             ? input + static_cast<size_t>(offset) * mInputChannels
                             : nullptr,
                     chunk);
        offset += chunk;
    }
}

void MacAudioEngine::processChunk(float* output, const float* input, int32_t numFrames) {
    // Downmix input to mono by SUMMING channels (not averaging): a guitar
    // sits on one channel of a stereo interface, and averaging would cost
    // 6 dB against a silent second channel.
    const float inGain = mInputGain.load(std::memory_order_relaxed);
    float inPeak = 0.0f;
    for (int32_t i = 0; i < numFrames; ++i) {
        float sum = 0.0f;
        if (input != nullptr) {
            const float* frame = input + static_cast<size_t>(i) * mInputChannels;
            for (int32_t c = 0; c < mInputChannels; ++c) {
                sum += frame[c];
            }
        }
        const float mono = sum * inGain;
        mMonoIn[static_cast<size_t>(i)] = mono;
        const float magnitude = mono < 0.0f ? -mono : mono;
        if (magnitude > inPeak) {
            inPeak = magnitude;
        }
    }
    if (inPeak > mInputPeak.load(std::memory_order_relaxed)) {
        mInputPeak.store(inPeak, std::memory_order_relaxed);
    }

    // Active plugin chain (amp sim etc.) processes the live input in place:
    // both the loop recording and the monitor hear the processed sound,
    // while existing loop content keeps the sound it was recorded with.
    mPlugins.processBlock(mMonoIn.data(), numFrames);

    float fxPeak = 0.0f;
    for (int32_t i = 0; i < numFrames; ++i) {
        const float sample = mMonoIn[static_cast<size_t>(i)];
        const float magnitude = sample < 0.0f ? -sample : sample;
        if (magnitude > fxPeak) {
            fxPeak = magnitude;
        }
    }
    if (fxPeak > mFxPeak.load(std::memory_order_relaxed)) {
        mFxPeak.store(fxPeak, std::memory_order_relaxed);
    }

    mLooper.process(mMonoIn.data(), mMonoOut.data(), numFrames, mMonoRhythm.data());

    // Post-loop effect chain: processes only the looped track (leaving
    // drums, click, and live monitor clean), with bypass and Dry/Wet mix.
    const bool loopFxOn = mLoopFxEnabled.load(std::memory_order_relaxed);
    const float loopFxMix = std::clamp(mLoopFxMix.load(std::memory_order_relaxed), 0.0f, 1.0f);
    if (loopFxOn && loopFxMix > 0.0f) {
        if (loopFxMix >= 0.999f) {
            mPlugins.processChain(PluginChainManager::kLoopFxChain, mMonoOut.data(), numFrames);
        } else {
            std::copy_n(mMonoOut.data(), numFrames, mMonoLoopWet.data());
            mPlugins.processChain(PluginChainManager::kLoopFxChain, mMonoLoopWet.data(), numFrames);
            const float dryMix = 1.0f - loopFxMix;
            for (int32_t i = 0; i < numFrames; ++i) {
                mMonoOut[static_cast<size_t>(i)] =
                        mMonoOut[static_cast<size_t>(i)] * dryMix +
                        mMonoLoopWet[static_cast<size_t>(i)] * loopFxMix;
            }
        }
    }

    // Mix loop + rhythm + (optional) live monitor, apply output gain, expand to all
    // output channels, and hard-limit as a final safety.
    const bool monitor = mMonitorEnabled.load(std::memory_order_relaxed);
    const float outGain = mOutputGain.load(std::memory_order_relaxed);
    float outPeak = 0.0f;
    for (int32_t i = 0; i < numFrames; ++i) {
        float sample = mMonoOut[static_cast<size_t>(i)] + mMonoRhythm[static_cast<size_t>(i)];
        if (monitor) {
            sample += mMonoIn[static_cast<size_t>(i)];
        }
        sample = std::clamp(sample * outGain, -1.0f, 1.0f);
        const float magnitude = sample < 0.0f ? -sample : sample;
        if (magnitude > outPeak) {
            outPeak = magnitude;
        }
        mSpeakerMix[static_cast<size_t>(i)] = sample;
    }
    if (mRouting) {
        route(numFrames, outGain, monitor);
    } else {
        mOnlyVolume.apply(mSpeakerMix.data(), numFrames);
        for (int32_t i = 0; i < numFrames; ++i) {
            float* frame = output + static_cast<size_t>(i) * mOutputChannels;
            std::fill_n(frame, mOutputChannels, mSpeakerMix[static_cast<size_t>(i)]);
        }
    }
    if (outPeak > mOutputPeak.load(std::memory_order_relaxed)) {
        mOutputPeak.store(outPeak, std::memory_order_relaxed);
    }
}

void MacAudioEngine::route(int32_t numFrames, float outGain, bool monitor) {
    // miniaudio does not pass on when a block was captured. The callback comes right
    // after its last frame, give or take some jitter that a slow average takes out.
    const double measured = hostSeconds() - static_cast<double>(numFrames) / mSampleRate;
    const double error = measured - mFrameTime;
    if (mFrame == 0 || std::fabs(error) > 0.02) {
        mFrameTime = measured;
    } else {
        mFrameTime += error * 0.01;
    }

    for (int32_t i = 0; i < numFrames; ++i) {
        const auto at = static_cast<size_t>(i);
        mLive[at] = monitor ? mMonoIn[at] * outGain : 0.0f;
        mLoopMix[at] = (mMonoOut[at] + mMonoRhythm[at]) * outGain;
    }
    mAligner.push(mLoopMix.data(), numFrames);

    const double phonesDelay = mUsePhones ? mPhones.delaySeconds() : 0.0;
    double slowest = phonesDelay;
    for (const Speaker& speaker : mSpeakers) {
        slowest = std::max(slowest, speaker.output->delaySeconds());
    }
    // A speaker that has not been measured yet plays along without waiting.
    const auto hold = [&](double delay) {
        return delay > 0.0 ? static_cast<int>(std::lround((slowest - delay) * mSampleRate)) : 0;
    };
    const int slack = mSampleRate / 250;  // 4 ms, nobody hears that

    for (Speaker& speaker : mSpeakers) {
        mAligner.mix(speaker.lane, mLive.data(), mSpeakerMix.data(), numFrames,
                     hold(speaker.output->delaySeconds()), slack);
        speaker.volume->apply(mSpeakerMix.data(), numFrames);
        speaker.output->write(mSpeakerMix.data(), numFrames, mFrame);
    }
    if (mUsePhones) {
        mAligner.mix(mPhonesLane, mLive.data(), mSpeakerMix.data(), numFrames, hold(phonesDelay), slack);
        // Phone speakers are weak. Loud passages are caught by the limiter behind this.
        mOnlyVolume.apply(mSpeakerMix.data(), numFrames);
        for (int32_t i = 0; i < numFrames; ++i) {
            mSpeakerMix[static_cast<size_t>(i)] *= 2.0f;
        }
        mPhones.write(mSpeakerMix.data(), mSpeakerMix.data(), numFrames, mFrame, mFrameTime);
    }
    mClock.set(mFrame, mFrameTime);
    mFrame += numFrames;
    mFrameTime += static_cast<double>(numFrames) / mSampleRate;

    if (slowest > 0.0) {
        mLooper.setLatencyFrames(static_cast<int32_t>(std::lround((slowest + mInputLatency) * mSampleRate)));
    }
}

void MacAudioEngine::setOutputLatencies(const std::vector<float>& ms) {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mRouting) {
        const float only = ms.empty() ? 0.0f : ms[0];
        mLooper.setLatencyFrames(static_cast<int32_t>(only * 0.001f * static_cast<float>(mSampleRate)));
        return;
    }
    for (size_t i = 0; i < std::min(ms.size(), mByOrder.size()); ++i) {
        if (mByOrder[i] != nullptr) {
            mByOrder[i]->setHeardAfter(ms[i]);
        }
    }
}

void MacAudioEngine::setOutputVolumes(const std::vector<float>& gains) {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mRouting) {
        mOnlyVolume.set(gains.empty() ? 1.0f : gains[0]);
        return;
    }
    size_t speaker = 0;
    for (size_t i = 0; i < std::min(gains.size(), mByOrder.size()); ++i) {
        (mByOrder[i] == nullptr ? mOnlyVolume : *mSpeakers[speaker++].volume).set(gains[i]);
    }
}

std::string MacAudioEngine::outputStatus() {
    std::lock_guard<std::mutex> lock(mLock);
    if (!mRouting || !mDevice) {
        return {};
    }
    const auto milliseconds = [](double s) { return std::to_string(static_cast<int>(s * 1000.0 + 0.5)) + " ms"; };
    std::string text;
    const auto line = [&](const std::string& s) { text += (text.empty() ? "" : "\n") + s; };
    if (mUsePhones) {
        std::string names;
        for (const auto& phone : mPhones.phones()) {
            static const char* const sides[] = {"links", "stereo", "rechts"};
            std::string name = phone.name;  // from the network, and maybe cut within a character
            for (char& c : name) {
                if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) >= 0x7f) {
                    c = '?';
                }
            }
            names += (names.empty() ? "" : ", ") + name + " (" + sides[std::clamp(phone.side, 0, 2)] + ")";
        }
        line(mPhones.blocked() ? "macOS blockiert die Handys: Lokales Netzwerk f\u00fcr NicheLooper erlauben"
             : names.empty()  ? "Warte auf die Handy-App \u2026"
                              : names + " \u00b7 " + milliseconds(mPhones.delaySeconds()));
    } else if (std::count(mByOrder.begin(), mByOrder.end(), nullptr) > 0) {
        line("Handys: Port belegt, l\u00e4uft noch ein anderer Looper?");
    }
    for (const Speaker& speaker : mSpeakers) {
        line(speaker.output->name() + " \u00b7 " +
             (speaker.output->active() ? milliseconds(speaker.output->delaySeconds()) : "getrennt"));
    }
    return text;
}
