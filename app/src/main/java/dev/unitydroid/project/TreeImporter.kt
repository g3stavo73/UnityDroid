package dev.unitydroid.project

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.security.MessageDigest
import java.util.Locale

/**
 * One entry of an imported tree, independent of the provider it came from.
 *
 * Implemented by the Storage Access Framework adapter in [WorkspaceStore] and by
 * test doubles, so the copy algorithm can be exercised without a device.
 */
interface TreeEntry {
    val name: String?
    val isDirectory: Boolean
    val isFile: Boolean

    /** Declared size in bytes, or a value below zero when the provider does not know. */
    val size: Long

    fun open(): InputStream

    fun children(): List<TreeEntry>
}

/** Raised for a tree that cannot be imported, with the entry that caused it. */
class TreeImportError(message: String, cause: Throwable? = null) : IOException(message, cause)

data class TreeCopyReport(
    val files: Int,
    val folders: Int,
    val bytes: Long,
    val skippedDirectories: List<String>,
    val verifiedMetaFiles: Int,
)

/**
 * Copies a provider tree into a directory with bounded, incremental resource use.
 *
 * Rules, in the order they are applied:
 *
 * 1. Names are sanitised and checked; an unsafe name aborts the import.
 * 2. Two entries that sanitise to the same name abort the import instead of one
 *    silently overwriting the other.
 * 3. A file whose declared size does not fit in the remaining budget is refused
 *    before its content is read.
 * 4. Each buffer is reserved against the budget before it is written, so an
 *    unknown or under-reported size cannot overshoot the limit.
 * 5. A file that fails mid-copy is deleted; the caller's staging directory then
 *    disappears entirely, so no partial project can be promoted.
 * 6. `.meta` files are copied byte for byte and verified with SHA-256.
 */
class TreeImporter(
    private val budget: ImportBudget = ImportBudget(),
    private val bufferBytes: Int = 64 * 1024,
) {
    private var files = 0
    private var folders = 0
    private var copiedBytes = 0L
    private var verifiedMetaFiles = 0
    private val skipped = mutableListOf<String>()

    fun import(source: TreeEntry, destination: File): TreeCopyReport {
        if (!source.isDirectory) {
            throw TreeImportError("'${source.name}' is not a folder")
        }
        copyDirectory(source, destination, depth = 0)
        return TreeCopyReport(
            files = files,
            folders = folders,
            bytes = copiedBytes,
            skippedDirectories = skipped.toList(),
            verifiedMetaFiles = verifiedMetaFiles,
        )
    }

    private fun copyDirectory(source: TreeEntry, target: File, depth: Int) {
        budget.onDirectory(depth)
        if (!target.isDirectory && !target.mkdirs() && !target.isDirectory) {
            throw TreeImportError("cannot create the folder '${target.name}'")
        }
        folders += 1

        val children = try {
            source.children()
        } catch (error: Exception) {
            throw TreeImportError("cannot list '${source.name ?: "the selected folder"}'", error)
        }

        val claimed = HashMap<String, String>()
        for (child in children) {
            val rawName = child.name ?: "entry"
            val name = ProjectPathPolicy.sanitizeSegment(rawName)
            if (!ProjectPathPolicy.isSafeSegment(name)) {
                throw TreeImportError("refusing the unsafe entry name '$rawName'")
            }
            if (child.isDirectory && ProjectPathPolicy.isIgnoredDirectory(name)) {
                skipped += rawName
                continue
            }
            val destination = File(target, name)
            if (!ProjectPathPolicy.isContained(target, destination)) {
                throw TreeImportError("the entry '$rawName' would escape the project folder")
            }
            // Android file systems can be case-insensitive, so the comparison is.
            val key = name.lowercase(Locale.ROOT)
            val other = claimed.putIfAbsent(key, rawName)
            if (other != null) {
                throw TreeImportError(
                    "'$other' and '$rawName' both become '$name'; refusing to overwrite one with the other",
                )
            }
            when {
                child.isDirectory -> copyDirectory(child, destination, depth + 1)
                child.isFile -> copyFile(child, rawName, destination)
                else -> throw TreeImportError("'$rawName' is neither a file nor a folder")
            }
        }
    }

    private fun copyFile(source: TreeEntry, rawName: String, target: File) {
        budget.onEntry()

        val declared = source.size
        if (declared > budget.remainingBytes) {
            // A budget refusal is not a broken provider: callers can report it as
            // "too large" rather than "the source failed".
            throw ImportLimitExceeded(
                "'$rawName' declares $declared bytes but only ${budget.remainingBytes} remain",
            )
        }

        val verifyDigest = target.name.endsWith(".meta", ignoreCase = true)
        val sourceDigest = if (verifyDigest) MessageDigest.getInstance("SHA-256") else null

        try {
            source.open().use { input ->
                target.outputStream().use { output ->
                    val buffer = ByteArray(bufferBytes)
                    while (true) {
                        val read = input.read(buffer)
                        if (read < 0) break
                        if (read == 0) continue
                        budget.reserve(read.toLong())
                        output.write(buffer, 0, read)
                        sourceDigest?.update(buffer, 0, read)
                    }
                    output.flush()
                }
            }
        } catch (error: ImportLimitExceeded) {
            target.delete()
            throw error
        } catch (error: Exception) {
            target.delete()
            throw TreeImportError("'$rawName' could not be copied", error)
        }

        // A provider that promised a size and delivered another one truncated the
        // file; the declared value is treated as unknown when it is zero.
        if (declared > 0 && target.length() != declared) {
            target.delete()
            throw TreeImportError("'$rawName' was truncated during the copy")
        }

        if (sourceDigest != null) {
            if (!MessageDigest.isEqual(sha256(target), sourceDigest.digest())) {
                target.delete()
                throw TreeImportError("'$rawName' did not survive the copy byte for byte")
            }
            verifiedMetaFiles += 1
        }

        files += 1
        copiedBytes += target.length()
    }

    private fun sha256(file: File): ByteArray {
        val digest = MessageDigest.getInstance("SHA-256")
        file.inputStream().use { input ->
            val buffer = ByteArray(bufferBytes)
            while (true) {
                val read = input.read(buffer)
                if (read < 0) break
                digest.update(buffer, 0, read)
            }
        }
        return digest.digest()
    }
}
