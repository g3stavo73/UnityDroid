package dev.unitydroid.runtime

/**
 * Bridge to `libunitydroid.so`. Every function is static on the C++ side and
 * takes an opaque handle, so a session can be destroyed while a late call is
 * still in flight without crashing the process.
 */
internal object NativeRuntime {

    /** Non-null when the native library could not be loaded (wrong ABI, broken build). */
    val loadFailure: Throwable? = try {
        System.loadLibrary("unitydroid")
        null
    } catch (error: Throwable) {
        error
    }

    @JvmStatic
    external fun nativeBridgeApiVersion(): Int
    @JvmStatic
    external fun nativeVersion(): String

    @JvmStatic
    external fun nativeCreate(
        vulkan: Boolean,
        openglEs3: Boolean,
        validationLayer: Boolean,
        maxTextureSize: Int,
        deviceName: String,
        preference: Int,
    ): Long

    @JvmStatic
    external fun nativeDestroy(handle: Long): Boolean
    @JvmStatic
    external fun nativeInitialize(handle: Long): Boolean
    @JvmStatic
    external fun nativeConfigure(handle: Long, width: Int, height: Int, dpiScale: Float): Boolean
    @JvmStatic
    external fun nativeSurfaceCreated(handle: Long, width: Int, height: Int): Boolean
    @JvmStatic
    external fun nativeSurfaceResized(handle: Long, width: Int, height: Int): Boolean
    @JvmStatic
    external fun nativeSurfaceLost(handle: Long): Boolean
    @JvmStatic
    external fun nativeAppResumed(handle: Long): Boolean
    @JvmStatic
    external fun nativeAppPaused(handle: Long): Boolean
    @JvmStatic
    external fun nativeResume(handle: Long): Boolean
    @JvmStatic
    external fun nativePause(handle: Long): Boolean
    @JvmStatic
    external fun nativeTick(handle: Long, timestampSeconds: Double): Boolean
    @JvmStatic
    external fun nativeInput(
        handle: Long,
        kind: Int,
        pointerId: Int,
        x: Float,
        y: Float,
        pressure: Float,
        keyCode: Int,
    ): Boolean

    @JvmStatic
    external fun nativeFail(handle: Long, reason: String)
    @JvmStatic
    external fun nativeStop(handle: Long): Boolean
    @JvmStatic
    external fun nativeState(handle: Long): String
    @JvmStatic
    external fun nativeBackend(handle: Long): String
    @JvmStatic
    external fun nativeReport(handle: Long): String

    external fun nativeRenderAttach(handle: Long, surface: android.view.Surface): Boolean

    external fun nativeRenderDetach(handle: Long)

    external fun nativeRenderSuspend(handle: Long)

    external fun nativeRenderResume(handle: Long, surface: android.view.Surface): Boolean

    external fun nativeRenderResize(handle: Long, width: Int, height: Int)

    external fun nativeRenderStats(handle: Long): String
}
