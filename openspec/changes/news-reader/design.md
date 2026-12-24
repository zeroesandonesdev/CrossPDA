# Design: news-reader

Owner decisions of 2026-12-13 (and 2026-12-24: also a plugin for stock CrossPoint, D12-D13): port the RSS reader from
chrisdiana/crosspoint-reader-rss as a new step; plan fetching on demand,
background refresh, and a desktop route, and later the desktop and Android
apps; CrossPDA is to be a full alternative to CrossPoint and does not follow
CrossPoint's "no RSS, no organiser" scope.

### D1. Port, not merge

The fork is 15 commits on a CrossPoint 640 commits older than CrossPDA's. Its
changes to Home, the reader, the themes and settings no longer apply. Taken:
`lib/RssParser` (RSS 2.0 and Atom, streamed through Expat) and
`lib/HtmlArticleExtractor` (readable text from an article page), with their PC
tests, adapted to CrossPDA's memory rules (PSRAM containers, size caps).
Rebuilt: the feed store, screens and settings, in the organiser's `PimScreen`
style. The fork's copyright and MIT notice are kept in the ported files.

As built (1.2, 2026-12-24): **not the fork's code.** D13 makes
`plugins/news/news-core.js` the reference, and the app must read feeds, pick
article text and name files exactly as the plugin does. Expat would build a
different tree from the plugin's lenient parser (entities, unclosed tags,
CDATA, HTML implied ends), so `lib/News` is a C++ port of news-core.js
instead, checked against JSON written by the plugin's own code
(`test/news_plugin/make-goldens.js` → `test/news/golden/`). No fork files are
used, so no fork notice is needed. Memory: one arena per parse (a string
pool no larger than the source, 28-byte nodes, linked children) from
`psramTryAlloc`, so running out of PSRAM fails the feed or page instead of
aborting; every walk is iterative; nesting is flattened past depth 256.
After review (2026-12-24) the plugin and the app share every limit
(FORMAT.md "Limits": items, field lengths, output caps, node and attribute
limits that cut a parse) and one date grammar (FORMAT.md "Dates"), since
`Date.parse` read dates by the browser's zone and engine. Remaining
differences, all outside ordinary feeds: host names that need more of
Unicode's IDNA mapping than simple lower-casing (Latin, Greek, Cyrillic,
full-width ASCII) and NFC, which the app doesn't have.

### D2. An article is an EPUB file

