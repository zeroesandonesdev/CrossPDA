# Design: news-reader

Owner decisions of 2026-12-13: port the RSS reader from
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

### D3. Feeds

Stored in `/CrossPDA/news/feeds.json`: name, URL, optional user name and
password (obfuscated with the device key, as CrossPoint's OPDS and Wi-Fi
stores do), and a per-feed "fetch full article" choice. Up to 32 feeds.
Typing URLs on e-ink is slow, so feeds can also be added from the web UI's
settings page and by importing an OPML file from the SD card (the format
other readers export).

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

### D5. Fetching

A job on a worker task, as the weather fetch (pim-apps-ui D14) does: Wi-Fi
joined through the saved networks, a heap check before each TLS request,
skipped below 20% battery, cancellable, with a time limit per feed and for the
whole run. A feed is streamed into the parser with a size cap (512 KB). If an
item carries the full text (`content:encoded`, Atom `content`), that is used;
otherwise, with "fetch full article" on, the linked page is downloaded (cap
1 MB, in PSRAM) and run through the extractor; else the summary is used.
HTTP basic authentication when a user name is set.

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

### D8. Hub routes (later)

When `hub-sync` (desktop) and `android-hub` (phone) are built, a **News
plugin** in the hub fetches the feeds on the computer or phone and delivers
article EPUBs into `/News` during sync, with the same names and index keys
(D2, D4), so device and hub fetches never duplicate. The feed list and read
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
labels a build gate (for example a `_builds: pim` mark in the YAML that the
generator drops from builds without the flag), which would also take the
organiser's labels off X4/X3 and give back most of the 4 KB budget. If that
is not workable, News labels are English-only constants under the flag until
it is.

### D11. Scope and upstream

CrossPDA follows its owner's scope, not CrossPoint's `SCOPE.md` (owner,
2026-12-13). Shared-code hooks stay small and flagged so CrossPoint updates
keep merging cleanly.
