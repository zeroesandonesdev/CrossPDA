# News files: the shared format (version 1)

The News plugin (`plugin.js`, any CrossPoint firmware), the CrossPDA News app
(firmware, `CROSSPDA_NEWS`) and later the desktop and Android hubs all read
and write these files. Whoever fetched an article, the others see it, don't
fetch it again, and keep its read mark. Design: news-reader D2-D6, D13. The
reference implementation is `news-core.js`; its tests are in
`test/news_plugin/`.

All files are UTF-8 JSON or EPUB. Every JSON file carries `"format"`. A
reader that finds a format newer than it knows must not write that file
(read-only use is fine if it can), so an older version never damages a newer
one. Unknown fields, at every level, must be written back unchanged.

## Text rules

- **Whitespace** means ASCII only: tab, LF, FF, CR and space. "Collapsed"
  means each run of them becomes one space, and leading and trailing spaces
  are dropped. Other spaces (no-break space and the like) are kept.
- **Case folding** is ASCII only (`A`-`Z` to `a`-`z`), as FAT compares names.
- **Cutting** to a byte limit keeps whole UTF-8 characters.

## Limits

Both implementations apply the same limits, so a hostile feed or page can't
exhaust memory and both still see the same items:

| Limit | Value | Rule |
|---|---|---|
| Feed size | 512 KB | larger feeds are skipped |
| Page size | 1 MB | larger pages are skipped (the summary is used) |
| Items per feed | 200 | the first 200 item elements; the rest are ignored |
| Field length | 2,048 bytes | GUID, link, title, author, feed title and language are cut after collapsing (a link is cut after resolving) |
| Link before resolving | 2,048 bytes | a longer link (after collapsing) counts as missing |
| Summaries and contents | 1 MB per feed | items are taken in order while the total of their summary and content bytes stays within 1 MB; the first item that would pass it, and all after it, are ignored |
| Markup output | 512 KB | Atom `xhtml` content, escaped Atom text, an extracted page block and the cut-down article text (Contents, below) each stop there: an opening tag is written only if it and its closing tag fit, text one character at a time while it fits, and once something doesn't fit nothing more is written except the closing tags already counted |
| Fallback text | 64 KB | an EPUB's plain-text fallback is cut there |
| Parsed nodes | 65,536 | elements, texts and raw-text blocks together; past 61,440 elements, or 65,536 attributes in all, the parse is **cut**: later tags are skipped, their text kept |
| Attributes per element | 64 | the first 64 distinct names (case-folded); later ones are ignored |
| Nesting | 256 | deeper elements are added to the deepest open one |
| Index entries | 2,500 | per feed's index; to add more, the oldest `removed` entries go first, then newer items wait and the feed reports "index full" (the app's JSON reader has a fixed number of slots) |

A feed whose parse was cut drops its last item element (it may be
incomplete) before the 200-item limit is applied.

## Markup

Feeds and pages are read with one lenient parser (`parseMarkup` in
`news-core.js`): tag and attribute names are case-folded; a repeated
attribute keeps its first position and last value. Entities are decoded in
text and attribute values: decimal (`&#65;`, up to 9 digits) and hex
(`&#x41;`, up to 8 digits) references, 0, surrogates and values past
U+10FFFF giving U+FFFD; and these names, case-insensitive (`&AMP;` = `&amp;`):
`amp lt gt quot apos nbsp hellip mdash ndash lsquo rsquo ldquo rdquo copy
reg trade middot bull eacute egrave agrave uuml ouml auml szlig euro pound
deg times`. Any other `&name;` stays as written. Every reference needs its
`;`.

## Feed file

Path: `<plugin root>/news/feeds.json`, where the plugin root is the first of
`/.crosspoint/plugins`, `/plugins`, `/.plugins` holding a `news` folder (the
order the firmware scans plugin roots). If there is none, the firmware app
creates `/plugins/news/` with `feeds.json` **and** a minimal `manifest.json`
(`{"name":"news","title":"News","description":"Your feeds, saved as books in
/News.","version":"0.0.0"}`), so the folder is a valid plugin and a later
plugin install updates it in place instead of making a second copy. It must
never leave a `news` folder without `manifest.json`.

```json
{
  "format": 1,
  "keep": 50,
  "feeds": [
    { "name": "BBC News", "url": "https://feeds.bbci.co.uk/news/rss.xml",
      "user": "", "password": "", "fullText": false, "folder": "BBC News" }
  ]
}
```

- `keep`: articles kept per feed: 10, 25, 50, 100, or 0 for all. Any other
  value means 50.
- `feeds`: the first 32 entries with an http or https `url` (after
  collapsing whitespace, which is ASCII only: a URL starting with a
  no-break space is not valid) are used. Other entries (bad URLs, past 32) are
  kept in the file unchanged, after the used ones.
