package nichelooper.audio

import nichelooper.platform.Platform
import java.nio.file.Files

/**
 * Kotlin facade over the native C++/miniaudio engine in libnichelooper
 * (.dylib on macOS with CoreAudio + Audio Units, .so on Linux with
 * PulseAudio/ALSA/JACK + VST3).
 *
 * All calls are cheap: they either flip atomics read by the audio thread or
 * read atomics written by it. start()/stop() are the only heavy calls and
 * must not be invoked from the main thread in a tight loop.
 */
object AudioEngine {

    const val MAX_BARS = 32
    const val MAX_ARRANGEMENT_STEPS = 32
    const val EMPTY_STEP = -1
    const val LOOP_FX_CHAIN = 3

    init {
        loadNativeLibrary()
        installShutdownHook()
    }

    /**
     * Every JVM exit path (window close, Cmd+Q, SIGTERM) passes through this
     * hook before the VM tears itself down. [nativeShutdown] stops the audio
     * device and then ends the process with _Exit() — deliberately skipping
     * the static destructors of the loaded AU plugin bundles.
     *
     * Without it, a normal exit() destroyed the plugin globals while the
     * plugins' own worker threads were still running (and the main run loop
     * had already stopped pumping), the JVM signal handler caught the fault
     * and macOS showed the "NicheLooper quit unexpectedly" report on every
     * quit. Nothing of ours needs the teardown: loops and presets are written
     * only on explicit user action.
     */
    private fun installShutdownHook() {
        Runtime.getRuntime().addShutdownHook(
            Thread({ nativeShutdown() }, "nichelooper-shutdown"),
        )
    }

    // The native library is packaged as a classpath resource (built by the
    // Gradle buildNative task); extract it to a temp file so System.load works
    // both from the exploded dev classpath and from a packaged jar/.app/.deb.
    private fun loadNativeLibrary() {
        val extension = if (Platform.isMac) "dylib" else "so"
        val fileName = "libnichelooper.$extension"
        val resource = AudioEngine::class.java.getResourceAsStream("/native/$fileName")
            ?: error("$fileName fehlt im Classpath — Gradle-Build ausführen (Task buildNative).")
        val temp = Files.createTempFile("libnichelooper", ".$extension")
        resource.use { input -> Files.newOutputStream(temp).use { output -> input.copyTo(output) } }
        System.load(temp.toAbsolutePath().toString())
        // deleteOnExit would never run (see installShutdownHook), so unlink
        // the copy right away — the loaded mapping stays valid on macOS and Linux.
        runCatching { Files.deleteIfExists(temp) }
    }

    // ---- Device enumeration (indices are positions in the last refresh) ----

    /** Re-enumerates the audio devices. Returns false if the audio context failed. */
    fun refreshDevices(): Boolean = nativeRefreshDevices()

    val inputDeviceNames: List<String> get() = nativeGetInputDeviceNames().toList()
    val outputDeviceNames: List<String> get() = nativeGetOutputDeviceNames().toList()
    val defaultInputIndex: Int get() = nativeGetDefaultInputIndex()
    val defaultOutputIndex: Int get() = nativeGetDefaultOutputIndex()

    /** The last output on macOS: phones on the Wi-Fi. Same text as in MacAudioEngine.cpp. */
    const val PHONES_OUTPUT = "Handy-Lautsprecher (WLAN)"

    /**
     * Opens and starts the devices with the given indices from the last
     * [refreshDevices] enumeration (< 0 or no output = system default). Several
     * outputs play at the same time on macOS; on Linux the first one counts.
     * [keepLoop]: only the devices change, the loop and all settings stay.
     * Returns false if the devices could not be opened/started.
     */
    fun start(inputIndex: Int, outputs: List<Int>, keepLoop: Boolean): Boolean =
        nativeStart(inputIndex, outputs.toIntArray(), keepLoop)

    fun stop() = nativeStop()

    val isRunning: Boolean get() = nativeIsRunning()

    /** True after the audio device disappeared; the engine must be stopped. */
    val isDisconnected: Boolean get() = nativeIsDisconnected()

