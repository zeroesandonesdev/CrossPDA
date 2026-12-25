# CrossPDA Hub

The desktop app that syncs with a CrossPDA device over Wi-Fi
(`openspec/changes/hub-sync`). It is one Gradle build with two modules:

| Module | What it holds |
| --- | --- |
| `shared/` | Kotlin Multiplatform, `jvm` target for now (Android later, design D1). `commonMain` has no UI and no platform calls: the record codec, the store log, field stamps, the repeat-rule subset, the store API, the sync file, restore, and the store side of a sync session. `jvmMain` has the file system. |
| `desktop/` | The Compose Desktop app. For now a placeholder window. |

The store is a byte-for-byte port of the firmware's (`lib/PimStore`), with the
same files: `docs/pim-record-format.md` is the contract for both, and
`docs/pim-sync-protocol.md` for the session.

## Versions

| Tool | Version |
| --- | --- |
| JDK | 17 (Temurin) |
| Gradle (wrapper) | 9.9.4 |
| Kotlin | 2.5.0 |
| Compose Multiplatform | 1.13.0 |
| kotlinx-serialization-json (tests only) | 1.11.0 |

Versions are pinned in `gradle/libs.versions.toml` and
`gradle/wrapper/gradle-wrapper.properties` (with the distribution's SHA-256).

## Build, test, run

You need JDK 17 on the path, or `JAVA_HOME` set to it. Gradle never
downloads a JDK (`org.gradle.java.installations.auto-download=false` in
`gradle.properties`).

```sh
cd hub
./gradlew :shared:jvmTest            # store tests; they read ../test/pim_fixtures in place
./gradlew :desktop:run               # opens the placeholder window
./gradlew :desktop:createDistributable   # app image in desktop/build/compose/binaries/main/app
```

On Windows use `gradlew.bat`. CI runs `./gradlew :shared:jvmTest
:desktop:check` in the `hub` job of `.github/workflows/ci.yml`.

The tests read the shared fixtures from `../test/pim_fixtures` (set by
`shared/build.gradle.kts`), so a fixture change breaks the C++ and the Kotlin
tests at once. `PIM_FIXTURES_REGENERATE=1 ./gradlew :shared:jvmTest` rewrites
`test/pim_fixtures/sync-file/hub-written.log`, the sync file the Kotlin store
writes for the C++ reader to check.

## Where data and keys are kept

The hub keeps its store in one folder, laid out as the device's `/CrossPDA/`:

- `records-<N>.log`: the store log (records, compaction, the copy ID in the
  header);
- `sync-peers-<N>.log`: the sync file: pairings with their keys (in clear, as
  on the device's card), the knowledge vector;
- `damaged-<N>-<k>.log`: copies of damaged log files, kept by the open that
  found the damage.

Which folder that is (the app data folder of each system) is chosen with the
hub screens (tasks group 7). Before a restore, the screen must take a safety backup of
the current store, as the firmware does (`PimStore::restoreBackup`): the
store's `restore()` doesn't take one itself. Copying a store folder between machines is not a
supported way to move data: restore a backup instead (design D16).

## Code map (`shared/src/commonMain/kotlin/org/crosspda/hub/store/`)

| File | What |
| --- | --- |
| `Bytes.kt` | Little-endian helpers, hex, CRC32 |
| `Ids.kt` | Record IDs, copy IDs (ordered as unsigned bytes), the hybrid version clock |
| `Entry.kt` | Entry layout: encode, check, decode; record types; the winner rule |
| `Files.kt` | The file system interface, and an in-memory one for tests |
| `Log.kt` | Generations, damage scan, torn tail, newer format, append, compaction, backups |
| `Item.kt`, `Records.kt` | Typed items, notebooks, tags and links; role ranges; validation |
| `Stamps.kt` | Field stamps: reading, the writer's rule on save |
| `Recurrence.kt` | The repeat-rule subset and its expansion |
| `Store.kt` | The store API: items, trash, private filter, notebooks, links, tags, settings areas 1, 7 and 13, labelled markers |
| `Sync.kt` | Knowledge vectors, what to send, the clock-ahead check, record-level apply, the ID list, restore in both modes |
| `SyncFile.kt` | The sync file |

The hub's field merge (tasks group 5) comes next: it replaces `applyReceived`
for items and settings and uses `FieldStamps`, `bringBack` and the labelled
markers.
