# Tasks: news-reader

Not approved to build (planned 2026-12-13). Each group ends with tests, both
builds, read-only reviews, an emulator check where it applies, and docs.

## 1. Groundwork

- [ ] 1.1 Give labels a build gate so organiser-only and news-only labels cost nothing on X4/X3 (D10); verify the default build drops them and the x4pro build keeps them, and record the bytes given back
- [ ] 1.2 Add the `CROSSPDA_NEWS` flag (x4pro only) and port `RssParser` and `HtmlArticleExtractor` with their tests, using PSRAM containers and size caps (D1); verify PC tests with real feeds (RSS 2.0, Atom, summary-only)
- [ ] 1.3 Write the stored-zip EPUB writer and the article-to-EPUB builder (D2); verify PC tests and that a written article opens in the emulator's reader

## 2. Feeds and fetching

- [ ] 2.1 Feed store (`/CrossPDA/news/feeds.json`, obfuscated passwords) and OPML import (D3); verify PC tests for the `news-feeds` "Feed list" scenarios
- [ ] 2.2 Fetch job: feeds, full-article download, limits, article files, the per-feed index and keeping (D4-D6); verify PC tests for naming, de-duplication and keeping, and an emulator refresh where networking allows

## 3. News app

- [ ] 3.1 Launcher entry, Feeds and Articles screens, Refresh, opening articles in the reader and returning (D4); verify the `news-reading` scenarios in the emulator
- [ ] 3.2 Details on an article (unread, keep, delete), adding and editing feeds on the device, and feed editing in the web UI; verify in the emulator and the web UI

## 4. Background refresh

- [ ] 4.1 Refresh on the way into sleep (D7 step 1) and its setting; verify the "Due at sleep" scenario as far as the emulator allows
- [ ] 4.2 **(device)** Measure what one timed wake with a refresh costs in battery and time
- [ ] 4.3 Timed wake refresh (D7 step 2), only after 4.2; verify the "Overnight refresh" scenario on the device

## 5. Later: hub routes

- [ ] 5.1 Optional stand-alone desktop script writing the same article EPUBs and copying them over Wi-Fi file transfer or WebDAV (host-only)
- [ ] 5.2 Add a News plugin to `hub-sync` (desktop) and `android-hub` (phone) when those steps start (D8)
