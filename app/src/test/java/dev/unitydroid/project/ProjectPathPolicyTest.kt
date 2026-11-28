package dev.unitydroid.project

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class ProjectPathPolicyTest {

    @get:Rule
    val temporaryFolder = TemporaryFolder()

    @Test
    fun path_separators_cannot_survive_sanitising() {
        assertEquals("_etc_passwd", ProjectPathPolicy.sanitizeSegment("../etc/passwd"))
        assertEquals("_etc_passwd", ProjectPathPolicy.sanitizeSegment("..\\etc\\passwd"))
        assertFalse(ProjectPathPolicy.sanitizeSegment("../../").contains('/'))
    }

    @Test
    fun dot_and_dot_dot_are_replaced() {
        assertEquals("entry", ProjectPathPolicy.sanitizeSegment(".."))
        assertEquals("entry", ProjectPathPolicy.sanitizeSegment("."))
        assertEquals("entry", ProjectPathPolicy.sanitizeSegment("   "))
        assertEquals("project", ProjectPathPolicy.sanitizeSegment("..", fallback = "project"))
    }

    @Test
    fun control_characters_and_reserved_symbols_are_replaced() {
        assertEquals("a_b_c", ProjectPathPolicy.sanitizeSegment("a\u0000b\u001Fc"))
        assertEquals("a_b", ProjectPathPolicy.sanitizeSegment("a:b"))
        assertEquals("a_b", ProjectPathPolicy.sanitizeSegment("a|b"))
    }

    @Test
    fun ordinary_names_are_preserved() {
        assertEquals("Main.unity", ProjectPathPolicy.sanitizeSegment("Main.unity"))
        assertEquals(
            "PlayerController.cs.meta",
            ProjectPathPolicy.sanitizeSegment("PlayerController.cs.meta"),
        )
        assertEquals("café", ProjectPathPolicy.sanitizeSegment("café"))
        assertEquals("my project", ProjectPathPolicy.sanitizeSegment("my project"))
    }

    @Test
    fun long_names_are_bounded() {
        val long = "a".repeat(500)
        assertEquals(ProjectPathPolicy.MAX_NAME_LENGTH, ProjectPathPolicy.sanitizeSegment(long).length)
    }

    @Test
    fun safe_segment_rejects_traversal_and_separators() {
        assertFalse(ProjectPathPolicy.isSafeSegment(".."))
        assertFalse(ProjectPathPolicy.isSafeSegment("."))
        assertFalse(ProjectPathPolicy.isSafeSegment("a/b"))
        assertFalse(ProjectPathPolicy.isSafeSegment(""))
        assertFalse(ProjectPathPolicy.isSafeSegment(" padded"))
        assertTrue(ProjectPathPolicy.isSafeSegment("Main.unity"))
    }

    @Test
    fun containment_rejects_siblings_and_parents() {
        val root = temporaryFolder.newFolder("staging")
        val scenes = File(root, "Scenes")
        assertTrue(scenes.mkdirs())
        assertTrue(ProjectPathPolicy.isContained(root, scenes))
        assertTrue(ProjectPathPolicy.isContained(root, File(root, "Scenes/Main.unity")))
        assertFalse(ProjectPathPolicy.isContained(root, File(root.parentFile, "staging-other")))
        assertFalse(ProjectPathPolicy.isContained(root, File(root, "../escape")))
    }

    @Test
    fun regenerated_directories_are_ignored_but_assets_are_not() {
        assertTrue(ProjectPathPolicy.isIgnoredDirectory("Library"))
        assertTrue(ProjectPathPolicy.isIgnoredDirectory("Temp"))
        assertTrue(ProjectPathPolicy.isIgnoredDirectory("obj"))
        assertTrue(ProjectPathPolicy.isIgnoredDirectory(".git"))
        assertFalse(ProjectPathPolicy.isIgnoredDirectory("Assets"))
        assertFalse(ProjectPathPolicy.isIgnoredDirectory("Packages"))
        assertFalse(ProjectPathPolicy.isIgnoredDirectory("ProjectSettings"))
    }
}