Each article is written as a one-chapter EPUB in
`/News/<feed name>/<yyyy-mm-dd> <title>.epub` (FAT-safe names, " (2)" on a
clash). Why: the reader then gives articles its fonts, layout, progress,
bookmarks, highlights, Send to Notes and the selection actions (D39 in
pim-apps-ui), with no second text renderer as in the fork's article screen;
articles stay readable offline; and the hub routes (D8) deliver the same
files. The EPUB is written with a small stored (uncompressed) zip writer in
`lib/` (miniz's writing APIs are compiled out), PC-tested, with the title,
feed, author, date and link in the metadata and a short source line at the
top. Images: text only at first; images later, as an option.

As built (1.3, 2026-12-24): `lib/News` `NewsEpub` writes the same six files,
byte for byte, as news-core.js `buildEpubFiles()` (FORMAT.md "Article
EPUBs"), then zips them with `ZipWriter`: every entry stored, mimetype first,
1980-01-01 entry times, streamed to a `ZipSink` one entry at a time (each
entry is built in memory first; an article is tens of KB). The plugin's JSZip
deflates the other entries, so the zip bytes differ but the files inside are
the same. Names follow FORMAT.md through `articleFileName()`; the caller
passes "now" for undated articles. No Zip64: more than 65,535 entries or
offsets past 4 GB fail. The device writer (group 2) must check the file's
close result and delete a partial EPUB.

### D3. Feeds

Stored in the News plugin's folder, `<plugin root>/news/feeds.json` (D13),
so the plugin and the built-in app read and write one list: name, URL,
optional user name and password, and a per-feed "fetch full article"
choice. Up to 32 feeds. Typing URLs on e-ink is slow, so feeds can also be
added from the plugin's web page and by importing an OPML file (the format
other readers export).

- **Passwords in plain text (owner, 2026-12-24):** the plugin runs in a
  browser and can't use the device key that CrossPoint's OPDS and Wi-Fi
  stores obfuscate with, so passwords are stored as plain text, as other
  CrossPoint plugins store their tokens and config. The feed editors say
  that the SD card isn't encrypted.

### D4. The News app

A Launcher entry (X4 Pro). Screens:
- **Feeds:** each feed with its unread count; All articles at the top.
- **Articles:** newest first, title, date and feed, unread ones marked; Refresh
  in the action bar.
- **Reading:** opens the article's EPUB in CrossPoint's reader; Back returns to
  the list. Opening an article marks it read; a Details action marks it
  unread, deletes it, or keeps it (kept articles are never removed by D6).
Read and kept marks live in a small per-feed index file next to the
articles, keyed by the item's GUID (or link), which also stops an article
being fetched twice by different routes.

As built (3.1-3.2, 2026-12-24), where it differs from the plan or the brief:
- **Launcher placement (owner, 2026-12-24):** Sync stays greyed on the first
  page and News is alone on a second page (the default order is all 13 apps
  in id order). Settings > Launcher shows at most 12 rows and the organiser's
  lists don't scroll, so Sync, which has nothing to configure yet, is left
  off it until hub sync is built (`launcherAppListed()`); moving an app there
  skips over Sync, so it keeps its place.
- **Keep** is one setting for every feed, as feeds.json has it (D6, FORMAT.md
  `keep`); the app offers it as "Keep per feed" on a long press in the feed
  list, not inside each feed's editor. Owner confirmed 2026-12-24.
- **Changes during a refresh:** refused with a message (the index may be
  rewritten under them), and so is opening an article (keeping could
  delete it while it is open). A read mark that fails to
  save is kept and tried again by the next read, or before sleep.
- **Results** stay on the News screens' status line until the next refresh;
  refusals and failures are shown there, never as popups.

### D5. Fetching

A job on a worker task, as the weather fetch (pim-apps-ui D14) does: Wi-Fi
joined through the saved networks, a heap check before each TLS request,
skipped below 20% battery, cancellable, with a time limit per feed and for the
whole run. A feed is streamed into the parser with a size cap (512 KB). If an
item carries the full text (`content:encoded`, Atom `content`), that is used;
otherwise, with "fetch full article" on, the linked page is downloaded (cap
1 MB, in PSRAM) and run through the extractor; else the summary is used.
HTTP basic authentication when a user name is set.

As built (2.2, 2026-12-24): the refresh logic is `lib/News` `runRefresh()`/
`processFeed()`, a port of plugin.js `refreshAll()`/`refreshFeed()` behind
network, card and clock interfaces, so whole refreshes are PC-tested; the
worker in `src/activities/news/NewsFetch.cpp` only supplies Wi-Fi, HTTP and
`Storage`. Where the app differs from the plugin, and why:
- The page of a fullText item is decoded by its own Content-Type first (the
  plugin can't see headers on that path and passes none); this only changes
  the article text, not any shared file.
- Redirects: up to 5, followed by the job itself, https to http refused (as
  the plugin's relay path, not the device's `/api/fetch`, which follows it),
  the login sent on each hop only to the feed's own origin. Only complete
  2xx bodies are parsed: a cut transfer fails the feed instead of dropping
  its last item. Certificates aren't checked, as elsewhere in the firmware.
- Each connect or read wait is at most 10 s, so cancel (and sleep, which
  stops the job) acts within seconds; cancel is also checked between parse
  stages.
- Time: besides the shared 8-minute run limit, each feed stops after 3
  minutes, so one slow site can't use the whole run.
- The app needs a set clock (after 2025): article dates fall back to "now"
  and the lock's age is judged by it. The join starts a sync; the job waits
  up to 10 s for it, then fails with "clock unset".
- The plugin's `refresh.lock` is shared (FORMAT.md "Refresh lock", moved out
  of the plugin-only files): the app takes, renews and removes it the same
  way, so the two never refresh at once.
- The worker stack is 20 KB (the weather job's 16 KB plus room for the
  parsers' frames); its high-water mark, the lowest internal heap and the
  lowest PSRAM are logged for the device check. It runs on the loop task's
  core at the same priority, so a long parse never starves the other core's
  idle task and watchdog.
- EPUBs are written as `.part` and renamed into place. The weather job and
  the refresh never run together; each turns Wi-Fi off only if it turned it
  on. Not covered: the web server and Wi-Fi selection screens don't stop a
  running refresh (no shared hook for that); it ends within 8 minutes.

### D6. How many are kept

A setting, newest 50 per feed by default (10 / 25 / 50 / 100 / All); older
unread and read articles are deleted after a refresh, kept ones never.

### D7. Background refresh

- **Step 1, on the way into sleep:** if refresh is due (a setting: Off, every
  1, 3, 6, 12 or 24 hours; Off by default), the sleep path fetches after the
  book sync and the weather, over the same Wi-Fi connection, with a total
  limit (60 s) so sleep is never held long. No extra wakes, so little extra
  battery.
- **Step 2, timed wake (optional):** the RTC wakes the device at the
  interval; it refreshes without drawing anything (the sleep screen stays) and
  sleeps again. Shares the wake routing used by alarms (pim-apps-ui 11.x).
  Built only after a device measurement of what one wake costs in battery;
  the setting says roughly how much it costs.

As built (4.1, 2026-12-24): step 1 as planned, with the setting on the
Feeds screen's long press and stored, with the last refresh time, in an
app-only `app.json` in the plugin folder (FORMAT.md "App-only files"). The
60 s limit includes the join; the refresh itself stops at 50 s so a read
waiting then still ends in time. The 60 s covers the News step only:
plugin event delivery, the book sync and the weather fetch before it have
their own limits (the weather 20 s), so a sleep with all of them due takes
longer. A sleep refresh that runs into the limit counts as the last refresh
only if it finished at least one feed (else it is a try); feeds are taken
in order, so a long list refreshes fully only by hand. Before joining, the
sleep path checks that feeds.json loads and lists a feed, and notes the
try (`lastAttempt` in app.json); any try waits an hour before the next, so
no network in range, a plugin lock, too little memory or a clock problem
doesn't cost a Wi-Fi join at every sleep. A damaged app.json reads as the
defaults, so the setting goes back to Off (only the app uses the file, so
it is written over at the next change).

### D8. Hub routes (later)

When `hub-sync` (desktop) and `android-hub` (phone) are built, a **News
plugin** in the hub fetches the feeds on the computer or phone and delivers
article EPUBs into `/News` during sync, with the same names and index keys
(D2, D4, D13), so device and hub fetches never duplicate. A hub can also
start the plugin's Refresh through CrossPoint's plugin job queue
(`/api/plugin-jobs`, `docs/sd-plugins.md` surface 2). The feed list and read
marks travel with sync. The device then needs no Wi-Fi for news. These are
added to those changes' plans when they start. Until then, an optional
stand-alone desktop script (host-only Python) can write the same EPUBs and
copy them over CrossPoint's existing Wi-Fi file transfer or WebDAV.

### D9. App scripting is not ported

The fork's Elk JavaScript apps are left out: CrossPoint's SD-card plugins
already extend the device without running scripts on it; an interpreter adds
flash, RAM and an attack surface; and the organiser already covers the fork's
calculator and weather examples. Can be reconsidered as its own change.

### D10. Costs nothing on X4/X3

All news code is under `CROSSPDA_NEWS` (x4pro only). Labels are the problem:
`gen_i18n.py` puts every label in every build, so about 15 news labels would
cost about 1.3 KB on X4/X3, more than the 250 B left. The first task gives
labels a build gate. **As built (1.1, 2026-12-14):** the gate is by key prefix:
`gen_i18n.py` puts `STR_PIM_*` keys inside `#if CROSSPDA_PIM` and `STR_NEWS_*`
inside `#if CROSSPDA_NEWS` (nested in the PIM block), last in the enum, the
text blobs and the offset tables, so one generated output serves every env
and ungated offsets never move. A prefix needs no YAML change and a gated key
used by unguarded shared code fails the X4/X3 build, which is the safety net;
the cost is that an organiser-only label without the prefix stays in every
build. The 309 organiser labels came off X4/X3: the default build fell by
26,112 B (about 84 B per label across the 35 languages, as estimated; most
of the 309 were added before the 4 KB budget was tracked).

### D11. Scope and upstream

CrossPDA follows its owner's scope, not CrossPoint's `SCOPE.md` (owner,
2026-12-13). Shared-code hooks stay small and flagged so CrossPoint updates
keep merging cleanly.

### D12. The News plugin (owner, 2026-12-24)

So that news works on stock CrossPoint, the first part is an SD-card plugin
made only of the surfaces stock firmware offers (`docs/sd-plugins.md`):
- **`plugin.js` (browser):** the feed editor, OPML import and Refresh. It
  fetches the feeds through the device's relay (`/api/relay`), parses them
  with the browser's XML parser, builds each article EPUB with the JSZip the
  web UI provides, and writes files with the plugin file API. It keeps the
  index (D4) and the number kept (D6). Full-article extraction runs in the
  browser on the downloaded page. The JavaScript contract comes from
  CrossPoint's `sd-plugins` repository.
- **`device.json` (device):** an XML catalog with one list per feed (the
  feed URL, `item` or `entry` as the repeating element), so Home > Plugins >
  News shows each feed's latest articles; Details shows the item's summary
  through the firmware's HTML reader. The browser page rewrites `device.json`
  whenever the feeds change, since stock lists can't be read from another
  file.
- **Limits:** fetching needs the web page open on a phone or computer; there
  is no refresh on the device or at sleep on stock firmware. Those are the
  built-in app's (D5, D7).
- **Source:** `plugins/news/` in this repo, copied to `/plugins/news/` on the
  card (any plugin root works). Files only: no firmware build carries it.
- **As built (0.1-0.3, 2026-12-24):** no `device.json`. Stock XML catalogs
  have no named lists and no item Details (both are JSON-only in
  `PluginCatalogActivity`), so one manifest can't show several RSS feeds, and
  rewriting it per feed would show only one. The device side is instead the
  plugin's `README.md`, rewritten after each refresh or feed change with the
  feeds and their latest titles (Home > Plugins > News shows it); articles are
  read from the Library. Device limits the browser side works around: the
  relay caps bodies at 64 KB and doesn't follow redirects (larger bodies go
  through `/api/fetch` into the plugin folder), `/api/plugin-fs` caps files at
  256 KB (EPUBs and the index go through `/upload`), `/api/files` answers `[]`
  for a missing folder (folders are always made with `/mkdir`), the job
  queue's lease is 10 minutes (a run stops at 8, with a lock file), and
  `/download` refuses dot files (the index is `news-index.json`). Each feed
  stores its folder name, so renaming a feed keeps its articles, and a login
  is sent only to the feed's own origin. The exact rules are in
  `plugins/news/FORMAT.md`.

### D13. One set of files for the plugin and the app

The plugin (D12), the built-in app (D4-D7) and later the hubs (D8) share a
written contract, kept in `plugins/news/FORMAT.md`:
- **Feed file:** `<plugin root>/news/feeds.json` (D3). The built-in app finds
  it in any plugin root, in the same order the firmware scans them, and
  creates `/plugins/news/feeds.json` if there is none.
- **Articles:** `/News/<feed name>/<yyyy-mm-dd> <title>.epub`, as D2, with the
  same metadata, so an article reads the same whoever fetched it.
- **Index:** the per-feed index of D4 (GUID or link, read and kept marks,
  file name), next to the articles, so neither route fetches an article
  twice and read marks carry across firmware changes.
A versioned format field in each file lets older readers refuse what they
don't understand rather than damage it.

As built (2.1, 2026-12-24): the app reads JSON with ArduinoJson (into PSRAM)
and writes it with its own `JsonWriter`, which copies `JSON.stringify()`
(member order with integer-like keys first, escapes, shortest numbers), so a
feeds.json the app rewrites is the text the plugin would write (checked
against the goldens). A strict check (`strictJson()`) runs before
ArduinoJson, so the app accepts only what `JSON.parse` accepts; it also
refuses lone surrogate escapes and bad UTF-8 (JavaScript keeps them) and
nesting past 32 levels, and may round a long decimal in the last digit. Both
sides keep a member named `__proto__` (the plugin copies unknown members
with `defineProperty`). A failed load can't be saved (`writable()`), and a
cut replace is recovered from its `.bak` or `.part`. An index holds at most
2,500 entries, because ArduinoJson on the 32-bit device has 65,535 slots per
document; the oldest removed entries make room first (review fixes,
2026-12-24).
