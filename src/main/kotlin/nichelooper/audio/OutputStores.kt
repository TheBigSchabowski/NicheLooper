package nichelooper.audio

import nichelooper.platform.Platform
import nichelooper.platform.UserDirs
import java.io.File
import java.util.Properties

/** Remembers a number per output device, by the device's name. */
open class OutputStore(fileName: String, private val comment: String) {
    private val file: File =
        if (Platform.isMac) {
            File(System.getProperty("user.home"), "Library/Application Support/NicheLooper/$fileName")
        } else {
            File(UserDirs.dataHome(), "NicheLooper/$fileName")
        }

    fun load(): Map<String, Int> = runCatching {
        val properties = Properties()
        if (file.isFile) file.reader().use(properties::load)
        properties.entries.mapNotNull { (name, value) ->
            value.toString().toIntOrNull()?.let { name.toString() to it }
        }.toMap()
    }.getOrDefault(emptyMap())

    fun save(values: Map<String, Int>): Boolean = runCatching {
        file.parentFile?.mkdirs()
        val properties = Properties()
        values.forEach { (name, value) -> properties.setProperty(name, value.toString()) }
        file.writer().use { properties.store(it, comment) }
        true
    }.getOrDefault(false)
}

/** Latency compensation: a Bluetooth speaker needs its own. */
object LatencyStore : OutputStore("latency.properties", "NicheLooper latency per output, in ms")

object VolumeStore : OutputStore("volume.properties", "NicheLooper volume per output, in percent")
