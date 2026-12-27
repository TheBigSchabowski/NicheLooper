#ifdef NDEBUG
#undef NDEBUG
#endif
#include "LooperEngine.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

constexpr int32_t kSampleRate = 48000;
constexpr int32_t kBpm = 120;
constexpr int32_t kFramesPerBar = kSampleRate * 60 / kBpm * 4; // 96000

void processConstant(LooperEngine& engine, float val, int32_t frames,
                     std::vector<float>* out = nullptr) {
    std::vector<float> in(static_cast<size_t>(frames), val);
    std::vector<float> scratch(static_cast<size_t>(frames), 0.0f);
    constexpr int32_t kBlock = 512;
    for (int32_t off = 0; off < frames; off += kBlock) {
        const int32_t n = std::min(kBlock, frames - off);
        engine.process(in.data() + off, scratch.data() + off, n);
    }
    if (out != nullptr) {
        *out = std::move(scratch);
    }
}

void test32BarAutoLoop() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0); // 4/4
    engine.rhythm().setMetronomeEnabled(false);
    engine.rhythm().setDrumsEnabled(false);
    engine.setCountInEnabled(false);
    engine.setPostCloseFoldEnabled(false);
    engine.setAutoLoopBars(32);

    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.2f, 32 * kFramesPerBar);

    assert(engine.state() == LooperState::Playing);
    assert(engine.loopLengthFrames() == 32 * kFramesPerBar);
    assert(engine.recordedBars() == 32);
    assert(engine.barLengthFrames() == kFramesPerBar);
    assert(engine.arrangementLength() == 32);
    for (int32_t i = 0; i < 32; ++i) {
        assert(engine.arrangementStep(i) == i);
    }
    std::printf("PASS: test32BarAutoLoop\n");
}

void testBarArrangementRepeatAndPlay() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0);
    engine.rhythm().setMetronomeEnabled(false);
    engine.rhythm().setDrumsEnabled(false);
    engine.setCountInEnabled(false);
    engine.setPostCloseFoldEnabled(false);
    engine.setAutoLoopBars(2);

    // Record bar 0 = +0.25, bar 1 = +0.75
    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.25f, kFramesPerBar);
    processConstant(engine, 0.75f, kFramesPerBar);

    assert(engine.state() == LooperState::Playing);
    assert(engine.recordedBars() == 2);
    assert(engine.arrangementLength() == 2);

    // Arrange [0, 1, 1, 1, 0] (repeat bar 2 three times, then back to bar 1)
    engine.setArrangementLength(5);
    engine.setArrangementStep(0, 0);
    engine.setArrangementStep(1, 1);
    engine.setArrangementStep(2, 1);
    engine.setArrangementStep(3, 1);
    engine.setArrangementStep(4, 0);
    assert(engine.arrangementLength() == 5);

    std::vector<float> out;
    processConstant(engine, 0.0f, 5 * kFramesPerBar, &out);

    const float expected[5] = {0.25f, 0.75f, 0.75f, 0.75f, 0.25f};
    for (int32_t bar = 0; bar < 5; ++bar) {
        const int32_t mid = bar * kFramesPerBar + kFramesPerBar / 2;
        (void)expected;
        (void)mid;
        assert(std::fabs(out[mid] - expected[bar]) < 1e-4f);
    }
    std::printf("PASS: testBarArrangementRepeatAndPlay\n");
}

