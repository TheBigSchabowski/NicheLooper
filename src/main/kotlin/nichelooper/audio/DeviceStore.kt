package nichelooper.audio

import nichelooper.platform.Platform
import nichelooper.platform.UserDirs
import java.io.File
import java.util.Properties

/** Remembers the chosen input and outputs, by name, for the next start. */
object DeviceStore {
    data class Devices(val input: String? = null, val outputs: List<String> = emptyList())

    private val file: File =
        if (Platform.isMac) {
            File(System.getProperty("user.home"), "Library/Application Support/NicheLooper/devices.properties")
        } else {
            File(UserDirs.dataHome(), "NicheLooper/devices.properties")
        }

    fun load(): Devices = runCatching {
        val properties = Properties()
        if (file.isFile) file.reader().use(properties::load)
        // "output", "output.1", "output.2", …
        val outputs = generateSequence(0) { it + 1 }.map { properties.getProperty(outputKey(it)) }
            .takeWhile { it != null }.filterNotNull().toList()
        Devices(properties.getProperty("input"), outputs)
    }.getOrDefault(Devices())

    fun save(devices: Devices): Boolean = runCatching {
        file.parentFile?.mkdirs()
        val properties = Properties()
        devices.input?.let { properties.setProperty("input", it) }
        devices.outputs.forEachIndexed { i, name -> properties.setProperty(outputKey(i), name) }
        file.writer().use { properties.store(it, "NicheLooper devices") }
        true
    }.getOrDefault(false)

    private fun outputKey(i: Int) = if (i == 0) "output" else "output.$i"
}
