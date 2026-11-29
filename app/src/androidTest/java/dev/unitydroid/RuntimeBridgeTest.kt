package dev.unitydroid

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import dev.unitydroid.runtime.BackendPreference
import dev.unitydroid.runtime.InputKind
import dev.unitydroid.runtime.GraphicsProbe
import dev.unitydroid.runtime.RuntimeSession
import dev.unitydroid.runtime.RuntimeState
import java.util.concurrent.CountDownLatch
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/**
 * Checks the Kotlin to C++ contract on a real device. This is the test that the
 * host proof-of-concept cannot replace: it exercises JNI, the actual library
 * load and the real surface sizes.
 */
@RunWith(AndroidJUnit4::class)
class RuntimeBridgeTest {

    @Test
    fun lifecycle_round_trip_reaches_running_and_stops_cleanly() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val session = RuntimeSession.create(GraphicsProbe.probe(context), BackendPreference.AUTO)
        val runtime = requireNotNull(session) { "native session was not created" }

        assertTrue("initialize rejected", runtime.initialize())
        assertTrue("configure rejected", runtime.configure(720, 1280, 2.75f))
        assertTrue("surface rejected", runtime.surfaceCreated(720, 1280))
        assertTrue("resume rejected", runtime.resume())
        assertEquals(RuntimeState.RUNNING, runtime.state())

        for (frame in 1..30) {
            assertTrue("frame $frame was rejected", runtime.tick(frame * 16_666_667L))
        }