void testMoveDuplicateRemoveMuteReset() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0);
    engine.setCountInEnabled(false);
    engine.setPostCloseFoldEnabled(false);
    engine.setAutoLoopBars(3);

    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.1f, kFramesPerBar);
    processConstant(engine, 0.4f, kFramesPerBar);
    processConstant(engine, 0.8f, kFramesPerBar);
    assert(engine.recordedBars() == 3);

    // [0, 1, 2] -> move 2 to 0 => [2, 0, 1]
    engine.moveArrangementStep(2, 0);
    assert(engine.arrangementStep(0) == 2);
    assert(engine.arrangementStep(1) == 0);
    assert(engine.arrangementStep(2) == 1);

    // duplicate step 0 => [2, 2, 0, 1]
    engine.duplicateArrangementStep(0);
    assert(engine.arrangementLength() == 4);
    assert(engine.arrangementStep(0) == 2);
    assert(engine.arrangementStep(1) == 2);
    assert(engine.arrangementStep(2) == 0);
    assert(engine.arrangementStep(3) == 1);

    // remove step 2 => [2, 2, 1]
    engine.removeArrangementStep(2);
    assert(engine.arrangementLength() == 3);
    assert(engine.arrangementStep(0) == 2);
    assert(engine.arrangementStep(1) == 2);
    assert(engine.arrangementStep(2) == 1);

    // mute step 1 => [2, -1, 1] and verify silence in middle of bar 1
    engine.setArrangementStep(1, LooperEngine::kEmptyStep);
    std::vector<float> out;
    processConstant(engine, 0.0f, 3 * kFramesPerBar, &out);
    assert(std::fabs(out[0 * kFramesPerBar + kFramesPerBar / 2] - 0.8f) < 1e-4f);
    assert(std::fabs(out[1 * kFramesPerBar + kFramesPerBar / 2] - 0.0f) < 1e-4f);
    assert(std::fabs(out[2 * kFramesPerBar + kFramesPerBar / 2] - 0.4f) < 1e-4f);

    // reset => [0, 1, 2]
    engine.resetArrangement();
    assert(engine.arrangementLength() == 3);
    assert(engine.arrangementStep(0) == 0);
    assert(engine.arrangementStep(1) == 1);
    assert(engine.arrangementStep(2) == 2);
    std::printf("PASS: testMoveDuplicateRemoveMuteReset\n");
}

void testClickFreeCrossfade() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0);
    engine.setCountInEnabled(false);
    engine.setPostCloseFoldEnabled(false);
    engine.setAutoLoopBars(2);

    // Bar 0 = +0.8, Bar 1 = -0.8 -> non-contiguous jump [1, 0] has 1.6 jump without fade
    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.8f, kFramesPerBar);
    processConstant(engine, -0.8f, kFramesPerBar);

    engine.setArrangementStep(0, 1);
    engine.setArrangementStep(1, 0);

    std::vector<float> out;
    processConstant(engine, 0.0f, 2 * kFramesPerBar, &out);

    // Check max adjacent sample delta around the bar 0->1 jump (kFramesPerBar)
    float maxJumpDelta = 0.0f;
    for (int32_t i = kFramesPerBar - 16; i < kFramesPerBar + 200; ++i) {
        const float d = std::fabs(out[i] - out[i - 1]);
        if (d > maxJumpDelta) {
            maxJumpDelta = d;
        }
    }
    assert(maxJumpDelta <= 0.05f);
    assert(std::fabs(out[kFramesPerBar + 256] - 0.8f) < 1e-4f);
    std::printf("PASS: testClickFreeCrossfade (maxDelta=%.5f)\n", maxJumpDelta);
}

void testOverdubInRearrangedOrder() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0);
    engine.setCountInEnabled(false);
    engine.setPostCloseFoldEnabled(false);
    engine.setAutoLoopBars(2);

    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.2f, kFramesPerBar);
    processConstant(engine, 0.5f, kFramesPerBar);

    // Play [1, 0] and overdub +0.1 during first bar (which is source bar 1)
    engine.setArrangementStep(0, 1);
    engine.setArrangementStep(1, 0);
    engine.sendCommand(LooperCommand::Overdub);
    processConstant(engine, 0.1f, kFramesPerBar);
    engine.sendCommand(LooperCommand::Play);
    // Finish second bar (source bar 0)
    processConstant(engine, 0.0f, kFramesPerBar);

    // Reset to [0, 1] and inspect: bar 0 should still be ~0.2, bar 1 should be ~0.6
    engine.resetArrangement();
    std::vector<float> out;
    processConstant(engine, 0.0f, 2 * kFramesPerBar, &out);
    assert(std::fabs(out[kFramesPerBar / 2] - 0.2f) < 1e-4f);
    assert(std::fabs(out[kFramesPerBar + kFramesPerBar / 2] - 0.6f) < 1e-4f);
    std::printf("PASS: testOverdubInRearrangedOrder\n");
}

