package dev.unitydroid.project

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class ProjectSummaryTest {

    @get:Rule
    val temp = TemporaryFolder()

    private fun project(): File {
        val root = temp.newFolder("Project")
        File(root, "ProjectSettings").mkdirs()
        File(root, "ProjectSettings/ProjectVersion.txt")
            .writeText("m_EditorVersion: 2022.3.62f3\nm_EditorVersionWithRevision: 2022.3.62f3 (a1b2c3)\n")
        File(root, "Assets").mkdirs()
        return root
    }

    private fun asset(root: File, relative: String, guid: String?, isDirectory: Boolean = false) {
        val path = File(root, relative)
        if (isDirectory) path.mkdirs() else {
            path.parentFile.mkdirs()
            path.writeText("content\n")
        }
        val meta = File(root, "$relative.meta")
        if (guid != null) {
            meta.writeText("fileFormatVersion: 2\nguid: $guid\n")
        } else if (meta.parentFile?.mkdirs() != true) {
            meta.parentFile.mkdirs()
        }
        if (guid == null && meta.exists()) meta.writeText("fileFormatVersion: 2\n")
    }

    @Test
    fun clean_project_reports_integrity_ok() {
        val root = project()
        asset(root, "Assets/Scenes", "0123456789abcdef0123456789abcdef", isDirectory = true)
        asset(root, "Assets/Scenes/Main.unity", "fedcba9876543210fedcba9876543210")

        val summary = ProjectSummary.read(root)

        assertTrue(summary.hasAssets)
        assertEquals("2022.3.62f3", summary.unityVersion)
        assertEquals(1, summary.assetFiles)
        assertEquals(1, summary.assetFolders)
        assertEquals(2, summary.metaFiles)
        assertEquals(0, summary.integrityIssues)
        assertTrue(summary.describe().contains("integrity ok"))
    }

    @Test
    fun asset_without_meta_is_reported() {
        val root = project()
        File(root, "Assets/Loose.cs").writeText("class Loose {}\n")

        val summary = ProjectSummary.read(root)

        assertEquals(listOf("Assets/Loose.cs"), summary.missingMeta)
        assertTrue(summary.describe().contains("1 integrity issues"))
    }

    @Test
    fun meta_without_asset_is_reported() {
        val root = project()
        File(root, "Assets/Gone.cs.meta").writeText("fileFormatVersion: 2\nguid: ${"a".repeat(32)}\n")

        val summary = ProjectSummary.read(root)

        assertEquals(listOf("Assets/Gone.cs.meta"), summary.orphanMeta)
    }

    @Test
    fun meta_without_guid_is_reported() {
        val root = project()
        File(root, "Assets/Empty.cs").writeText("class Empty {}\n")
        File(root, "Assets/Empty.cs.meta").writeText("fileFormatVersion: 2\n")

        val summary = ProjectSummary.read(root)

        assertEquals(listOf("Assets/Empty.cs.meta"), summary.metaWithoutGuid)
    }

    @Test
    fun duplicate_guids_are_case_insensitive() {
        val root = project()
        asset(root, "Assets/A.cs", "AAAAAAAABBBBBBBBCCCCCCCCDDDDDDDD")
        asset(root, "Assets/B.cs", "aaaaaaaabbbbbbbbccccccccdddddddd")

        val summary = ProjectSummary.read(root)

        assertEquals(1, summary.duplicateGuids.size)
        assertTrue(summary.duplicateGuids[0].contains("Assets/A.cs.meta"))
        assertTrue(summary.duplicateGuids[0].contains("Assets/B.cs.meta"))
    }

    @Test
    fun regenerated_and_hidden_entries_are_ignored() {
        val root = project()
        File(root, "Assets/Library").mkdirs()
        File(root, "Assets/Library/Artifact.asset").writeText("x")
        File(root, "Assets/.git").mkdirs()
        File(root, "Assets/.git/HEAD").writeText("x")
        File(root, "Assets/Scenes.cs~").writeText("x")

        val summary = ProjectSummary.read(root)

        assertEquals(0, summary.assetFiles)
        assertEquals(0, summary.assetFolders)
        assertEquals(0, summary.integrityIssues)
    }

    @Test
    fun missing_assets_folder_is_reported_without_throwing() {
        val root = temp.newFolder("NotAProject")

        val summary = ProjectSummary.read(root)

        assertFalse(summary.hasAssets)
        assertEquals(0, summary.entriesScanned)
        assertTrue(summary.describe().contains("no Assets/"))
    }

    @Test
    fun truncated_scan_is_flagged() {
        val root = project()
        repeat(6) { index -> asset(root, "Assets/File$index.cs", "%032x".format(index + 1)) }

        val summary = ProjectSummary.read(root, maxEntries = 3)

        assertTrue(summary.truncated)
        assertTrue(summary.describe().contains("truncated"))
    }

    @Test
    fun paths_are_relative_with_forward_slashes() {
        val root = project()
        File(root, "Assets/Deep/Nested").mkdirs()
        File(root, "Assets/Deep/Nested/Thing.cs").writeText("x")

        val summary = ProjectSummary.read(root)

        assertTrue(summary.missingMeta.contains("Assets/Deep/Nested/Thing.cs"))
        assertTrue(summary.missingMeta.none { it.contains('\\') })
    }
}
