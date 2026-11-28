package dev.unitydroid.runtime

import android.content.Context
import android.util.AttributeSet
import android.view.Choreographer
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView

/**
 * Owns the window surface and forwards the Android surface lifecycle to the
 * native session. Frames are driven by [Choreographer] on the main thread for
 * the proof of concept; the native overlay renderer is CPU-side, so this is
 * enough to measure the contract. Moving rendering to a dedicated thread with
 * an EGL/Vulkan surface is milestone 2 (see docs/roadmap.md).
 */
class RuntimeSurfaceView(context: Context, attrs: AttributeSet? = null) :
    SurfaceView(context, attrs), SurfaceHolder.Callback, Choreographer.FrameCallback {

    var session: RuntimeSession? = null

    var onFrame: ((Long) -> Unit)? = null

    private var resumed = false
    private var frameScheduled = false

    init {
        holder.addCallback(this)
        isFocusable = true
        isFocusableInTouchMode = true
    }

    fun setResumed(resumed: Boolean) {
        this.resumed = resumed
        if (resumed) scheduleFrame() else cancelFrame()
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        attachSurface()
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        val runtime = session ?: return
        when (runtime.state()) {
            RuntimeState.SURFACE_READY, RuntimeState.RUNNING, RuntimeState.SUSPENDED ->
                runtime.surfaceResized(width, height)

            else -> runtime.surfaceCreated(width, height)
        }
        scheduleFrame()
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        cancelFrame()
        session?.surfaceLost()
    }

    override fun doFrame(frameTimeNanos: Long) {
        frameScheduled = false
        val runtime = session
        if (runtime == null || !resumed || !holder.surface.isValid) return
        if (runtime.tick(frameTimeNanos)) onFrame?.invoke(frameTimeNanos)
        scheduleFrame()
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val runtime = session ?: return false
        val kind = when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> InputKind.POINTER_DOWN
            MotionEvent.ACTION_MOVE -> InputKind.POINTER_MOVE
            MotionEvent.ACTION_UP -> InputKind.POINTER_UP
            MotionEvent.ACTION_CANCEL -> InputKind.POINTER_CANCEL
            else -> return true
        }
        val index = event.actionIndex.coerceIn(0, event.pointerCount - 1)
        runtime.input(
            kind = kind,
            pointerId = event.getPointerId(index),
            x = event.getX(index),
            y = event.getY(index),
            pressure = event.getPressure(index),
        )
        return true
    }

    override fun onDetachedFromWindow() {
        cancelFrame()
        super.onDetachedFromWindow()
    }

    // surfaceCreated can run before the view has been measured, so the size may
    // still be zero; surfaceChanged then creates the surface instead.
    private fun attachSurface() {
        val runtime = session ?: return
        if (width > 0 && height > 0) runtime.surfaceCreated(width, height)
        scheduleFrame()
    }

    private fun scheduleFrame() {
        if (frameScheduled || !resumed || !holder.surface.isValid) return
        frameScheduled = true
        Choreographer.getInstance().postFrameCallback(this)
    }

    private fun cancelFrame() {
        if (!frameScheduled) return
        frameScheduled = false
        Choreographer.getInstance().removeFrameCallback(this)
    }
}
