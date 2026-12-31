# CrossPDA Hub

The desktop app that syncs with a CrossPDA device over Wi-Fi
(`openspec/changes/hub-sync`). It is one Gradle build with two modules:

| Module | What it holds |
| --- | --- |
| `shared/` | Kotlin Multiplatform, `jvm` target for now (Android later, design D1). `commonMain` has no UI and no platform calls: the record codec, the store log, field stamps, the repeat-rule subset, the store API, the sync file, restore, and the store side of a sync session. `jvmMain` has the file system. |
| `desktop/` | The Compose Desktop app: Notes, Tasks, Calendar, Contacts, the Sync page, backup and restore. |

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
./gradlew :desktop:run               # opens the hub window (or ./run-desktop.sh, below)
./gradlew :desktop:createDistributable   # app image in desktop/build/compose/binaries/main/app
./gradlew :desktop:packageDeb        # Linux package in desktop/build/compose/binaries/main/deb
```

On Windows use `gradlew.bat`. CI runs `./gradlew :shared:jvmTest
:desktop:check` in the `hub` job of `.github/workflows/ci.yml`.

The tests read the shared fixtures from `../test/pim_fixtures` (set by
`shared/build.gradle.kts`), so a fixture change breaks the C++ and the Kotlin
tests at once. `PIM_FIXTURES_REGENERATE=1 ./gradlew :shared:jvmTest` rewrites
`test/pim_fixtures/sync-file/hub-written.log`, the sync file the Kotlin store
writes for the C++ reader to check.

`./run-desktop.sh` starts the hub from a checkout for development (it finds
JDK 17 in `JAVA_HOME` or `~/.local/jdk`). The installers below are for use.

## Install

The installers are not signed.

### Windows (MSI)

1. Get `CrossPDA Hub-<version>.msi`: from the `crosspda-hub-msi` artifact of a
   manual run of the CI workflow, or build it yourself (below).
2. Double-click it. Windows SmartScreen says "Windows protected your PC",
   because the installer is unsigned: click **More info**, then **Run anyway**.
3. The installer is per user: it needs no administrator rights and by default
   installs under `%LOCALAPPDATA%`; you can choose another folder, but not a
   protected one such as `C:\Program Files` (that needs administrator rights,
   and the install fails). It adds a
   Start menu entry in the **CrossPDA** group and a desktop shortcut.
4. On the first start the hub shows a note about the firewall, then starts to
   listen for the device. Windows Defender Firewall then asks whether
   **CrossPDA Hub** (`CrossPDA Hub.exe` in the install folder) may use the
   network: allow **Private networks**, the network your device uses.
   Without that the device can't find or reach the hub.

Data lives in `%APPDATA%\CrossPDA` (see "Where data and keys are kept").
Uninstall from **Settings › Apps › Installed apps › CrossPDA Hub**. That
removes the program but keeps the data folder; delete `%APPDATA%\CrossPDA`
yourself to remove the notes, pairings and keys too. A newer MSI upgrades the
installed copy in place (same upgrade code, `upgradeUuid` in
`desktop/build.gradle.kts`).

### Linux (deb)

```sh
sudo apt install ./crosspda-hub_<version>-1_amd64.deb
```

It installs to `/opt/crosspda-hub` with a menu entry (Office). Data lives in
`~/.local/share/crosspda`. Uninstall with `sudo apt remove crosspda-hub`
(the data folder stays). If a firewall runs, allow UDP 47320 and TCP 47321
and 47322 from the local network.

## Updating the X4 Pro's firmware

The hub writes firmware to an X4 Pro over USB (Windows packages only: they
carry esptool 5.3.0, see Packaging; elsewhere the page says the tool is
missing). Open it from the Sync page (This computer › "Update firmware...")
or from Help › "Update firmware...". Plug the X4 Pro in with a USB cable;
when it isn't found and you say it is plugged in, the page shows the
download-mode steps: hold the left button while you press Power (or while
you plug the cable in), let go after two seconds, then Look again. These
steps are still to be confirmed on a real X4 Pro (task 4.2).

Firmware comes from one of two places:

- **The newest release:** found on the releases page the hub was built with
  (`hub.releasesUrl` in `gradle.properties`, the GitHub releases API
  address; with none set this choice doesn't show). The hub downloads
  `crosspda-<version>-x4pro.bin`, and `-x4pro-factory.bin` for Reinstall,
  to its `firmware` cache folder and checks the digest GitHub gives.
- **Choose a file...:** a `.bin` from a local build, such as
  `.pio/build/x4pro/firmware.bin` (or `firmware.factory.bin` for Reinstall).

Every image is checked before anything is written: size, ESP32-S3 image
format, checksum and hash, and the board tag (another board's firmware is
refused). Its version comes from the `CROSSPDA-VERSION-V1` tag, if it has
one.

Two actions:

- **Update** writes the app image to the first app slot and clears the
  boot choice (otadata), so the X4 Pro starts the new firmware. It needs an
  app image (`firmware.bin`).
- **Reinstall everything...**, after a question, writes a full image
  (`firmware.factory.bin`): the bootloader, partition table, otadata and
  app. Use it when an update doesn't fix a problem. It skips the NVS area,
  which holds the keys for protected books and the plugin device ID, and
  refuses an image whose partition table differs from the X4 Pro's.

Both keep the SD card (books, settings, Wi-Fi, pairings) and NVS. Sync is
paused while firmware is written and resumes after. Cancel works until
writing starts; after that the hub won't close until it ends. If writing
stops (cable pulled), plug the X4 Pro back in and Try again: it may not
start until firmware is written. Details: `openspec/changes/hub-firmware-update`.

## Packaging

Gradle builds the installers with jpackage (`compose.desktop` in
`desktop/build.gradle.kts`). The runtime is trimmed to the JDK modules that
`./gradlew :desktop:suggestRuntimeModules` lists; TLS and pairing use
BouncyCastle's own code, so no JDK crypto module is needed. The version is
`hub.version` in `gradle.properties`: raise it for each release (the MSI
needs `MAJOR.MINOR.BUILD`, MAJOR and MINOR at most 255).

Third-party libraries beyond Kotlin and Compose (versions in
`gradle/libs.versions.toml`): BouncyCastle (MIT-style BouncyCastle licence),
kotlinx.serialization (Apache-2.0) and JNA core 5.19.1 (`net.java.dev.jna:jna`,
Apache-2.0 or LGPL-2.1+, used under Apache-2.0; 1,950,853 B jar). JNA is used
only on Windows, for the Native skin's registry reads and the modern file
dialogs (`ComFileDialog.kt`, falling back to `java.awt.FileDialog` on any
failure), and is never loaded on Linux. Windows packages also carry JNA's
own `jnidispatch.dll` in the app's `resources` folder (unpacked from the jar
by the `windowsAppResources` task), and the app points
`jna.boot.library.path` at it, so JNA doesn't unpack it to `%TEMP%` at each
start; without the file JNA unpacks its copy as usual.

- **Linux:** `./gradlew :desktop:packageDeb` (needs `dpkg-deb` and `fakeroot`).
- **Windows:** jpackage can build an MSI only on Windows, with WiX 3.
  - CI: run the workflow by hand (Actions › CI › Run workflow); the
    `hub-windows` job uploads the MSI as `crosspda-hub-msi`. The `hub` job
    uploads the deb as `crosspda-hub-deb` on every run.
  - On a Windows PC, with no JDK or WiX installed: run
    `powershell -ExecutionPolicy Bypass -File hub\package-windows.ps1`
    (also from a `\\wsl.localhost\...` path; it copies the sources out first).
    It downloads a portable Temurin JDK 17.0.21.1+2, WiX 3.14.1, Inno
    Setup 6.7.4 and esptool 5.3.0 into `%TEMP%\crosspda-hub-build` (or
    `-ToolsDir <folder>`), checks their SHA-256, builds the MSI (with esptool
    in it), runs the packaged `esptool.exe version`, builds `CrossPDA Hub
    Setup.exe`, and prints both paths. Nothing is installed; delete that
    folder afterwards.

**CrossPDA Hub Setup.exe** (`packaging/windows/setup.iss`, Inno Setup) is
the file to give people. It carries the MSI and runs it; the MSI stays the
installed program (Settings > Apps), and Setup.exe leaves no uninstall entry
of its own. It needs no administrator rights.

- No copy installed: it starts the MSI's own wizard straight away.
- A copy installed (found by the MSI UpgradeCode through
  `MsiEnumRelatedProducts`): it asks **Keep my data** (default) or **Remove
  my data too**, then:
  1. asks the user to close CrossPDA Hub if it is open (the process, or a
     locked `hub.lock`);
  2. Remove only: copies `%APPDATA%\CrossPDA` to
     `Documents\CrossPDA backup YYYY-MM-DD HHMM` and checks that every copied
     file exists in the backup with its original size. Junctions and symbolic
     links are not followed or copied (they are listed at the end). If the
     backup fails, Setup stops with nothing changed;
  3. removes the old copy quietly (`msiexec /x {ProductCode} /qn`, log in
     `%TEMP%\CrossPDA Hub uninstall.log`), and stops if that fails, with the
     data untouched;
  4. Remove only: deletes the data folder.
- Then it runs the new MSI with its normal wizard, so the install folder can
  still be chosen.

Plain MSI upgrades still work as before: the MSI on its own never touches
`%APPDATA%\CrossPDA`.

Inno Setup comes from its own signed installer, run with `/PORTABLE=1
/CURRENTUSER /VERYSILENT`. Inno Setup's `setup.iss` (tag `is-6_7_4` in
`jrsoftware/issrc`) sets `Uninstallable=not PortableCheck` and has no
`[Registry]` section, and portable mode skips its shortcuts and the `.iss`
file association; so it only unpacks files into the tools folder (its log,
`innosetup-unpack.log`, shows no registry or uninstall step).

The pinned SHA-256 values (in `package-windows.ps1` and, for esptool, `packaging/windows/get-esptool.ps1`; JDK and WiX also in the CI job):

| File | SHA-256 | Checked against |
| --- | --- | --- |
| `OpenJDK17U-jdk_x64_windows_hotspot_17.0.21.1_2.zip` | `eafba0944f777abdc74d5aad16049c9b5a1275b6ce99e2939ba9f7f3e6f08c87` | Adoptium's `.sha256.txt` next to the zip, and the GitHub release asset digest |
| `wix314-binaries.zip` (release `wix3141rtm`) | `6ac824e1642d6f7277d0ed7ea09411a508f6116ba6fae0aa5f2c7daa2ff43d31` | WiX publishes no checksum for this zip: its 220 files are byte-identical to `tools/` in the NuGet package `WiX` 3.14.1, whose SHA-512 matches the nuget.org catalog |
| `innosetup-6.7.4.exe` (release `is-6_7_4`) | `a549929319f9120716677c685535ca4671e4b937b5fdc87e2585f32d8eb30e8c` | The GitHub release asset digest, and the `file-hash` in `innosetup-6.7.4.exe.issig` from files.jrsoftware.org (signature in it not checked); Authenticode signature valid, publisher Pyrsys B.V. |
| `esptool-v5.3.0-windows-amd64.zip` (release `v5.3.0` of `espressif/esptool`) | `c86e30586e559f0ae5b41a828f21b4c69a7fc11a194e09391f5a2e31952b2471` | The GitHub release asset digest, matched by the downloaded file |
| `esptool-5.3.0.tar.gz` (PyPI sdist) | `0a077cb3ee8e60e223882c06ab7dae9b3686816c2547904d7472a42e6284e7de` | PyPI's SHA-256 for the file |
| `build_esptool.yml` (tag `v5.3.0`, `.github/workflows/`) | `080414714699fd962e32cb04b9bb03115961fa42018e1a1670f39f239fdb018c` | Hashed when downloaded on 2026-12-30 |

**esptool** (Espressif, GPL-2.0-or-later) writes firmware for "Update
firmware..." (`openspec/changes/hub-firmware-update`, design D1).
`packaging/windows/get-esptool.ps1` gets it for both `package-windows.ps1`
and the CI `hub-windows` job: it downloads the release zip, the source and
the build workflow, checks every SHA-256 (also of `esptool.exe` and `LICENSE`
inside the zip), fills a folder, and runs `esptool.exe version` there as the
hub runs it (`-VerifyDir <folder>` runs only that check). The MSI carries the
folder as the app's `resources\esptool`:

- `esptool.exe`: unchanged from the zip (14,254,824 B, SHA-256
  `c674f46a5d7dc2ad70a0d306a7a4b6b5f8b014b4089c6b46d33f75def48ae514`), a
  PyInstaller one-file build: each run unpacks itself to `%TEMP%` and runs as
  a child process;
- `LICENSE.txt`: esptool's licence, from the zip;
- `esptool-5.3.0.tar.gz`: its source, PyPI's sdist (SHA-256
  `0a077cb3ee8e60e223882c06ab7dae9b3686816c2547904d7472a42e6284e7de`). PyPI
  files never change; a GitHub tag archive isn't promised to stay
  byte-for-byte the same, so it isn't used;
- `build_esptool.yml`: the workflow that builds `esptool.exe`, from the
  `v5.3.0` tag (SHA-256
  `080414714699fd962e32cb04b9bb03115961fa42018e1a1670f39f239fdb018c`), as the
  sdist has no CI files;
- `SOURCE.txt`: what these are and where they come from;
- `THIRD-PARTY.txt`: notices for the software inside `esptool.exe` (CPython
  3.13, pyserial 3.5, click 8.4.1, rich-click 1.9.8, rich, bitstring 4.4.0,
  intelhex, colorama 0.4.6, OpenSSL 3, libffi, the PyInstaller bootloader and
  others), from `packaging/windows/esptool-THIRD-PARTY.txt`. Versions are
  those found in the exe; the licence texts come from the packages' own
  licence files;
- `esptool.cfg`: only `[esptool]`, so esptool takes it instead of looking for
  one in the user's folders.

Gradle copies the folder in when `-Phub.esptoolDir=<folder>` is given (and
fails if it has no `esptool.exe`); a Windows MSI without it fails unless
`-Phub.noEsptool=true` is given. Setup.exe grows by about 14 MB. "Update firmware..."
(`FirmwarePage.kt`) finds it with `bundledEsptool()` and chooses where to run
it with `esptoolWorkDir()` (`EsptoolRunner.kt`).

The packaged esptool ignores `PYTHONUTF8` and `PYTHONIOENCODING`
(PyInstaller ignores the `PYTHON*` variables) and writes piped output in the
Windows code page, so the hub decodes it with `native.encoding`. It prints
the path of the `esptool.cfg` it loads and crashes (UnicodeEncodeError) when
the code page can't encode that path, as for a per-user install under a
profile folder named in another script (checked with `%TEMP%\测试`). So the
hub runs it in its own folder when that path can be encoded, and otherwise in
`%ProgramData%\CrossPDA Hub\esptool`, where it writes an `esptool.cfg` holding
only `[esptool]` (checked: from there it runs). Upstream's Windows build
draws ASCII progress bars (`[=====>    ]`), unlike the PlatformIO copy, whose
bars use block characters.

With `WIX_PATH` set, the Compose plugin uses that WiX instead of downloading
its own (WiX 3.11.2, unchecked, without the 3.14.1 security fixes).

The app icon is `desktop/icons/icon.svg` (original artwork).
`desktop/icons/make_icons.py` regenerates `icon.png` (Linux, window icon)
and `icon.ico` (Windows) from it; it needs `pip install cairosvg pillow`.

## Where data and keys are kept

The hub keeps its store in one folder, laid out as the device's `/CrossPDA/`:

- `records-<N>.log`: the store log (records, compaction, the copy ID in the
  header);
- `sync-peers-<N>.log`: the sync file: pairings with their keys (in clear, as
  on the device's card), the knowledge vector;
- `damaged-<N>-<k>.log`: copies of damaged log files, kept by the open that
  found the damage.

The folder is `%APPDATA%\CrossPDA` on Windows and
`${XDG_DATA_HOME:-~/.local/share}/crosspda` on Linux; the `CROSSPDA_HUB_DIR`
environment variable overrides it (`HubService.kt`, `storeFolder`). The
folder also holds `hub.lock` (one hub per folder), `firewall-note-shown`,
`options.json` (the desktop's own settings, such as the chosen skin; never
synced) and `skins/` (user skins, below).
Before a restore, the screen must take a safety backup of
the current store, as the firmware does (`PimStore::restoreBackup`): the
store's `restore()` doesn't take one itself. Copying a store folder between machines is not a
supported way to move data: restore a backup instead (design D16).

## Skins

The desktop app's look comes from a skin (hub-desktop-redesign design D4,
D5). Built in: **System** (Light or Dark, following the computer's setting),
**Light**, **Dark** and, on Windows only, **Native**, the Windows 11 look
(light or dark following the computer, Fluent-style controls; design D17)
(`desktop/.../ui/skin/Skin.kt`). With no saved choice the default is Native
on Windows and System elsewhere; a saved choice is always kept (a `native`
choice copied to Linux still draws Native, and Options then lists it). With
Native the window can't be made smaller than 960 x 600 (its taller rows and
larger text still fit there); other skins have no minimum. Our own title bar
(Windows only, for checking the custom frame until it is turned on for
everyone): start the app with `-Dhub.frame=custom` (for the installed app,
add it to `app\CrossPDA Hub.cfg` under `[JavaOptions]` as
`java-options=-Dhub.frame=custom`); a start that crashed before the frame
drew leaves `mica-starting` in the store folder, and the next start is normal.
On Windows, Native takes the accent colour,
light or dark and the font (Segoe UI Variable Text, else Segoe UI) from the
system, read again whenever the window is activated
(`desktop/.../ui/skin/windows/`); anything that can't be read keeps the fixed
blue and the default font. Skins with base `native` get the same. A skin
changes the look only: colours, text sizes, spacing, corners, the font and
icons. It never changes which panels a screen shows or where.

A user skin is a folder in `<store>/skins/` (on Windows
`%APPDATA%\CrossPDA\skins\<name>\`) holding a `skin.json`. The folder name is
what the app lists (letters, digits, space, `_ . -`, up to 40 characters).
`skin.json` names a base and only the values it changes; everything else comes
from the base:

```json
{
  "name": "Sea",
  "base": "system",
  "colors": { "accent": "#1F8A70", "rail": "#12343B", "railSelected": "#1F8A70" },
  "darkColors": { "accent": "#3CC4A0", "rail": "#0B1F23" },
  "text": { "body": 15, "detail": 14 },
  "metrics": { "rowHeight": 30, "cornerSmall": 2 },
  "font": "Inter-Regular.ttf"
}
```

- `base`: `light`, `dark`, `system` or `native`. `colors` apply on top of it;
  `darkColors` apply as well whenever the result is dark. `native` follows the
  computer's light or dark setting, as `system` does.
- `style`: how controls are drawn, `classic` (square outlines, as Light and
  Dark) or `fluent` (Windows 11 shapes, as Native). Left out, the base's.
- Colours are `#RRGGBB` or `#AARRGGBB`. Keys: `background`, `sidebar`,
  `selected`, `text`, `secondary`, `faint`, `divider`, `scrim`, `link`,
  `canvas`, `accent`, `onAccent`, `accentSoft`, `header`, `rail`, `railText`,
  `railSelected`, `event`, `eventLine`, `today`, `badge`.