    fun sendCommand(command: LooperCommand) = nativeSendCommand(command.nativeValue)

    val looperState: LooperState get() = LooperState.fromNative(nativeGetState())
    val positionFrames: Int get() = nativeGetPositionFrames()
    val countInBar: Int get() = nativeGetCountInBar()
    val loopLengthFrames: Int get() = nativeGetLoopLengthFrames()
    val maxLoopFrames: Int get() = nativeGetMaxLoopFrames()
    val sampleRate: Int get() = nativeGetSampleRate()
    val framesPerBurst: Int get() = nativeGetFramesPerBurst()

    /**
     * Snapshot of the current loop as mono float samples, or null if there
     * is no loop. Safe to call while the engine keeps running.
     */
    fun copyLoop(): FloatArray? {
        val length = loopLengthFrames
        if (length <= 0) return null
        val samples = FloatArray(length)
        val copied = nativeCopyLoop(samples)
        if (copied <= 0) return null
        return if (copied == length) samples else samples.copyOf(copied)
    }

    /**
     * Replaces the current loop with the given mono samples (at the engine
     * sample rate) and starts playback. Requires a running engine.
     */
    fun loadLoop(samples: FloatArray): Boolean = nativeLoadLoop(samples)

    /** There is an overdub that UNDO can take out or put back. */
    val canUndo: Boolean get() = nativeCanUndo()
    val isUndone: Boolean get() = nativeIsUndone()

    /**
     * How late each output is heard, in the order given to [start]; overdubs are moved
     * back by the longest. Ignored for phones on the Wi-Fi, their delay is measured. With
     * several outputs 0 means what macOS reports. Applies from the next take on.
     */
    fun setOutputLatencies(ms: List<Float>) = nativeSetOutputLatencies(ms.toFloatArray())

    /** Volume of each output, in the order given to [start]; 1 = unchanged. */
    fun setOutputVolumes(gains: List<Float>) = nativeSetOutputVolumes(gains.toFloatArray())

    /** A line per output, empty with a single ordinary one. */
    val outputStatus: String get() = nativeOutputStatus()

    /** One of several outputs went away or changed; a restart opens it again. */
    val hasLostOutput: Boolean get() = nativeHasLostOutput()

    /** Peak |sample| since the last call (reading resets the meter). */
    fun readInputPeak(): Float = nativeReadInputPeak()

    /** Post-chain peak — differs from the input peak when plugins are active. */
    fun readFxPeak(): Float = nativeReadFxPeak()
    fun readOutputPeak(): Float = nativeReadOutputPeak()

    fun setMonitor(enabled: Boolean) = nativeSetMonitor(enabled)
    fun setInputGain(gain: Float) = nativeSetInputGain(gain)
    fun setOutputGain(gain: Float) = nativeSetOutputGain(gain)

    // Rhythm section (metronome click + drum machine).
    fun setBpm(bpm: Int) = nativeSetBpm(bpm)
    fun setMetronome(enabled: Boolean) = nativeSetMetronome(enabled)
    fun setDrums(enabled: Boolean) = nativeSetDrums(enabled)

    /**
     * Silences the drums while the bar clock keeps running — a live "drop
     * out for a bar" gesture. Unmuting re-enters the groove at the current
     * step, so it always lands in time. Hits already sounding ring out; the
     * metronome is not affected.
     */
    fun setDrumsMuted(muted: Boolean) = nativeSetDrumsMuted(muted)

    /** Index into [RhythmTables.timeSignatureNames]; sets bar length + accents. */
    fun setTimeSignature(index: Int) = nativeSetTimeSignature(index)

    /**
     * Index into [RhythmTables.grooveNames] — the drum pattern played inside
     * the bar. A groove written for a different signature than the current
     * one is ignored by the engine (it falls back to that signature's first
     * groove), so the two calls can be made in either order.
     */
    fun setGroove(index: Int) = nativeSetGroove(index)

