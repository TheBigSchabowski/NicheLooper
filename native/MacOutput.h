#pragma once

#include <CoreAudio/CoreAudio.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "DriftSink.h"

/** Which frame was captured when. Written by the capture thread, read by the outputs. */
class CaptureClock {
public:
    void reset() { mSeq.store(0); }
    void set(int64_t frame, double seconds) {
        const uint32_t seq = mSeq.load(std::memory_order_relaxed);
        mSeq.store(seq + 1);
        mFrame.store(frame);
        mSeconds.store(seconds);
        mSeq.store(seq + 2);
    }
    // False before the first block.
    bool get(int64_t& frame, double& seconds) const {
        uint32_t seq;
        do {
            seq = mSeq.load();
            frame = mFrame.load();
            seconds = mSeconds.load();
        } while ((seq & 1u) != 0 || mSeq.load() != seq);
        return seq != 0;
    }

private:
    std::atomic<uint32_t> mSeq{0};
    std::atomic<int64_t> mFrame{0};
    std::atomic<double> mSeconds{0.0};
};

/**
 * One of several speakers playing at the same time. Each has its own clock: it reads
 * the captured audio at a constant distance behind the input (DriftSink).
 */
class MacOutput {
public:
    MacOutput(std::string name, std::string uid) : mName(std::move(name)), mUid(std::move(uid)) {}
    ~MacOutput() { stop(); }

    // App thread. captureFrames = block size of the input.
    bool start(const CaptureClock* clock, double captureRate, int captureFrames, AudioObjectID input);
    void stop();
    // App thread: unplugged, or changed its sample rate (Bluetooth speakers do for calls).
    bool lost();

    // Capture thread.
    void write(const float* samples, int frames, int64_t frame) { mSink.write(samples, frames, frame); }

    const std::string& name() const { return mName; }
    bool active() const { return mActive.load(std::memory_order_acquire); }
    int gaps() const { return mSink.underruns(); }
    // From the input to the ear: the user's own figure if there is one, else what macOS
    // reports. 0 until the first block has been played.
    double delaySeconds() const;
    void setHeardAfter(float ms) { mHeardAfterMs.store(ms, std::memory_order_relaxed); }

private:
    static constexpr int kMaxBlock = 4096;
    static OSStatus render(AudioObjectID, const AudioTimeStamp* now, const AudioBufferList*, const AudioTimeStamp*,
                           AudioBufferList* out, const AudioTimeStamp* heard, void* self);

    const std::string mName, mUid;
    const CaptureClock* mClock = nullptr;
    AudioObjectID mDevice = 0;
    AudioDeviceIOProcID mProc = nullptr;
    double mCaptureRate = 0.0, mRate = 0.0, mCushion = 0.0, mDeviceLatency = 0.0;
    int mCaptureFrames = 0;
    int mCalls = 0;
    DriftSink mSink;
    std::vector<float> mBlock;
    std::atomic<bool> mActive{false};
    std::atomic<double> mDelay{0.0};  // capture frames between capture and output time
    std::atomic<float> mHeardAfterMs{0.0f};
};
