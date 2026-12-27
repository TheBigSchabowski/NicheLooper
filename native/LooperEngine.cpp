#include "LooperEngine.h"

#include "DrumGate.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace {
inline int32_t ctz32(uint32_t x) {
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<int32_t>(__builtin_ctz(x));
#else
    int32_t b = 0;
    while ((x & 1u) == 0u) {
        x >>= 1u;
        ++b;
    }
    return b;
#endif
}
}  // namespace

void LooperEngine::prepare(int32_t sampleRate, int32_t maxLoopSeconds, bool enableDrumGate) {
    mMaxFrames = sampleRate * maxLoopSeconds;
    mBuffer.assign(static_cast<size_t>(mMaxFrames), 0.0f);
    if (enableDrumGate) {
        mCleanBuffer.assign(static_cast<size_t>(mMaxFrames), 0.0f);
        mRefBuffer.assign(static_cast<size_t>(mMaxFrames), 0.0f);
        // Half a second covers output + input latency + air, phones included.
        mHistory.assign(static_cast<size_t>(sampleRate / 2), 0.0f);
        mRefPre.assign(mHistory.size(), 0.0f);
    } else {
        std::vector<float>().swap(mCleanBuffer);
        std::vector<float>().swap(mRefBuffer);
        std::vector<float>().swap(mHistory);
        std::vector<float>().swap(mRefPre);
    }
    mCleanReady.store(false, std::memory_order_relaxed);
    mCleanMixNow = 0.0f;
    mHistoryPos = 0;
    mTakePending = false;
    mSampleRate = sampleRate;
    mLoopLength = 0;
    mPosition = 0;
    mCountInPos = 0;
    mCountInTarget = 0;
    mCountInPhase = 0;
    mCountInClicks = false;
    mFreeClock = 0;
    mPendingClose = 0;
    mFoldRemaining = 0;
    mSyncRecording = false;
    mLastLoopSample = 0.0f;
    mJumpFadeFrom = 0.0f;
    mJumpFadeRemaining = 0;
    mJumpFadeTotal = 1;
    mPrevPlayedBar = kEmptyStep;
    clearBarsAndArrangement();
    // One-pole glide with a ~5 ms time constant.
    mLoopGainCoeff = 1.0f - std::exp(-1.0f / (0.005f * static_cast<float>(sampleRate)));
    mLoopGainNow = mLoopGain.load(std::memory_order_relaxed);
    mRhythm.prepare(sampleRate);
    mSharedPosition.store(0, std::memory_order_relaxed);
    mSharedCountInBar.store(0, std::memory_order_relaxed);
    mSharedLoopLength.store(0, std::memory_order_relaxed);
    mState.store(static_cast<int32_t>(LooperState::Empty), std::memory_order_relaxed);
    mCommand.store(static_cast<int32_t>(LooperCommand::None), std::memory_order_relaxed);
}

int32_t LooperEngine::copyLoop(float* dest, int32_t maxSamples) const {
    const int32_t n = std::min(loopLengthFrames(), maxSamples);
    if (n <= 0) {
        return 0;
    }
    // Save what is heard: the filtered version while the drum filter is on.
    const bool clean = mCleanReady.load(std::memory_order_acquire) &&
                       mDrumFilterOn.load(std::memory_order_relaxed);
    std::copy_n(clean ? mCleanBuffer.data() : mBuffer.data(), n, dest);
    return n;
}

void LooperEngine::sendCommand(LooperCommand command) {
    mCommand.store(static_cast<int32_t>(command), std::memory_order_release);
}

