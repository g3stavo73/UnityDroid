package dev.unitydroid.runtime

import java.io.Closeable

enum class RuntimeState {
    UNINITIALIZED,
    INITIALIZED,
    CONFIGURED,
    SURFACE_READY,
    RUNNING,
    SUSPENDED,
    STOPPED,
    FAILED,
    ;

    companion object {
        fun fromNative(name: String): RuntimeState = when (name) {
            "initialized" -> INITIALIZED
            "configured" -> CONFIGURED
            "surface_ready" -> SURFACE_READY
            "running" -> RUNNING
            "suspended" -> SUSPENDED
            "stopped" -> STOPPED
            "failed" -> FAILED
            else -> UNINITIALIZED
        }
    }
}

enum class BackendPreference(val code: Int) {
    AUTO(0),
    FORCE_OPENGL_ES3(1),
    FORCE_VULKAN(2),
}

enum class InputKind(val code: Int) {
    POINTER_DOWN(0),
    POINTER_MOVE(1),
    POINTER_UP(2),
    POINTER_CANCEL(3),
    KEY_DOWN(4),
    KEY_UP(5),
}

data class RuntimeCapabilities(
    val vulkan: Boolean,
    val openglEs3: Boolean,
    val deviceName: String,
    val maxTextureSize: Int = 0,
    val vulkanValidationLayer: Boolean = false,
)

/**
 * One running instance of the native environment. Closing is idempotent; every
 * call after [close] is ignored instead of reaching a freed handle.
 */
class RuntimeSession private constructor(initialHandle: Long) : Closeable {

    @Volatile
    private var handle: Long = initialHandle

    val isOpen: Boolean
        get() = handle != 0L

    fun initialize(): Boolean = withHandle(false) { NativeRuntime.nativeInitialize(it) }

    fun configure(width: Int, height: Int, dpiScale: Float): Boolean =
        withHandle(false) { NativeRuntime.nativeConfigure(it, width, height, dpiScale) }

    fun surfaceCreated(width: Int, height: Int): Boolean =
        withHandle(false) { NativeRuntime.nativeSurfaceCreated(it, width, height) }

    fun surfaceResized(width: Int, height: Int): Boolean =
        withHandle(false) { NativeRuntime.nativeSurfaceResized(it, width, height) }

    fun surfaceLost(): Boolean = withHandle(false) { NativeRuntime.nativeSurfaceLost(it) }

    fun resume(): Boolean = withHandle(false) { NativeRuntime.nativeResume(it) }

    fun pause(): Boolean = withHandle(false) { NativeRuntime.nativePause(it) }

    fun tick(timestampNanos: Long): Boolean =
        withHandle(false) { NativeRuntime.nativeTick(it, timestampNanos / 1_000_000_000.0) }

    fun stop(): Boolean = withHandle(false) { NativeRuntime.nativeStop(it) }

    fun fail(reason: String) {
        withHandle(Unit) { NativeRuntime.nativeFail(it, reason) }
    }

    fun input(
        kind: InputKind,
        pointerId: Int,
        x: Float,
        y: Float,
        pressure: Float,
        keyCode: Int = 0,
    ) {
        withHandle(Unit) {
            NativeRuntime.nativeInput(it, kind.code, pointerId, x, y, pressure, keyCode)
        }
    }

    fun state(): RuntimeState =
        RuntimeState.fromNative(withHandle("uninitialized") { NativeRuntime.nativeState(it) })

    fun backend(): String = withHandle("none") { NativeRuntime.nativeBackend(it) }

    fun report(): String = withHandle("{}") { NativeRuntime.nativeReport(it) }

    override fun close() {
        val current = handle
        if (current == 0L) return
        handle = 0L
        NativeRuntime.nativeStop(current)
        NativeRuntime.nativeDestroy(current)
    }

    private inline fun <T> withHandle(fallback: T, block: (Long) -> T): T {
        val current = handle
        return if (current == 0L) fallback else block(current)
    }

    companion object {
        val bridgeApiVersion: Int
            get() = NativeRuntime.loadFailure?.let { 0 } ?: NativeRuntime.nativeBridgeApiVersion()

        fun version(): String = NativeRuntime.loadFailure?.message ?: NativeRuntime.nativeVersion()

        fun create(
            capabilities: RuntimeCapabilities,
            preference: BackendPreference = BackendPreference.AUTO,
        ): RuntimeSession? {
            if (NativeRuntime.loadFailure != null) return null
            val handle = NativeRuntime.nativeCreate(
                capabilities.vulkan,
                capabilities.openglEs3,
                capabilities.vulkanValidationLayer,
                capabilities.maxTextureSize,
                capabilities.deviceName,
                preference.code,
            )
            return if (handle == 0L) null else RuntimeSession(handle)
        }
    }
}
