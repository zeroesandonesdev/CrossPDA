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

## What Changes

- **News app on the X4 Pro** (Launcher entry): the user's feeds, each feed's
  articles with read marks, Refresh, and articles opened in the normal reader.
- **Articles as small EPUB files** on the SD card (`/News/<feed>/`), written on
  the device, so they get everything books get and stay readable offline. The
  same files can later be delivered by the desktop or Android hub.
- **Feeds** added on the device, from the web UI, or by importing an OPML file;
  optional user name and password per feed.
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
- `news-feeds`: the feed list, how feeds are added and stored, fetching, the
  article files, and how many are kept.
- `news-reading`: the News app's screens, read marks, and reading articles.
- `news-background`: refreshing feeds on the way into sleep and on a timed
  wake.

### Modified Capabilities
None. Hub delivery is added to `hub-sync` and `android-hub` when those steps
start.

## Impact

- New code under a `CROSSPDA_NEWS` build flag, on in the x4pro environment
  only. X4/X3 builds carry no news code.
- **Strings:** about 15 new labels. Under the X4/X3 flash rule every label
  costs about 84 B on X4/X3 even when unused, and only about 250 B is left, so
  the first task is a way for organiser-only and news-only labels to cost
  nothing on X4/X3 (see design D10).
- Ported libraries: `RssParser` (uses the Expat already in `lib/expat`) and
  `HtmlArticleExtractor`, with their PC tests.
- Small hooks: the Launcher, the sleep path (after book sync and weather), the
  web UI's settings, and RTC wake routing for the timed wake.
- Network: TLS requests from the X4 Pro; the weather fetch's job and limits
  are the model.