- `text` sizes in points (8-64): `caption`, `small`, `detail`, `body`,
  `heading`, `title`, `editorTitle`, `editor`, `display`.
- `metrics` in dp: `xs`, `s`, `m`, `l`, `xl` (spacing steps), `cornerSmall`,
  `cornerLarge`, `rowHeight`, `iconSize`, `railWidth`.
- `font`: a `.ttf` or `.otf` file in the same folder (at most 8 MB).
- Icons: an SVG file in the folder named after the icon replaces it (at most
  256 KB each): `agenda.svg`, `calendar.svg`, `contacts.svg`, `tasks.svg`,
  `notes.svg`, `sync.svg`, `new.svg`, `delete.svg`, `cut.svg`, `copy.svg`,
  `paste.svg`, `find.svg`, `private.svg`, `event.svg`, `task.svg`, `note.svg`,
  `contact.svg`, `birthday.svg`, `projects.svg`, `project.svg`,
  `target.svg`, `file.svg`. Built-in icons take the skin's colours; an
  SVG icon keeps its own. Each SVG is checked and drawn once, when the skin
  loads: no DOCTYPE, no `<image>`, `<filter>`, `<pattern>`, `<script>`,
  `<style>` or links to other files (every `url()` must be a local `#id`), at most 2000 elements nested 32 deep, at most 8
  `<use>`, sizes up to 4096, and 0.5 s to draw. An icon that fails keeps the
  built-in one, and the app says which.

A value the app can't use (an unknown key, a bad colour, a size out of range)
is skipped and the rest of the skin still applies; the app says what it
skipped. A `skin.json` that isn't valid JSON, is over 64 KB or is missing
makes the app use the built-in skin and say so. Files are only read from
inside the skin's own folder: no `..`, and no links or Windows junctions, for
the folder or any file in it. If the app closed before it drew its first
frame with a user skin (the `<store>/skin-starting` mark is still there), the
next start uses the built-in skin once and says so.

The chosen skin is saved in `options.json` as `"skin": "system"`, `"light"`,
`"dark"`, `"native"` or `"user:<folder>"`; Tools > Options > Skin picks it (redesign task
2.2). One worker owns `options.json` and keeps every other key and value as it
was. If the file exists but isn't a valid JSON object or is over 64 KB, the
app leaves it alone, says so and saves nothing until it is fixed or removed.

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
