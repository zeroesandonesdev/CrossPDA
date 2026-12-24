// Host tests for the News plugin core (plugins/news/news-core.js).
// Run: node --test test/news_plugin/news-core.test.js
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const ROOT = path.join(__dirname, '..', '..');
const core = require(path.join(ROOT, 'plugins/news/news-core.js'));
const JSZip = require(path.join(ROOT, 'src/network/html/js/jszip.min.js'));
const fixture = (name) => fs.readFileSync(path.join(__dirname, 'fixtures', name), 'utf8');

test('RSS 2.0 with content:encoded', () => {
  const feed = core.parseFeed(fixture('rss-full.xml'));
  assert.equal(feed.type, 'rss');
  assert.equal(feed.title, 'Example News');
  assert.equal(feed.items.length, 2);
  const [a, b] = feed.items;
  assert.equal(a.title, 'Council approves new park & ride');
  assert.equal(a.guid, 'ex-1001');
  assert.equal(a.link, 'https://example.com/news/park-ride');
  assert.equal(a.author, 'Jo Bloggs');
  assert.equal(a.date, '2026-12-22T08:30:00.000Z');
  assert.match(a.contentHtml, /9 to 2/);
  assert.equal(core.summaryOnly(a), false);
  assert.equal(core.itemKey(a), 'ex-1001');
  assert.equal(b.guid, 'https://example.com/news/second');
  assert.equal(b.summaryHtml, '<p>Escaped <em>HTML</em> summary.</p>');
});

test('Atom with xhtml content and a plain summary', () => {
  const feed = core.parseFeed(fixture('atom.xml'));
  assert.equal(feed.type, 'atom');
  const [a, b] = feed.items;
  assert.equal(a.link, 'https://blog.example.org/2026/release');
  assert.equal(a.author, 'Ana');
  assert.equal(a.date, '2026-12-19T09:00:00.000Z');  // published before updated
  assert.match(a.contentHtml, /<li>Faster<\/li>/);
  assert.equal(a.title, 'Release 2.0 out');
  assert.equal(b.date, '2026-12-21T12:00:00.000Z');
  assert.equal(core.summaryOnly(b), true);
  // A text summary is escaped, so "<not a tag>" stays text.
  assert.match(core.itemBody(b), /Plain &lt;not a tag&gt; summary\./);
});

test('not a feed is refused', () => {
  assert.throws(() => core.parseFeed('<html><body>hi</body></html>'), /not a feed/);
  assert.throws(() => core.parseFeed(''), /not a feed/);
});

test('sanitizing keeps text and safe tags only', () => {
  const xhtml = core.sanitizeHtml(core.parseFeed(fixture('rss-full.xml')).items[0].contentHtml);
  assert.equal(xhtml, '<p>The council voted <strong>9 to 2</strong>.</p>\n' +
    '<p>Work starts in <a href="https://example.com/spring">spring</a>.</p>');
  assert.equal(core.sanitizeHtml('<div>loose <b>text</b><br>more</div><a href="javascript:x">bad</a>'),
    '<p>loose <b>text</b><br/>more<a>bad</a></p>');
  assert.equal(core.sanitizeHtml('<p>a &amp; b &lt; c &#x263A;</p>'), '<p>a &amp; b &lt; c \u263a</p>');
});

test('readable article extraction picks the article block', () => {
  const page = core.extractArticle(fixture('article.html'));
  assert.ok(page);
  assert.equal(page.title, 'Story 42: the full text');
  assert.match(page.html, /first paragraph of the real article/);
  assert.match(page.html, /third paragraph/);
  assert.doesNotMatch(page.html, /Most read|Comment one|Copyright|Share this|not text|Home/);
  assert.equal(core.extractArticle('<html><body><p>tiny</p></body></html>'), null);
});

