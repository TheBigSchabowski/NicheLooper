#include "MacOutput.h"

#include <mach/mach_time.h>
#include <unistd.h>

#include <algorithm>

namespace {
double seconds(uint64_t host) {
    static const double scale = [] {
        mach_timebase_info_data_t info;
        mach_timebase_info(&info);
        return 1e-9 * info.numer / info.denom;
    }();
    return static_cast<double>(host) * scale;
}

template <typename T>
T get(AudioObjectID object, AudioObjectPropertySelector selector,
      AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal) {
    T value{};
    UInt32 size = sizeof value;
    const AudioObjectPropertyAddress address{selector, scope, 0};
    AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value);
    return value;
}

AudioObjectID deviceFor(const std::string& uid) {
    CFStringRef text = CFStringCreateWithCString(nullptr, uid.c_str(), kCFStringEncodingUTF8);
    if (text == nullptr) {
        return 0;
    }
    AudioObjectID device = 0;
    UInt32 size = sizeof device;
    const AudioObjectPropertyAddress address{kAudioHardwarePropertyTranslateUIDToDevice,
                                             kAudioObjectPropertyScopeGlobal, 0};
    AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, sizeof text, &text, &size, &device);
    CFRelease(text);
    return device;
}

void setBuffer(AudioObjectID device, UInt32 frames) {
    const auto range = get<AudioValueRange>(device, kAudioDevicePropertyBufferFrameSizeRange);
    if (range.mMaximum > 0) {
        frames = static_cast<UInt32>(std::clamp<double>(frames, range.mMinimum, range.mMaximum));
    }
    const AudioObjectPropertyAddress address{kAudioDevicePropertyBufferFrameSize, kAudioObjectPropertyScopeGlobal, 0};
    AudioObjectSetPropertyData(device, &address, 0, nullptr, sizeof frames, &frames);
}
}  // namespace

bool MacOutput::start(const CaptureClock* clock, double captureRate, int captureFrames, AudioObjectID input) {
    mDevice = deviceFor(mUid);
    if (mDevice == 0) {
        return false;
    }
    mClock = clock;
    mCaptureRate = captureRate;
    mCaptureFrames = captureFrames;
    mRate = get<Float64>(mDevice, kAudioDevicePropertyNominalSampleRate);
    if (mRate <= 0.0) {
        return false;
    }
    const auto transport = get<UInt32>(mDevice, kAudioDevicePropertyTransportType);
    const bool bluetooth =
            transport == kAudioDeviceTransportTypeBluetooth || transport == kAudioDeviceTransportTypeBluetoothLE;
    mCushion = bluetooth ? 96.0 : 48.0;
    mSink.prepare(mCaptureRate, mRate);
    mBlock.assign(kMaxBlock, 0.0f);
    mDelay.store(0.0);
    mCalls = 0;
    // Input and output of one interface share the buffer size, the input has set it already.
    if (mDevice != input) {
        setBuffer(mDevice, bluetooth ? 128 : 64);
    }
    UInt32 latency = get<UInt32>(mDevice, kAudioDevicePropertyLatency, kAudioObjectPropertyScopeOutput);
    if (const auto stream = get<AudioObjectID>(mDevice, kAudioDevicePropertyStreams, kAudioObjectPropertyScopeOutput)) {
        latency += get<UInt32>(stream, kAudioStreamPropertyLatency);
    }
    mDeviceLatency = latency / mRate;
    if (AudioDeviceCreateIOProcID(mDevice, &MacOutput::render, this, &mProc) != noErr) {
        mProc = nullptr;
        return false;
    }
    mActive.store(true, std::memory_order_release);
    if (AudioDeviceStart(mDevice, mProc) != noErr) {
        stop();
        return false;
    }
    return true;
}

void MacOutput::stop() {
    mActive.store(false);
    if (mProc != nullptr) {
        AudioDeviceStop(mDevice, mProc);
        AudioDeviceDestroyIOProcID(mDevice, mProc);
        mProc = nullptr;
        usleep(20000);  // a last render may still be on its way
    }
}

bool MacOutput::lost() {
    if (!active()) {
        return true;
    }
    if (get<UInt32>(mDevice, kAudioDevicePropertyDeviceIsAlive) == 0 ||
        get<Float64>(mDevice, kAudioDevicePropertyNominalSampleRate) != mRate) {
        stop();
        return true;
    }
    return false;
}

double MacOutput::delaySeconds() const {
    const double delay = mDelay.load(std::memory_order_relaxed);
    if (!active() || delay <= 0.0) {
        return 0.0;
    }
    const float own = mHeardAfterMs.load(std::memory_order_relaxed);
    return own > 0.0f ? own * 1e-3 : delay / mCaptureRate + mDeviceLatency;
}

OSStatus MacOutput::render(AudioObjectID, const AudioTimeStamp* now, const AudioBufferList*, const AudioTimeStamp*,
                           AudioBufferList* out, const AudioTimeStamp* heard, void* context) {
    MacOutput& self = *static_cast<MacOutput*>(context);
    int64_t frame;
    double clock;
    if (!self.mActive.load(std::memory_order_acquire) || out->mNumberBuffers == 0 || !self.mClock->get(frame, clock)) {
        return noErr;  // macOS hands the buffers out silent
    }
    const auto channelsOf = [](const AudioBuffer& b) { return std::max(1, static_cast<int>(b.mNumberChannels)); };
    const int frames =
            std::min(kMaxBlock, static_cast<int>(out->mBuffers[0].mDataByteSize / sizeof(float)) /
                                        channelsOf(out->mBuffers[0]));
    const double at = seconds(heard->mHostTime);
    double delay = self.mDelay.load(std::memory_order_relaxed);
    if (delay <= 0.0) {
        // Until the next input block arrives, the newest one is up to two blocks old.
        delay = self.mCaptureFrames + (at - seconds(now->mHostTime)) * self.mCaptureRate +
                frames * self.mCaptureRate / self.mRate + DriftSink::kTaps / 2 + self.mCushion;
    }
    const double wanted = static_cast<double>(frame) + (at - clock) * self.mCaptureRate - delay;
    const bool complete = self.mSink.read(self.mBlock.data(), frames, wanted);
    if (++self.mCalls > 50 && !complete && delay < self.mCaptureRate * 0.4) {
        delay += 64.0;  // too close to the input (heavy plugins), give way a little
    }
    self.mDelay.store(delay, std::memory_order_relaxed);
    for (UInt32 b = 0; b < out->mNumberBuffers; ++b) {
        const AudioBuffer& buffer = out->mBuffers[b];
        const int channels = channelsOf(buffer);
        auto* data = static_cast<float*>(buffer.mData);
        if (data == nullptr) {
            continue;
        }
        const int count = std::min(frames, static_cast<int>(buffer.mDataByteSize / sizeof(float)) / channels);
        for (int i = 0; i < count; ++i) {
            for (int c = 0; c < channels; ++c) {
                data[i * channels + c] = std::clamp(self.mBlock[static_cast<size_t>(i)], -1.0f, 1.0f);
            }
        }
    }
    return noErr;
}
