package dev.unitydroid.runtime

import android.view.Surface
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
 * One running instance of the native environment.
 *
 * Every call and [close] run under the same monitor. A volatile handle alone is
 * not enough: a thread could read a live handle and then block while another
 * thread destroys the object behind it. Serialising the pair removes that
 * window, and closing twice is a no-op rather than a double free.
 *
 * The native side is defended as well: handles are never reused and each call
 * resolves through a registry that keeps the object alive for the duration of
 * the call. Either layer alone would work; together they mean a bug in one does
 * not become a use-after-free.
 *
 * Native calls are short (a state transition, a frame tick), so the monitor is
 * not a throughput concern. Rendering will move off the main thread in M2, and
 * that work happens inside native code, not across this boundary.
 */
class RuntimeSession private constructor(initialHandle: Long) : Closeable {

    private val lock = Any()
    private var handle: Long = initialHandle

    val isOpen: Boolean
        get() = synchronized(lock) { handle != 0L }

    fun initialize(): Boolean = call(false) { NativeRuntime.nativeInitialize(it) }

    fun configure(width: Int, height: Int, dpiScale: Float): Boolean =
        call(false) { NativeRuntime.nativeConfigure(it, width, height, dpiScale) }

    fun surfaceCreated(width: Int, height: Int): Boolean =
        call(false) { NativeRuntime.nativeSurfaceCreated(it, width, height) }

    fun surfaceResized(width: Int, height: Int): Boolean =
        call(false) { NativeRuntime.nativeSurfaceResized(it, width, height) }

    fun surfaceLost(): Boolean = call(false) { NativeRuntime.nativeSurfaceLost(it) }

    /**
     * Attaches a real EGL surface to the native session and starts its rendering
     * thread. Separate from [surfaceCreated]: the session decides whether the
     * project runs, the renderer decides whether pixels can reach this surface,
     * and either can exist without the other.
     */
    fun attachRenderSurface(surface: Surface): Boolean =
        call(false) { NativeRuntime.nativeRenderAttach(it, surface) }

    fun detachRenderSurface() {
        call(Unit) { NativeRuntime.nativeRenderDetach(it) }
    }

    fun suspendRendering() {
        call(Unit) { NativeRuntime.nativeRenderSuspend(it) }
    }

    fun resumeRendering(surface: Surface): Boolean =
        call(false) { NativeRuntime.nativeRenderResume(it, surface) }

    fun resizeRendering(width: Int, height: Int) {
        call(Unit) { NativeRuntime.nativeRenderResize(it, width, height) }
    }

    /** Counters and timings from the rendering thread, as JSON. */
    fun renderStats(): String = call("""{"attached":false}""") { NativeRuntime.nativeRenderStats(it) }

    /** Activity resumed. The intent is remembered natively and re-applied when a surface arrives. */
    fun appResumed(): Boolean = call(false) { NativeRuntime.nativeAppResumed(it) }

    /** Activity paused. Any running session is paused; a later resume restarts it. */
    fun appPaused(): Boolean = call(false) { NativeRuntime.nativeAppPaused(it) }

    fun resume(): Boolean = call(false) { NativeRuntime.nativeResume(it) }

    fun pause(): Boolean = call(false) { NativeRuntime.nativePause(it) }

    fun tick(timestampNanos: Long): Boolean =
        call(false) { NativeRuntime.nativeTick(it, timestampNanos / 1_000_000_000.0) }

    fun stop(): Boolean = call(false) { NativeRuntime.nativeStop(it) }

    fun fail(reason: String) {
        call(Unit) { NativeRuntime.nativeFail(it, reason) }
    }

    fun input(
        kind: InputKind,
        pointerId: Int,
        x: Float,
        y: Float,
        pressure: Float,
        keyCode: Int = 0,
    ): Boolean = call(false) {
        NativeRuntime.nativeInput(it, kind.code, pointerId, x, y, pressure, keyCode)
    }

    fun state(): RuntimeState =
        RuntimeState.fromNative(call("uninitialized") { NativeRuntime.nativeState(it) })

    fun backend(): String = call("none") { NativeRuntime.nativeBackend(it) }

    fun report(): String = call("{}") { NativeRuntime.nativeReport(it) }

    override fun close() {
        synchronized(lock) {
            val current = handle
            if (current == 0L) return
            handle = 0L
            NativeRuntime.nativeStop(current)
            NativeRuntime.nativeDestroy(current)
        }
    }

    private inline fun <T> call(fallback: T, block: (Long) -> T): T = synchronized(lock) {
        val current = handle
        if (current == 0L) fallback else block(current)
    }

    companion object {
        /** Must match kBridgeApiVersion in native/include/unitydroid/version.hpp. */
        const val EXPECTED_BRIDGE_API_VERSION = 2

        val bridgeApiVersion: Int
            get() = NativeRuntime.loadFailure?.let { 0 } ?: NativeRuntime.nativeBridgeApiVersion()

        fun version(): String = NativeRuntime.loadFailure?.message ?: NativeRuntime.nativeVersion()

        fun create(
            capabilities: RuntimeCapabilities,
            preference: BackendPreference = BackendPreference.AUTO,
        ): RuntimeSession? {
            if (NativeRuntime.loadFailure != null) return null
            if (NativeRuntime.nativeBridgeApiVersion() != EXPECTED_BRIDGE_API_VERSION) return null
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
