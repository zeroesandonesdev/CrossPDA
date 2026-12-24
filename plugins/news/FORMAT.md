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
  collapsing whitespace) are used. Other entries (bad URLs, past 32) are
  kept in the file unchanged, after the used ones.
- `name`: shown to the user; empty means the URL.
- `folder`: the feed's folder under `/News`. Given once, when the feed is
  added: its `name` made file-safe (Names, below) and cut to 76 bytes, then
  ` (2)`, ` (3)` and on while another feed's folder matches (case-folded).
  **A rename keeps the folder**, so its articles aren't fetched again. A
  missing folder, one that isn't already file-safe, or one an earlier feed
  in the list has (case-folded) is replaced by the same rule when the file is
  read.
- `user`/`password`: HTTP Basic authentication (`user:password` in UTF-8,
  base64), empty for none. Sent **only** to the feed's own origin (scheme,
  host and port all equal to the feed URL's), never to article links on
  other sites. Redirects: the plugin's relay path refuses https to http;
  the device's `/api/fetch` (large feeds, article pages) follows redirects,
  https to http included, but drops the login once the scheme, host or port
  changes. **Stored as
  plain text** (owner, 2026-12-24): the plugin runs in a browser and can't use
  the device key. Editors must say the SD card isn't encrypted.
- `fullText`: when an item has only a summary, download the linked page and
  keep its readable text.

## Reading a feed

- **Charset:** the HTTP `Content-Type` charset, else the XML declaration's
  `encoding`, else UTF-8. (ISO-8859-1 is decoded as windows-1252, as
  browsers do.)
- **RSS 2.0** (root `rss`) and **RSS 1.0** (root `rdf:RDF`; items under
  `channel` or the root):
  - title: `title`, as text (entities decoded once, no tag stripping),
    collapsed;
  - link: `link`, resolved against the feed URL; else the `guid` when it
    starts with `http://` or `https://` and `isPermaLink` isn't `false`;
  - GUID: `guid`, else the item's `rdf:about`;
  - author: `dc:creator`, else `author`;
  - date: `pubDate`, else `dc:date`;
  - full content: `content:encoded`; summary: `description`;
  - language: the channel's `language`.
- **Atom** (root `feed`):
  - link: the first `link` whose `rel` is missing or `alternate`, else the
    first `link`; its `href` resolved against the feed URL;
  - title: with `type="html"`, the text is parsed as HTML and only its text
    kept; otherwise as text; collapsed;
  - GUID: `id`; author: `author/name`; date: `published`, else `updated`;
  - `content`/`summary`: `type="xhtml"` keeps the inner markup, `html` (or
    `text/html`) uses the text as HTML, anything else (Atom's default `text`)
    is plain text with markup shown, not used;
  - language: the root's `xml:lang`.
- **Dates** become ISO 8601 UTC with milliseconds
  (`2026-12-24T08:00:00.000Z`). A date with no zone is taken as UTC. An
  unreadable date is empty.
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
- `<yyyy-mm-dd>`: the item's date as a UTC calendar date, else the fetch
  date.
- A name already in the folder (case-folded) gets ` (2)`, ` (3)` and on
  before `.epub`.

### Contents

EPUB 3 with an EPUB 2 NCX, one chapter, text only (no pictures yet):

| File | Content |
|---|---|
| `mimetype` | `application/epub+zip`, first in the zip and stored uncompressed |
| `META-INF/container.xml` | points at `OEBPS/content.opf` |
| `OEBPS/content.opf` | `dc:identifier` = `news:<key>`, `dc:title`, `dc:creator` (author, else feed name), `dc:publisher` (feed name), `dc:date` (ISO date, else the fetch time), `dc:source` (the link, if http/https), `dc:language` (the feed's language, else `en`) |
| `OEBPS/nav.xhtml`, `OEBPS/toc.ncx` | one entry |
| `OEBPS/article.xhtml` | `<h1>` title, a small source line (feed · author · date, then the link), then the text |

The text is the item's full content, else the readable part of the linked
page when `fullText` is on, else the summary. It is cut down to safe XHTML:
paragraphs, headings, lists, quotes, code, tables, emphasis and http(s)
links; scripts, styles, pictures, forms and page furniture are removed. Pages
over 1 MB and feeds over 512 KB are skipped.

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
  at most the newest 2,000 such entries are kept.
- Write the index after every few articles, and once more however a feed's
  refresh ends, so articles already saved are always in it.
- The plugin writes it with `/upload`, which removes the old file before
  renaming the new `news-index.json.part` into place; a reader that finds no
  index must try `news-index.json.part` before starting from empty.
- Entries that aren't JSON objects are dropped when the index is read.

## Keeping

After a refresh, per feed: entries with a file and not kept are sorted by
date, newest first (equal dates by key, in code unit order); those after the
first `keep` lose their file and become `removed` entries. Their files are
deleted only when the name is a single path component ending in `.epub`
(case-insensitive), with no `/`, `\` or `..` and not starting with a dot.
Kept articles are never removed and don't count. A refresh fetches at most
`keep` new articles, the newest; the older new ones are noted as `removed`.

## Plugin-only files

In the plugin folder, not read by the firmware app:
- `README.md`: rewritten after each refresh or feed change with the feeds
  and their latest titles; stock firmware shows it under Home > Plugins >
  News.
- `status.json`: the last refresh time and latest titles behind it.
- `refresh.lock`: `{"started": <ms>, "token": "<random>"}` while a refresh
  runs, renewed at each feed; another refresh refuses to start unless it is
  over 10 minutes old or dated in the future. A refresh lasts at most 8
  minutes, every request cut to the time left.
- `fetch-*.tmp`: downloads in progress, removed after use and at the next
  refresh.