void testCountInBarsConfigurable() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0);
    engine.setCountInEnabled(true);
    engine.setPostCloseFoldEnabled(false);

    // Default count-in is 1 bar
    assert(engine.countInBars() == 1);
    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.0f, kFramesPerBar - 512);
    assert(engine.state() == LooperState::CountIn);
    processConstant(engine, 0.0f, 512);
    assert(engine.state() == LooperState::Recording);

    engine.sendCommand(LooperCommand::Clear);
    processConstant(engine, 0.0f, 512);
    assert(engine.state() == LooperState::Empty);

    // Configurable 3-bar count-in
    engine.setCountInBars(3);
    assert(engine.countInBars() == 3);
    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.0f, 2 * kFramesPerBar);
    assert(engine.state() == LooperState::CountIn);
    processConstant(engine, 0.0f, kFramesPerBar);
    assert(engine.state() == LooperState::Recording);
    std::printf("PASS: testCountInBarsConfigurable\n");
}

void testCountIn2AutoLoop4At145Bpm() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    const int32_t bpm = 145;
    const int32_t framesPerBeat = kSampleRate * 60 / bpm;
    const int32_t framesPerBar = framesPerBeat * 4;
    engine.rhythm().setBpm(bpm);
    engine.rhythm().setTimeSignature(0); // 4/4
    engine.rhythm().setDrumsEnabled(true);
    engine.rhythm().setMetronomeEnabled(false);
    engine.setCountInEnabled(true);
    engine.setCountInBars(2);
    engine.setAutoLoopBars(4);
    engine.setPostCloseFoldEnabled(true);

    // First recording from Empty
    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.0f, framesPerBar / 2);
    assert(engine.state() == LooperState::CountIn);
    assert(engine.countInBar() == 0);

    processConstant(engine, 0.0f, framesPerBar);
    assert(engine.state() == LooperState::CountIn);
    assert(engine.countInBar() == 1);

    processConstant(engine, 0.0f, framesPerBar - framesPerBar / 2);
    assert(engine.state() == LooperState::Recording);
    assert(engine.countInBar() == 0);

    // Record 4 distinct bars
    processConstant(engine, 0.1f, framesPerBar);
    processConstant(engine, 0.2f, framesPerBar);
    processConstant(engine, 0.3f, framesPerBar);
    processConstant(engine, 0.4f, framesPerBar);

    assert(engine.state() == LooperState::Playing);
    assert(engine.loopLengthFrames() == 4 * framesPerBar);
    assert(engine.recordedBars() == 4);
    assert(engine.arrangementLength() == 4);
    assert(engine.barLengthFrames() == framesPerBar);

    // Re-record from Playing: still 2-bar CountIn + 4-bar AutoLoop
    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.0f, framesPerBar);
    assert(engine.state() == LooperState::CountIn);
    assert(engine.countInBar() == 1);
    processConstant(engine, 0.0f, framesPerBar);
    assert(engine.state() == LooperState::Recording);

    processConstant(engine, 0.5f, 4 * framesPerBar);
    assert(engine.state() == LooperState::Playing);
    assert(engine.loopLengthFrames() == 4 * framesPerBar);
    assert(engine.recordedBars() == 4);
    assert(engine.arrangementLength() == 4);
    std::printf("PASS: testCountIn2AutoLoop4At145Bpm\n");
}

