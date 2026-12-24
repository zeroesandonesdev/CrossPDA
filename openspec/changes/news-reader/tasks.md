# Tasks: news-reader

Planned 2026-12-13; approved to build 2026-12-24 (owner: "start the news
reader", with a plugin for stock CrossPoint, design D12-D13). Build order:
group 1.1 (done), then group 0 (the plugin), then groups 1.2 onwards. Each
group ends with tests, builds where firmware changes, read-only reviews, an
emulator check where it applies, and docs.

## 0. News plugin (any CrossPoint firmware), built first

- [ ] 0.1 Write the shared file contract `plugins/news/FORMAT.md` (D13): feed file, article EPUB names and metadata, per-feed index, format versions; verify by review against D2-D6
  - As built (2026-12-24): `plugins/news/FORMAT.md`, format 1, with every parsing, naming, key, date, keeping and charset rule the firmware app must match. Each feed has a `folder` given once when added (renames keep it, clashes get " (2)"); the index is `news-index.json` (not a dot file: `/download` refuses dot files) and names its feed; logins go only to the feed's own origin; ASCII-only whitespace and case folding; dates without a zone are UTC.
- [ ] 0.2 Build `plugins/news/plugin.js` from the `sd-plugins` JavaScript contract: feed editor with the plain-text password note, OPML import, Refresh (relay fetch, RSS 2.0/Atom parsing, full-article extraction, JSZip EPUB, index, keeping, failed-feed report); verify with host tests of the pure parts (Node, saved example feeds) and the `news-plugin` browser scenarios
  - As built (2026-12-24): `plugins/news/plugin.js` plus `news-core.js` (the pure logic, loaded by a script tag from `api.pluginFile`, UMD so Node tests use it). Feeds go through `api.relay` (64 KB cap, redirects followed by hand, never https to http) unless known to be large or declaring a non-UTF-8 charset; large feeds and article pages go through `/api/fetch` with `maxBytes` = cap + 1 into a temp file of their own in the plugin folder. EPUBs and the index are written with `/upload` (no 256 KB plugin-fs cap), small JSON with `api.writeFile`; folders with `/mkdir` ("already exists" accepted), removals with `/delete`. The index is saved every 5 articles and in a `finally`; items past Keep are noted, not fetched. A run lasts at most 8 minutes, every request cut to the time left, under a renewed `refresh.lock` with a random token (stale after 10 minutes or when dated in the future), inside the job queue's 10-minute lease; a missing index falls back to `news-index.json.part` (`/upload` removes the old file before the rename); the queued refresh fails if feeds.json is unreadable; `registerAction('refresh')` lets a hub start it. Parser input is bounded (depth 256, linear raw-text and tag scans). Tests: `node --test test/news_plugin/news-core.test.js` (27, including timing tests on hostile input); sample EPUBs from `test/news_plugin/make-sample-epubs.js`.
- [ ] 0.3 Generate `device.json` from the feeds (one XML list per feed, Details from the summary) and add `manifest.json` and `README.md`; verify the "Feeds on the device" scenario in the emulator
  - As built (2026-12-24): **no `device.json`**: stock XML catalogs have no named lists and no item Details (`PluginCatalogActivity.cpp`: lists and Details are JSON-only), so one catalog can't show several RSS feeds. Instead the plugin rewrites its `README.md` after each refresh or feed change with the feeds and their latest titles, which Home > Plugins > News shows on the device; articles themselves are read from the Library (`/News`). The `news-plugin` spec's "Feeds on the device" requirement (live list, Details from the summary) needs the owner's decision. `manifest.json` (version 0.1.0) and `README.md` added.
- [ ] 0.4 Check the plugin end to end in the emulator's web UI (or record what the emulator can't run, for the owner's device check), and add install steps to `README.md` and HANDOVER

## 1. Groundwork

- [x] 1.1 Give labels a build gate so organiser-only and news-only labels cost nothing on X4/X3 (D10); verify the default build drops them and the x4pro build keeps them, and record the bytes given back
- [ ] 1.2 Add the `CROSSPDA_NEWS` flag (x4pro only) and port `RssParser` and `HtmlArticleExtractor` with their tests, using PSRAM containers and size caps (D1); verify PC tests with real feeds (RSS 2.0, Atom, summary-only)
- [ ] 1.3 Write the stored-zip EPUB writer and the article-to-EPUB builder (D2); verify PC tests and that a written article opens in the emulator's reader

## 2. Feeds and fetching

- [ ] 2.1 Feed store on the shared feed file (D3, D13) and OPML import; verify PC tests for the `news-feeds` "Feed list" scenarios
- [ ] 2.2 Fetch job: feeds, full-article download, limits, article files, the per-feed index and keeping (D4-D6), to the shared contract (D13); verify PC tests for naming, de-duplication and keeping, and an emulator refresh where networking allows

## 3. News app

- [ ] 3.1 Launcher entry, Feeds and Articles screens, Refresh, opening articles in the reader and returning (D4); verify the `news-reading` scenarios in the emulator
- [ ] 3.2 Details on an article (unread, keep, delete) and adding and editing feeds on the device (browser editing is the plugin's, 0.2); verify in the emulator

## 4. Background refresh

- [ ] 4.1 Refresh on the way into sleep (D7 step 1) and its setting; verify the "Due at sleep" scenario as far as the emulator allows
- [ ] 4.2 **(device)** Measure what one timed wake with a refresh costs in battery and time
- [ ] 4.3 Timed wake refresh (D7 step 2), only after 4.2; verify the "Overnight refresh" scenario on the device

## 5. Later: hub routes

- [ ] 5.1 Optional stand-alone desktop script writing the same article EPUBs and copying them over Wi-Fi file transfer or WebDAV (host-only)
- [ ] 5.2 Add a News plugin to `hub-sync` (desktop) and `android-hub` (phone) when those steps start (D8)
