// Several speakers at once: the loop is heard together, the live signal early, volumes glide and never clip.
//   clang++ -std=c++20 -O2 native/tests/outputs_test.cpp -o /tmp/outputs_test && /tmp/outputs_test
#include <cstdio>
#include <vector>

#include "../LoopAligner.h"
#include "../OutputVolume.h"

int main() {
    int failed = 0;
    const auto check = [&](bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); failed += !ok; };
    constexpr int kBlock = 128, kDelay[3] = {900, 1650, 7600};  // Mac, phone, Bluetooth
    LoopAligner aligner;
    aligner.prepare();
    LoopAligner::Lane lanes[3];
    std::vector<float> heard[3];
    for (auto& h : heard) h.assign(60000, 0.0f);
    for (int start = 0; start < 40000; start += kBlock) {
        std::vector<float> loop(kBlock), live(kBlock), out(kBlock);
        for (int i = 0; i < kBlock; ++i) {
            loop[i] = start + i == 20000 ? 1.0f : 0.0f;
            live[i] = start + i == 30000 ? 0.5f : 0.0f;
        }
        aligner.push(loop.data(), kBlock);
        for (int s = 0; s < 3; ++s) {
            const int jitter = (start / kBlock) % 3 * 20;  // measured delays are never quite still
            aligner.mix(lanes[s], live.data(), out.data(), kBlock, 7600 - kDelay[s] + (start > 0 ? jitter : 0), 176);
            for (int i = 0; i < kBlock; ++i) heard[s][start + i + kDelay[s]] += out[i];
        }
    }
    const auto find = [](const std::vector<float>& v, float x) {
        for (size_t i = 0; i < v.size(); ++i) if (v[i] == x) return static_cast<int>(i);
        return -1;
    };
    for (int s = 0; s < 3; ++s) {
        check(find(heard[s], 1.0f) == 27600, "loop at the same moment on every speaker");
        check(find(heard[s], 0.5f) == 30000 + kDelay[s], "live signal without waiting");
    }
    // The slowest speaker leaves: the others stop waiting, without a click.
    LoopAligner tone;
    tone.prepare();
    LoopAligner::Lane lane;
    float last = 0, step = 0;
    for (int start = 0; start < 40000; start += kBlock) {
        std::vector<float> loop(kBlock), live(kBlock, 0.0f), out(kBlock);
        for (int i = 0; i < kBlock; ++i) loop[i] = std::sin((start + i) * 0.02f);
        tone.push(loop.data(), kBlock);
        tone.mix(lane, live.data(), out.data(), kBlock, start < 20000 ? 6700 : 0, 176);
        for (float x : out) { step = std::max(step, std::fabs(x - last)); last = x; }
    }
    check(step < 0.05f, "changing the delay does not click");

    OutputVolume volume;
    std::vector<float> x(kBlock, 0.5f);
    volume.apply(x.data(), kBlock);
    check(x[0] == 0.5f && x[127] == 0.5f, "100 % leaves the signal alone");
    volume.set(0.0f);
    volume.apply(x.data(), kBlock);
    check(x[0] > 0.49f && std::fabs(x[127]) < 1e-3f, "volume glides to silence");
    volume.set(2.0f);
    std::vector<float> loud(kBlock, 1.0f);
    volume.apply(loud.data(), kBlock);
    loud.assign(kBlock, 1.0f);
    volume.apply(loud.data(), kBlock);
    check(loud[64] > 0.99f && loud[64] <= 1.0f, "200 % of a full signal stays within range");
    return failed;
}
