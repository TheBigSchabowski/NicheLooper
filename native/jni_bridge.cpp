#include <jni.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "PlatformEngine.h"

namespace {
PlatformAudioEngine gEngine;

std::vector<float> toVector(JNIEnv* env, jfloatArray array) {
    std::vector<float> v(static_cast<size_t>(env->GetArrayLength(array)));
    env->GetFloatArrayRegion(array, 0, static_cast<jsize>(v.size()), v.data());
    return v;
}

jobjectArray toStringArray(JNIEnv* env, const std::vector<std::string>& strings) {
    jclass stringClass = env->FindClass("java/lang/String");
    jobjectArray result = env->NewObjectArray(
            static_cast<jsize>(strings.size()), stringClass, nullptr);
    for (size_t i = 0; i < strings.size(); ++i) {
        jstring s = env->NewStringUTF(strings[i].c_str());
        env->SetObjectArrayElement(result, static_cast<jsize>(i), s);
        env->DeleteLocalRef(s);
    }
    return result;
}
}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeRefreshDevices(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.refreshDevices() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobjectArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetInputDeviceNames(JNIEnv* env, jobject /*thiz*/) {
    return toStringArray(env, gEngine.inputDeviceNames());
}

JNIEXPORT jobjectArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetOutputDeviceNames(JNIEnv* env, jobject /*thiz*/) {
    return toStringArray(env, gEngine.outputDeviceNames());
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetDefaultInputIndex(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.defaultInputIndex();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetDefaultOutputIndex(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.defaultOutputIndex();
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeStart(
        JNIEnv* /*env*/, jobject /*thiz*/, jint inputIndex, jint outputIndex) {
    return gEngine.start(inputIndex, outputIndex) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeStop(JNIEnv* /*env*/, jobject /*thiz*/) {
    gEngine.stop();
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeIsRunning(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.isRunning() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeIsDisconnected(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.isDisconnected() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSendCommand(
        JNIEnv* /*env*/, jobject /*thiz*/, jint command) {
    gEngine.looper().sendCommand(static_cast<LooperCommand>(command));
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetState(JNIEnv* /*env*/, jobject /*thiz*/) {
    return static_cast<jint>(gEngine.looper().state());
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetPositionFrames(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().positionFrames();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetLoopLengthFrames(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().loopLengthFrames();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetMaxLoopFrames(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().maxLoopFrames();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetSampleRate(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.sampleRate();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetFramesPerBurst(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.framesPerBurst();
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeLoadLoop(
        JNIEnv* env, jobject /*thiz*/, jfloatArray samples) {
    const jsize length = env->GetArrayLength(samples);
    jfloat* ptr = env->GetFloatArrayElements(samples, nullptr);
    if (ptr == nullptr) {
        return JNI_FALSE;
    }
    const bool ok = gEngine.loadLoop(ptr, static_cast<int32_t>(length));
    env->ReleaseFloatArrayElements(samples, ptr, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeCopyLoop(
        JNIEnv* env, jobject /*thiz*/, jfloatArray dest) {
    const jsize capacity = env->GetArrayLength(dest);
    jfloat* ptr = env->GetFloatArrayElements(dest, nullptr);
    if (ptr == nullptr) {
        return 0;
    }
    const int32_t copied = gEngine.copyLoop(ptr, static_cast<int32_t>(capacity));
    env->ReleaseFloatArrayElements(dest, ptr, 0);
    return copied;
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativePrepareDrumFilter(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.prepareDrumFilter() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetDrumFilter(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled) {
    gEngine.looper().setDrumFilterEnabled(enabled == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeIsDrumFilterReady(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().drumFilterReady() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloat JNICALL
Java_nichelooper_audio_AudioEngine_nativeReadInputPeak(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.readInputPeak();
}

JNIEXPORT jfloat JNICALL
Java_nichelooper_audio_AudioEngine_nativeReadFxPeak(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.readFxPeak();
}

JNIEXPORT jfloat JNICALL
Java_nichelooper_audio_AudioEngine_nativeReadOutputPeak(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.readOutputPeak();
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetMonitor(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled) {
    gEngine.setMonitorEnabled(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetInputGain(
        JNIEnv* /*env*/, jobject /*thiz*/, jfloat gain) {
    gEngine.setInputGain(gain);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetOutputGain(
        JNIEnv* /*env*/, jobject /*thiz*/, jfloat gain) {
    gEngine.setOutputGain(gain);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetBpm(
        JNIEnv* /*env*/, jobject /*thiz*/, jint bpm) {
    gEngine.looper().rhythm().setBpm(bpm);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetMetronome(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled) {
    gEngine.looper().rhythm().setMetronomeEnabled(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetDrums(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled) {
    gEngine.looper().rhythm().setDrumsEnabled(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetDrumsMuted(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean muted) {
    gEngine.looper().rhythm().setDrumsMuted(muted == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetTimeSignature(
        JNIEnv* /*env*/, jobject /*thiz*/, jint index) {
    gEngine.looper().rhythm().setTimeSignature(index);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetGroove(
        JNIEnv* /*env*/, jobject /*thiz*/, jint index) {
    gEngine.looper().rhythm().setGroove(index);
}

// The four calls below read compile-time tables, not engine state, so they
// work before start() — the UI builds its menus from them.

JNIEXPORT jobjectArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetTimeSignatureNames(
        JNIEnv* env, jobject /*thiz*/) {
    std::vector<std::string> names;
    names.reserve(RhythmSection::kNumTimeSignatures);
    for (int32_t i = 0; i < RhythmSection::kNumTimeSignatures; ++i) {
        names.emplace_back(RhythmSection::timeSignatureName(i));
    }
    return toStringArray(env, names);
}

JNIEXPORT jintArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetBeatsPerBar(JNIEnv* env, jobject /*thiz*/) {
    jint beats[RhythmSection::kNumTimeSignatures];
    for (int32_t i = 0; i < RhythmSection::kNumTimeSignatures; ++i) {
        beats[i] = RhythmSection::beatsPerBar(i);
    }
    jintArray result = env->NewIntArray(RhythmSection::kNumTimeSignatures);
    env->SetIntArrayRegion(result, 0, RhythmSection::kNumTimeSignatures, beats);
    return result;
}

JNIEXPORT jobjectArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetGrooveNames(JNIEnv* env, jobject /*thiz*/) {
    std::vector<std::string> names;
    names.reserve(RhythmSection::kNumGrooves);
    for (int32_t i = 0; i < RhythmSection::kNumGrooves; ++i) {
        names.emplace_back(RhythmSection::grooveName(i));
    }
    return toStringArray(env, names);
}

JNIEXPORT jintArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetGrooveTimeSignatures(
        JNIEnv* env, jobject /*thiz*/) {
    jint sigs[RhythmSection::kNumGrooves];
    for (int32_t i = 0; i < RhythmSection::kNumGrooves; ++i) {
        sigs[i] = RhythmSection::grooveTimeSignature(i);
    }
    jintArray result = env->NewIntArray(RhythmSection::kNumGrooves);
    env->SetIntArrayRegion(result, 0, RhythmSection::kNumGrooves, sigs);
    return result;
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetRhythmVolume(
        JNIEnv* /*env*/, jobject /*thiz*/, jfloat volume) {
    gEngine.looper().rhythm().setVolume(volume);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetCountIn(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled) {
    gEngine.looper().setCountInEnabled(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetCountInBars(
        JNIEnv* /*env*/, jobject /*thiz*/, jint bars) {
    gEngine.looper().setCountInBars(bars);
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetCountInBar(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().countInBar();
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetLoopVolume(
        JNIEnv* /*env*/, jobject /*thiz*/, jfloat gain) {
    gEngine.looper().setLoopGain(gain);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetPostCloseFold(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled) {
    gEngine.looper().setPostCloseFoldEnabled(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetAutoLoopBars(
        JNIEnv* /*env*/, jobject /*thiz*/, jint bars) {
    gEngine.looper().setAutoLoopBars(bars);
}

// ---- Bar arrangement sequencer ----

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetRecordedBars(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().recordedBars();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetBarLengthFrames(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().barLengthFrames();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetArrangementLength(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().arrangementLength();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetCurrentArrangementStep(
        JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().currentArrangementStep();
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetCurrentBarFrame(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().currentBarFrame();
}

JNIEXPORT jintArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetArrangementSteps(JNIEnv* env, jobject /*thiz*/) {
    constexpr int32_t n = LooperEngine::kMaxArrangementSteps;
    jint buf[n];
    for (int32_t i = 0; i < n; ++i) {
        buf[i] = static_cast<jint>(gEngine.looper().arrangementStep(i));
    }
    jintArray result = env->NewIntArray(n);
    if (result != nullptr) {
        env->SetIntArrayRegion(result, 0, n, buf);
    }
    return result;
}

JNIEXPORT jfloatArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetBarLevels(JNIEnv* env, jobject /*thiz*/) {
    constexpr int32_t n = LooperEngine::kMaxBars;
    float levels[n]{};
    gEngine.looper().computeBarLevels(levels, n);
    jfloatArray result = env->NewFloatArray(n);
    if (result != nullptr) {
        env->SetFloatArrayRegion(result, 0, n, levels);
    }
    return result;
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetArrangementStep(
        JNIEnv* /*env*/, jobject /*thiz*/, jint step, jint sourceBar) {
    gEngine.looper().setArrangementStep(step, static_cast<int8_t>(sourceBar));
}

JNIEXPORT jintArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetArrangementStepMasks(JNIEnv* env, jobject /*thiz*/) {
    constexpr int32_t n = LooperEngine::kMaxArrangementSteps;
    jint buf[n];
    for (int32_t i = 0; i < n; ++i) {
        buf[i] = static_cast<jint>(gEngine.looper().arrangementStepMask(i));
    }
    jintArray result = env->NewIntArray(n);
    if (result != nullptr) {
        env->SetIntArrayRegion(result, 0, n, buf);
    }
    return result;
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetArrangementStepMask(
        JNIEnv* /*env*/, jobject /*thiz*/, jint step, jint mask) {
    gEngine.looper().setArrangementStepMask(step, static_cast<uint32_t>(mask));
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeToggleArrangementStepBar(
        JNIEnv* /*env*/, jobject /*thiz*/, jint step, jint barIndex) {
    gEngine.looper().toggleArrangementStepBar(step, barIndex);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetArrangementStepBar(
        JNIEnv* /*env*/, jobject /*thiz*/, jint step, jint barIndex, jboolean enabled) {
    gEngine.looper().setArrangementStepBar(step, barIndex, enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetArrangementLength(
        JNIEnv* /*env*/, jobject /*thiz*/, jint len) {
    gEngine.looper().setArrangementLength(len);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeMoveArrangementStep(
        JNIEnv* /*env*/, jobject /*thiz*/, jint from, jint to) {
    gEngine.looper().moveArrangementStep(from, to);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeDuplicateArrangementStep(
        JNIEnv* /*env*/, jobject /*thiz*/, jint step) {
    gEngine.looper().duplicateArrangementStep(step);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeRemoveArrangementStep(
        JNIEnv* /*env*/, jobject /*thiz*/, jint step) {
    gEngine.looper().removeArrangementStep(step);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeResetArrangement(JNIEnv* /*env*/, jobject /*thiz*/) {
    gEngine.looper().resetArrangement();
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetDrumSamples(
        JNIEnv* env, jobject /*thiz*/, jfloatArray kick, jfloatArray snare,
        jfloatArray hat, jint sourceRate) {
    gEngine.setDrumSamples(toVector(env, kick), toVector(env, snare),
                           toVector(env, hat), sourceRate);
}

// ---- Plugin chains (Audio Units on macOS, VST3 on Linux) ----

JNIEXPORT jobjectArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetEffectPluginNames(JNIEnv* env, jobject /*thiz*/) {
    return toStringArray(env, gEngine.plugins().availablePluginNames());
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeChainAddPlugin(
        JNIEnv* /*env*/, jobject /*thiz*/, jint chain, jint pluginIndex) {
    return gEngine.plugins().addPlugin(chain, pluginIndex) ? JNI_TRUE : JNI_FALSE;
}

#if defined(__linux__)
// VST3 bundles can live anywhere on disk; the user picks one in a file dialog.
JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeChainAddPluginFromPath(
        JNIEnv* env, jobject /*thiz*/, jint chain, jstring path) {
    const char* utf8 = env->GetStringUTFChars(path, nullptr);
    if (utf8 == nullptr) {
        return JNI_FALSE;
    }
    std::string nativePath(utf8);
    env->ReleaseStringUTFChars(path, utf8);
    return gEngine.plugins().addPluginFromPath(chain, nativePath) ? JNI_TRUE : JNI_FALSE;
}
#endif

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeChainRemovePlugin(
        JNIEnv* /*env*/, jobject /*thiz*/, jint chain, jint slot) {
    return gEngine.plugins().removePlugin(chain, slot) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeChainMovePlugin(
        JNIEnv* /*env*/, jobject /*thiz*/, jint chain, jint from, jint to) {
    return gEngine.plugins().movePlugin(chain, from, to) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobjectArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeChainGetPluginNames(
        JNIEnv* env, jobject /*thiz*/, jint chain) {
    return toStringArray(env, gEngine.plugins().chainPluginNames(chain));
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeOpenPluginEditor(
        JNIEnv* /*env*/, jobject /*thiz*/, jint chain, jint slot) {
    gEngine.plugins().openEditor(chain, slot);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetActiveChain(
        JNIEnv* /*env*/, jobject /*thiz*/, jint index) {
    gEngine.plugins().setActiveChain(index);
}

JNIEXPORT jint JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetActiveChain(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.plugins().activeChain();
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetLoopFxEnabled(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled) {
    gEngine.setLoopFxEnabled(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetLoopFxMix(
        JNIEnv* /*env*/, jobject /*thiz*/, jfloat mix) {
    gEngine.setLoopFxMix(mix);
}

JNIEXPORT jstring JNICALL
Java_nichelooper_audio_AudioEngine_nativeGetChainDebugReport(JNIEnv* env, jobject /*thiz*/) {
    return env->NewStringUTF(gEngine.plugins().debugReport().c_str());
}

// ---- Preset bank (all 3 chains: identity + full plugin state) ----

JNIEXPORT jbyteArray JNICALL
Java_nichelooper_audio_AudioEngine_nativeSaveBank(JNIEnv* env, jobject /*thiz*/) {
    const auto bytes = gEngine.plugins().saveBank();
    jbyteArray arr = env->NewByteArray(static_cast<jsize>(bytes.size()));
    if (arr != nullptr && !bytes.empty()) {
        env->SetByteArrayRegion(arr, 0, static_cast<jsize>(bytes.size()),
                                reinterpret_cast<const jbyte*>(bytes.data()));
    }
    return arr;
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeLoadBank(
        JNIEnv* env, jobject /*thiz*/, jbyteArray data) {
    const jsize len = env->GetArrayLength(data);
    jbyte* ptr = env->GetByteArrayElements(data, nullptr);
    if (ptr == nullptr) {
        return JNI_FALSE;
    }
    const bool ok = gEngine.plugins().loadBank(
            reinterpret_cast<const uint8_t*>(ptr), static_cast<size_t>(len));
    env->ReleaseByteArrayElements(data, ptr, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

// ---- Undo, latency, phone speakers ----------------------------------------

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeCanUndo(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().canUndo() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_nichelooper_audio_AudioEngine_nativeIsUndone(JNIEnv* /*env*/, jobject /*thiz*/) {
    return gEngine.looper().isUndone() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeSetLatencyMs(JNIEnv* /*env*/, jobject /*thiz*/, jfloat ms) {
#if defined(__APPLE__)
    if (gEngine.phonesActive()) {
        return;  // measured, see MacAudioEngine::sendToPhones()
    }
#endif
    gEngine.looper().setLatencyFrames(static_cast<int32_t>(ms * 0.001f * static_cast<float>(gEngine.sampleRate())));
}

// null unless phones are the output.
JNIEXPORT jstring JNICALL
Java_nichelooper_audio_AudioEngine_nativePhoneStatus(JNIEnv* env, jobject /*thiz*/) {
#if defined(__APPLE__)
    if (gEngine.phonesActive()) {
        if (gEngine.phonesBlocked()) {
            return env->NewStringUTF("macOS blockiert: Lokales Netzwerk f\u00fcr NicheLooper erlauben");
        }
        std::string text;
        for (const auto& phone : gEngine.phones()) {
            static const char* const sides[] = {"links", "stereo", "rechts"};
            std::string name = phone.name;  // from the network, and maybe cut within a character
            for (char& c : name) {
                if (c < 0x20 || c == 0x7f) {
                    c = '?';
                }
            }
            text += (text.empty() ? "" : ", ") + name + " (" + sides[phone.side] + ")";
        }
        if (text.empty()) {
            return env->NewStringUTF("Warte auf die Handy-App \u2026");
        }
        text += " \u00b7 " + std::to_string(static_cast<int>(gEngine.phonesDelaySeconds() * 1000.0 + 0.5)) + " ms";
        return env->NewStringUTF(text.c_str());
    }
#endif
    (void)env;
    return nullptr;
}

// ---- Process shutdown -----------------------------------------------------

// Called from the JVM shutdown hook (every quit path: window close, Cmd+Q,
// SIGTERM). Stops the audio device and then ends the process with _Exit(),
// i.e. WITHOUT running atexit handlers and static destructors.
//
// Why the hard exit: hosted AU plugins keep their own threads running for the
// whole session (JUCE-based ones — Neural DSP Archetypes & Co. — have a
// "JUCE Timer" thread). A normal exit() runs __cxa_finalize, which tears down
// the plugin bundles' globals underneath those still-live threads, while the
// JVM has already parked the main thread at a safepoint — so the main run
// loop no longer pumps and our own editor-window teardown (dispatch_sync)
// would deadlock on top of it. The plugin thread then faults, the JVM signal
// handler turns that into a fatal error report and macOS shows the
// "NicheLooper quit unexpectedly" dialog on every single quit. On Linux the
// plugin UI thread and the plugins' own threads would likewise keep running
// while libraries unload.
//
// Nothing of ours needs that teardown: loops and chain presets are written
// only on explicit user action, and the OS reclaims audio device, memory and
// windows. Stopping the device is the one step that must still happen
// synchronously, so the CoreAudio callback is provably done first.
JNIEXPORT void JNICALL
Java_nichelooper_audio_AudioEngine_nativeShutdown(JNIEnv* /*env*/, jobject /*thiz*/) {
    // Watchdog: should stop() ever block (CoreAudio hiccup, lock held by a
    // start still in flight), quit anyway instead of hanging on the last
    // window.
    std::thread([] {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        std::_Exit(0);
    }).detach();

    gEngine.stop();
    std::fflush(nullptr);
    std::_Exit(0);
}

}  // extern "C"