test('file-safe names and clashes', () => {
  assert.equal(core.safeName('a/b:c*d?"e<f>g|h'), 'a b c d e f g h');
  assert.equal(core.safeName('  ..Dots.. '), 'Dots');
  assert.equal(core.safeName('CON'), '_CON');
  assert.equal(core.safeName(''), 'Untitled');
  const long = core.safeName('\u00e9'.repeat(100));
  assert.ok(Buffer.byteLength(long) <= 80 && !long.includes('\ufffd'));
  const item = { title: 'Big: news?', date: '2026-12-22T23:59:00Z' };
  const taken = new Set(['2026-12-22 Big news.EPUB']);
  assert.equal(core.articleFileName(item, taken), '2026-12-22 Big news (2).epub');
  taken.add('2026-12-22 Big news (2).epub');
  assert.equal(core.articleFileName(item, taken), '2026-12-22 Big news (3).epub');
});

test('feed file: round trip, unknown fields kept, newer format refused', () => {
  const text = JSON.stringify({ format: 1, keep: 25, future: { x: 1 },
    feeds: [{ name: 'A', url: 'https://a.example/rss', user: 'u', password: 'p', fullText: true, colour: 'red' },
      { name: 'bad', url: 'ftp://nope' }] });
  const feeds = core.parseFeedsFile(text);
  assert.equal(feeds.keep, 25);
  assert.equal(feeds.feeds.length, 1);
  const again = JSON.parse(core.serializeFeedsFile(feeds));
  assert.deepEqual(again.future, { x: 1 });
  assert.equal(again.feeds[0].colour, 'red');
  assert.equal(again.feeds[0].password, 'p');
  // The invalid feed is written back unchanged, not dropped.
  assert.deepEqual(again.feeds[1], { name: 'bad', url: 'ftp://nope' });
  assert.throws(() => core.parseFeedsFile('{"format":2,"feeds":[]}'), core.FormatError);
  assert.equal(core.parseFeedsFile(null).feeds.length, 0);
  assert.equal(core.parseFeedsFile('{"format":1,"keep":7}').keep, 50);
});

test('OPML import adds each feed once', () => {
  const found = core.parseOpml(fixture('feeds.opml'));
  assert.equal(found.length, 3);
  const feeds = core.emptyFeeds();
  const added = found.filter((f) => core.addFeed(feeds, f)).length;
  assert.equal(added, 2);
  assert.deepEqual(feeds.feeds.map((f) => f.name), ['Example News', 'Atom Blog']);
  assert.equal(core.addFeed(feeds, { url: 'https://example.com/feed.xml' }), false);
});

test('index: new items once, keeping, pruning', () => {
  const items = core.parseFeed(fixture('rss-summary.xml')).items;
  const index = core.emptyIndex('https://news.example.net/rss');
  const fresh = core.newItems(index, items);
  assert.equal(fresh.length, 1);  // the duplicate link counts once
  core.recordItem(index, fresh[0], 'f.epub', '2026-12-24T00:00:00Z');
  assert.equal(core.newItems(index, items).length, 0);

  const idx = core.emptyIndex('u');
  for (let d = 1; d <= 5; d++) {
    core.recordItem(idx, { guid: 'g' + d, title: 't' + d, date: '2026-12-0' + d + 'T00:00:00Z' }, 'f' + d + '.epub', 'now');
  }
  idx.items.g1.kept = true;
  const removed = core.applyKeeping(idx, 2);
  assert.deepEqual(removed.sort(), ['f2.epub', 'f3.epub']);
  assert.equal(idx.items.g1.file, 'f1.epub');  // kept, never removed
  assert.equal(idx.items.g2.removed, true);
  assert.equal(core.newItems(idx, [{ guid: 'g2' }]).length, 0);  // not fetched again
  core.pruneIndex(idx, [{ guid: 'g3' }]);
  assert.equal(idx.items.g2, undefined);
  assert.ok(idx.items.g3);
  assert.deepEqual(core.applyKeeping(idx, 0), []);
  assert.throws(() => core.parseIndex('{"format":9}', 'u'), core.FormatError);
});

