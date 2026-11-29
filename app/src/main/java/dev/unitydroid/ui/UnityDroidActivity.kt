package dev.unitydroid.ui

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.view.Menu
import android.view.MenuItem
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.lifecycleScope
import dev.unitydroid.R
import dev.unitydroid.project.ProjectSummary
import dev.unitydroid.project.WorkspaceStore
import dev.unitydroid.runtime.BackendPreference
import dev.unitydroid.runtime.GraphicsProbe
import dev.unitydroid.runtime.RuntimeSession
import dev.unitydroid.runtime.RuntimeState
import dev.unitydroid.runtime.RuntimeSurfaceView
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

class UnityDroidActivity : AppCompatActivity() {

    private lateinit var surfaceView: RuntimeSurfaceView
    private lateinit var statusView: TextView
    private lateinit var workspaceStore: WorkspaceStore
    private var session: RuntimeSession? = null
    private var frames = 0L
    private var projectSummary: ProjectSummary? = null

    private val importProject = registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
        if (uri != null) importTree(uri)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_unity_droid)
        surfaceView = findViewById(R.id.runtime_surface)
        statusView = findViewById(R.id.status)
        workspaceStore = WorkspaceStore(this)
        // A previous run may have been killed mid-import; its staging copy is
        // incomplete by definition and is not a project.
        workspaceStore.cleanStaleStaging()

        surfaceView.onFrame = {
            frames += 1
            if (frames % 30L == 0L) updateStatus()
        }
        createRuntime()
    }

    override fun onCreateOptionsMenu(menu: Menu): Boolean {
        menu.add(Menu.NONE, MENU_IMPORT, Menu.NONE, R.string.action_import)
            .setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM)
        return true
    }

    override fun onOptionsItemSelected(item: MenuItem): Boolean {
        if (item.itemId == MENU_IMPORT) {
            importProject.launch(null)
            return true
        }
        return super.onOptionsItemSelected(item)
    }

    override fun onResume() {
        super.onResume()
        // Durable intent, not a one-shot call: the native session keeps it and
        // applies it as soon as a surface exists, so a resume that arrives
        // before surfaceCreated is not lost.
        session?.appResumed()
        surfaceView.setResumed(true)
        updateStatus()
    }

    override fun onPause() {
        // Stop the frame loop first: a tick after the activity paused would be
        // refused by the session but would still cost a JNI round trip.
        surfaceView.setResumed(false)
        session?.appPaused()
        super.onPause()
    }

    override fun onDestroy() {
        session?.close()
        session = null
        super.onDestroy()
    }

    private fun createRuntime() {
        val capabilities = GraphicsProbe.probe(this)
        if (RuntimeSession.bridgeApiVersion != RuntimeSession.EXPECTED_BRIDGE_API_VERSION) {
            showRuntimeError(
                "native bridge ${RuntimeSession.bridgeApiVersion} does not match the expected " +
                    RuntimeSession.EXPECTED_BRIDGE_API_VERSION,
            )
            return
        }
        val runtime = RuntimeSession.create(capabilities, BackendPreference.AUTO)
        if (runtime == null) {
            showRuntimeError("the native runtime library is unavailable")
            return
        }
        session = runtime
        if (!runtime.initialize()) {
            showRuntimeError("initialize rejected on backend ${runtime.backend()}")
            return
        }
        val metrics = resources.displayMetrics
        if (!runtime.configure(metrics.widthPixels, metrics.heightPixels, metrics.density)) {
            showRuntimeError("configure rejected for ${metrics.widthPixels}x${metrics.heightPixels}")
            return
        }
        surfaceView.session = runtime
        updateStatus()
    }

    private fun updateStatus() {
        val runtime = session ?: return
        statusView.text = buildString {
            append("UnityDroid ").append(RuntimeSession.version())
            append("  bridge ").append(RuntimeSession.bridgeApiVersion)
            append('\n').append(runtime.state().name.lowercase())
            append("  backend=").append(runtime.backend())
            append("  frames=").append(frames)
            projectSummary?.let { append("\nproject ").append(it.describe()) }
        }
        if (runtime.state() == RuntimeState.FAILED) {
            showRuntimeError("the runtime entered the failed state")
        }
    }

    private fun showRuntimeError(message: String) {
        statusView.text = getString(R.string.runtime_failed, message)
        Toast.makeText(this, getString(R.string.runtime_failed, message), Toast.LENGTH_LONG).show()
    }

    private fun importTree(uri: Uri) {
        try {
            contentResolver.takePersistableUriPermission(
                uri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION,
            )
        } catch (error: SecurityException) {
            // Not every provider grants a persistable permission; the import can
            // still proceed while the grant is valid.
            Toast.makeText(this, error.message, Toast.LENGTH_SHORT).show()
        }
        lifecycleScope.launch {
            try {
                val result = workspaceStore.importTree(uri)
                val summary = withContext(Dispatchers.IO) { ProjectSummary.read(result.directory) }
                projectSummary = summary
                val detail = buildString {
                    append(getString(R.string.import_done, result.fileCount, result.projectName))
                    if (result.skippedDirectories > 0) {
                        append(" (${result.skippedDirectories} regenerated folders skipped)")
                    }
                    if (!result.hasAssets) append(" (no Assets/ folder)")
                    if (!result.hasProjectVersion) append(" (no ProjectSettings/ProjectVersion.txt)")
                    append('\n').append(summary.describe())
                }
                Toast.makeText(this@UnityDroidActivity, detail, Toast.LENGTH_LONG).show()
            } catch (error: Exception) {
                Toast.makeText(
                    this@UnityDroidActivity,
                    getString(R.string.import_failed, error.message ?: "unknown error"),
                    Toast.LENGTH_LONG,
                ).show()
            }
        }
    }

    private companion object {
        const val MENU_IMPORT = 1
    }
}
