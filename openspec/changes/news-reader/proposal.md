# Proposal

## Why

The owner wants CrossPDA to become a full alternative to CrossPoint, not a
variant bound by CrossPoint's scope (owner, 2026-12-13). CrossPoint's
`SCOPE.md` rules out RSS readers ("Background Wi-Fi drains the battery");
CrossPDA does not take that rule, as it did not take the "no organiser" one.
A news reader is the next piece: articles from the user's feeds, read with the
same reader, fonts, highlights and selection actions as books.

A working starting point exists: the MIT-licensed fork
[chrisdiana/crosspoint-reader-rss](https://github.com/chrisdiana/crosspoint-reader-rss)
adds an RSS/Atom parser, a readable-article extractor (both with tests), a feed
list and feed/article screens. It sits 640 commits behind current CrossPoint,
so this change ports its parser and extractor and rebuilds the rest in
CrossPDA's own style; it is not a merge.

The owner added on 2026-12-24 that news must stay available if they go back
to stock CrossPoint firmware. Stock CrossPoint has no on-device app system,
only SD-card plugins (`docs/sd-plugins.md`), so news comes in two parts that
share their files: a plugin that works on any CrossPoint firmware, and the
built-in CrossPDA app (owner chose "Both").

## What Changes

- **News plugin for any CrossPoint firmware** (stock or CrossPDA), built
  first: in the browser (the device's web page, on a phone or computer) the
  user adds feeds, imports OPML and presses Refresh, which fetches the feeds,
  builds article EPUBs and writes them to `/News/<feed>/`; on the device,
  Home > Plugins > News lists the feeds and their latest articles with a short
  preview. Articles are read as books on any firmware.
- **Shared files:** the plugin and the built-in app use one feed file, the
  same article EPUB layout and the same read/kept index, so either can fetch
  without duplicates and read marks carry across.
- **News app on the X4 Pro** (Launcher entry): the user's feeds, each feed's
  articles with read marks, Refresh, and articles opened in the normal reader.
- **Articles as small EPUB files** on the SD card (`/News/<feed>/`), written on
  the device, so they get everything books get and stay readable offline. The
  same files can later be delivered by the desktop or Android hub.
- **Feeds** added on the device, from the plugin's web page, or by importing
  an OPML file; optional user name and password per feed.
- **Fetching on demand** over Wi-Fi, with time, size and memory limits.
- **Background refresh in two steps:** first on the way into sleep, over the
  Wi-Fi connection the book sync and weather already use; then an optional
  timed wake that refreshes and sleeps again (after a battery check on the
  device).
- **Hub delivery later:** when the desktop hub (`hub-sync`) and Android hub
  (`android-hub`) are built, a News plugin there fetches feeds and delivers the
  same article files during sync, so the device needs no Wi-Fi for news.
- **Not ported:** the fork's JavaScript app scripting (Elk). CrossPoint's
  SD-card plugins already provide extensions without running scripts on the
  device, and a second extension system would add memory and security risk.

## Capabilities

### New Capabilities
- `news-plugin`: the News SD-card plugin for any CrossPoint firmware, and the
  file contract it shares with the built-in app.
- `news-feeds`: the feed list, how feeds are added and stored, fetching, the
  article files, and how many are kept.
- `news-reading`: the News app's screens, read marks, and reading articles.
- `news-background`: refreshing feeds on the way into sleep and on a timed
  wake.

### Modified Capabilities
None. Hub delivery is added to `hub-sync` and `android-hub` when those steps
start.

## Impact

- The plugin is files only (`plugins/news/` in this repo, copied to the SD
  card): no firmware change, so it costs nothing in any build.
- New code under a `CROSSPDA_NEWS` build flag, on in the x4pro environment
  only. X4/X3 builds carry no news code.
- **Strings:** about 15 new labels. Under the X4/X3 flash rule every label
  costs about 84 B on X4/X3 even when unused, and only about 250 B is left, so
  the first task is a way for organiser-only and news-only labels to cost
  nothing on X4/X3 (see design D10).
- Ported libraries: `RssParser` (uses the Expat already in `lib/expat`) and
  `HtmlArticleExtractor`, with their PC tests.
- Small hooks: the Launcher, the sleep path (after book sync and weather), and
  RTC wake routing for the timed wake. Feed editing in the browser is the
  plugin's page, not a firmware web UI change.
- Network: TLS requests from the X4 Pro; the weather fetch's job and limits
  are the model.
