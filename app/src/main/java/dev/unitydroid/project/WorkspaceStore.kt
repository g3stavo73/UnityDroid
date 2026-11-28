package dev.unitydroid.project

import android.content.Context
import android.net.Uri
import androidx.documentfile.provider.DocumentFile
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.io.IOException
import java.security.MessageDigest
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
 * 4. The copy is bounded in entries, depth and bytes. A hostile tree fails with
 *    a clear message instead of filling the device.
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
                val budget = ImportBudget()
                val stats = CopyStats()
                copyDirectory(tree, staging, depth = 0, budget = budget, stats = stats)
                val destination = renameIntoPlace(staging, name)
                ImportResult(
                    projectName = destination.name,
                    directory = destination,
                    fileCount = stats.files,
                    byteCount = stats.bytes,
                    skippedDirectories = stats.skipped,
                    hasAssets = File(destination, "Assets").isDirectory,
                    hasProjectVersion = File(destination, "ProjectSettings/ProjectVersion.txt").isFile,
                )
            } catch (error: Throwable) {
                staging.deleteRecursively()
                throw error
            }
        }

    private class CopyStats {
        var files = 0
        var bytes = 0L
        var skipped = 0
    }

    private fun copyDirectory(
        source: DocumentFile,
        target: File,
        depth: Int,
        budget: ImportBudget,
        stats: CopyStats,
    ) {
        budget.onDirectory(depth)
        if (!target.isDirectory && !target.mkdirs()) {
            throw IOException("cannot create ${target.name}")
        }
        for (child in source.listFiles()) {
            val rawName = child.name ?: "entry"
            val name = ProjectPathPolicy.sanitizeSegment(rawName)
            if (!ProjectPathPolicy.isSafeSegment(name)) {
                throw IOException("refusing an unsafe entry name in ${source.name}")
            }
            if (child.isDirectory && ProjectPathPolicy.isIgnoredDirectory(name)) {
                stats.skipped += 1
                continue
            }
            val destination = File(target, name)
            if (!ProjectPathPolicy.isContained(target, destination)) {
                throw IOException("the entry '$rawName' would escape the project directory")
            }
            when {
                child.isDirectory -> copyDirectory(child, destination, depth + 1, budget, stats)
                child.isFile -> copyFile(child, destination, budget, stats)
                else -> throw IOException("'$rawName' is neither a file nor a folder")
            }
        }
    }

    private fun copyFile(source: DocumentFile, target: File, budget: ImportBudget, stats: CopyStats) {
        budget.onEntry()
        val declaredSize = source.length()
        val verifyDigest = target.name.endsWith(META_SUFFIX, ignoreCase = true)
        val sourceDigest = if (verifyDigest) MessageDigest.getInstance("SHA-256") else null

        val written = context.contentResolver.openInputStream(source.uri)?.use { input ->
            target.outputStream().use { output ->
                val buffer = ByteArray(BUFFER_BYTES)
                var total = 0L
                while (true) {
                    val read = input.read(buffer)
                    if (read < 0) break
                    output.write(buffer, 0, read)
                    sourceDigest?.update(buffer, 0, read)
                    total += read
                }
                total
            }
        } ?: throw IOException("cannot read '${source.name}'")

        budget.onBytes(written)
        // Some providers report 0 for an unknown size; only compare when the
        // provider actually promised a size.
        if (declaredSize > 0 && written != declaredSize) {
            throw IOException("'${source.name}' was truncated during the copy")
        }
        if (sourceDigest != null) {
            val copied = sha256(target)
            if (!copied.contentEquals(sourceDigest.digest())) {
                throw IOException("'${source.name}' did not survive the copy byte for byte")
            }
        }
        stats.files += 1
        stats.bytes += written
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

    private fun sha256(file: File): ByteArray {
        val digest = MessageDigest.getInstance("SHA-256")
        file.inputStream().use { input ->
            val buffer = ByteArray(BUFFER_BYTES)
            while (true) {
                val read = input.read(buffer)
                if (read < 0) break
                digest.update(buffer, 0, read)
            }
        }
        return digest.digest()
    }

    private companion object {
        const val STAGING_PREFIX = ".incoming-"
        const val META_SUFFIX = ".meta"
        const val BUFFER_BYTES = 64 * 1024
    }
}
