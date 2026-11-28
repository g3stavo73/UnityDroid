package dev.unitydroid.project

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.security.MessageDigest
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Exercises the copy algorithm itself, not the budget arithmetic.
 *
 * Each test drives [TreeImporter] with a provider double and real files on disk,
 * so the assertions are about what a user would end up with after an import.
 */
class TreeImporterTest {

    @get:Rule
    val temp = TemporaryFolder()

    private class FakeFile(
        override val name: String?,
        private val content: ByteArray,
        private val declared: Long = content.size.toLong(),
        private val failAfter: Int = -1,
        private val opened: AtomicBoolean? = null,
    ) : TreeEntry {
        override val isDirectory = false
        override val isFile = true
        override val size = declared

        override fun open(): InputStream {
            opened?.set(true)
            return object : InputStream() {
                private var position = 0

                override fun read(): Int {
                    val one = ByteArray(1)
                    return if (read(one, 0, 1) < 0) -1 else one[0].toInt() and 0xFF
                }

                override fun read(buffer: ByteArray, offset: Int, length: Int): Int {
                    if (failAfter >= 0 && position >= failAfter) {
                        throw IOException("the provider reset the connection")
                    }
                    if (position >= content.size) return -1
                    var count = minOf(length, content.size - position)
                    if (failAfter >= 0) count = minOf(count, failAfter - position)
                    if (count <= 0) throw IOException("the provider reset the connection")
                    System.arraycopy(content, position, buffer, offset, count)
                    position += count
                    return count
                }
            }
        }

        override fun children(): List<TreeEntry> = error("a file has no children")
    }

    private class FakeDir(override val name: String?, private val entries: List<TreeEntry>) : TreeEntry {
        override val isDirectory = true
        override val isFile = false
        override val size = 0L

        override fun open(): InputStream = error("a folder has no content")

        override fun children(): List<TreeEntry> = entries
    }

    private fun sha256(bytes: ByteArray): ByteArray =
        MessageDigest.getInstance("SHA-256").digest(bytes)

    private fun destination(): File = temp.newFolder("staging")

    @Test
    fun copies_a_nested_tree_and_reports_what_it_did() {
        val payload = ByteArray(200_000) { (it % 251).toByte() }
        val source = FakeDir(
            "Project",
            listOf(
                FakeDir("Assets", listOf(FakeFile("Asset.cs", payload), FakeFile("Asset.cs.meta", "guid: 1\n".toByteArray()))),
                FakeFile("README.md", "# hi\n".toByteArray()),
            ),
        )
        val staging = destination()

        val report = TreeImporter().import(source, staging)

        assertEquals(3, report.files)
        assertArrayEquals(payload, File(staging, "Assets/Asset.cs").readBytes())
        assertArrayEquals("guid: 1\n".toByteArray(), File(staging, "Assets/Asset.cs.meta").readBytes())
        assertEquals(1, report.verifiedMetaFiles)
        assertEquals(payload.size + "guid: 1\n".toByteArray().size + "# hi\n".length, report.bytes.toInt())
    }

    @Test
    fun a_declared_size_beyond_the_budget_is_refused_before_reading() {
        val opened = AtomicBoolean(false)
        val big = FakeFile("Big.bin", ByteArray(4096), declared = 4096, opened = opened)
        val source = FakeDir("Project", listOf(big))
        val budget = ImportBudget(maxEntries = 10, maxDepth = 5, maxBytes = 1024)

        val failure = assertThrows(ImportLimitExceeded::class.java) {
            TreeImporter(budget).import(source, destination())
        }

        assertTrue(failure.message!!.contains("only 1024 remain"))
        assertFalse("the stream must not be opened when the declared size cannot fit", opened.get())
    }

    @Test
    fun an_unknown_size_is_capped_while_streaming_and_leaves_no_partial_file() {
        val source = FakeDir("Project", listOf(FakeFile("Stream.bin", ByteArray(10_000), declared = -1)))
        val budget = ImportBudget(maxEntries = 10, maxDepth = 5, maxBytes = 2048)
        val staging = destination()

        assertThrows(ImportLimitExceeded::class.java) {
            TreeImporter(budget).import(source, staging)
        }

        assertFalse("a refused file must not survive", File(staging, "Stream.bin").exists())
    }

    @Test
    fun a_provider_that_reports_zero_is_streamed_until_the_budget_stops_it() {
        val source = FakeDir("Project", listOf(FakeFile("Zero.bin", ByteArray(4096), declared = 0)))
        val budget = ImportBudget(maxEntries = 10, maxDepth = 5, maxBytes = 1024)
        val staging = destination()

        assertThrows(ImportLimitExceeded::class.java) {
            TreeImporter(budget).import(source, staging)
        }
        assertFalse(File(staging, "Zero.bin").exists())
    }

