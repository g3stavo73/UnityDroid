package dev.unitydroid.project

import android.content.Context
import android.net.Uri
import androidx.documentfile.provider.DocumentFile
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.io.IOException

data class ImportResult(
    val projectName: String,
    val directory: File,
    val fileCount: Int,
    val hasAssets: Boolean,
    val hasProjectVersion: Boolean,
)

/**
 * Copies a project tree chosen through the Storage Access Framework into
 * app-private storage.
 *
 * The copy is byte-for-byte, including every `.meta` file. That is deliberate:
 * rewriting metadata is the fastest way to break GUID references, and this
 * class must never do it. No storage permission is needed because the user
 * grants access to one tree through the system picker.
 */
class WorkspaceStore(private val context: Context) {

    private val projectsRoot: File
        get() = File(context.filesDir, "projects").apply { mkdirs() }

    fun listProjects(): List<File> =
        projectsRoot.listFiles().orEmpty().filter { it.isDirectory }.sortedBy { it.name }

    suspend fun importTree(uri: Uri, requestedName: String? = null): ImportResult =
        withContext(Dispatchers.IO) {
            val tree = DocumentFile.fromTreeUri(context, uri)
                ?: throw IOException("the picked folder cannot be read")
            val name = sanitize(requestedName ?: tree.name ?: "project")
            val destination = uniqueDirectory(name)
            var count = 0

            fun copy(source: DocumentFile, target: File) {
                if (source.isDirectory) {
                    if (!target.isDirectory && !target.mkdirs()) {
                        throw IOException("cannot create ${target.absolutePath}")
                    }
                    for (child in source.listFiles()) copy(child, File(target, sanitize(child.name ?: "entry")))
                    return
                }
                context.contentResolver.openInputStream(source.uri)?.use { input ->
                    target.outputStream().use { output -> input.copyTo(output) }
                    count += 1
                } ?: throw IOException("cannot open ${source.name}")
            }

            copy(tree, destination)
            ImportResult(
                projectName = name,
                directory = destination,
                fileCount = count,
                hasAssets = File(destination, "Assets").isDirectory,
                hasProjectVersion = File(destination, "ProjectSettings/ProjectVersion.txt").isFile,
            )
        }

    private fun uniqueDirectory(name: String): File {
        var candidate = File(projectsRoot, name)
        var suffix = 2
        while (candidate.exists()) {
            candidate = File(projectsRoot, "$name-$suffix")
            suffix += 1
        }
        candidate.mkdirs()
        return candidate
    }

    private fun sanitize(name: String): String {
        val cleaned = name.replace(Regex("[/\\\\:*?\"<>|\\u0000]"), "_").trim()
        return cleaned.ifEmpty { "entry" }
    }
}
