package nichelooper.audio

import nichelooper.platform.Platform
import nichelooper.platform.UserDirs
import java.io.File
import java.util.Properties

/** Remembers the latency compensation per output device: a Bluetooth speaker needs its own. */
object LatencyStore {
    private val file: File =
        if (Platform.isMac) {
            File(System.getProperty("user.home"), "Library/Application Support/NicheLooper/latency.properties")
        } else {
            File(UserDirs.dataHome(), "NicheLooper/latency.properties")
        }

    fun load(): Map<String, Int> = runCatching {
        val properties = Properties()
        if (file.isFile) file.reader().use(properties::load)
        properties.entries.mapNotNull { (name, ms) ->
            ms.toString().toIntOrNull()?.let { name.toString() to it }
        }.toMap()
    }.getOrDefault(emptyMap())

    fun save(latencies: Map<String, Int>): Boolean = runCatching {
        file.parentFile?.mkdirs()
        val properties = Properties()
        latencies.forEach { (name, ms) -> properties.setProperty(name, ms.toString()) }
        file.writer().use { properties.store(it, "NicheLooper latency per output, in ms") }
        true
    }.getOrDefault(false)
}
