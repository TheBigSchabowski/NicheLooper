#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

/**
 * Speakers are heard after different delays. The live signal goes to each as early as
 * possible; the loop is held back for the faster ones, so it sounds together everywhere.
 * push() once per block, then mix() for every speaker with its own Lane. Audio thread only.
 */
class LoopAligner {
public:
    struct Lane {
        int hold = 0;  // frames
    };

    void prepare() {
        mRing.assign(kRing, 0.0f);
        mEnd = 0;
    }

    void push(const float* loop, int frames) {
        for (int i = 0; i < frames; ++i) {
            mRing[static_cast<size_t>((mEnd + i) & (kRing - 1))] = loop[i];
        }
        mEnd += frames;
    }

    // out = live + the loop, held back by wanted frames. Small changes of a measured
    // delay are ignored (slack), larger ones fade over within the block.
    void mix(Lane& lane, const float* live, float* out, int frames, int wanted, int slack) {
        const int from = lane.hold;
        wanted = std::clamp(wanted, 0, kRing / 2);
        if (std::abs(wanted - lane.hold) > slack) {
            lane.hold = wanted;
        }
        const int64_t start = mEnd - frames;
        for (int i = 0; i < frames; ++i) {
            float loop = at(start + i - lane.hold);
            if (from != lane.hold) {
                const float t = static_cast<float>(i + 1) / static_cast<float>(frames);
                loop = loop * t + at(start + i - from) * (1.0f - t);
            }
            out[i] = live[i] + loop;
        }
    }

private:
    static constexpr int kRing = 1 << 16;
    float at(int64_t frame) const { return frame < 0 ? 0.0f : mRing[static_cast<size_t>(frame & (kRing - 1))]; }

    std::vector<float> mRing;
    int64_t mEnd = 0;
};