        assertTrue("pause rejected", runtime.pause())
        assertEquals(RuntimeState.SUSPENDED, runtime.state())
        assertTrue("stop rejected", runtime.stop())
        assertEquals(RuntimeState.STOPPED, runtime.state())
        runtime.close()
    }

    @Test
    fun bridge_api_version_matches_the_native_core() {
        assertEquals(RuntimeSession.EXPECTED_BRIDGE_API_VERSION, RuntimeSession.bridgeApiVersion)
        assertTrue(RuntimeSession.version().isNotBlank())
    }

    @Test
    fun report_is_json_with_state_and_bridge_metadata() {
        val session = RuntimeSession.create(
            RuntimeCapabilitiesStub.capabilities(),
            BackendPreference.FORCE_OPENGL_ES3,
        )
        val runtime = requireNotNull(session)
        runtime.initialize()
        runtime.configure(320, 240, 1.0f)
        runtime.surfaceCreated(320, 240)
        runtime.resume()
        runtime.tick(1_000_000L)
        val report = runtime.report()
        assertTrue(report.contains("\"state\": \"running\""))
        assertTrue(report.contains("\"bridge_api\": ${RuntimeSession.EXPECTED_BRIDGE_API_VERSION}"))
        assertTrue(report.contains("\"backend\": \"opengl_es3\""))
        runtime.close()

        // Two identical runs must produce identical overlay output. A fixed
        // golden checksum is not asserted: pixel rounding may differ between
        // ABIs, and a flaky device test is worse than no device test.
        val first = runOverlay()
        val second = runOverlay()
        assertEquals(first, second)
        assertTrue(first > 0L)
    }

    @Test
    fun resume_before_surface_is_deferred_not_lost() {
        val runtime = requireNotNull(
            RuntimeSession.create(RuntimeCapabilitiesStub.capabilities(), BackendPreference.AUTO),
        )
        assertTrue(runtime.initialize())
        assertTrue(runtime.configure(720, 1280, 2.75f))

        // Android delivers onResume before surfaceCreated on a cold start.
        assertTrue(runtime.appResumed())
        assertEquals(RuntimeState.CONFIGURED, runtime.state())

        assertTrue(runtime.surfaceCreated(720, 1280))
        assertEquals(RuntimeState.RUNNING, runtime.state())
        assertTrue("the deferred resume did not start the frame loop", runtime.tick(16_666_667L))

        assertTrue(runtime.appPaused())
        assertEquals(RuntimeState.SUSPENDED, runtime.state())
        runtime.close()
    }

    @Test
    fun invalid_arguments_are_refused_without_changing_state() {
        val runtime = requireNotNull(
            RuntimeSession.create(RuntimeCapabilitiesStub.capabilities(), BackendPreference.AUTO),
        )
        assertTrue(runtime.initialize())
        assertFalse("a NaN dpi scale must be refused", runtime.configure(720, 1280, Float.NaN))
        runtime.close()

        val second = requireNotNull(
            RuntimeSession.create(RuntimeCapabilitiesStub.capabilities(), BackendPreference.AUTO),
        )
        assertTrue(second.initialize())
        assertTrue(second.configure(720, 1280, 2.75f))
        assertFalse("a zero-sized surface must be refused", second.surfaceCreated(0, 1280))
        assertFalse("an oversized surface must be refused", second.surfaceCreated(100_000, 1280))
        assertEquals(RuntimeState.CONFIGURED, second.state())
        assertFalse(
            "pressure outside 0..1 must be refused",
            second.input(InputKind.POINTER_DOWN, 0, 10f, 10f, 2f),
        )
        second.close()
    }

    @Test
    fun close_is_idempotent_and_leaves_an_inert_handle() {
        val runtime = requireNotNull(
            RuntimeSession.create(RuntimeCapabilitiesStub.capabilities(), BackendPreference.AUTO),
        )
        runtime.initialize()
        runtime.close()
        runtime.close()
        runtime.close()

        assertFalse(runtime.isOpen)
        assertEquals(RuntimeState.UNINITIALIZED, runtime.state())
        assertEquals("none", runtime.backend())
        assertEquals("{}", runtime.report())
        assertFalse(runtime.tick(1_000_000L))
        assertFalse(runtime.appResumed())
        assertFalse(runtime.input(InputKind.POINTER_DOWN, 0, 1f, 1f, 0.5f))
    }

    @Test
    fun concurrent_calls_while_closing_do_not_crash() {
        repeat(20) {
            val runtime = requireNotNull(
                RuntimeSession.create(RuntimeCapabilitiesStub.capabilities(), BackendPreference.AUTO),
            )
            runtime.initialize()
            runtime.configure(320, 240, 1.0f)
            runtime.surfaceCreated(320, 240)
            runtime.appResumed()

            val start = CountDownLatch(1)
            val workers = (1..4).map { worker ->
                Thread {
                    start.await()
                    repeat(200) { step ->
                        runtime.tick((step + 1) * 1_000_000L)
                        runtime.state()
                        runtime.input(
                            InputKind.POINTER_MOVE,
                            worker,
                            step.toFloat(),
                            step.toFloat(),
                            0.5f,
                        )
                    }
                }
            }
            workers.forEach { it.start() }
            start.countDown()
            Thread.sleep(2)
            runtime.close()
            workers.forEach { it.join(2_000) }
            assertFalse(runtime.isOpen)
        }
    }

    private fun runOverlay(): Long {
        val runtime = requireNotNull(
            RuntimeSession.create(
                RuntimeCapabilitiesStub.capabilities(),
                BackendPreference.FORCE_OPENGL_ES3,
            ),
        )
        runtime.initialize()
        runtime.configure(320, 240, 1.0f)
        runtime.surfaceCreated(320, 240)
        runtime.resume()
        runtime.tick(1_000_000L)
        val report = runtime.report()
        runtime.close()
        val marker = "\"checksum\": "
        val start = report.indexOf(marker)
        require(start >= 0) { "report has no overlay checksum" }
        val rest = report.substring(start + marker.length)
        return rest.takeWhile { it.isDigit() }.toLong()
    }

    private object RuntimeCapabilitiesStub {
        fun capabilities() = dev.unitydroid.runtime.RuntimeCapabilities(
            vulkan = false,
            openglEs3 = true,
            deviceName = "instrumented-test",
        )
    }
}