test('EPUB: mimetype first and stored, metadata present, XHTML well formed', async () => {
  const item = core.parseFeed(fixture('rss-full.xml')).items[0];
  const files = core.buildEpubFiles({ key: core.itemKey(item), title: item.title, author: item.author,
    date: item.date, link: item.link, feedName: 'Example News', bodyXhtml: core.itemBody(item) });
  assert.equal(files[0].path, 'mimetype');
  const zip = new JSZip();
  for (const f of files) zip.file(f.path, f.data, { compression: f.store ? 'STORE' : 'DEFLATE' });
  const buf = await zip.generateAsync({ type: 'nodebuffer' });
  assert.equal(buf.readUInt32LE(0), 0x04034b50);
  assert.equal(buf.readUInt16LE(8), 0);  // stored
  assert.equal(buf.toString('latin1', 30, 38), 'mimetype');
  assert.equal(buf.toString('latin1', 38, 58), 'application/epub+zip');

  const back = await JSZip.loadAsync(buf);
  const opf = await back.file('OEBPS/content.opf').async('string');
  assert.match(opf, /<dc:identifier id="uid">news:ex-1001<\/dc:identifier>/);
  assert.match(opf, /<dc:title>Council approves new park &amp; ride<\/dc:title>/);
  assert.match(opf, /<dc:source>https:\/\/example.com\/news\/park-ride<\/dc:source>/);
  assert.match(opf, /properties="nav"/);
  const chapter = await back.file('OEBPS/article.xhtml').async('string');
  assert.match(chapter, /<h1>Council approves new park &amp; ride<\/h1>/);
  assert.match(chapter, /Example News \u00b7 Jo Bloggs \u00b7 2026-12-22/);
  // Every element closes: parse as XML and compare tag counts.
  const opens = (chapter.match(/<[a-z][a-z0-9]*(\s[^>]*)?(?<!\/)>/g) || []).length;
  const closes = (chapter.match(/<\/[a-z]/g) || []).length;
  assert.equal(opens, closes);
});

