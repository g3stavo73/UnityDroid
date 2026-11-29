package dev.unitydroid.project

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class ImportBudgetTest {

    @Test
    fun counts_entries_and_bytes() {
        val budget = ImportBudget(maxEntries = 10, maxDepth = 3, maxBytes = 1000)
        budget.onDirectory(0)
        budget.onEntry()
        budget.onBytes(400)
        budget.onBytes(500)
        assertEquals(2, budget.entries)
        assertEquals(900L, budget.bytes)
    }

    @Test
    fun too_many_entries_is_refused() {
        val budget = ImportBudget(maxEntries = 2, maxDepth = 3, maxBytes = 1000)
        budget.onEntry()
        budget.onEntry()
        assertThrows(ImportLimitExceeded::class.java) { budget.onEntry() }
    }

    @Test
    fun too_much_data_is_refused() {
        val budget = ImportBudget(maxEntries = 10, maxDepth = 3, maxBytes = 100)
        budget.onBytes(60)
        assertThrows(ImportLimitExceeded::class.java) { budget.onBytes(60) }
    }

    @Test
    fun deep_nesting_is_refused() {
        val budget = ImportBudget(maxEntries = 10, maxDepth = 2, maxBytes = 1000)
        budget.onDirectory(2)
        assertThrows(ImportLimitExceeded::class.java) { budget.onDirectory(3) }
    }

    @Test
    fun negative_sizes_are_refused() {
        val budget = ImportBudget()
        assertThrows(ImportLimitExceeded::class.java) { budget.onBytes(-1) }
    }

    @Test
    fun defaults_allow_a_realistic_project() {
        val budget = ImportBudget()
        repeat(5_000) { budget.onEntry() }
        budget.onBytes(1L * 1024 * 1024 * 1024)
        assertEquals(5_000, budget.entries)
    }
}
