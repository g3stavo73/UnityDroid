package dev.unitydroid.runtime

import android.content.Context
import android.util.AttributeSet
import android.view.Choreographer
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView

/**
 * Owns the window surface and forwards the Android surface lifecycle to the
 * native session.
 *
 * The view forwards facts; it does not decide when the runtime runs. The native
 * session reconciles "activity resumed" and "surface present" itself, so every
 * ordering Android can produce (surface before resume, resume before surface,
 * surface loss while running) ends in the same state without this class having
 * to guess.
 *
 * Two independent paths exist by design. [Choreographer] drives the session
 * tick on the main thread, which advances the deterministic runtime model. The
 * EGL surface is handed to the native renderer, which draws on its own thread;
 * it is attached and detached here because this view is the only component that
 * knows when the surface is valid. Neither path decides the other's state.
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
        val runtime = session
        if (resumed) {
            val surface = holder.surface
            if (surface != null && surface.isValid) runtime?.resumeRendering(surface)
            scheduleFrame()
        } else {
            runtime?.suspendRendering()
            cancelFrame()
        }
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        if (width > 0 && height > 0) session?.surfaceCreated(width, height)
        session?.attachRenderSurface(holder.surface)
        scheduleFrame()
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        if (width > 0 && height > 0) {
            // The native session treats a create-while-active as a resize, so
            // the first real size and later rotations both land correctly.
            session?.surfaceResized(width, height)
            session?.resizeRendering(width, height)
        }
        scheduleFrame()
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        cancelFrame()
        session?.detachRenderSurface()
        session?.surfaceLost()
    }

    override fun doFrame(frameTimeNanos: Long) {
        frameScheduled = false
        val runtime = session
        if (runtime == null || !resumed || !holder.surface.isValid) return
        // tick() is refused unless the session is running, which is exactly the
        // condition the session reconciles for us.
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
        if (event.pointerCount <= 0) return true
        val index = event.actionIndex.coerceIn(0, event.pointerCount - 1)
        runtime.input(
            kind = kind,
            pointerId = event.getPointerId(index),
            x = event.getX(index),
            y = event.getY(index),
            pressure = event.getPressure(index).coerceIn(0f, 1f),
        )
        return true
    }

    override fun onDetachedFromWindow() {
        cancelFrame()
        super.onDetachedFromWindow()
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
