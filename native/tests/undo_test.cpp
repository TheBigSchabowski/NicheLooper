// Undo/redo of the last overdub, for the plain loop and the drum-filtered one:
//   clang++ -std=c++17 -O2 native/tests/undo_test.cpp native/{LooperEngine,RhythmSection,DrumGate}.cpp -o /tmp/undo_test && /tmp/undo_test
#include <cmath>
#include <cstdio>
#include <vector>

#include "../LooperEngine.h"

namespace {
constexpr int kRate = 48000, kBlock = 128;

struct Rig {
    LooperEngine engine;
    std::vector<float> room = std::vector<float>(480, 0.0f);  // speaker -> microphone, 10 ms
    size_t at = 0;
    long clock = 0;

    void run(double seconds, double hz, float level) {
        std::vector<float> in(kBlock), out(kBlock);
        for (int n = 0; n < seconds * kRate; n += kBlock) {
            for (int i = 0; i < kBlock; ++i) {
                in[i] = level * static_cast<float>(std::sin(2 * M_PI * hz * (clock + i) / kRate)) +
                        0.3f * room[(at + i) % room.size()];
            }
            engine.process(in.data(), out.data(), kBlock);
            for (int i = 0; i < kBlock; ++i) {
                room[(at + i) % room.size()] = out[i];
            }
            at += kBlock;
            clock += kBlock;
        }
    }
    void command(LooperCommand c) { engine.sendCommand(c); run(0.003, 0, 0); }
    std::vector<float> loop() {
        std::vector<float> v(static_cast<size_t>(engine.loopLengthFrames()));
        engine.copyLoop(v.data(), static_cast<int32_t>(v.size()));
        return v;
    }
};

double difference(const std::vector<float>& a, const std::vector<float>& b) {
    double worst = a.size() == b.size() ? 0 : 1e9;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) worst = std::max<double>(worst, std::fabs(a[i] - b[i]));
    return worst;
}
}  // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failures += !ok;
    };
    for (const bool filtered : {false, true}) {
        printf("-- %s\n", filtered ? "with drum filter" : "plain");
        Rig rig;
        LooperEngine& e = rig.engine;
        e.setUndoEnabled(true);
        e.prepare(kRate, 20);
        e.setPostCloseFoldEnabled(false);
        e.rhythm().setDrumsEnabled(true);
        rig.run(0.5, 0, 0);
        rig.command(LooperCommand::Record);
        rig.run(5.0, 220, 0.2f);
        rig.command(LooperCommand::Record);
        rig.run(1.5, 0, 0);
        check(e.state() == LooperState::Playing && !e.canUndo(), "loop is playing, nothing to undo yet");
        if (filtered) {
            const auto raw = rig.loop();
            check(e.prepareDrumFilter(), "drum filter built");
            check(difference(raw, rig.loop()) > 0.01, "filtered version differs");
        }
        const auto before = rig.loop();
        rig.command(LooperCommand::Overdub);
        rig.run(1.0, 700, 0.2f);
        rig.command(LooperCommand::Overdub);
        const auto one = rig.loop();
        check(difference(before, one) > 0.1 && e.canUndo(), "overdub is in the loop");
        rig.command(LooperCommand::Undo);
        check(difference(before, rig.loop()) == 0 && e.isUndone(), "undo restores the loop exactly");
        rig.command(LooperCommand::Undo);
        check(difference(one, rig.loop()) == 0 && !e.isUndone(), "redo brings it back exactly");
        rig.command(LooperCommand::Undo);
        rig.command(LooperCommand::Overdub);
        rig.run(8.0, 500, 0.05f);  // over the whole loop, on top of the undone layer
        rig.command(LooperCommand::Overdub);
        rig.command(LooperCommand::Undo);
        check(difference(before, rig.loop()) == 0, "a new overdub after undo leaves the undone one out");
        if (filtered) {
            e.setDrumFilterEnabled(false);
            rig.run(0.1, 0, 0);
            rig.command(LooperCommand::Undo);
            rig.command(LooperCommand::Undo);
            const auto raw = rig.loop();
            check(difference(before, raw) > 0.01, "switching the filter off still gives the original");
        }
        rig.command(LooperCommand::Clear);
        check(!e.canUndo(), "clear drops the undo");
    }
    puts(failures ? "FAILED" : "all ok");
    return failures;
}
