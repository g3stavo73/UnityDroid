package dev.unitydroid.project

import java.io.File

/**
 * A read-only integrity report for a Unity project, computed on the device.
 *
 * It deliberately duplicates nothing from the Python validator except the
 * invariants the editor itself needs before it shows a project: every asset and
 * folder under `Assets/` has metadata, every metadata file belongs to an asset,
 * and no GUID is used twice. Writing assets, importing them or building them
 * stays out of scope.
 *
 * The scan is bounded. A tree that exceeds the entry limit is reported as
 * truncated instead of hanging the UI on a pathological folder.
 */
data class ProjectSummary(
    val hasAssets: Boolean,
    val unityVersion: String?,
    val assetFiles: Int,
    val assetFolders: Int,
    val metaFiles: Int,
    val missingMeta: List<String>,
    val orphanMeta: List<String>,
    val metaWithoutGuid: List<String>,
    val duplicateGuids: List<String>,
    val entriesScanned: Int,
    val truncated: Boolean,
) {
    val integrityIssues: Int
        get() = missingMeta.size + orphanMeta.size + metaWithoutGuid.size + duplicateGuids.size

    fun describe(): String = buildString {
        if (!hasAssets) {
            append("no Assets/ folder")
            return@buildString
        }
        append("$assetFiles assets, $assetFolders folders, $metaFiles metadata")
        if (integrityIssues == 0) {
            append(" · integrity ok")
        } else {
            append(" · $integrityIssues integrity issues")
        }
        if (truncated) append(" · scan truncated")
    }

    companion object {
        const val MAX_ENTRIES = 20_000
        const val MAX_DEPTH = 32
        const val MAX_REPORTED = 25
        private const val MAX_META_BYTES = 64 * 1024
        private val GUID = Regex("^[0-9a-fA-F]{32}$")

        /** Folders Unity regenerates; copying or judging them is pointless. */
        private val IGNORED_DIRECTORIES = setOf(
            "Library", "Temp", "Logs", "obj", "Obj", "UserSettings", "Builds", "build",
        )

        fun read(root: File, maxEntries: Int = MAX_ENTRIES): ProjectSummary {
            val assets = File(root, "Assets")
            val version = readVersion(File(root, "ProjectSettings/ProjectVersion.txt"))
            if (!assets.isDirectory) {
                return ProjectSummary(
                    hasAssets = false,
                    unityVersion = version,
                    assetFiles = 0,
                    assetFolders = 0,
                    metaFiles = 0,
                    missingMeta = emptyList(),
                    orphanMeta = emptyList(),
                    metaWithoutGuid = emptyList(),
                    duplicateGuids = emptyList(),
                    entriesScanned = 0,
                    truncated = false,
                )
            }

            val files = mutableListOf<String>()
            val folders = mutableListOf<String>()
            val metas = mutableListOf<String>()
            var truncated = false
            var scanned = 0

            val stack = ArrayDeque<Pair<File, Int>>()
            stack.addLast(assets to 0)
            while (stack.isNotEmpty()) {
                val (folder, depth) = stack.removeLast()
                if (depth > MAX_DEPTH) {
                    truncated = true
                    continue
                }
                val children = folder.listFiles()?.sortedBy { it.name } ?: continue
                for (child in children) {
                    if (++scanned > maxEntries) {
                        truncated = true
                        break
                    }
                    val relative = relativePath(root, child)
                    if (child.isDirectory) {
                        if (isIgnored(child.name)) continue
                        folders.add(relative)
                        stack.addLast(child to depth + 1)
                    } else if (child.name.endsWith(".meta")) {
                        metas.add(relative)
                    } else {
                        if (isIgnored(child.name)) continue
                        files.add(relative)
                    }
                }
                if (truncated) break
            }

            val metaByAsset = metas.associateBy { it.removeSuffix(".meta") }
            val missingMeta = files.filter { it !in metaByAsset }.sorted()
            val missingFolderMeta = folders.filter { it !in metaByAsset }.sorted()
            val known = files.toHashSet().apply { addAll(folders) }
            val orphanMeta = metas.filter { it.removeSuffix(".meta") !in known }.sorted()

            val withoutGuid = mutableListOf<String>()
            val seen = HashMap<String, String>()
            val duplicates = mutableListOf<String>()
            for (meta in metas.sorted()) {
                val guid = readGuid(File(root, meta))
                if (guid == null) {
                    withoutGuid.add(meta)
                    continue
                }
                val previous = seen.putIfAbsent(guid.lowercase(), meta)
                if (previous != null) duplicates.add("$guid used by $previous and $meta")
            }

            return ProjectSummary(
                hasAssets = true,
                unityVersion = version,
                assetFiles = files.size,
                assetFolders = folders.size,
                metaFiles = metas.size,
                missingMeta = (missingMeta + missingFolderMeta).take(MAX_REPORTED),
                orphanMeta = orphanMeta.take(MAX_REPORTED),
                metaWithoutGuid = withoutGuid.take(MAX_REPORTED),
                duplicateGuids = duplicates.take(MAX_REPORTED),
                entriesScanned = scanned,
                truncated = truncated,
            )
        }

        private fun isIgnored(name: String): Boolean =
            name.startsWith(".") || name.endsWith("~") || name in IGNORED_DIRECTORIES

        private fun relativePath(root: File, file: File): String =
            file.relativeTo(root).invariantSeparatorsPath

        private fun readVersion(file: File): String? {
            if (!file.isFile) return null
            return try {
                file.useLines { lines ->
                    lines.firstOrNull { it.startsWith("m_EditorVersion:") }
                        ?.substringAfter(':')
                        ?.trim()
                        ?.takeIf { it.isNotEmpty() }
                }
            } catch (_: java.io.IOException) {
                null
            }
        }

        private fun readGuid(meta: File): String? {
            if (meta.length() > MAX_META_BYTES) return null
            return try {
                meta.useLines { lines ->
                    lines.take(64)
                        .firstOrNull { it.startsWith("guid:") }
                        ?.substringAfter(':')
                        ?.trim()
                        ?.takeIf { GUID.matches(it) }
                }
            } catch (_: java.io.IOException) {
                null
            }
        }
    }
}