    @Test
    fun two_names_that_sanitise_to_the_same_name_are_refused() {
        val first = FakeFile("a:b.txt", "first".toByteArray())
        val second = FakeFile("a*b.txt", "second".toByteArray())
        val source = FakeDir("Project", listOf(first, second))
        val staging = destination()

        val failure = assertThrows(TreeImportError::class.java) {
            TreeImporter().import(source, staging)
        }

        assertTrue(failure.message!!.contains("a:b.txt"))
        assertTrue(failure.message!!.contains("a*b.txt"))
        assertEquals("first", File(staging, "a_b.txt").readText())
    }

    @Test
    fun collision_detection_is_case_insensitive() {
        val source = FakeDir(
            "Project",
            listOf(FakeFile("Data.bin", "one".toByteArray()), FakeFile("data.bin", "two".toByteArray())),
        )

        assertThrows(TreeImportError::class.java) {
            TreeImporter().import(source, destination())
        }
    }

    @Test
    fun the_same_name_in_different_folders_is_allowed() {
        val source = FakeDir(
            "Project",
            listOf(
                FakeDir("A", listOf(FakeFile("same.txt", "a".toByteArray()))),
                FakeDir("B", listOf(FakeFile("same.txt", "b".toByteArray()))),
            ),
        )
        val staging = destination()

        TreeImporter().import(source, staging)

        assertEquals("a", File(staging, "A/same.txt").readText())
        assertEquals("b", File(staging, "B/same.txt").readText())
    }

    @Test
    fun metadata_is_copied_byte_for_byte_and_digest_verified() {
        val meta = ByteArray(512) { (it * 7 and 0xFF).toByte() }
        val source = FakeDir("Project", listOf(FakeFile("Asset.cs.meta", meta)))
        val staging = destination()

        val report = TreeImporter().import(source, staging)

        val copied = File(staging, "Asset.cs.meta").readBytes()
        assertArrayEquals(meta, copied)
        assertArrayEquals(sha256(meta), sha256(copied))
        assertEquals(1, report.verifiedMetaFiles)
    }

    @Test
    fun a_provider_failure_mid_file_leaves_nothing_behind() {
        val source = FakeDir("Project", listOf(FakeFile("Broken.bin", ByteArray(4096), failAfter = 100)))
        val staging = destination()

        val failure = assertThrows(TreeImportError::class.java) {
            TreeImporter().import(source, staging)
        }

        assertTrue(failure.cause is IOException)
        assertFalse(File(staging, "Broken.bin").exists())
    }

    @Test
    fun a_truncated_file_is_detected() {
        val source = FakeDir("Project", listOf(FakeFile("Short.bin", ByteArray(100), declared = 500)))
        val staging = destination()

        val failure = assertThrows(TreeImportError::class.java) {
            TreeImporter().import(source, staging)
        }

        assertTrue(failure.message!!.contains("truncated"))
        assertFalse(File(staging, "Short.bin").exists())
    }

    @Test
    fun the_depth_limit_is_enforced() {
        val deep = FakeDir("a", listOf(FakeDir("b", listOf(FakeDir("c", listOf(FakeDir("d", emptyList())))))))
        val budget = ImportBudget(maxEntries = 100, maxDepth = 2, maxBytes = 1_000_000)

        assertThrows(ImportLimitExceeded::class.java) {
            TreeImporter(budget).import(FakeDir("Project", listOf(deep)), destination())
        }
    }

    @Test
    fun the_entry_limit_is_enforced() {
        val files = (1..5).map { FakeFile("f$it.txt", "x".toByteArray()) }
        val budget = ImportBudget(maxEntries = 2, maxDepth = 5, maxBytes = 1_000_000)

        assertThrows(ImportLimitExceeded::class.java) {
            TreeImporter(budget).import(FakeDir("Project", files), destination())
        }
    }

    @Test
    fun regenerated_folders_are_skipped_and_named() {
        val source = FakeDir(
            "Project",
            listOf(
                FakeDir("Library", listOf(FakeFile("cache.bin", ByteArray(10)))),
                FakeDir("Assets", emptyList()),
                FakeFile("keep.txt", "keep".toByteArray()),
            ),
        )
        val staging = destination()

        val report = TreeImporter().import(source, staging)

        assertEquals(listOf("Library"), report.skippedDirectories)
        assertFalse(File(staging, "Library").exists())
        assertTrue(File(staging, "Assets").isDirectory)
        assertEquals("keep", File(staging, "keep.txt").readText())
    }

    @Test
    fun a_traversal_name_cannot_escape_the_destination() {
        val source = FakeDir("Project", listOf(FakeFile("../../escape.txt", "payload".toByteArray())))
        val staging = temp.newFolder("staging2")

        TreeImporter().import(source, staging)

        val escaped = File(staging.parentFile, "escape.txt")
        assertFalse("nothing may be written outside the destination", escaped.exists())
        assertEquals(1, staging.listFiles()!!.count { it.isFile })
    }

    @Test
    fun an_empty_file_is_copied() {
        val source = FakeDir("Project", listOf(FakeFile("empty.txt", ByteArray(0), declared = 0)))
        val staging = destination()

        val report = TreeImporter().import(source, staging)

        assertTrue(File(staging, "empty.txt").isFile)
        assertEquals(0L, File(staging, "empty.txt").length())
        assertEquals(1, report.files)
    }
}
