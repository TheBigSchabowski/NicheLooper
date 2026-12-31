#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "RhythmSection.h"

// Mirrored in Kotlin: audio/LooperState.kt
enum class LooperState : int32_t {
    Empty = 0,
    Recording = 1,
    Playing = 2,
    Overdubbing = 3,
    Stopped = 4,
    CountIn = 5,
};

// Mirrored in Kotlin: audio/LooperState.kt (LooperCommand).
// Load is internal-only (issued by loadLoop(), not by the UI). Undo needs
// setUndoEnabled(true) before prepare().
enum class LooperCommand : int32_t {
    None = 0,
    Record = 1,
    Play = 2,
    Overdub = 3,
    Stop = 4,
    Clear = 5,
    Load = 6,
    Undo = 7,
};

/**
 * Mono loop buffer with a Record/Play/Overdub state machine, plus an
 * integrated rhythm section (metronome click + drum machine).
 *
 * Rhythm/loop sync: the bar phase is derived from the loop position while a
 * loop plays, so clicks and drums re-align with the loop start on every
 * repetition and can never drift. While metronome/drums/count-in are active
 * during recording, the loop length is quantized to whole 4/4 bars when the
 * loop is closed.
 *
 * Record start is grid-synced: when a rhythm clock is already audible
 * (free-running drums/metronome, or an old loop during re-record), a Record
 * command waits in CountIn until the NEXT bar line before recording begins —
 * starting the grid at the button press instead would shift the drums by the
 * press offset and make an auto-closed loop end early relative to what the
 * player hears. With count-in enabled the wait is extended by one full bar;
 * without a running clock the count-in is two full bars of clicks.
 *
 * Whenever a recording is closed ON the bar line (auto-loop, or a close
 * command that arrived before the line), the player is typically still
 * sounding — ring-out, a slightly late last hit, the phrase carrying into
 * the repeat. Input keeps being folded onto the loop start for half a bar
 * after the close so that material survives the seam, mirroring the
 * overhang fold of a close command that arrives after the line.
 *
 * Latency compensation (setLatencyFrames, off by default): with a slow output
 * such as a Bluetooth speaker the player hears — and plays along to — what the
 * engine rendered L frames ago. The engine clock is the output side; every
 * input frame is written to the position that was rendered L frames earlier. A
 * take without a running clock is recorded as played, and its playback starts
 * L frames in, so the first repeat is heard in time instead of L late.
 *
 * Threading model:
 *  - prepare() is called from an app thread while the streams are stopped.
 *  - process() is called ONLY from the real-time audio callback. It never
 *    allocates, locks or logs.
 *  - sendCommand() may be called from any thread; commands are handed to the
 *    audio thread through a single atomic slot (last write wins) and applied
 *    at the next block boundary.
 */
class LooperEngine {
public:
    static constexpr int32_t kMaxBars = 32;
    static constexpr int32_t kMaxArrangementSteps = 32;
    static constexpr int32_t kMinCountInBars = 1;
    static constexpr int32_t kMaxCountInBars = 4;
    static constexpr int8_t kEmptyStep = -1;

    static constexpr uint32_t barBit(int32_t bar) {
        return (bar >= 0 && bar < kMaxBars) ? (1u << static_cast<uint32_t>(bar)) : 0u;
    }
    static constexpr uint32_t validBarsMask(int32_t bars) {
        if (bars <= 0) return 0u;
        if (bars >= kMaxBars) return 0xFFFFFFFFu;
        return (1u << static_cast<uint32_t>(bars)) - 1u;
    }

    void prepare(int32_t sampleRate, int32_t maxLoopSeconds, bool enableDrumGate = true);

    void sendCommand(LooperCommand command);

    // Any thread. Round trip in frames: rendering a sample -> hearing it, plus
    // playing a note -> its sample arriving in process(). At most one second.
    // Taken over between takes, never in the middle of one.
    void setLatencyFrames(int32_t frames) {
        mLatencyWanted.store(frames, std::memory_order_relaxed);
    }

