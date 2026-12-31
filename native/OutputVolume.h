#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>

/** Volume of one output. Changes glide over a block; turned up, loud passages round off instead of clipping. */
class OutputVolume {
public:
    void set(float gain) { mWanted.store(gain, std::memory_order_relaxed); }  // any thread

    // Audio thread.
    void apply(float* samples, int frames) {
        const float wanted = mWanted.load(std::memory_order_relaxed);
        const float step = (wanted - mNow) / static_cast<float>(frames > 0 ? frames : 1);
        for (int i = 0; i < frames; ++i) {
            mNow += step;
            const float x = samples[i] * mNow;
            samples[i] = mNow > 1.0f ? round(x) : std::clamp(x, -1.0f, 1.0f);
        }
        mNow = wanted;
    }

private:
    static float round(float x) {
        constexpr float knee = 0.8f;
        const float level = std::fabs(x);
        if (level <= knee) {
            return x;
        }
        return std::copysign(knee + (1.0f - knee) * std::tanh((level - knee) / (1.0f - knee)), x);
    }

    std::atomic<float> mWanted{1.0f};
    float mNow = 1.0f;
};