- `name`: shown to the user, collapsed; empty means the URL.
- `folder`: the feed's folder under `/News`, at most 80 bytes. Given once,
  when the feed is added: its `name` made file-safe (Names, below) with a
  limit of 80 bytes; while another feed's folder matches (case-folded), the
  name is made file-safe again with a limit of 80 bytes less the suffix
  ` (n)` and ` (n)` added, for n = 2, 3 and on.
  **A rename keeps the folder**, so its articles aren't fetched again. A
  missing folder, one that isn't already file-safe, or one an earlier feed
  in the list has (case-folded) is replaced by the same rule when the file is
  read.
- `user`/`password`: HTTP Basic authentication (`user:password` in UTF-8,
  base64), empty for none. Sent **only** to the feed's own origin (scheme,
  host and port all equal to the feed URL's), never to article links on
  other sites. Redirects: the plugin's relay path and the CrossPDA app
  refuse https to http (the app sends the login on each hop only while it
  stays on the feed's origin); the device's `/api/fetch` (large feeds,
  article pages, used by the plugin) follows redirects, https to http
  included, but drops the login once the scheme, host or port changes.
  Certificates are not checked (the firmware has no trust store for news
  sites, as elsewhere), so https keeps the content private from casual
  listeners but doesn't prove the server. **Stored as
  plain text** (owner, 2026-12-24): the plugin runs in a browser and can't use
  the device key. Editors must say the SD card isn't encrypted.
- `fullText`: when an item has only a summary, download the linked page and
  keep its readable text.

## Reading a feed

- **Charset:** the first of: the HTTP `Content-Type` header's `charset`
  parameter; in the first 2,048 bytes (read as windows-1252), the
  `encoding` of an XML declaration at the start (after whitespace); the
  `charset` of the first `<meta` tag that has one. Labels are case-folded.
  Only two decoders are shared: **windows-1252** for `ansi_x3.4-1968`,
  `ascii`, `cp1252`, `cp819`, `csisolatin1`, `ibm819`, `iso-8859-1`,
  `iso-ir-100`, `iso8859-1`, `iso88591`, `iso_8859-1`, `iso_8859-1:1987`,
  `l1`, `latin1`, `us-ascii`, `windows-1252`, `x-cp1252` (ISO-8859-1 and
  ASCII as windows-1252, as browsers do); and **ISO-8859-15** for
  `csisolatin9`, `iso-8859-15`, `iso8859-15`, `iso885915`, `iso_8859-15`,
  `l9`. Anything else, or no label, is UTF-8 (a leading byte-order mark
  dropped, each bad sequence one U+FFFD).
- **Links** resolve as the WHATWG URL parser does (`new URL(link, feedUrl)`),
  host names through IDNA ToASCII (`https://Bücher.example/` becomes
  `https://xn--bcher-kva.example/`); a link that doesn't parse is kept as
  written (collapsed). The firmware app maps host names by simple
  lower-casing (Latin, Greek, Cyrillic, full-width ASCII) without Unicode
  normalisation, so exotic host names can differ.
- **RSS 2.0** (root `rss`) and **RSS 1.0** (root `rdf:RDF`; items under
  `channel` or the root):
  - title: `title`, as text (entities decoded once, no tag stripping),
    collapsed;
  - link: `link`, resolved against the feed URL; else the `guid` when it
    starts with `http://` or `https://` and `isPermaLink` isn't `false`
    (case-folded; any other value, or none, counts as true);
  - GUID: `guid`, else the item's `rdf:about`;
  - author: `dc:creator`, else `author`;
  - date: `pubDate`, else `dc:date`;
  - full content: `content:encoded`; summary: `description`;
  - language: the channel's `language`.
- **Atom** (root `feed`):
  - link: the first `link` whose `rel` is missing, empty or `alternate`,
    else the first `link`; its `href` resolved against the feed URL;
  - title: with `type="html"`, the text is parsed as HTML and only its text
    kept; otherwise as text; collapsed;
  - GUID: `id`; author: `author/name`; date: `published`, else `updated`;
  - `content`/`summary`: `type="xhtml"` keeps the inner markup, `html` (or
    `text/html`) uses the text as HTML, anything else (Atom's default `text`)
    is plain text with markup shown, not used;
  - language: the root's `xml:lang`.
- **Dates** become ISO 8601 UTC with milliseconds
  (`2026-12-24T08:00:00.000Z`), or empty when unreadable. One grammar, so
  every browser and the firmware read a date the same way (never the
  browser's own date parser). After collapsing, a date longer than 64 bytes
  is unreadable; otherwise it must match one of:
  - ISO 8601: `yyyy-mm-dd`, optionally followed by `T`, `t` or a space and
    `hh:mm`, optionally `:ss` and then `.` or `,` and one or more fraction
    digits (the first three count), then optionally a space and a zone:
    `Z`, `z`, `+hh`, `+hhmm` or `+hh:mm` (or `-`);
  - RFC 822/1123: optionally a day name (letters) with an optional comma
    and a space; the day (1-2 digits); a space or `-`; the month; a space or
    `-`; the year (4 digits, or 2: below 50 is 20xx, else 19xx); optionally a
    space and `h:mm` or `hh:mm`, optionally `:ss`, then optionally a space
    and a zone: `GMT`, `UT`, `UTC`, `Z`, `EST`/`EDT` (-5/-4), `CST`/`CDT`
    (-6/-5), `MST`/`MDT` (-7/-6), `PST`/`PDT` (-8/-7) (case-folded), or
    `+hhmm`/`+hh:mm` (or `-`). The month is an English name or its first
    three letters, case-folded.
  No zone means UTC. Offsets need hours up to 23 and minutes up to 59. The
  day must exist in its month (no rolling over: 31 April is unreadable),
  hours up to 23, minutes and seconds up to 59.
- **Key** (the index key): the GUID, else the link, else
  `title:<title>|<date>` with the collapsed title and the ISO date above (or
  empty).

## Article files

Path: `/News/<feed folder>/<yyyy-mm-dd> <title>.epub`.

### Names

To make a name file-safe: `\ / : * ? " < > |` and control characters
(U+0000-U+001F, U+007F) become spaces; whitespace is collapsed; the name is
cut to its byte limit between UTF-8 characters; leading and trailing dots and
spaces are dropped; an empty name becomes `Untitled`; finally, if the part
before the first dot is `CON`, `PRN`, `AUX`, `NUL`, `COM1`-`COM9` or
`LPT1`-`LPT9` (case-insensitive), a `_` is put in front.

- `<title>`: the item title made file-safe, at most 64 bytes.
- `<yyyy-mm-dd>`: the item's date (by the grammar above) as a UTC calendar
  date, else the fetch date.
- A name already in the folder, or named by any entry in the index (both
  case-folded), gets ` (2)`, ` (3)` and on before `.epub`.
- Write each EPUB under `<name>.part` and rename it into place, so a cut
  write never sits under an article's name. A refresh removes any
  `*.epub.part` left in the folder before it starts the feed.

### Contents

EPUB 3 with an EPUB 2 NCX, one chapter, text only (no pictures yet):

| File | Content |
|---|---|
| `mimetype` | `application/epub+zip`, first in the zip and stored uncompressed |
| `META-INF/container.xml` | points at `OEBPS/content.opf` |
| `OEBPS/content.opf` | `dc:identifier` = `news:<key>`, `dc:title`, `dc:creator` (author, else feed name), `dc:publisher` (feed name), `dc:date` (ISO date, else the fetch time), `dc:source` (the link, if http/https), `dc:language` (the feed's language, else `en`), `dcterms:modified` (the date to the second, else the fetch time) |
| `OEBPS/nav.xhtml`, `OEBPS/toc.ncx` | one entry |
| `OEBPS/article.xhtml` | `<h1>` title, a small source line (feed · author · date, then the link), then the text |

The text is the item's full content, else the readable part of the linked
page when `fullText` is on, else the summary. It is cut down to safe XHTML:
paragraphs, headings, lists, quotes, code, tables, emphasis and http(s)
links; scripts, styles, pictures, forms and page furniture are removed; at
most 512 KB (Limits). Text fields are cut to 2,048 bytes before use.

## Index

Path: `/News/<feed folder>/news-index.json` (not a dot file: the web server
won't serve dot files to the plugin). It can grow past 256 KB with Keep All,
so the plugin writes it with `/upload`.

```json
{
  "format": 1,
  "feed": "https://feeds.bbci.co.uk/news/rss.xml",
  "items": {
    "<key>": { "file": "2026-12-24 Title.epub", "title": "Title",
      "date": "2026-12-24T08:00:00.000Z", "link": "https://...",
      "read": false, "kept": false, "added": "2026-12-24T09:12:00.000Z" }
  }
}
```

- `feed`: the feed URL. A folder whose index names another feed (compared
  with scheme and host case-folded) is not used: that feed fails with an
  error instead of mixing articles.
- Keys are arbitrary strings: implementations must treat them as map keys
  only (a GUID can be `__proto__`).
- An item already in `items` is never fetched again, whoever fetched it.
- `read`: set when the article is opened in the CrossPDA app (the plugin
  can't see reading on stock firmware). `kept`: never removed by keeping.
- `"removed": true` and no `file`: an article removed by keeping, or a new
  item past `keep` that was noted without fetching. It stays while the feed
  still lists the item, so it isn't fetched again, and is dropped after that;
  at most the newest 2,000 such entries are kept. An index holds at most
  2,500 entries in all (Limits).
- Write the index after every few articles, and once more however a feed's
  refresh ends, so articles already saved are always in it.
- The plugin writes it with `/upload`, which removes the old file before
  renaming the new `news-index.json.part` into place; the app renames the
  old file to `news-index.json.bak` first. A reader that finds no index
  must try `news-index.json.part`, then `news-index.json.bak`, before
  starting from empty. The same goes for `feeds.json` (the app tries the
  `.bak` first there: only the app leaves one).
- Both read JSON only as `JSON.parse` does (no single quotes, unquoted keys,
  raw control characters in strings or trailing text). A file either side
  can't read is never written over. The app also refuses lone surrogate
  escapes and bad UTF-8, which JavaScript would accept.
- Entries that aren't JSON objects are dropped when the index is read.

## Keeping

After a refresh, per feed: entries with a file and not kept are sorted by
date, newest first (dates compared as strings in code unit order, equal
dates by key, likewise); those after the
first `keep` lose their file and become `removed` entries. Their files are
deleted only when the name is a single path component ending in `.epub`
(case-insensitive), with no `/`, `\`, `..` or control character
(U+0000-U+001F, U+007F) and not starting with a dot, and only when no other
entry still names the same file (case-folded); each file is deleted once.
Kept articles are never removed and don't count. A refresh fetches at most
`keep` new articles, the newest; the older new ones are noted as `removed`.
The firmware app also treats the book the reader reopens on wake as kept
for that refresh only (it isn't marked), so it is removed by a later one.
It is the last book open when the refresh started: one opened from the
Library during a refresh isn't spared.

## Refresh lock

`<plugin root>/news/refresh.lock`: `{"started": <ms>, "token": "<random>"}`
while a refresh runs, so the plugin and the firmware app never refresh at
the same time. Both take it the same way: a lock with another token that is
under 10 minutes old (and not dated in the future) refuses the refresh;
otherwise write your own, read it back and go on only if it still holds your
token. Renew it at each feed and remove it when the refresh ends, however it
ends. A refresh lasts at most 8 minutes, every request cut to the time left.
The app needs a set clock (after 2025) to judge a lock's age.

## Plugin folder

The app finds feeds.json in the first plugin root (`/.crosspoint/plugins`,
`/plugins`, `/.plugins`) that has a `news` folder. A folder with an
`.installing` marker (an install in progress) is left alone: the app neither
reads nor writes it until the marker is gone. The firmware's Plugins setting
doesn't stop the app: its feeds work with plugins turned off.

## Status page

In the plugin folder, written by both the plugin and the firmware app after
each refresh or feed change (`statusReadme()` in news-core.js; the app's
README must match it byte for byte):
- `status.json`: `{"lastRun": "...", "latest": {"<feed url>": ["title",
  ...]}}`. `lastRun` is display text (the plugin writes the browser's local
  time, the app `YYYY-MM-DD HH:MM` in the device's zone); `latest` holds
  each feed's newest 10 titles on the card, replaced only by a refresh that
  reached the feed; titles of feeds no longer listed are dropped. Anything
  but a JSON object reads as `{"lastRun": "", "latest": {}}`; other members
  are kept.
- `README.md`: the feeds and their latest titles, made from `status.json`;
  stock firmware shows it under Home > Plugins > News. Cut at 15 KB.

## Plugin-only files

In the plugin folder, not read by the firmware app:
- `fetch-*.tmp`: downloads in progress, removed after use and at the next
  refresh.

## App-only files

In the plugin folder, read and written only by the firmware app; the plugin
leaves them alone:
- `app.json`: the app's Refresh at sleep setting and its last refresh
  (news-reader D7).

```json
{
  "format": 1,
  "sleepRefreshHours": 3,
  "lastRefresh": 1798113600000,
  "lastAttempt": 1798113600000
}
```

  `sleepRefreshHours` is 0 (Off), 1, 3, 6, 12 or 24; any other value means
  0. `lastRefresh` is the wall clock in ms when the app's last refresh that
  reached the feeds ended (0: never); the plugin's refreshes don't change it.
  `lastAttempt` is when a refresh at sleep last tried (joined Wi-Fi), so a
  failure waits an hour before the next try (0: never).
  Written like the other JSON files (`.part`, then replaced) with unknown
  fields kept; a newer format is never written, but a damaged file is
  written over, since nothing else uses it.