    // App thread, before prepare(). One level of undo/redo for the last overdub
    // (LooperCommand::Undo toggles).
    void setUndoEnabled(bool enabled) { mUndoWanted = enabled; }
    bool canUndo() const { return mSharedCanUndo.load(std::memory_order_relaxed); }
    bool isUndone() const { return mSharedUndone.load(std::memory_order_relaxed); }

    // Audio thread only. input/output are mono, numFrames samples each.
    // When rhythmOut is null, output receives loop playback plus click/drums.
    // When rhythmOut is non-null, output receives only the loop playback and
    // rhythmOut receives the click/drums separately (so callers can apply
    // post-loop effects to the loop alone). Monitoring is mixed in by the caller.
    void process(const float* input, float* output, int32_t numFrames,
                 float* rhythmOut = nullptr);

    // App thread: copy the current loop into dest (up to maxSamples mono
    // samples). Returns the number of samples copied. No reallocation
    // happens outside prepare(), so the read itself is safe while the
    // engine runs — but a copy taken during recording/overdubbing is a
    // best-effort snapshot: the audio thread may concurrently write single
    // floats (which do not tear on ARM/x86), so a few samples around the
    // write position may already contain the new take. The caller must
    // serialize against prepare().
    int32_t copyLoop(float* dest, int32_t maxSamples) const;

    // App thread: replace the loop with the given mono samples and start
    // playback. Parks the state machine in Empty first so the audio thread
    // does not touch the buffer during the copy; requires a running stream
    // (commands are only consumed by the audio callback). The caller must
    // serialize against prepare().
    bool loadLoop(const float* data, int32_t numSamples);

    // App thread, after a take closed: builds a second version of the loop
    // with the click/drums the mic picked up from the speakers gated out
    // (DrumGate.h). The original stays; setDrumFilterEnabled() switches
    // between the two with a short crossfade, and overdubs go onto both.
    // Returns false when there was nothing to filter or the loop changed
    // meanwhile. A new take, Clear or Load drops the filtered version. The
    // caller must serialize against prepare().
    bool prepareDrumFilter();

    // Plays (and saves) the filtered version once there is one.
    void setDrumFilterEnabled(bool enabled) {
        mDrumFilterOn.store(enabled, std::memory_order_relaxed);
    }
    bool drumFilterReady() const { return mCleanReady.load(std::memory_order_acquire); }

    RhythmSection& rhythm() { return mRhythm; }

    void setCountInEnabled(bool enabled) {
        mCountInEnabled.store(enabled, std::memory_order_relaxed);
    }
    void setCountInBars(int32_t bars) {
        mCountInBars.store(std::clamp(bars, kMinCountInBars, kMaxCountInBars),
                           std::memory_order_relaxed);
    }
    int32_t countInBars() const { return mCountInBars.load(std::memory_order_relaxed); }

    // Playback volume of the loop track only (recording stays full-scale so
    // the loop content itself is not attenuated). Changes glide over a few ms,
    // so muting the loop mid-phrase (gain 0) does not click.
    void setLoopGain(float gain) { mLoopGain.store(gain, std::memory_order_relaxed); }

    // Post-close fold (see class comment). Off for looping through a room
    // mic and speakers: there the mic also hears the loop restarting, and the
    // fold would lay that onto the loop start a second time.
    void setPostCloseFoldEnabled(bool enabled) {
        mFoldEnabled.store(enabled, std::memory_order_relaxed);
    }

    // > 0: recording auto-closes after that many bars; 0 = off.
    void setAutoLoopBars(int32_t bars) {
        mAutoLoopBars.store(bars, std::memory_order_relaxed);
    }

    LooperState state() const {
        return static_cast<LooperState>(mState.load(std::memory_order_relaxed));
    }
    int32_t positionFrames() const { return mSharedPosition.load(std::memory_order_relaxed); }
    int32_t countInBar() const { return mSharedCountInBar.load(std::memory_order_relaxed); }
    int32_t loopLengthFrames() const { return mSharedLoopLength.load(std::memory_order_relaxed); }
    int32_t maxLoopFrames() const { return mMaxFrames; }