void testSeparateRhythmOutput() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0);
    engine.rhythm().setMetronomeEnabled(false);
    engine.rhythm().setDrumsEnabled(false);
    engine.setCountInEnabled(false);
    engine.setPostCloseFoldEnabled(false);
    engine.setAutoLoopBars(1);

    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.25f, kFramesPerBar);
    assert(engine.state() == LooperState::Playing);

    engine.rhythm().setMetronomeEnabled(true);
    std::vector<float> in(static_cast<size_t>(kFramesPerBar), 0.0f);
    std::vector<float> loopOut(static_cast<size_t>(kFramesPerBar), 0.0f);
    std::vector<float> rhythmOut(static_cast<size_t>(kFramesPerBar), 0.0f);

    constexpr int32_t kBlock = 512;
    for (int32_t off = 0; off < kFramesPerBar; off += kBlock) {
        const int32_t n = std::min(kBlock, kFramesPerBar - off);
        engine.process(in.data() + off, loopOut.data() + off, n, rhythmOut.data() + off);
    }

    float maxLoopErr = 0.0f;
    float maxRhythmPeak = 0.0f;
    for (int32_t i = 0; i < kFramesPerBar; ++i) {
        maxLoopErr = std::max(maxLoopErr, std::fabs(loopOut[static_cast<size_t>(i)] - 0.25f));
        maxRhythmPeak = std::max(maxRhythmPeak, std::fabs(rhythmOut[static_cast<size_t>(i)]));
    }
    assert(maxLoopErr < 1e-4f);
    assert(maxRhythmPeak > 0.1f);
    std::printf("PASS: testSeparateRhythmOutput (loopErr=%.6f, rhythmPeak=%.3f)\n",
                maxLoopErr, maxRhythmPeak);
}

void testMultiBarLayeringAndDuplicate() {
    LooperEngine engine;
    engine.prepare(kSampleRate, 240, false);
    engine.rhythm().setBpm(kBpm);
    engine.rhythm().setTimeSignature(0);
    engine.rhythm().setMetronomeEnabled(false);
    engine.rhythm().setDrumsEnabled(false);
    engine.setCountInEnabled(false);
    engine.setPostCloseFoldEnabled(false);
    engine.setAutoLoopBars(2);

    // Record bar 0 = +0.25, bar 1 = +0.40
    engine.sendCommand(LooperCommand::Record);
    processConstant(engine, 0.25f, kFramesPerBar);
    processConstant(engine, 0.40f, kFramesPerBar);
    assert(engine.state() == LooperState::Playing);
    assert(engine.recordedBars() == 2);

    // Layer bar 1 on top of step 0 -> mask 0b11 (0.25 + 0.40 = 0.65)
    engine.toggleArrangementStepBar(0, 1);
    assert(engine.arrangementStepMask(0) == 0b11u);

    std::vector<float> out1;
    processConstant(engine, 0.0f, kFramesPerBar, &out1);
    assert(std::fabs(out1[kFramesPerBar / 2] - 0.65f) < 1e-4f);

    // Duplicate step 0 -> [0b11, 0b11, 0b10]
    engine.duplicateArrangementStep(0);
    assert(engine.arrangementLength() == 3);
    assert(engine.arrangementStepMask(1) == 0b11u);

    // Turn off bar 0 on step 0 -> [0b10, 0b11, 0b10]
    engine.toggleArrangementStepBar(0, 0);
    assert(engine.arrangementStepMask(0) == 0b10u);

    // Reset playhead via Stop -> Play and verify all 3 steps
    engine.sendCommand(LooperCommand::Stop);
    processConstant(engine, 0.0f, 512);
    engine.sendCommand(LooperCommand::Play);
    std::vector<float> out3;
    processConstant(engine, 0.0f, 3 * kFramesPerBar, &out3);
    const float expected[3] = {0.40f, 0.65f, 0.40f};
    for (int32_t bar = 0; bar < 3; ++bar) {
        const int32_t mid = bar * kFramesPerBar + kFramesPerBar / 2;
        assert(std::fabs(out3[static_cast<size_t>(mid)] - expected[bar]) < 1e-4f);
    }
    std::printf("PASS: testMultiBarLayeringAndDuplicate\n");
}

} // namespace

int main() {
    test32BarAutoLoop();
    testBarArrangementRepeatAndPlay();
    testMoveDuplicateRemoveMuteReset();
    testClickFreeCrossfade();
    testOverdubInRearrangedOrder();
    testCountInBarsConfigurable();
    testCountIn2AutoLoop4At145Bpm();
    testSeparateRhythmOutput();
    testMultiBarLayeringAndDuplicate();
    std::printf("ALL LOOPER ENGINE TESTS PASSED\n");
    return 0;
}
