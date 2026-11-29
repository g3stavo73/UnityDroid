package dev.unitydroid.project

import android.content.Context
import android.net.Uri
import androidx.documentfile.provider.DocumentFile
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.util.UUID

data class ImportResult(
    val projectName: String,
    val directory: File,
    val fileCount: Int,
    val byteCount: Long,
    val skippedDirectories: Int,
    val hasAssets: Boolean,
    val hasProjectVersion: Boolean,
)

/**
 * Copies a project tree chosen through the Storage Access Framework into
 * app-private storage.
 *
 * Guarantees, in order of importance:
 *
 * 1. A project appears at its final path only after every file has been copied.
 *    An interrupted import leaves nothing behind, because the copy is staged in
 *    a hidden sibling directory and renamed into place at the end.
 * 2. `.meta` files are copied byte for byte and verified by digest. Rewriting
 *    metadata is the fastest way to break GUID references.
 * 3. Provider-supplied names are sanitised and every destination is checked
 *    against the staging root, so `..` or a separator in a document name cannot
 *    write outside it.
 * 4. The copy is bounded in entries, depth and bytes, and the byte budget is
 *    enforced incrementally: each buffer is reserved before it is written, and a
 *    file whose declared size cannot fit is refused before it is read. A hostile
 *    or broken provider fails with a clear message instead of filling the device.
 *
 * Regenerated directories (`Library`, `Temp`, `Logs`, `obj`, dot-directories)
 * are skipped and counted. No asset or metadata file is ever modified.
 */
class WorkspaceStore(private val context: Context) {

    private val projectsRoot: File
        get() = File(context.filesDir, "projects").apply { mkdirs() }

    fun listProjects(): List<File> =
        projectsRoot.listFiles().orEmpty()
            .filter { it.isDirectory && !it.name.startsWith(".") }
            .sortedBy { it.name }

    /** Removes the staging directories left by an import that the process killed. */
    fun cleanStaleStaging(): Int =
        projectsRoot.listFiles().orEmpty()
            .count { it.isDirectory && it.name.startsWith(STAGING_PREFIX) && it.deleteRecursively() }

    suspend fun importTree(uri: Uri, requestedName: String? = null): ImportResult =
        withContext(Dispatchers.IO) {
            val tree = DocumentFile.fromTreeUri(context, uri)
                ?: throw IOException("the picked folder cannot be read")
            if (!tree.isDirectory) throw IOException("the picked document is not a folder")

            val name = ProjectPathPolicy.sanitizeSegment(requestedName ?: tree.name ?: "project", "project")
            val staging = File(projectsRoot, "$STAGING_PREFIX${UUID.randomUUID()}")
            if (!staging.mkdirs()) throw IOException("cannot create a staging directory in ${projectsRoot.name}")

            try {
                val report = TreeImporter(ImportBudget())
                    .import(DocumentTreeEntry(tree, context.contentResolver), staging)
                val destination = renameIntoPlace(staging, name)
                ImportResult(
                    projectName = destination.name,
                    directory = destination,
                    fileCount = report.files,
                    byteCount = report.bytes,
                    skippedDirectories = report.skippedDirectories.size,
                    hasAssets = File(destination, "Assets").isDirectory,
                    hasProjectVersion = File(destination, "ProjectSettings/ProjectVersion.txt").isFile,
                )
            } catch (error: Throwable) {
                staging.deleteRecursively()
                throw error
            }
        }

    /** Adapts a Storage Access Framework tree to the provider-neutral importer. */
    private class DocumentTreeEntry(
        private val document: DocumentFile,
        private val resolver: android.content.ContentResolver,
    ) : TreeEntry {
        override val name: String? = document.name
        override val isDirectory: Boolean = document.isDirectory
        override val isFile: Boolean = document.isFile

        // SAF reports 0 both for an empty file and for an unknown length; the
        // importer treats anything that is not positive as unknown.
        override val size: Long = document.length()

        override fun open(): InputStream =
            resolver.openInputStream(document.uri)
                ?: throw IOException("the provider returned no content for '${document.name}'")

        override fun children(): List<TreeEntry> =
            document.listFiles().map { DocumentTreeEntry(it, resolver) }
    }

    /**
     * Renames the finished staging directory to its final, unique name. A rename
     * inside the same parent is atomic on Android's file systems, so a project
     * is either fully present or absent.
     */
    private fun renameIntoPlace(staging: File, name: String): File {
        var candidate = File(projectsRoot, name)
        var suffix = 2
        while (candidate.exists()) {
            candidate = File(projectsRoot, "$name-$suffix")
            suffix += 1
        }
        if (!ProjectPathPolicy.isContained(projectsRoot, candidate)) {
            throw IOException("the project name '$name' would escape the workspace")
        }
        if (!staging.renameTo(candidate)) {
            throw IOException("cannot move the finished import into place")
        }
        return candidate
    }

    private companion object {
        const val STAGING_PREFIX = ".incoming-"
    }
}