    // ---- Bar arrangement sequencer (UI thread API, lock-free with audio thread) ----
    int32_t recordedBars() const { return mSharedRecordedBars.load(std::memory_order_acquire); }
    int32_t barLengthFrames() const { return mSharedBarLengthFrames.load(std::memory_order_acquire); }
    int32_t arrangementLength() const { return mArrangementLen.load(std::memory_order_acquire); }
    int32_t currentArrangementStep() const {
        return mSharedArrangementStep.load(std::memory_order_relaxed);
    }
    int32_t currentBarFrame() const { return mSharedBarFrame.load(std::memory_order_relaxed); }
    int8_t arrangementStep(int32_t step) const;
    void setArrangementStep(int32_t step, int8_t sourceBar);
    uint32_t arrangementStepMask(int32_t step) const;
    void setArrangementStepMask(int32_t step, uint32_t mask);
    void toggleArrangementStepBar(int32_t step, int32_t barIndex);
    void setArrangementStepBar(int32_t step, int32_t barIndex, bool enabled);
    void setArrangementLength(int32_t len);
    void swapArrangementSteps(int32_t a, int32_t b);
    void moveArrangementStep(int32_t from, int32_t to);
    void duplicateArrangementStep(int32_t step);
    void removeArrangementStep(int32_t step);
    void resetArrangement();
    void computeBarLevels(float* outLevels, int32_t maxBars) const;

private:
    void applyCommand(LooperCommand command, const RhythmParams& rp);
    void startRecording(const RhythmParams& rp);
    void armAutoClose(const RhythmParams& rp);
    void finalizeLoop(int32_t framesPerBar);
    void finalizeLoopQuantized(const RhythmParams& rp);
    void initBarsAndArrangement(int32_t framesPerBar, int32_t initialOffsetFrames = 0);
    void clearBarsAndArrangement();
    void beginTake(int32_t position);
    void beginTail(int32_t written, int32_t length);
    int32_t routeInput(int32_t position);
    void beginOverdubLayer();
    void toggleUndo();
    void resetUndo();
    void overdub(int32_t pos, float in, bool cleanReady);
    void fadeInPlayback(float from);
    // Loop sample with an undone overdub taken out.
    float loopSample(int32_t pos) const {
        return (!mUndoTag.empty() && mLayerUndone[mUndoTag[pos]] != 0) ? mUndoBuffer[pos]
                                                                      : mBuffer[pos];
    }
    // The same for the drum-filtered version.
    float cleanSample(int32_t pos) const {
        return (!mCleanUndoBuffer.empty() && mLayerUndone[mUndoTag[pos]] != 0)
                ? mCleanUndoBuffer[pos]
                : mCleanBuffer[pos];
    }
    // Loop sample at pos as heard: original, filtered, or the crossfade between.
    float playbackSample(int32_t pos) const {
        const float original = loopSample(pos);
        return (mCleanMixNow > 0.0f && !mCleanBuffer.empty())
                ? original + (cleanSample(pos) - original) * mCleanMixNow
                : original;
    }
    void setState(LooperState state) {
        mState.store(static_cast<int32_t>(state), std::memory_order_relaxed);
    }