    /**
     * The engine's built-in signature and groove tables. Constant, but read
     * from native so the UI cannot drift out of sync with RhythmSection.cpp.
     * Safe to call before start().
     */
    fun rhythmTables(): RhythmTables = RhythmTables(
        timeSignatureNames = nativeGetTimeSignatureNames().toList(),
        beatsPerBar = nativeGetBeatsPerBar().toList(),
        grooveNames = nativeGetGrooveNames().toList(),
        grooveTimeSignature = nativeGetGrooveTimeSignatures().toList(),
    )

    fun setRhythmVolume(volume: Float) = nativeSetRhythmVolume(volume)
    fun setCountIn(enabled: Boolean) = nativeSetCountIn(enabled)
    fun setCountInBars(bars: Int) = nativeSetCountInBars(bars)

    /** Playback volume of the loop track (recording stays full-scale). */
    fun setLoopVolume(volume: Float) = nativeSetLoopVolume(volume)

    /**
     * Builds a version of the loop with the click/drums the mic picked up from the speakers gated
     * out (one-shot mode, built-in mic). The original stays; [setDrumFilter] switches between
     * them. Takes a moment — call off the UI thread. False when there was nothing to filter.
     */
    fun prepareDrumFilter(): Boolean = nativePrepareDrumFilter()

    /** Plays (and saves) the drum-filtered loop when there is one. */
    fun setDrumFilter(enabled: Boolean) = nativeSetDrumFilter(enabled)

    /** A drum-filtered version exists for the current loop (dropped by a new take, Clear, Load). */
    val isDrumFilterReady: Boolean get() = nativeIsDrumFilterReady()

    /** Half a bar of input folded onto the loop start after a bar-line close; off for mic + speakers. */
    fun setPostCloseFold(enabled: Boolean) = nativeSetPostCloseFold(enabled)

    /** Recording auto-closes after this many bars; 0 disables auto-loop. */
    fun setAutoLoopBars(bars: Int) = nativeSetAutoLoopBars(bars)

    // ---- Bar arrangement sequencer ----

    val recordedBars: Int get() = nativeGetRecordedBars()
    val barLengthFrames: Int get() = nativeGetBarLengthFrames()
    val arrangementLength: Int get() = nativeGetArrangementLength()
    val currentArrangementStep: Int get() = nativeGetCurrentArrangementStep()
    val currentBarFrame: Int get() = nativeGetCurrentBarFrame()

    fun arrangementSteps(): List<Int> = nativeGetArrangementSteps().toList()
    fun arrangementStepMasks(): List<Int> = nativeGetArrangementStepMasks().toList()
    fun barLevels(): List<Float> = nativeGetBarLevels().toList()
    fun setArrangementStep(step: Int, sourceBar: Int) = nativeSetArrangementStep(step, sourceBar)
    fun setArrangementStepMask(step: Int, mask: Int) = nativeSetArrangementStepMask(step, mask)
    fun toggleArrangementStepBar(step: Int, barIndex: Int) =
        nativeToggleArrangementStepBar(step, barIndex)
    fun setArrangementStepBar(step: Int, barIndex: Int, enabled: Boolean) =
        nativeSetArrangementStepBar(step, barIndex, enabled)
    fun setArrangementLength(len: Int) = nativeSetArrangementLength(len)
    fun moveArrangementStep(from: Int, to: Int) = nativeMoveArrangementStep(from, to)
    fun duplicateArrangementStep(step: Int) = nativeDuplicateArrangementStep(step)
    fun removeArrangementStep(step: Int) = nativeRemoveArrangementStep(step)
    fun resetArrangement() = nativeResetArrangement()

    fun isBarActive(mask: Int, barIndex: Int): Boolean =
        barIndex in 0 until MAX_BARS && ((mask ushr barIndex) and 1) != 0

    fun activeBarsInMask(mask: Int): List<Int> =
        (0 until MAX_BARS).filter { ((mask ushr it) and 1) != 0 }