bool LooperEngine::loadLoop(const float* data, int32_t numSamples) {
    if (numSamples <= 0 || numSamples > mMaxFrames) {
        return false;
    }
    // Park the state machine: in Empty the audio thread neither reads nor
    // writes the buffer. The Clear command is consumed at the next block
    // boundary (blocks are a few ms); poll up to ~200 ms instead of trusting
    // a single fixed sleep so a scheduling hiccup cannot fail the load.
    sendCommand(LooperCommand::Clear);
    for (int attempt = 0; attempt < 40 && state() != LooperState::Empty; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (state() != LooperState::Empty) {
        // Stream not processing (or a user command raced us) — abort rather
        // than write a buffer the audio thread might be using.
        return false;
    }
    std::copy_n(data, numSamples, mBuffer.begin());
    mPendingLoadLength.store(numSamples, std::memory_order_release);
    sendCommand(LooperCommand::Load);
    return true;
}

bool LooperEngine::prepareDrumFilter() {
    if (mRefBuffer.empty() || mCleanBuffer.empty()) {
        return false;
    }
    const LooperState s = state();
    if (s != LooperState::Playing && s != LooperState::Stopped &&
        s != LooperState::Overdubbing) {
        return false;
    }
    const int32_t take = mTake.load(std::memory_order_acquire);
    const int32_t length = loopLengthFrames();
    const auto pre = static_cast<int32_t>(mRefPre.size());
    if (length <= 0) {
        return false;
    }
    const auto unchanged = [&] {
        return mTake.load(std::memory_order_acquire) == take && loopLengthFrames() == length &&
               state() != LooperState::Empty;
    };

    std::vector<float> recorded(mBuffer.begin(), mBuffer.begin() + length);
    std::vector<float> ref(static_cast<size_t>(pre) + length);
    std::copy(mRefPre.begin(), mRefPre.end(), ref.begin());
    std::copy_n(mRefBuffer.begin(), length, ref.begin() + pre);
    const std::vector<float> clean =
            drum_gate::apply(recorded.data(), length, ref.data(), pre, mSampleRate);
    if (clean.empty() || !unchanged()) {
        return false;
    }

    // The audio thread leaves mCleanBuffer alone until mCleanReady. An
    // overdub since the snapshot only added to mBuffer: carry it over.
    for (int32_t n = 0; n < length; ++n) {
        mCleanBuffer[n] = std::clamp(clean[n] + (mBuffer[n] - recorded[n]), -1.0f, 1.0f);
    }
    if (!unchanged()) {
        return false;
    }
    mCleanReady.store(true, std::memory_order_release);
    if (!unchanged()) {
        // A new take started in between; its start already dropped the flag
        // or will — make sure the stale version is never played.
        mCleanReady.store(false, std::memory_order_release);
        return false;
    }
    return true;
}

void LooperEngine::clearBarsAndArrangement() {
    mRecordedBars = 0;
    mBarLengthFrames = 0;
    mArrStep = 0;
    mArrFrameInBar = 0;
    mLastLoopSample = 0.0f;
    mJumpFadeRemaining = 0;
    mPrevPlayedBar = kEmptyStep;
    for (auto& slot : mArrangement) {
        slot.store(0u, std::memory_order_release);
    }
    mArrangementLen.store(0, std::memory_order_release);
    mSharedRecordedBars.store(0, std::memory_order_release);
    mSharedBarLengthFrames.store(0, std::memory_order_release);
    mSharedArrangementStep.store(0, std::memory_order_relaxed);
    mSharedBarFrame.store(0, std::memory_order_relaxed);
}

void LooperEngine::initBarsAndArrangement(int32_t framesPerBar, int32_t initialOffsetFrames) {
    if (mLoopLength <= 0) {
        clearBarsAndArrangement();
        return;
    }
    if (framesPerBar > 0 && mLoopLength >= framesPerBar / 2) {
        const int32_t bars = std::clamp(
                static_cast<int32_t>((static_cast<int64_t>(mLoopLength) + framesPerBar / 2) /
                                     framesPerBar),
                1, kMaxBars);
        mRecordedBars = bars;
        mBarLengthFrames = std::max(1, mLoopLength / bars);
    } else {
        mRecordedBars = 1;
        mBarLengthFrames = mLoopLength;
    }
    for (int32_t i = 0; i < kMaxArrangementSteps; ++i) {
        mArrangement[i].store(i < mRecordedBars ? barBit(i) : 0u,
                              std::memory_order_release);
    }
    mArrangementLen.store(mRecordedBars, std::memory_order_release);
    mArrStep = 0;
    mArrFrameInBar = mBarLengthFrames > 0 ? (initialOffsetFrames % mBarLengthFrames) : 0;
    mPrevPlayedBar = 0;
    mJumpFadeRemaining = 0;
    mLastLoopSample = 0.0f;
    mSharedRecordedBars.store(mRecordedBars, std::memory_order_release);
    mSharedBarLengthFrames.store(mBarLengthFrames, std::memory_order_release);
    mSharedArrangementStep.store(mArrStep, std::memory_order_relaxed);
    mSharedBarFrame.store(mArrFrameInBar, std::memory_order_relaxed);
}

void LooperEngine::finalizeLoop(int32_t framesPerBar) {
    mLoopLength = mPosition;
    mSharedLoopLength.store(mLoopLength, std::memory_order_relaxed);
    mPosition = 0;
    mPendingClose = 0;
    mFoldRemaining = 0;
    initBarsAndArrangement(framesPerBar, 0);
    // A zero-length loop (double-tap within one block) degenerates to Empty.
    setState(mLoopLength > 0 ? LooperState::Playing : LooperState::Empty);
}

void LooperEngine::finalizeLoopQuantized(const RhythmParams& rp) {
    if (!mSyncRecording || rp.framesPerBar <= 0) {
        finalizeLoop(rp.framesPerBar);
        return;
    }
    const int32_t bar = rp.framesPerBar;
    int64_t bars = (static_cast<int64_t>(mPosition) + bar / 2) / bar;  // nearest
    if (bars < 1) {
        bars = 1;
    }
    const int64_t target = bars * bar;
    if (target > mMaxFrames) {
        // Recording nearly filled the whole buffer; bar alignment is moot.
        finalizeLoop(rp.framesPerBar);
        return;
    }
    const int32_t length = static_cast<int32_t>(target);
    if (mPosition >= length) {
        // Pressed just after the bar line: fold the overhang onto the loop
        // start (the player kept playing over the repeat) and continue
        // playback in place. Overhang < half a bar by construction.
        const int32_t overhang = mPosition - length;
        for (int32_t k = 0; k < overhang; ++k) {
            mBuffer[k] = std::clamp(mBuffer[k] + mBuffer[length + k], -1.0f, 1.0f);
            if (!mRefBuffer.empty()) {
                mRefBuffer[k] += mRefBuffer[length + k];
            }
        }
        mLoopLength = length;
        mSharedLoopLength.store(length, std::memory_order_relaxed);
        initBarsAndArrangement(rp.framesPerBar, overhang);
        mPosition = overhang;
        mPendingClose = 0;
        setState(LooperState::Playing);
    } else {
        // Pressed just before the bar line: keep recording until it.
        mPendingClose = length;
    }
}

void LooperEngine::startRecording(const RhythmParams& rp) {
    // Bar phase of whatever rhythm clock is currently audible; -1 = none.
    // Without a count-in, recording must start on THAT clock's bar line and
    // the grid must keep its place: the press lands somewhere mid-bar, and
    // restarting the grid there shifts the drums by the press offset and
    // makes an auto-closed loop end early relative to what the player hears.
    // (With a count-in the grid is deliberately restarted instead — below.)
    int32_t gridPhase = -1;
    if ((rp.metronome || rp.drums) && rp.framesPerBar > 0) {
        const LooperState s = state();
        if (s == LooperState::Empty || s == LooperState::Stopped) {
            gridPhase = mFreeClock % rp.framesPerBar;
        } else if ((s == LooperState::Playing || s == LooperState::Overdubbing) &&
                   mLoopLength > 0) {
            gridPhase = mPosition % rp.framesPerBar;  // re-record: keep the groove
        }
    }

    // Replaces any existing loop. No buffer wipe needed — recording
    // overwrites and playback never reads past mLoopLength.
    mCleanReady.store(false, std::memory_order_release);
    mLoopLength = 0;
    mSharedLoopLength.store(0, std::memory_order_relaxed);
    mPosition = 0;
    mPendingClose = 0;
    clearBarsAndArrangement();

    const bool countIn =
            mCountInEnabled.load(std::memory_order_relaxed) && rp.framesPerBar > 0;
    int32_t wait = 0;
    int32_t startPhase = 0;
    if (countIn) {
        // Configurable whole bars (default 1, 1..4), restarting the grid at the press.
        const int32_t bars = std::clamp(mCountInBars.load(std::memory_order_relaxed),
                                        kMinCountInBars, kMaxCountInBars);
        wait = bars * rp.framesPerBar;
        startPhase = 0;
        // The jump to phase 0 can land on the step the sequencer is already
        // on; clear it so the downbeat is guaranteed to sound.
        mRhythm.resetStepTracking();
    } else if (gridPhase >= 0) {
        // No count-in: just finish the running bar so recording starts on
        // the bar line the player hears, grid untouched.
        wait = (rp.framesPerBar - gridPhase) % rp.framesPerBar;
        startPhase = gridPhase;
    }

    if (wait > 0) {
        mCountInPos = 0;
        mCountInTarget = wait;
        mCountInPhase = startPhase;
        mCountInClicks = countIn;  // a pure bar-line wait adds no clicks
        setState(LooperState::CountIn);
    } else {
        mSyncRecording = rp.metronome || rp.drums;
        armAutoClose(rp);
        mTakePending = true;
        setState(LooperState::Recording);
    }
}

void LooperEngine::armAutoClose(const RhythmParams& rp) {
    const int32_t bars = mAutoLoopBars.load(std::memory_order_relaxed);
    if (bars <= 0 || rp.framesPerBar <= 0) {
        return;
    }
    const int64_t target = static_cast<int64_t>(bars) * rp.framesPerBar;
    if (target <= mMaxFrames) {
        mPendingClose = static_cast<int32_t>(target);
        mSyncRecording = true;
    }
}

void LooperEngine::applyCommand(LooperCommand command, const RhythmParams& rp) {
    // Any explicit user action ends a post-close fold: Overdub would
    // otherwise write the same input twice, and Stop/Record/Play/Clear/Load
    // all move the play head away from the fold region.
    mFoldRemaining = 0;
    const LooperState s = state();
    switch (command) {
        case LooperCommand::Record:
            if (s == LooperState::Recording) {
                finalizeLoopQuantized(rp);
            } else if (s != LooperState::CountIn) {
                startRecording(rp);
            }
            break;
        case LooperCommand::Play:
            if (s == LooperState::Recording) {
                finalizeLoopQuantized(rp);
            } else if (s == LooperState::Overdubbing) {
                setState(LooperState::Playing);
            } else if (s == LooperState::Stopped && mLoopLength > 0) {
                mPosition = 0;
                mArrStep = 0;
                mArrFrameInBar = 0;
                mJumpFadeRemaining = 0;
                mLastLoopSample = 0.0f;
                setState(LooperState::Playing);
            }
            break;
        case LooperCommand::Overdub:
            if (s == LooperState::Overdubbing) {
                setState(LooperState::Playing);
            } else if (s == LooperState::Playing) {
                setState(LooperState::Overdubbing);
            } else if (s == LooperState::Stopped && mLoopLength > 0) {
                mPosition = 0;
                mArrStep = 0;
                mArrFrameInBar = 0;
                mJumpFadeRemaining = 0;
                mLastLoopSample = 0.0f;
                setState(LooperState::Overdubbing);
            }
            break;
        case LooperCommand::Stop:
            if (s == LooperState::CountIn) {
                // Cancel the count-in. The previous loop was already
                // discarded when the count-in started (same as re-record).
                // The free clock takes over at the count-in's bar phase so
                // running drums keep their place.
                setState(LooperState::Empty);
                mFreeClock = mCountInPhase;
                break;
            }
            if (s == LooperState::Recording) {
                finalizeLoop(rp.framesPerBar);  // keep what was recorded, exactly as played
                if (state() == LooperState::Playing) {
                    mPosition = 0;
                    mArrStep = 0;
                    mArrFrameInBar = 0;
                    mJumpFadeRemaining = 0;
                    mLastLoopSample = 0.0f;
                    setState(LooperState::Stopped);
                }
            } else if (s == LooperState::Playing || s == LooperState::Overdubbing) {
                mPosition = 0;
                mArrStep = 0;
                mArrFrameInBar = 0;
                mJumpFadeRemaining = 0;
                mLastLoopSample = 0.0f;
                setState(LooperState::Stopped);
            }
            mFreeClock = 0;  // metronome/drums restart on beat 1
            break;
        case LooperCommand::Clear:
            mCleanReady.store(false, std::memory_order_release);
            mLoopLength = 0;
            mSharedLoopLength.store(0, std::memory_order_relaxed);
            mPosition = 0;
            mPendingClose = 0;
            mFreeClock = 0;
            clearBarsAndArrangement();
            setState(LooperState::Empty);
            break;
        case LooperCommand::Load:
            // Buffer contents were written by the app thread while the
            // machine was parked in Empty (see loadLoop()).
            mCleanReady.store(false, std::memory_order_release);
            mLoopLength = mPendingLoadLength.load(std::memory_order_acquire);
            mSharedLoopLength.store(mLoopLength, std::memory_order_relaxed);
            mPosition = 0;
            initBarsAndArrangement(rp.framesPerBar, 0);
            setState(mLoopLength > 0 ? LooperState::Playing : LooperState::Empty);
            break;
        case LooperCommand::None:
            break;
    }
}

void LooperEngine::process(const float* input, float* output, int32_t numFrames,
                           float* rhythmOut) {
    const RhythmParams rp = mRhythm.beginBlock();

    const auto pending = static_cast<LooperCommand>(
            mCommand.exchange(static_cast<int32_t>(LooperCommand::None),
                              std::memory_order_acquire));
    if (pending != LooperCommand::None) {
        applyCommand(pending, rp);
    }

    const bool clockWanted = rp.metronome || rp.drums;
    const float loopGainTarget = mLoopGain.load(std::memory_order_relaxed);
    // Drum filter: crossfade towards the filtered loop while it is on. Without
    // a valid filtered version, play the original at once (it may be stale).
    const bool cleanReady = mCleanReady.load(std::memory_order_acquire);
    const float cleanTarget =
            cleanReady && mDrumFilterOn.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
    if (!cleanReady) {
        mCleanMixNow = 0.0f;
    }
    LooperState s = state();
    for (int32_t i = 0; i < numFrames; ++i) {
        // Snap when close, so a glide to 0 never decays into denormals.
        const float gainDiff = loopGainTarget - mLoopGainNow;
        mLoopGainNow = std::fabs(gainDiff) < 1e-5f ? loopGainTarget
                                                   : mLoopGainNow + gainDiff * mLoopGainCoeff;
        const float loopGain = mLoopGainNow;
        const float cleanDiff = cleanTarget - mCleanMixNow;
        mCleanMixNow = std::fabs(cleanDiff) < 1e-5f ? cleanTarget
                                                    : mCleanMixNow + cleanDiff * mLoopGainCoeff;
        // Bar phase for this frame; -1 = no rhythm clock running.
        int32_t phase = -1;
        // Take position recorded this frame (its speaker output is stored there); -1 = none.
        int32_t refIndex = -1;
        bool clicks = rp.metronome;
        switch (s) {
            case LooperState::Recording:
                if (mTakePending) {
                    if (!mHistory.empty()) {
                        // Speaker history up to the frame before the take, oldest first.
                        const size_t h = mHistory.size();
                        for (size_t k = 0; k < h; ++k) {
                            mRefPre[k] = mHistory[(mHistoryPos + k) % h];
                        }
                    }
                    mTakePending = false;
                    mTake.fetch_add(1, std::memory_order_release);
                }
                refIndex = mPosition;
                mBuffer[mPosition] = input[i];
                output[i] = 0.0f;
                // Recording always starts on beat 1, so the record head IS
                // the bar phase.
                if ((mSyncRecording || clockWanted) && rp.framesPerBar > 0) {
                    phase = mPosition % rp.framesPerBar;
                }
                ++mPosition;
                if (mPendingClose > 0 && mPosition >= mPendingClose) {
                    // Quantized close: the bar line has been reached. The
                    // player is still sounding, so keep folding input onto
                    // the loop start for half a bar (see class comment).
                    mLoopLength = mPendingClose;
                    mSharedLoopLength.store(mLoopLength, std::memory_order_relaxed);
                    mPosition = 0;
                    mPendingClose = 0;
                    initBarsAndArrangement(rp.framesPerBar, 0);
                    mFoldRemaining = mFoldEnabled.load(std::memory_order_relaxed)
                            ? std::min(rp.framesPerBar / 2, mLoopLength)
                            : 0;
                    setState(LooperState::Playing);
                    s = LooperState::Playing;
                } else if (mPosition >= mMaxFrames) {
                    // Buffer full: close the loop automatically.
                    finalizeLoop(rp.framesPerBar);
                    s = state();
                }
                break;
            case LooperState::Playing:
            case LooperState::Overdubbing: {
                const bool isOverdub = (s == LooperState::Overdubbing);
                if (mBarLengthFrames > 0 && mRecordedBars > 0) {
                    const int32_t arrLen = std::clamp(
                            mArrangementLen.load(std::memory_order_acquire), 1,
                            kMaxArrangementSteps);
                    if (mArrStep >= arrLen) {
                        mArrStep = 0;
                        mArrFrameInBar = 0;
                    }
                    const uint32_t validMask = validBarsMask(mRecordedBars);
                    const uint32_t mask =
                            mArrangement[mArrStep].load(std::memory_order_acquire) & validMask;
                    int32_t primaryReadPos = -1;
                    float sample = 0.0f;
                    int32_t activeCount = 0;
                    uint32_t rem = mask;
                    while (rem != 0u) {
                        const int32_t b = ctz32(rem);
                        rem &= (rem - 1u);
                        const int32_t rpBar = b * mBarLengthFrames + mArrFrameInBar;
                        if (rpBar < mLoopLength) {
                            if (primaryReadPos < 0) {
                                primaryReadPos = rpBar;
                            }
                            sample += playbackSample(rpBar);
                            ++activeCount;
                        }
                    }
                    if (activeCount > 1) {
                        sample = std::clamp(sample, -1.0f, 1.0f);
                    }
                    if (mJumpFadeRemaining > 0) {
                        const float t = 1.0f - static_cast<float>(mJumpFadeRemaining) /
                                                       static_cast<float>(mJumpFadeTotal);
                        sample = mJumpFadeFrom * (1.0f - t) + sample * t;
                        --mJumpFadeRemaining;
                    }
                    mLastLoopSample = sample;
                    output[i] = sample * loopGain;

                    if (!isOverdub && mFoldRemaining > 0) {
                        if (mArrFrameInBar < mLoopLength) {
                            mBuffer[mArrFrameInBar] =
                                    std::clamp(mBuffer[mArrFrameInBar] + input[i], -1.0f, 1.0f);
                        }
                        --mFoldRemaining;
                    } else if (isOverdub && primaryReadPos >= 0 && primaryReadPos < mLoopLength) {
                        mBuffer[primaryReadPos] =
                                std::clamp(mBuffer[primaryReadPos] + input[i], -1.0f, 1.0f);
                        if (cleanReady && !mCleanBuffer.empty()) {
                            mCleanBuffer[primaryReadPos] =
                                    std::clamp(mCleanBuffer[primaryReadPos] + input[i], -1.0f, 1.0f);
                        }
                    }

                    if (clockWanted && rp.framesPerBar > 0) {
                        phase = mArrFrameInBar % rp.framesPerBar;
                    }
                    mPosition = (primaryReadPos >= 0) ? primaryReadPos : mArrFrameInBar;
                    if (++mArrFrameInBar >= mBarLengthFrames) {
                        mArrFrameInBar = 0;
                        const uint32_t prevMask = mask;
                        if (++mArrStep >= arrLen) {
                            mArrStep = 0;
                        }
                        const uint32_t nextMask =
                                mArrangement[mArrStep].load(std::memory_order_acquire) & validMask;
                        const bool singlePrev =
                                (prevMask != 0u) && ((prevMask & (prevMask - 1u)) == 0u);
                        const bool singleNext =
                                (nextMask != 0u) && ((nextMask & (nextMask - 1u)) == 0u);
                        const bool contiguous = singlePrev && singleNext &&
                                                prevMask != 0x80000000u &&
                                                nextMask == (prevMask << 1);
                        if (!contiguous) {
                            mJumpFadeFrom = mLastLoopSample;
                            mJumpFadeTotal = std::max(1, std::min(128, mBarLengthFrames / 4));
                            mJumpFadeRemaining = mJumpFadeTotal;
                        }
                    }
                } else {
                    output[i] = playbackSample(mPosition) * loopGain;
                    if (!isOverdub && mFoldRemaining > 0) {
                        mBuffer[mPosition] =
                                std::clamp(mBuffer[mPosition] + input[i], -1.0f, 1.0f);
                        --mFoldRemaining;
                    } else if (isOverdub) {
                        mBuffer[mPosition] =
                                std::clamp(mBuffer[mPosition] + input[i], -1.0f, 1.0f);
                        if (cleanReady && !mCleanBuffer.empty()) {
                            mCleanBuffer[mPosition] =
                                    std::clamp(mCleanBuffer[mPosition] + input[i], -1.0f, 1.0f);
                        }
                    }
                    if (clockWanted && rp.framesPerBar > 0) {
                        phase = mPosition % rp.framesPerBar;
                    }
                    if (++mPosition >= mLoopLength) {
                        mPosition = 0;
                    }
                }
                break;
            }
            case LooperState::CountIn:
                output[i] = 0.0f;
                // The count-in / bar-line wait runs on its own bar phase so
                // already-running drums and clicks continue in time (the
                // phase was seeded from the free clock / old loop).
                phase = mCountInPhase;
                clicks = rp.metronome || mCountInClicks;
                if (++mCountInPhase >= rp.framesPerBar) {
                    mCountInPhase = 0;
                }
                if (++mCountInPos >= mCountInTarget) {
                    // Wait over: recording begins on the next frame, exactly
                    // on beat 1 of the (continuing) grid.
                    mPosition = 0;
                    mSyncRecording = true;
                    mPendingClose = 0;
                    armAutoClose(rp);
                    mTakePending = true;
                    setState(LooperState::Recording);
                    s = LooperState::Recording;
                }
                break;
            case LooperState::Empty:
            case LooperState::Stopped:
                output[i] = 0.0f;
                if (clockWanted && rp.framesPerBar > 0) {
                    // Free-running clock so you can practice to the drums
                    // without a loop. Restarts at beat 1 when re-enabled.
                    phase = mFreeClock;
                    if (++mFreeClock >= rp.framesPerBar) {
                        mFreeClock = 0;
                    }
                } else {
                    mFreeClock = 0;
                }
                break;
        }

        if (phase >= 0) {
            mRhythm.triggerStep(phase, rp.framesPerBar, clicks, rp.drums);
        } else {
            mRhythm.resetStepTracking();
        }
        const float rhythmSample = mRhythm.render();
        const float speakerSample = output[i] + rhythmSample;
        if (rhythmOut != nullptr) {
            rhythmOut[i] = rhythmSample;
        } else {
            output[i] = speakerSample;
        }

        if (refIndex >= 0 && !mRefBuffer.empty()) {
            mRefBuffer[refIndex] = speakerSample;
        }
        if (!mHistory.empty()) {
            mHistory[mHistoryPos] = speakerSample;
            if (++mHistoryPos >= static_cast<int32_t>(mHistory.size())) {
                mHistoryPos = 0;
            }
        }
    }

    // During count-in the UI shows the beat within the bar, so share the
    // bar phase rather than the raw wait counter.
    mSharedPosition.store(s == LooperState::CountIn ? mCountInPhase : mPosition,
                          std::memory_order_relaxed);
    mSharedCountInBar.store(
            (s == LooperState::CountIn && rp.framesPerBar > 0) ? (mCountInPos / rp.framesPerBar)
                                                               : 0,
            std::memory_order_relaxed);
    mSharedArrangementStep.store(mArrStep, std::memory_order_relaxed);
    mSharedBarFrame.store(mArrFrameInBar, std::memory_order_relaxed);
}

int8_t LooperEngine::arrangementStep(int32_t step) const {
    const uint32_t mask = arrangementStepMask(step) & validBarsMask(recordedBars());
    if (mask == 0u) {
        return kEmptyStep;
    }
    return static_cast<int8_t>(ctz32(mask));
}

void LooperEngine::setArrangementStep(int32_t step, int8_t sourceBar) {
    if (step < 0 || step >= kMaxArrangementSteps) {
        return;
    }
    const int32_t bars = recordedBars();
    const uint32_t mask = (sourceBar >= 0 && sourceBar < bars) ? barBit(sourceBar) : 0u;
    mArrangement[step].store(mask, std::memory_order_release);
}

uint32_t LooperEngine::arrangementStepMask(int32_t step) const {
    if (step < 0 || step >= kMaxArrangementSteps) {
        return 0u;
    }
    return mArrangement[step].load(std::memory_order_acquire);
}

void LooperEngine::setArrangementStepMask(int32_t step, uint32_t mask) {
    if (step < 0 || step >= kMaxArrangementSteps) {
        return;
    }
    const uint32_t valid = validBarsMask(recordedBars());
    mArrangement[step].store(mask & valid, std::memory_order_release);
}

void LooperEngine::toggleArrangementStepBar(int32_t step, int32_t barIndex) {
    if (step < 0 || step >= kMaxArrangementSteps) {
        return;
    }
    const uint32_t valid = validBarsMask(recordedBars());
    const uint32_t bit = barBit(barIndex) & valid;
    if (bit == 0u) {
        return;
    }
    const uint32_t cur = mArrangement[step].load(std::memory_order_acquire) & valid;
    mArrangement[step].store(cur ^ bit, std::memory_order_release);
}

void LooperEngine::setArrangementStepBar(int32_t step, int32_t barIndex, bool enabled) {
    if (step < 0 || step >= kMaxArrangementSteps) {
        return;
    }
    const uint32_t valid = validBarsMask(recordedBars());
    const uint32_t bit = barBit(barIndex) & valid;
    if (bit == 0u) {
        return;
    }
    const uint32_t cur = mArrangement[step].load(std::memory_order_acquire) & valid;
    mArrangement[step].store(enabled ? (cur | bit) : (cur & ~bit), std::memory_order_release);
}

void LooperEngine::setArrangementLength(int32_t len) {
    const int32_t bars = recordedBars();
    if (bars <= 0) {
        mArrangementLen.store(0, std::memory_order_release);
        return;
    }
    const uint32_t valid = validBarsMask(bars);
    const int32_t oldLen = mArrangementLen.load(std::memory_order_acquire);
    const int32_t clamped = std::clamp(len, 1, kMaxArrangementSteps);
    if (clamped > oldLen) {
        for (int32_t i = oldLen; i < clamped; ++i) {
            const uint32_t cur = mArrangement[i].load(std::memory_order_acquire);
            mArrangement[i].store(cur & valid, std::memory_order_release);
        }
    }
    mArrangementLen.store(clamped, std::memory_order_release);
}

void LooperEngine::swapArrangementSteps(int32_t a, int32_t b) {
    const int32_t len = arrangementLength();
    if (a < 0 || b < 0 || a >= len || b >= len || a == b) {
        return;
    }
    const uint32_t va = mArrangement[a].load(std::memory_order_acquire);
    const uint32_t vb = mArrangement[b].load(std::memory_order_acquire);
    mArrangement[a].store(vb, std::memory_order_release);
    mArrangement[b].store(va, std::memory_order_release);
}

void LooperEngine::moveArrangementStep(int32_t from, int32_t to) {
    const int32_t len = arrangementLength();
    if (from < 0 || to < 0 || from >= len || to >= len || from == to) {
        return;
    }
    const uint32_t val = mArrangement[from].load(std::memory_order_acquire);
    if (from < to) {
        for (int32_t i = from; i < to; ++i) {
            mArrangement[i].store(mArrangement[i + 1].load(std::memory_order_acquire),
                                  std::memory_order_release);
        }
    } else {
        for (int32_t i = from; i > to; --i) {
            mArrangement[i].store(mArrangement[i - 1].load(std::memory_order_acquire),
                                  std::memory_order_release);
        }
    }
    mArrangement[to].store(val, std::memory_order_release);
}

void LooperEngine::duplicateArrangementStep(int32_t step) {
    const int32_t len = arrangementLength();
    if (recordedBars() <= 0 || step < 0 || step >= len || len >= kMaxArrangementSteps) {
        return;
    }
    for (int32_t i = len; i > step + 1; --i) {
        mArrangement[i].store(mArrangement[i - 1].load(std::memory_order_acquire),
                              std::memory_order_release);
    }
    const uint32_t val = mArrangement[step].load(std::memory_order_acquire);
    mArrangement[step + 1].store(val, std::memory_order_release);
    mArrangementLen.store(len + 1, std::memory_order_release);
}

void LooperEngine::removeArrangementStep(int32_t step) {
    const int32_t len = arrangementLength();
    if (recordedBars() <= 0 || step < 0 || step >= len || len <= 1) {
        return;
    }
    for (int32_t i = step; i < len - 1; ++i) {
        mArrangement[i].store(mArrangement[i + 1].load(std::memory_order_acquire),
                              std::memory_order_release);
    }
    mArrangement[len - 1].store(0u, std::memory_order_release);
    mArrangementLen.store(len - 1, std::memory_order_release);
}

void LooperEngine::resetArrangement() {
    const int32_t bars = recordedBars();
    if (bars <= 0) {
        return;
    }
    for (int32_t i = 0; i < kMaxArrangementSteps; ++i) {
        mArrangement[i].store(i < bars ? barBit(i) : 0u,
                              std::memory_order_release);
    }
    mArrangementLen.store(bars, std::memory_order_release);
}

void LooperEngine::computeBarLevels(float* outLevels, int32_t maxBars) const {
    if (outLevels == nullptr || maxBars <= 0) {
        return;
    }
    const int32_t bars = recordedBars();
    const int32_t barLen = barLengthFrames();
    const int32_t count = std::min(bars, maxBars);
    const int32_t bufSize = static_cast<int32_t>(mBuffer.size());
    for (int32_t b = 0; b < maxBars; ++b) {
        outLevels[b] = 0.0f;
    }
    if (barLen <= 0 || bufSize <= 0) {
        return;
    }
    const int32_t stride = std::max(1, barLen / 128);
    for (int32_t b = 0; b < count; ++b) {
        const int32_t start = b * barLen;
        const int32_t end = std::min(start + barLen, bufSize);
        float peak = 0.0f;
        for (int32_t idx = start; idx < end; idx += stride) {
            const float v = std::fabs(mBuffer[idx]);
            if (v > peak) {
                peak = v;
            }
        }
        outLevels[b] = std::clamp(peak, 0.0f, 1.0f);
    }
}
