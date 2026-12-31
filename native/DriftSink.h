#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

/**
 * One output's side of the clock bridge: the input's callback writes samples by
 * absolute frame number, the output device reads them with its own clock.
 *
 * The reader is told which input frame should be heard first in its block and
 * glides there by resampling very slightly faster or slower, so two devices whose
 * clocks differ stay a constant distance apart for hours. No CoreAudio in here:
 * tests/sink_test.cpp drives it with simulated clocks.
 */
class DriftSink {
public:
    static constexpr int kRing = 1 << 16;
    static constexpr int kTaps = 64;
    static constexpr int kPhases = 256;
    static constexpr double kMaxBend = 0.003;       // 5 cents, only while catching up
    static constexpr double kJumpFrames = 1500.0;   // further off than this: jump

    void setJumpFrames(double frames) { mJump = frames; }  // app thread, before start

    // App thread, before the output starts.
    void prepare(double inputRate, double deviceRate) {
        mStep = inputRate / deviceRate;
        mGlide = 1.0 / inputRate;  // one second time constant
        // Going down (16 kHz headset mode) the filter needs room below the new limit.
        const double ratio = deviceRate / inputRate;
        const double cutoff = ratio >= 0.99 ? 0.95 : ratio * 0.85;
        mKernel.assign(static_cast<size_t>((kPhases + 1) * kTaps), 0.0f);
        for (int p = 0; p <= kPhases; ++p) {
            double sum = 0.0;
            for (int t = 0; t < kTaps; ++t) {
                const double x = t - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases;
                const double w = x / (kTaps / 2);
                const double window =
                        std::fabs(w) >= 1.0 ? 0.0
                                            : 0.42 + 0.5 * std::cos(M_PI * w) + 0.08 * std::cos(2 * M_PI * w);
                const double a = M_PI * x * cutoff;
                const double v = (std::fabs(a) < 1e-9 ? 1.0 : std::sin(a) / a) * window;
                mKernel[static_cast<size_t>(p * kTaps + t)] = static_cast<float>(v);
                sum += v;
            }
            for (int t = 0; t < kTaps; ++t) {
                mKernel[static_cast<size_t>(p * kTaps + t)] /= static_cast<float>(sum);
            }
        }
        mRing.assign(kRing, 0.0f);
        mWritten.store(0, std::memory_order_relaxed);
        mStarted = false;
        mUnderruns.store(0, std::memory_order_relaxed);
    }

    // Input thread. frame = absolute number of the first sample.
    void write(const float* in, int n, int64_t frame) {
        for (int i = 0; i < n; ++i) {
            mRing[static_cast<size_t>((frame + i) & (kRing - 1))] = in[i];
        }
        mWritten.store(frame + n, std::memory_order_release);
    }

    // Output thread. wanted = input frame to be heard at out[0]. Returns false when
    // the input side had not delivered enough yet (the rest is silence).
    bool read(float* out, int n, double wanted) {
        const int64_t written = mWritten.load(std::memory_order_acquire);
        const double error = wanted - mPos;
        if (!mStarted || std::fabs(error) > mJump) {
            mPos = wanted;
            mStarted = true;
            mFade = 0.0f;
        }
        const double bend = std::clamp((wanted - mPos) * mGlide, -kMaxBend, kMaxBend);
        const double step = mStep * (1.0 + bend);
        bool complete = true;
        for (int i = 0; i < n; ++i) {
            const auto base = static_cast<int64_t>(std::floor(mPos));
            const int64_t first = base - (kTaps / 2 - 1);
            float sample = 0.0f;
            if (first + kTaps > written) {
                complete = false;
                mFade = 0.0f;
            } else if (first >= 0 && first > written - kRing + 4096) {
                const double phase = (mPos - static_cast<double>(base)) * kPhases;
                const int p = static_cast<int>(phase);
                const float mix = static_cast<float>(phase - p);
                const float* k0 = &mKernel[static_cast<size_t>(p * kTaps)];
                const float* k1 = k0 + kTaps;
                for (int t = 0; t < kTaps; ++t) {
                    sample += mRing[static_cast<size_t>((first + t) & (kRing - 1))] *
                              (k0[t] + (k1[t] - k0[t]) * mix);
                }
                sample *= mFade;
                mFade = std::min(1.0f, mFade + 1.0f / 256.0f);
            }
            out[i] = sample;
            mPos += step;
        }
        if (!complete) {
            mUnderruns.fetch_add(1, std::memory_order_relaxed);
        }
        return complete;
    }

    double position() const { return mPos; }  // output thread / tests
    int underruns() const { return mUnderruns.load(std::memory_order_relaxed); }

private:
    std::vector<float> mKernel;
    std::vector<float> mRing;
    std::atomic<int64_t> mWritten{0};
    std::atomic<int> mUnderruns{0};
    double mStep = 1.0;
    double mGlide = 0.0;
    double mJump = kJumpFrames;
    double mPos = 0.0;
    float mFade = 0.0f;
    bool mStarted = false;
};
