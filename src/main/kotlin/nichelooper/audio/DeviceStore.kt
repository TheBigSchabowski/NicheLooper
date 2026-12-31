package nichelooper.audio

import nichelooper.platform.Platform
import nichelooper.platform.UserDirs
import java.io.File
import java.util.Properties

/** Remembers the chosen input and output, by name, for the next start. */
object DeviceStore {
    data class Devices(val input: String? = null, val output: String? = null)

    private val file: File =
        if (Platform.isMac) {
            File(System.getProperty("user.home"), "Library/Application Support/NicheLooper/devices.properties")
        } else {
            File(UserDirs.dataHome(), "NicheLooper/devices.properties")
        }

    fun load(): Devices = runCatching {
        val properties = Properties()
        if (file.isFile) file.reader().use(properties::load)
        Devices(properties.getProperty("input"), properties.getProperty("output"))
    }.getOrDefault(Devices())

    fun save(devices: Devices): Boolean = runCatching {
        file.parentFile?.mkdirs()
        val properties = Properties()
        devices.input?.let { properties.setProperty("input", it) }
        devices.output?.let { properties.setProperty("output", it) }
        file.writer().use { properties.store(it, "NicheLooper devices") }
        true
    }.getOrDefault(false)
}