    std::vector<float> mBuffer;      // mono samples, allocated in prepare()
    std::vector<float> mCleanBuffer; // mBuffer with the drums gated out, valid while mCleanReady
    float mCleanMixNow = 0.0f;       // audio thread only, 0 = original, 1 = filtered
    // What went to the speakers, for prepareDrumFilter(). mRefBuffer runs
    // alongside mBuffer during a take; mHistory is a ring of the most recent
    // output, copied to mRefPre when a take starts (the mic hears it late).
    std::vector<float> mRefBuffer;
    std::vector<float> mHistory;
    std::vector<float> mRefPre;
    int32_t mHistoryPos = 0;         // audio thread only
    bool mTakePending = false;       // audio thread only, snapshot history on 1st frame
    int32_t mSampleRate = 0;
    int32_t mMaxFrames = 0;
    int32_t mLoopLength = 0;         // audio thread only
    int32_t mPosition = 0;           // audio thread only
    int32_t mCountInPos = 0;         // audio thread only, frames into count-in/wait
    int32_t mCountInTarget = 0;      // audio thread only, count-in length in frames
    int32_t mCountInPhase = 0;       // audio thread only, bar phase during count-in
    bool mCountInClicks = false;     // audio thread only, count-in adds clicks
    int32_t mFreeClock = 0;          // audio thread only, bar phase w/o a loop
    int32_t mPendingClose = 0;       // audio thread only, close loop at this frame
    int32_t mFoldRemaining = 0;      // audio thread only, post-close input frames
                                     // still folded onto the loop start
    bool mSyncRecording = false;     // audio thread only, quantize this recording
    float mLoopGainNow = 1.0f;       // audio thread only, smoothed mLoopGain
    float mLoopGainCoeff = 1.0f;     // audio thread only, per-frame glide factor
    int32_t mRecordedBars = 0;       // audio thread only
    int32_t mBarLengthFrames = 0;    // audio thread only
    int32_t mArrStep = 0;            // audio thread only
    int32_t mArrFrameInBar = 0;      // audio thread only
    float mLastLoopSample = 0.0f;    // audio thread only
    float mJumpFadeFrom = 0.0f;      // audio thread only
    int32_t mJumpFadeRemaining = 0;  // audio thread only
    int32_t mJumpFadeTotal = 1;      // audio thread only
    int8_t mPrevPlayedBar = kEmptyStep; // audio thread only

    // Latency compensation, audio thread only. mRoute is a ring of the loop
    // positions rendered most recently (-1 = none): the input arriving now
    // belongs to the entry mLatency frames back.
    std::vector<int32_t> mRoute;
    int32_t mRoutePos = 0;
    int32_t mLatency = 0;
    int32_t mTailRemaining = 0;      // end of a closed take still arriving

    // Undo, audio thread only. mUndoTag says which overdub layer touched a
    // sample last, mUndoBuffer holds its value from before that layer.
    bool mUndoWanted = false;
    std::vector<float> mUndoBuffer;
    std::vector<float> mCleanUndoBuffer;  // the same for mCleanBuffer
    std::vector<uint16_t> mUndoTag;
    std::vector<uint8_t> mLayerUndone;
    int32_t mLayer = 0;              // newest layer, 0 = none
    bool mLayerValid = false;        // the newest layer belongs to this loop

    RhythmSection mRhythm;

    std::atomic<int32_t> mCommand{static_cast<int32_t>(LooperCommand::None)};
    std::atomic<int32_t> mState{static_cast<int32_t>(LooperState::Empty)};
    std::atomic<int32_t> mSharedPosition{0};
    std::atomic<int32_t> mSharedCountInBar{0};
    std::atomic<int32_t> mSharedLoopLength{0};
    std::atomic<int32_t> mPendingLoadLength{0};
    std::atomic<bool> mCountInEnabled{false};
    std::atomic<int32_t> mCountInBars{1};
    std::atomic<float> mLoopGain{1.0f};
    std::atomic<int32_t> mAutoLoopBars{0};
    std::atomic<bool> mFoldEnabled{true};
    std::atomic<int32_t> mTake{0};   // counts takes, so prepareDrumFilter() notices a new one
    std::atomic<bool> mCleanReady{false};
    std::atomic<bool> mDrumFilterOn{true};
    std::atomic<int32_t> mLatencyWanted{0};
    std::atomic<bool> mSharedCanUndo{false};
    std::atomic<bool> mSharedUndone{false};

    std::array<std::atomic<uint32_t>, kMaxArrangementSteps> mArrangement{};
    std::atomic<int32_t> mArrangementLen{0};
    std::atomic<int32_t> mSharedRecordedBars{0};
    std::atomic<int32_t> mSharedBarLengthFrames{0};
    std::atomic<int32_t> mSharedArrangementStep{0};
    std::atomic<int32_t> mSharedBarFrame{0};
};