    fun formatStepMask(mask: Int): String {
        val bars = activeBarsInMask(mask)
        return when {
            bars.isEmpty() -> "Pause"
            bars.size <= 3 -> bars.joinToString("+") { "T${it + 1}" }
            else -> "T${bars[0] + 1}+T${bars[1] + 1}… (${bars.size})"
        }
    }

    /**
     * Stages real drum one-shots (mono float at [sourceRate]) for the drum
     * machine. Call before start(); the engine converts them to its own
     * sample rate when the streams open.
     */
    fun setDrumSamples(kick: FloatArray, snare: FloatArray, hat: FloatArray, sourceRate: Int) =
        nativeSetDrumSamples(kick, snare, hat, sourceRate)

    // ---- Plugin chains (Audio Units on macOS, VST3 on Linux) ----
    // Three chains process the live input in front of the looper; the active
    // one is switched glitch-free (keys A/S/D). Plugin indices refer to the
    // most recent [effectPluginNames] enumeration.

    val effectPluginNames: List<String> get() = nativeGetEffectPluginNames().toList()

    fun chainAddPlugin(chain: Int, pluginIndex: Int): Boolean =
        nativeChainAddPlugin(chain, pluginIndex)

    /**
     * Linux only: loads a VST3 plugin from a `.vst3` bundle directory that is
     * not in one of the standard search paths and appends it to the chain.
     */
    fun chainAddPluginFromPath(chain: Int, path: String): Boolean =
        nativeChainAddPluginFromPath(chain, path)

    fun chainRemovePlugin(chain: Int, slot: Int): Boolean =
        nativeChainRemovePlugin(chain, slot)

    fun chainMovePlugin(chain: Int, from: Int, to: Int): Boolean =
        nativeChainMovePlugin(chain, from, to)

    fun chainPluginNames(chain: Int): List<String> =
        nativeChainGetPluginNames(chain).toList()

    /** Opens (or refocuses) the plugin's own editor window. */
    fun openPluginEditor(chain: Int, slot: Int) = nativeOpenPluginEditor(chain, slot)

    fun setActiveChain(index: Int) = nativeSetActiveChain(index)
    val activeChain: Int get() = nativeGetActiveChain()

    fun setLoopFxEnabled(enabled: Boolean) = nativeSetLoopFxEnabled(enabled)
    fun setLoopFxMix(mix: Float) = nativeSetLoopFxMix(mix)

    /** Render/error counters per plugin — ground truth for chain debugging. */
    val chainDebugReport: String get() = nativeGetChainDebugReport()

    // ---- Preset bank (all 3 chains) ----

    /** Snapshots all 3 chains (plugin identity + full plugin state, incl. NAM model) as bytes. */
    fun saveBank(): ByteArray = nativeSaveBank()

    /** Replaces all 3 chains from a previously saved bank. Requires a running engine. */
    fun loadBank(data: ByteArray): Boolean = nativeLoadBank(data)

