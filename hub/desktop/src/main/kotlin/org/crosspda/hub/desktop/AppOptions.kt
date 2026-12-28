package org.crosspda.hub.desktop

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.intOrNull
import kotlinx.serialization.json.doubleOrNull
import kotlin.math.roundToInt
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException

// Tools > Options (design D11): the start screen, details panes, what the
// Agenda shows, Sync automatically, the Notes tree's collapsed notebooks and
// the dragged pane widths, kept in options.json beside the skin.
// Desktop-only: none of it syncs.

const val OPTION_START = "startIn"
const val OPTION_DETAILS = "detailsPanes"
const val OPTION_AGENDA = "agenda"
const val OPTION_SYNC_AUTO = "syncAutomatically"
const val OPTION_COLLAPSED = "collapsedNotebooks"
const val OPTION_PANE_WIDTHS = "paneWidths"

/** A saved pane width past this is a mistake, not a width: it is dropped as unreadable. */
private const val PANE_WIDTH_LIMIT = 10_000

/** The screens Start in offers: the apps, not the Sync page. */
val START_SCREENS: List<Section> = Section.entries - Section.Sync

/** The options a window shows, as one value. */
data class AppSettings(
    val startIn: Section = Section.Agenda,
    val detailsPanes: Boolean = true,
    val agenda: AgendaFilter = AgendaFilter(),
    /** Go to every waiting device about 5 s after a saved change (design D14); on by default. */
    val syncAutomatically: Boolean = true,
    /** The Notes tree's collapsed notebooks (record IDs in hex). */
    val collapsedNotebooks: Set<String> = emptySet(),
    /**
     * Pane widths in dp the user dragged, by pane id (design D19): clamped
     * to each pane's limits where used; ids this version doesn't know are
     * kept, so an older or newer hub's widths survive.
     */
    val paneWidths: Map<String, Int> = emptyMap(),
)

fun paneWidthsToJson(w: Map<String, Int>): JsonElement = JsonObject(w.toSortedMap().mapValues { JsonPrimitive(it.value) })

/** The saved pane widths: whole positive numbers by id; anything else (or no object) is left out. */
fun paneWidthsFromJson(e: JsonElement?): Map<String, Int> =
    (e as? JsonObject).orEmpty().mapNotNull { (id, v) ->
        val n = (v as? JsonPrimitive)?.takeIf { !it.isString }?.doubleOrNull ?: return@mapNotNull null
        if (n.isNaN() || n < 1 || n > PANE_WIDTH_LIMIT) null else id to n.roundToInt()
    }.toMap()

fun agendaToJson(f: AgendaFilter): JsonElement = JsonObject(
    mapOf(
        "back" to JsonPrimitive(f.daysBack),
        "ahead" to JsonPrimitive(f.daysAhead),
        "categories" to JsonObject(
            f.categories.filterValues { !it.all }.entries.associate { (kind, c) ->
                kind.key to JsonObject(mapOf("none" to JsonPrimitive(c.none), "tags" to JsonArray(c.tags.map { JsonPrimitive(it) })))
            },
        ),
    ),
)

/** The Agenda options read back; anything unreadable is left at its default. */
fun agendaFromJson(e: JsonElement?): AgendaFilter {
    val o = e as? JsonObject ?: return AgendaFilter()
    fun reach(key: String) = ((o[key] as? JsonPrimitive)?.intOrNull ?: MAX_AGENDA_REACH).coerceIn(0, MAX_AGENDA_REACH)
    val cats = (o["categories"] as? JsonObject).orEmpty().mapNotNull { (key, v) ->
        val kind = AgendaKind.entries.firstOrNull { it.key == key } ?: return@mapNotNull null
        val c = v as? JsonObject ?: return@mapNotNull null
        val none = (c["none"] as? JsonPrimitive)?.booleanOrNull ?: false
        val tags = (c["tags"] as? JsonArray).orEmpty().mapNotNull { (it as? JsonPrimitive)?.takeIf { p -> p.isString }?.content }
        kind to AgendaCategories(none, tags.distinct())
    }.toMap()
    return AgendaFilter(reach("back"), reach("ahead"), cats)
}

/** Reads the options from [options] (blocking: off the UI thread); defaults for anything missing or unreadable. */
fun readSettings(options: Options?): AppSettings {
    if (options == null) return AppSettings()
    fun get(key: String) = runCatching { options.get(key) }.getOrNull()
    return AppSettings(
        startIn = Section.parse((get(OPTION_START) as? JsonPrimitive)?.takeIf { it.isString }?.content)?.takeIf { it in START_SCREENS } ?: Section.Agenda,
        detailsPanes = (get(OPTION_DETAILS) as? JsonPrimitive)?.booleanOrNull ?: true,
        agenda = agendaFromJson(get(OPTION_AGENDA)),
        syncAutomatically = (get(OPTION_SYNC_AUTO) as? JsonPrimitive)?.booleanOrNull ?: true,
        collapsedNotebooks = (get(OPTION_COLLAPSED) as? JsonArray).orEmpty()
            .mapNotNull { (it as? JsonPrimitive)?.takeIf { p -> p.isString }?.content }.toSet(),
        paneWidths = paneWidthsFromJson(get(OPTION_PANE_WIDTHS)),
    )
}

/**
 * The window's options. [settings] is published for the UI; [save] writes
 * the changed values on this owner's worker (never the UI thread). With no
 * [options] (tests) nothing is written.
 */
class AppOptions(private val options: Options?, initial: AppSettings = AppSettings()) : AutoCloseable {
    private val rp = Republisher()
    var settings by mutableStateOf(initial, rp.policy())
        private set
    /** Why the last save failed, or null. */
    var error by mutableStateOf<String?>(null, rp.policy())
        private set
    private val worker: ExecutorService = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-app-options").apply { isDaemon = true } }

    /** Shows [new] at once and saves what changed from the current settings. UI thread. */
    fun save(new: AppSettings) {
        val old = settings
        settings = new
        val store = options ?: return
        if (old == new) return
        val writes = buildList {
            if (old.startIn != new.startIn) add(OPTION_START to JsonPrimitive(new.startIn.key))
            if (old.detailsPanes != new.detailsPanes) add(OPTION_DETAILS to JsonPrimitive(new.detailsPanes))
            if (old.agenda != new.agenda) add(OPTION_AGENDA to agendaToJson(new.agenda))
            if (old.syncAutomatically != new.syncAutomatically) add(OPTION_SYNC_AUTO to JsonPrimitive(new.syncAutomatically))
            if (old.collapsedNotebooks != new.collapsedNotebooks) add(OPTION_COLLAPSED to JsonArray(new.collapsedNotebooks.sorted().map { JsonPrimitive(it) }))
            if (old.paneWidths != new.paneWidths) add(OPTION_PANE_WIDTHS to paneWidthsToJson(new.paneWidths))
        }
        try {
            worker.execute {
                val failed = writes.mapNotNull { (k, v) -> runCatching { store.set(k, v) }.exceptionOrNull() }.firstOrNull()
                Snapshot.withMutableSnapshot { error = failed?.let { "Options not saved: ${it.message ?: it}" } }
            }
        } catch (_: RejectedExecutionException) {
            // Closed: the window is going away.
        }
    }

    fun dismissError() {
        error = null
    }

    /** Writes the values again once the window is composed (see [Republisher]). */
    fun windowShown() = try {
        worker.execute { rp.all { Snapshot.withMutableSnapshot { settings = settings; error = error } } }
    } catch (_: RejectedExecutionException) {
    }

    override fun close() {
        worker.shutdown()
    }
}
