package dev.unitydroid

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import dev.unitydroid.runtime.BackendPreference
import dev.unitydroid.runtime.GraphicsProbe
import dev.unitydroid.runtime.RuntimeSession
import dev.unitydroid.runtime.RuntimeState
import org.junit.Assert.assertEquals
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
        assertEquals(1, RuntimeSession.bridgeApiVersion)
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
        assertTrue(report.contains("\"bridge_api\": 1"))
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