    private external fun nativeRefreshDevices(): Boolean
    private external fun nativeGetInputDeviceNames(): Array<String>
    private external fun nativeGetOutputDeviceNames(): Array<String>
    private external fun nativeGetDefaultInputIndex(): Int
    private external fun nativeGetDefaultOutputIndex(): Int
    private external fun nativeStart(inputIndex: Int, outputs: IntArray, keepLoop: Boolean): Boolean
    private external fun nativeStop()
    private external fun nativeShutdown()
    private external fun nativeIsRunning(): Boolean
    private external fun nativeIsDisconnected(): Boolean
    private external fun nativeSendCommand(command: Int)
    private external fun nativeGetState(): Int
    private external fun nativeGetPositionFrames(): Int
    private external fun nativeGetLoopLengthFrames(): Int
    private external fun nativeGetMaxLoopFrames(): Int
    private external fun nativeGetSampleRate(): Int
    private external fun nativeGetFramesPerBurst(): Int
    private external fun nativeCopyLoop(dest: FloatArray): Int
    private external fun nativeLoadLoop(samples: FloatArray): Boolean
    private external fun nativeReadInputPeak(): Float
    private external fun nativeReadFxPeak(): Float
    private external fun nativeReadOutputPeak(): Float
    private external fun nativeSetMonitor(enabled: Boolean)
    private external fun nativeSetInputGain(gain: Float)
    private external fun nativeSetOutputGain(gain: Float)
    private external fun nativeSetBpm(bpm: Int)
    private external fun nativeSetMetronome(enabled: Boolean)
    private external fun nativeSetDrums(enabled: Boolean)
    private external fun nativeSetDrumsMuted(muted: Boolean)
    private external fun nativeSetTimeSignature(index: Int)
    private external fun nativeSetGroove(index: Int)
    private external fun nativeGetTimeSignatureNames(): Array<String>
    private external fun nativeGetBeatsPerBar(): IntArray
    private external fun nativeGetGrooveNames(): Array<String>
    private external fun nativeGetGrooveTimeSignatures(): IntArray
    private external fun nativeSetRhythmVolume(volume: Float)
    private external fun nativeSetCountIn(enabled: Boolean)
    private external fun nativeSetCountInBars(bars: Int)
    private external fun nativeGetCountInBar(): Int
    private external fun nativeSetLoopVolume(volume: Float)
    private external fun nativeSetPostCloseFold(enabled: Boolean)
    private external fun nativePrepareDrumFilter(): Boolean
    private external fun nativeSetDrumFilter(enabled: Boolean)
    private external fun nativeIsDrumFilterReady(): Boolean
    private external fun nativeSetAutoLoopBars(bars: Int)
    private external fun nativeGetRecordedBars(): Int
    private external fun nativeGetBarLengthFrames(): Int
    private external fun nativeGetArrangementLength(): Int
    private external fun nativeGetCurrentArrangementStep(): Int
    private external fun nativeGetCurrentBarFrame(): Int
    private external fun nativeGetArrangementSteps(): IntArray
    private external fun nativeGetArrangementStepMasks(): IntArray
    private external fun nativeGetBarLevels(): FloatArray
    private external fun nativeSetArrangementStep(step: Int, sourceBar: Int)
    private external fun nativeSetArrangementStepMask(step: Int, mask: Int)
    private external fun nativeToggleArrangementStepBar(step: Int, barIndex: Int)
    private external fun nativeSetArrangementStepBar(step: Int, barIndex: Int, enabled: Boolean)
    private external fun nativeSetArrangementLength(len: Int)
    private external fun nativeMoveArrangementStep(from: Int, to: Int)
    private external fun nativeDuplicateArrangementStep(step: Int)
    private external fun nativeRemoveArrangementStep(step: Int)
    private external fun nativeResetArrangement()
    private external fun nativeSetDrumSamples(
        kick: FloatArray,
        snare: FloatArray,
        hat: FloatArray,
        sourceRate: Int,
    )
    private external fun nativeGetEffectPluginNames(): Array<String>
    private external fun nativeChainAddPlugin(chain: Int, pluginIndex: Int): Boolean
    private external fun nativeChainAddPluginFromPath(chain: Int, path: String): Boolean
    private external fun nativeChainRemovePlugin(chain: Int, slot: Int): Boolean
    private external fun nativeChainMovePlugin(chain: Int, from: Int, to: Int): Boolean
    private external fun nativeChainGetPluginNames(chain: Int): Array<String>
    private external fun nativeOpenPluginEditor(chain: Int, slot: Int)
    private external fun nativeSetActiveChain(index: Int)
    private external fun nativeGetActiveChain(): Int
    private external fun nativeSetLoopFxEnabled(enabled: Boolean)
    private external fun nativeSetLoopFxMix(mix: Float)
    private external fun nativeGetChainDebugReport(): String
    private external fun nativeSaveBank(): ByteArray
    private external fun nativeLoadBank(data: ByteArray): Boolean
    private external fun nativeCanUndo(): Boolean
    private external fun nativeIsUndone(): Boolean
    private external fun nativeSetOutputLatencies(ms: FloatArray)
    private external fun nativeSetOutputVolumes(gains: FloatArray)
    private external fun nativeOutputStatus(): String
    private external fun nativeHasLostOutput(): Boolean
}