test('status page lists feeds and stays small', () => {
  const feeds = core.emptyFeeds();
  core.addFeed(feeds, { name: 'A', url: 'https://a.example/rss' });
  const text = core.statusReadme(feeds, '24/12/2026', { 'https://a.example/rss': ['One', 'Two'] });
  assert.match(text, /## A\n- One\n- Two/);
  const many = core.statusReadme(feeds, null, { 'https://a.example/rss': Array(20).fill('x'.repeat(2000)) });
  assert.ok(Buffer.byteLength(many) <= 15 * 1024 + 8);
});

// --- review fixes ------------------------------------------------------------

test('login goes only to the feed\'s own origin', () => {
  const feed = { url: 'https://news.example.com/private/rss', user: 'me', password: 'p\u00e4ss' };
  const h = core.requestHeaders(feed, 'https://news.example.com/article/1');
  assert.equal(h.Authorization, 'Basic ' + Buffer.from('me:p\u00e4ss', 'utf8').toString('base64'));
  assert.deepEqual(core.requestHeaders(feed, 'https://other.example.net/article/1'), {});
  assert.deepEqual(core.requestHeaders(feed, 'http://news.example.com/article/1'), {});   // scheme
  assert.deepEqual(core.requestHeaders(feed, 'https://news.example.com:8443/a'), {});     // port
  assert.deepEqual(core.requestHeaders({ url: feed.url }, feed.url), {});                // no login
  assert.equal(core.redirectAllowed('https://a.example/x', 'http://a.example/x'), false);
  assert.equal(core.redirectAllowed('http://a.example/x', 'https://a.example/x'), true);
  assert.equal(core.redirectAllowed('https://a.example/x', 'https://b.example/x'), true);
});

test('feed folders: unique, kept through a rename, invalid ones replaced', () => {
  const feeds = core.emptyFeeds();
  core.addFeed(feeds, { name: 'A/B', url: 'https://a.example/1' });
  core.addFeed(feeds, { name: 'A B', url: 'https://a.example/2' });
  core.addFeed(feeds, { name: 'a b', url: 'https://a.example/3' });
  assert.deepEqual(feeds.feeds.map((f) => f.folder), ['A B', 'A B (2)', 'a b (3)']);
  feeds.feeds[0].name = 'Renamed';
  const back = core.parseFeedsFile(core.serializeFeedsFile(feeds));
  assert.deepEqual(back.feeds.map((f) => f.folder), ['A B', 'A B (2)', 'a b (3)']);
  const tampered = core.parseFeedsFile(JSON.stringify({ format: 1, feeds: [
    { name: 'X', url: 'https://x.example/', folder: '../etc' },
    { name: 'Y', url: 'https://y.example/', folder: 'Same' },
    { name: 'Z', url: 'https://z.example/', folder: 'same' }] }));
  assert.deepEqual(tampered.feeds.map((f) => f.folder), ['X', 'Same', 'Z']);
});

test('feeds past 32 are kept in the file but not used', () => {
  const list = [];
  for (let i = 0; i < 35; i++) list.push({ name: 'F' + i, url: 'https://f.example/' + i });
  const feeds = core.parseFeedsFile(JSON.stringify({ format: 1, feeds: list }));
  assert.equal(feeds.feeds.length, 32);
  const again = JSON.parse(core.serializeFeedsFile(feeds));
  assert.equal(again.feeds.length, 35);
  assert.equal(again.feeds[34].url, 'https://f.example/34');
});

test('index: odd keys, tampered names, unknown fields, another feed\'s folder', () => {
  // A string, as on the card: in a JS literal __proto__ would set the prototype.
  const idx = core.parseIndex('{"format":1,"feed":"https://a.example/rss","items":{' +
    '"__proto__":{"file":"2026-12-01 A.epub","date":"2026-12-01T00:00:00Z","note":"x"},' +
    '"constructor":{"file":"../../Books/x.epub","date":"2026-12-02T00:00:00Z"},' +
    '"k3":{"file":"2026-12-03 C.epub","date":"2026-12-03T00:00:00Z"}}}', 'HTTPS://A.EXAMPLE/rss');
  assert.equal(Object.getPrototypeOf(idx.items), null);
  assert.equal(core.newItems(idx, [{ guid: '__proto__' }, { guid: 'constructor' }]).length, 0);
  const removed = core.applyKeeping(idx, 1);
  assert.deepEqual(removed, ['2026-12-01 A.epub']);  // the tampered name is never deleted
  assert.equal(idx.items.__proto__.note, 'x');       // unknown fields stay
  assert.equal(idx.items.__proto__.removed, true);
  assert.equal(idx.items.__proto__.file, undefined);
  assert.throws(() => core.parseIndex('{"format":1,"feed":"https://b.example/rss","items":{}}', 'https://a.example/rss'),
    /another feed/);
  assert.equal(core.isArticleFile('x.EPUB'), true);
  for (const bad of ['a/b.epub', 'a\\b.epub', '..epub', '.x.epub', 'x.txt', null]) assert.equal(core.isArticleFile(bad), false);
});

test('backlog past keep is noted, not fetched later', () => {
  const idx = core.emptyIndex('u');
  const items = [];
  for (let d = 1; d <= 9; d++) items.push({ guid: 'g' + d, title: 't' + d, date: '2026-12-0' + d + 'T00:00:00Z' });
  const fresh = core.newItems(idx, items);
  assert.deepEqual(fresh.slice(0, 3).map((i) => i.guid), ['g9', 'g8', 'g7']);
  for (const it of fresh.slice(0, 3)) core.recordItem(idx, it, it.guid + '.epub', 'now');
  for (const it of fresh.slice(3)) core.recordSkipped(idx, it, 'now');
  assert.equal(core.newItems(idx, items).length, 0);
  assert.deepEqual(core.applyKeeping(idx, 3), []);
  assert.deepEqual(core.latestTitles(idx), ['t9', 't8', 't7']);
});

test('index stays bounded and round-trips past 256 KB', () => {
  const idx = core.emptyIndex('u');
  const items = [];
  for (let i = 0; i < 3000; i++) {
    const it = { guid: 'guid-' + i + '-' + 'x'.repeat(40), title: 'Title ' + i + ' ' + 'y'.repeat(40),
      date: new Date(Date.UTC(2026, 0, 1) + i * 60000).toISOString(), link: 'https://e.example/' + i };
    items.push(it);
    core.recordItem(idx, it, 'f' + i + '.epub', 'now');
  }
  const removed = core.applyKeeping(idx, 100);
  assert.equal(removed.length, 2900);
  core.pruneIndex(idx, items);
  const left = Object.values(idx.items);
  assert.equal(left.filter((v) => v.file).length, 100);
  assert.equal(left.filter((v) => v.removed).length, core.MAX_REMOVED_ENTRIES);
  // Keep = All: every entry stays and the file passes plugin-fs's 256 KB, so
  // the plugin writes it with /upload; it must still parse back.
  const all = core.emptyIndex('u');
  for (const it of items) core.recordItem(all, it, 'f.epub', 'now');
  const text = JSON.stringify(all);
  assert.ok(text.length > 256 * 1024);
  assert.equal(Object.keys(core.parseIndex(text, 'u').items).length, 3000);
});

test('equal dates keep in key order', () => {
  const idx = core.emptyIndex('u');
  for (const k of ['b', 'a', 'c']) core.recordItem(idx, { guid: k, title: k, date: '2026-12-01T00:00:00.000Z' }, k + '.epub', 'now');
  assert.deepEqual(core.applyKeeping(idx, 1), ['b.epub', 'c.epub']);
});

test('relative links, zone-less dates, languages', () => {
  const rss = '<rss><channel><language>de</language><item><title>T</title><link>/a/1</link>' +
    '<pubDate>Tue, 22 Dec 2026 08:30:00</pubDate></item><item><title>U</title><guid>g</guid>' +
    '<dc:date>2026-12-22T08:30:00</dc:date></item></channel></rss>';
  const feed = core.parseFeed(rss, 'https://site.example/feeds/rss.xml');
  assert.equal(feed.language, 'de');
  assert.equal(feed.items[0].link, 'https://site.example/a/1');
  assert.equal(feed.items[0].date, '2026-12-22T08:30:00.000Z');
  assert.equal(feed.items[1].date, '2026-12-22T08:30:00.000Z');
  assert.equal(core.itemKey({ title: 'T', date: '' }), 'title:T|');
  const atom = '<feed xml:lang="fr"><entry><title>E</title><link href="../post/2"/><id>i</id></entry></feed>';
  const a = core.parseFeed(atom, 'https://blog.example/x/atom.xml');
  assert.equal(a.items[0].link, 'https://blog.example/post/2');
  assert.equal(a.language, 'fr');
  assert.equal(core.isoDate('2026-12-22'), '2026-12-22T00:00:00.000Z');
  assert.equal(core.isoDate('Tue, 22 Dec 2026 08:30:00 +0100'), '2026-12-22T07:30:00.000Z');
  assert.equal(core.isoDate('garbage'), '');
});

test('charsets: Latin-1 and windows-1252 feeds decode', () => {
  const latin = Buffer.concat([Buffer.from('<?xml version="1.0" encoding="ISO-8859-1"?><rss><channel><item><title>Caf'),
    Buffer.from([0xe9]), Buffer.from(' ') , Buffer.from([0x80]), Buffer.from('</title><guid>1</guid></item></channel></rss>')]);
  const text = core.decodeBytes(new Uint8Array(latin), '');
  assert.equal(core.parseFeed(text).items[0].title, 'Caf\u00e9 \u20ac');  // WHATWG maps ISO-8859-1 to windows-1252
  assert.equal(core.declaredCharset('', 'text/xml; charset=windows-1252'), 'windows-1252');
  assert.equal(core.declaredCharset('<html><head><meta charset="iso-8859-15">', ''), 'iso-8859-15');
  assert.equal(core.decodeBytes(new Uint8Array(Buffer.from('caf\u00e9')), ''), 'caf\u00e9');
});

test('ASCII-only whitespace and case rules', () => {
  assert.equal(core.clean(' a\u00a0 \t\nb '), 'a\u00a0 b');
  assert.equal(core.fold('\u00c9A'), '\u00c9a');
  const taken = new Set(['2026-12-01 \u00c9t\u00e9.epub']);
  assert.equal(core.articleFileName({ title: '\u00e9t\u00e9', date: '2026-12-01' }, taken), '2026-12-01 \u00e9t\u00e9.epub');
  assert.equal(core.safeName('com1.txt'), '_com1.txt');
  assert.equal(core.safeName('Console'), 'Console');
});

// --- hostile input: each must finish quickly --------------------------------
const quick = (fn, ms = 2000) => { const t = Date.now(); fn(); const took = Date.now() - t; assert.ok(took < ms, 'took ' + took + ' ms'); };

test('timing: 512 KB of <style></style>', () => {
  quick(() => core.sanitizeHtml('<style></style>'.repeat(Math.floor(512 * 1024 / 15))));
});
test('timing: 85k unclosed <a> then 85k </b>', () => {
  quick(() => core.parseMarkup('<a>'.repeat(85000) + '</b>'.repeat(85000), true));
});
test('timing: summaryOnly on many "<"', () => {
  quick(() => core.summaryOnly({ contentHtml: '<'.repeat(200000) + 'x' }));
  assert.equal(core.summaryOnly({ contentHtml: '<'.repeat(10) + 'x' }), false);
});
test('deep nesting is flattened, not a stack overflow', () => {
  quick(() => {
    const html = '<div>'.repeat(100000) + '<p>' + 'word '.repeat(60) + '</p>' + '</div>'.repeat(100000);
    assert.match(core.sanitizeHtml(html), /word/);
    core.extractArticle('<html><body>' + html + '</body></html>');
    core.parseFeed('<rss><channel>' + '<x>'.repeat(100000) + '</channel></rss>');
  }, 5000);
});

test('index entries that are not objects are dropped, not fatal', () => {
  const idx = core.parseIndex('{"format":1,"feed":"u","items":{"x":null,"y":3,"z":[1],"ok":{"file":"a.epub","date":"2026-12-01T00:00:00Z"}}}', 'u');
  assert.deepEqual(Object.keys(idx.items), ['ok']);
  assert.deepEqual(core.applyKeeping(idx, 1), []);
  core.pruneIndex(idx, []);
  assert.deepEqual(core.latestTitles(idx).length, 1);
  assert.equal(Object.keys(core.parseIndex('{"format":1,"items":[1,2]}', 'u').items).length, 0);
});

test('timing: nested <p><b> paragraphs score in linear time', () => {
  const html = '<html><body><div>' + ('<p><b>' + 'text that is long enough to count. ').repeat(20000) + '</div></body></html>';
  quick(() => core.extractArticle(html));
  quick(() => core.sanitizeHtml(html));
});

test('dates: one grammar, the same in every time zone', () => {
  // Date.parse would read these by the browser's zone and engine; parseDateMs never does.
  assert.equal(core.isoDate('2026-12-22 08:30'), '2026-12-22T08:30:00.000Z');
  assert.equal(core.isoDate('Tue, 22 Dec 2026 08:30:00'), '2026-12-22T08:30:00.000Z');
  assert.equal(core.isoDate('22 Dec 2026 08:30 EST'), '2026-12-22T13:30:00.000Z');
  assert.equal(core.isoDate('Tue, 22 Dec 26 08:30 +0530'), '2026-12-22T03:00:00.000Z');
  assert.equal(core.isoDate('01 Jan 50'), '1950-01-01T00:00:00.000Z');
  for (const bad of ['December 22, 2026', '12/22/2026', '2026-02-30', '31 Apr 2026', '22 Dec 2026 08:30 CET',
    '2026-12-22T24:00Z', 'x'.repeat(70)]) {
    assert.equal(core.isoDate(bad), '', bad);
  }
  assert.equal(core.dateDay('2026-12-22T23:30:00-05:00'), '2026-12-23');
});

test('limits: items, fields, cut parses', () => {
  const items = (n) => '<item><guid>g</guid></item>'.repeat(n);
  assert.equal(core.parseFeed('<rss><channel>' + items(250) + '</channel></rss>').items.length, core.MAX_ITEMS);
  const long = core.parseFeed('<rss><channel><item><title>' + 'T'.repeat(3000) + '</title><link>https://x.example/' +
    'p'.repeat(2100) + '</link></item></channel></rss>', 'https://x.example/').items[0];
  assert.equal(long.title.length, core.FIELD_MAX_BYTES);
  assert.equal(long.link, '');  // too long to resolve: missing
  // A parse cut by the element limit drops its last (possibly cut) item.
  const cut = core.parseFeed('<rss><channel>' + items(3) + '<item><guid>cut</guid>' + '<b/>'.repeat(core.MAX_ELEMENTS) +
    '</item></channel></rss>');
  assert.deepEqual(cut.items.map((i) => i.guid), ['g', 'g', 'g']);
  // Summaries and contents stop at ITEMS_HTML_CAP together.
  const big = '<item><guid>b</guid><description>' + 'x'.repeat(400000) + '</description></item>';
  assert.equal(core.parseFeed('<rss><channel>' + big.repeat(3) + '</channel></rss>').items.length, 2);
  // Output caps: escaping can't grow past OUTPUT_CAP.
  const atom = core.parseFeed('<feed><entry><id>1</id><content>' + '&lt;'.repeat(200000) + '</content></entry></feed>');
  assert.equal(core.utf8Len(atom.items[0].contentHtml), core.OUTPUT_CAP);
  assert.ok(core.utf8Len(core.sanitizeHtml('<p>a &amp; b</p>'.repeat(60000))) <= core.OUTPUT_CAP);
});

test('folder names stay within 80 bytes with their " (n)"', () => {
  const feeds = { feeds: [] };
  for (let k = 0; k < 12; k++) {
    const folder = core.freeFolder(feeds, 'N'.repeat(78));
    assert.ok(core.utf8Len(folder) <= 80, folder);
    feeds.feeds.push({ folder });
  }
  assert.equal(feeds.feeds[11].folder, 'N'.repeat(75) + ' (12)');
  assert.equal(core.safeName('con' + 'x'.repeat(80)).length, 80);
  assert.equal(core.safeName('con.' + 'x'.repeat(76), 80).length <= 80, true);
});

test('isPermaLink is case-insensitive and IDN hosts become xn--', () => {
  const feed = core.parseFeed('<rss><channel><item><guid isPermaLink="FALSE">https://g.example/f</guid></item>' +
    '<item><link>../p</link></item></channel></rss>', 'https://b\u00fccher.example/feed/rss.xml');
  assert.equal(feed.items[0].link, '');
  assert.equal(feed.items[1].link, 'https://xn--bcher-kva.example/p');
});

test('a "__proto__" member is written back like any other', () => {
  const text = '{"format":1,"__proto__":{"x":1},"feeds":[{"url":"https://p.example/","__proto__":"v"}]}';
  const out = JSON.parse(core.serializeFeedsFile(core.parseFeedsFile(text)));
  assert.deepEqual(Object.getOwnPropertyDescriptor(out, '__proto__').value, { x: 1 });
  assert.equal(Object.getOwnPropertyDescriptor(out.feeds[0], '__proto__').value, 'v');
});

test('keeping never deletes a file another entry names, nor names with control characters', () => {
  assert.equal(core.isArticleFile('Kept.epub\u0000x.epub'), false);
  const index = core.emptyIndex('https://x/');
  index.items.a = { file: 'same.epub', date: '2026-12-01' };
  index.items.b = { file: 'SAME.epub', date: '2026-12-03' };
  assert.deepEqual(core.applyKeeping(index, 1), []);
  assert.equal(index.items.a.removed, true);
  const name = core.articleFileName({ title: 'Same', date: '2026-12-20T00:00:00.000Z' },
    new Set(core.takenNames({ items: { o: { file: '2026-12-20 Same.epub' } } }, [])));
  assert.equal(name, '2026-12-20 Same (2).epub');
});

test('a full index drops the oldest removed entries, then takes no more', () => {
  const index = core.emptyIndex('https://x/');
  for (let k = 0; k < core.MAX_INDEX_ENTRIES - 1; k++) index.items['f' + k] = { file: 'f.epub' };
  index.items.r = { removed: true, date: '2026-01-01' };
  assert.equal(core.makeRoom(index, 1), 1);
  assert.equal(index.items.r, undefined);
  assert.equal(core.makeRoom(index, 3), 1);
});
