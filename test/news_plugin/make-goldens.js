// Writes the News plugin's outputs for fixed inputs as JSON, so the built-in
// app's C++ port (lib/News) can be checked against plugins/news/news-core.js.
// Usage: node test/news_plugin/make-goldens.js [out dir, default test/news/golden]
// Re-run after any change to news-core.js and commit the result. The output
// must not depend on the time zone: CTest NewsGoldensTimeZones runs this
// under several and compares.
'use strict';
const fs = require('node:fs');
const path = require('node:path');

// A fixed "now", so EPUB dates and day names don't change between runs.
const NOW = Date.parse('2026-12-24T12:00:00.000Z');
const RealDate = Date;
class FixedDate extends RealDate {
  constructor(...args) { if (args.length === 0) super(NOW); else super(...args); }
  static now() { return NOW; }
}
globalThis.Date = FixedDate;

const ROOT = path.join(__dirname, '..', '..');
const core = require(path.join(ROOT, 'plugins/news/news-core.js'));
const fixture = (name) => fs.readFileSync(path.join(__dirname, 'fixtures', name), 'utf8');
const out = process.argv[2] || path.join(ROOT, 'test', 'news', 'golden');
const BASE = 'https://example.com/feed.xml';

function write(name, value) {
  fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, name), JSON.stringify(value, null, 1) + '\n');
}
const hex = (bytes) => Buffer.from(bytes).toString('hex');
// Big inputs are stored as [text, count] runs; the C++ test rebuilds them.
const build = (runs) => runs.map(([t, n]) => t.repeat(n)).join('');
// Big outputs are stored as their length, CRC-32 (zip's) and ends.
const CRC_TABLE = Array.from({ length: 256 }, (_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});
function summary(text) {
  const bytes = Buffer.from(text, 'utf8');
  let c = 0xffffffff;
  for (const b of bytes) c = CRC_TABLE[(c ^ b) & 0xff] ^ (c >>> 8);
  return { bytes: bytes.length, crc32: (c ^ 0xffffffff) >>> 0, head: core.utf8Cut(text, 120),
    tail: bytes.length > 120 ? bytes.subarray(bytes.length - 120).toString('utf8') : text };
}

// --- text rules ---------------------------------------------------------------
const textCases = [
  '', ' ', 'a', ' a\u00a0 \t\nb ', '\f\rx\vy  z\u2003', 'one  two\t\tthree', '\u00c9A', 'ABC def',
  'Caf\u00e9 \u20ac \ud83d\ude00', 'a & b < c > d " e \' f', 'ctl\u0001\u0008\u000b\u000c\u000e\u001f\t\n\rend',
  'bad \ufffe and \uffff', '&amp;&lt;&gt;&quot;&apos;&nbsp;&hellip;&mdash;&ndash;', '&AMP; &Eacute; &euro; &unknown; &x;',
  '&#65; &#x41; &#X41; &#0; &#x110000; &#xD800; &#1114111; &#123456789; &#1234567890;', '&#x; &#; & amp; &amp',
  '&a1234567890123456789012345678901; &a12345678901234567890123456789012;', '&#x0000041; &#x123456789;',
  '\u3000trim\u2028', '\ufeff x \ufeff', 'con', 'COM1.txt', 'lpt9', 'com0', 'aux.tar.gz', 'Console',
  ' .. hidden . ', 'a/b\\c:d*e?f"g<h>i|j', '...', '', 'x'.repeat(100), '\u00e9'.repeat(50), 'ab\ud83d\ude00cd'.repeat(20),
];
write('text.json', {
  clean: textCases.map((s) => [s, core.clean(s)]),
  fold: textCases.map((s) => [s, core.fold(s)]),
  escapeXml: textCases.map((s) => [s, core.escapeXml(s)]),
  decodeEntities: textCases.map((s) => [s, core.decodeEntities(s)]),
  safeName: textCases.map((s) => [s, core.safeName(s), core.safeName(s, 64)]),
  utf8Cut: textCases.map((s) => [s, core.utf8Cut(s, 5), core.utf8Cut(s, 64)]),
  hasText: ['', ' ', '<p></p>', '<p> x </p>', '<<p>', 'a<b', '<a<b>', '<br/>\n<hr/>', '&nbsp;', '<p>\u00a0</p>',
    '<' + 'x'.repeat(10) + '>'].map((s) => [s, core.hasText(s)]),
});

// --- markup -------------------------------------------------------------------
const markupCases = [
  '<p>one<p>two<div>three</div>',
  '<ul><li>a<li>b</ul><li>c',
  '<a href="x" HREF=\'y\' data-x=1 disabled>t</a>',
  '<x 2="b" 1="a" z="c" 10="d" 01="e">',
  '<img src=a.jpg alt="a > b"><br/><hr>',
  '<script>if (a < b) { "</p>" }</script><style>p{}</STYLE ><title>A &amp; B</title><textarea>&lt;x&gt;</textarea>',
  '<!-- c --><![CDATA[<b>raw</b>]]><!DOCTYPE html><?pi x?>after',
  'a < b <3 <> </> <',
  '<b><i>x</b>y</i>z',
  '<div class="a"><span>t</span></DIV>',
  '<p a="&amp;&quot;" b=\'&#65;\' c=&lt; d e=>x',
  '<p a="unterminated>text',
  '<t\u00e9st x="1">u</t\u00e9st>',
  '<a\u00a0b="1">nbsp</a>',
  '<' + 'div>'.repeat(300) + 'deep' + '</div>'.repeat(300),
];
const serializeDoc = (doc, cap = core.OUTPUT_CAP) => core.serializeChildren(doc, cap);
// Limits: [runs, html, cap] -> truncated flag and the capped markup.
const bigMarkup = [
  [[['<b>', 70000]], true, core.OUTPUT_CAP],
  [[['<i a=1 b=2>x</i>', 30000]], false, core.OUTPUT_CAP],
  [[['<p', 1], [' a=1', 70], ['>', 1], ['<q a=1>', 1100]], true, core.OUTPUT_CAP],
  [[['<x', 1], [' k=v', 64], ['>t</x>', 1], ['<y', 1100], [' z="&amp;"', 64], ['/>', 1100]], false, core.OUTPUT_CAP],
  [[['<p>a &amp; b</p>', 2000]], true, 1000],
  [[['<p><b>\u00e9\u20ac', 3], ['</b></p>', 3]], true, 23],
  [[['<div>', 300], ['&lt;', 200000], ['</div>', 300]], true, core.OUTPUT_CAP],
  [[['<a>', 256], ['</zz>', 200000]], true, core.OUTPUT_CAP],
];
write('markup.json', {
  html: markupCases.map((s) => [s, serializeDoc(core.parseMarkup(s, true))]),
  xml: markupCases.map((s) => [s, serializeDoc(core.parseMarkup(s, false))]),
  limits: bigMarkup.map(([runs, html, cap]) => {
    const doc = core.parseMarkup(build(runs), html);
    return { runs, html, cap, truncated: !!doc.truncated, out: summary(serializeDoc(doc, cap)) };
  }),
});

// --- dates ----------------------------------------------------------------------
const dateCases = [
  '', 'garbage', '2026-12-22', '2026-12-22T08:30:00', '2026-12-22T08:30:00Z', '2026-12-22T08:30:00.5',
  '2026-12-22T08:30:00.123456Z', '2026-12-22T08:30:00+01:00', '2026-12-22T08:30:00-0530', '2026-12-22T08:30Z',
  '2026-12-22T08Z', '2026-12-22T24:00:00Z', '2026-12-22T24:00:01Z', '2026-12-22T08:30:60Z', '2026-12-22T25:00Z',
  '2026-02-30', '2026-13-01', '2026-12', '2026', '+002026-12-22T00:00:00Z', '-000001-01-01T00:00:00Z',
  '+275760-09-13T00:00:00Z', '+275760-09-13T00:00:01Z',
  'Tue, 22 Dec 2026 08:30:00 GMT', 'Tue, 22 Dec 2026 08:30:00', 'Tue, 22 Dec 2026 08:30:00 +0100',
  'Tue, 22 Dec 2026 08:30:00 +01', 'Tue, 22 Dec 2026 08:30:00 EST', 'Tue, 22 Dec 2026 08:30:00 PDT',
  'Tue, 22 Dec 2026 08:30:00 UT', 'Tue, 22 Dec 2026 08:30:00 Z', 'Tue, 22 Dec 2026 08:30:00 CET',
  'Tue, 22 Dec 26 08:30:00 GMT', 'Tue, 22 Dec 76 08:30:00 GMT', 'Tue, 32 Dec 2026', 'Tue 22 Dec 2026 08:30',
  '22 Dec 2026', '22 Dec 2026 08:30:00', 'December 22, 2026', 'Dec 22 2026 8:30 pm', '8:30 pm Dec 22 2026',
  'pm 8:30 Dec 22 2026', '2026-12-22 08:30:00', '2026-12-22 08:30', '2026/12/22', '12/22/2026', '22-Dec-2026',
  'Dec-22-2026 10:00', 'Tuesday, December 22, 2026 8:30 AM EST', 'Tue, 22 Dec 2026 08:30:00 (CET) GMT',
  'Tue, 22 Dec 2026 08:30:00 GMT+0100', '2026-12-22T08:30:00.0001234567891Z', '2026-12-22T08:30:00T', '22 Dec',
  '  Tue,   22 Dec 2026\t08:30:00 GMT ', 'Mon, 01 Jan 0001 00:00:00 GMT', '1970-01-01T00:00:00Z',
  '1969-12-31T23:59:59.999Z', '12:30 2026-12-22', 'Wed, 23 Dec 2026 10:00:00 +0000', 'Dec 22 999999999', '1 1 2000000',
  'tue, 22 dec 2026 08:30:00 gmt', 'Tue, 22 December 2026 08:30', 'Tue, 22 Decem 2026', 'Tue, 22 Sept 2026',
  '22 Dec 2026 08:30 +05:30', '22 Dec 2026 08:30+0530', '22 Dec 2026 8:30:59 -1200', '22 Dec 2026 08:30 +2400',
  '22 Dec 2026 08:30 +0060', '22 Dec 2026 08:30 +05', '22-Dec-26', '01 Jan 49', '01 Jan 50', '1 Jan 00',
  '29 Feb 2028', '29 Feb 2027', '29 Feb 2000', '29 Feb 2100', '31 Apr 2026', '0 Dec 2026', '22 Dec 2026 24:00',
  '2026-12-22T08:30:00 +0530', '2026-12-22t08:30z', '2026-12-22T08:30:00,5Z', '2026-12-22T08:30:00.Z',
  '2026-12-22T08:30+01', '2026-12-22T08:30+1', '2026-12-22T08:30 +01:0', '2026-12-22 Z', '2026-12-22T08:30:00ZZ',
  '0000-01-01T00:00:00+01:00', '9999-12-31T23:59:59.999-23:59', '2026-12-22T08:30:00.' + '1'.repeat(60),
  'Wednesday, 23 Dec 2026 10:00:00 GMT', 'Wed 23 Dec 2026', 'Wed, 23 Dec 2026 10:00:00 gMt', 'Wed, 23 Dec 2026 10:00 CEST',
  'Wed, 23 Dec 2026 10:00:00 +0000 (UTC)', '23 Dec 2026 10:00:00 Z', 'X, 23 Dec 2026', ', 23 Dec 2026', '23  Dec 2026',
  ' \t2026-12-22\n', '\u00a02026-12-22', '\uff12026-12-22', '2026-12-22\u3000', 'Tue,22 Dec 2026',
];
write('dates.json', { isoDate: dateCases.map((s) => [s, core.isoDate(s)]),
  dateDay: dateCases.map((s) => [s, core.dateDay(s)]) });

// --- links ----------------------------------------------------------------------
const resolveUrl = core.resolveUrl;
const urlBases = ['https://example.com/feed.xml', 'https://site.example/feeds/rss.xml?x=1#f', 'http://a.b/c/d;p?q',
  'https://B\u00fccher.example/feed/rss.xml'];
const urlCases = [
  '', '  ', '/a/1', 'a/1', '../post/2', '../../../../x', './x/./y/../z', '?q=1', '#frag', '//cdn.example/x.js',
  'https://Other.EXAMPLE:443/A/../B', 'HTTP://h:80/p', 'http://h:8080', 'https://h:0443/', 'mailto:someone@example.com',
  'javascript:alert(1)', 'https://h/a b"c<d>e`f{g}h', 'https://h/?a b\'c"d#e f`g', 'https://h/caf\u00e9?\u00e9#\u00e9',
  '\\\\host\\path', 'a\\b', 'https://user:pass@h/x', 'https://h/%2e%2E/x', 'https://h/a/%2e/b', 'https:other/path',
  'http:other', 'urn:isbn:123', 'https://[::1]/x', 'https://h:99999/', 'https://h:x/', 'https://exa mple.com/',
  'https://ex%41mple.com/', ' \n https://example.com/padded \t', 'https://h', 'data:text/plain,hi there',
  'https://h/a?b#c?d#e', 'https://127.0.0.1/x', 'https://1.2.3/x', 'https://h./x', 'https://0x7f.1/x', 'https://1.2.3.4.5/',
  'https://256.1.1.1/', 'https://09.1/', 'Bhttps://BBBB\\[::1]', 'foo://Host:12/P?q#f', 'foo://h', 'foo:/a/./b/../c',
  'https://B\u00fccher.example/x', 'https://\u4f8b\u3048.\u30c6\u30b9\u30c8/\u30d1\u30b9', 'https://xn--bcher-kva.example/',
  'https://\u041f\u0420\u0418\u041c\u0415\u0420.\u0440\u0444/', 'https://stra\u00dfe.de/', 'https://\u00c9COLE.fr/a',
  'https://a\u3002b\uff0ec\uff61d/', 'https://\uff25\uff38\uff21\uff2d\uff30\uff2c\uff25.com/',
  'https://\u0141\u00d3D\u0179.pl/', 'https://\u0395\u03bb\u03bb\u03ac\u03b4\u03b1.gr/', 'https://m\u00fcnchen.de:8080/p?q',
  'https://\u0130stanbul.example/', 'https://\u00e9.example/', 'https://ab\u00e9cd-\u00e9-x.example/',
  'https://%C3%A9.example/', 'https://%C3.example/', 'https://\u00e9\u00e9\u00e9\u00e9.\u4e2d\u6587/',
  'https://\u0436\u0436.example/', 'https://\u00c0\u00de\u00d7.example/', 'https://\u0100\u0139\u0178\u017f.example/',
];
write('urls.json', {
  resolveUrl: urlBases.flatMap((b) => urlCases.map((h) => [h, b, resolveUrl(h, b)]))
    .concat(urlCases.map((h) => [h, '', resolveUrl(h, '')])),
});

// --- charsets -------------------------------------------------------------------
const enc = (s) => Buffer.from(s, 'latin1');
const charsetCases = [
  [Buffer.concat([enc('<?xml version="1.0" encoding="ISO-8859-1"?><rss><title>Caf'), Buffer.from([0xe9, 0x20, 0x80, 0x81, 0x9d]), enc('</title></rss>')]), ''],
  [Buffer.from('<?xml version="1.0"?><x>caf\u00e9 \u20ac</x>', 'utf8'), ''],
  [Buffer.from('\ufeff<x>bom</x>', 'utf8'), ''],
  [Buffer.from([0x61, 0xff, 0x62, 0xc3, 0x28, 0xe2, 0x82, 0x28, 0xf0, 0x9f, 0x98, 0x41, 0xed, 0xa0, 0x80, 0xc0, 0xaf, 0xe0, 0x80, 0xaf, 0xf4, 0x90, 0x80, 0x80, 0xe2, 0x82]), ''],
  [enc('<html><head><meta charset="windows-1252"><title>\x93q\x94</title>'), ''],
  [enc('<html><head><meta http-equiv="Content-Type" content="text/html; charset=iso-8859-1">\xe9'), ''],
  [enc('<html><head><meta charset="iso-8859-15">\xa4'), ''],
  [enc('<html><meta name="x"><meta charset=latin1>\xe9'), ''],
  [enc('<html>\xe9'), 'text/html; charset="Windows-1252"'],
  [enc('<?xml version="1.0" encoding="utf-8"?>\xe9'), 'text/xml; charset=latin1'],
  [enc('<?xml version="1.0" encoding="UTF-8"?>\xe9'), 'text/xml; CHARSET = us-ascii'],
  [enc('  <?XML version="1.0" encoding=\'l1\' x encoding="utf-8"?>\xe9'), ''],
  [enc('<?xml version="1.0" encoding=latin1?>\xe9'), ''],
  [enc('<?xml version="1.0"?><meta charset="latin1">\xe9'), ''],
  [enc('<?xml version="1.0" encoding="shift_jis"?>abc'), ''],
  [enc('<?xml version="1.0" encoding="bogus-label"?>\xc3\xa9'), ''],
  [enc('<meta>charset=latin1>\xe9'), ''],
  [enc('<meta x=">" charset=latin1>\xe9'), ''],
  [enc(' '.repeat(2050) + '<meta charset=latin1>\xe9'), ''],
  [enc('<p>\xe9</p>'), 'text/html;charset=ascii'],
  [enc('<p>\xe9</p>'), 'text/html; charset=utf8'],
  [enc('<p>\xe9</p>'), 'text/html; charset=\u00a0latin1'],
];
write('charsets.json', {
  cases: charsetCases.map(([bytes, type]) => {
    const head = new TextDecoder('latin1').decode(bytes.subarray(0, 2048));
    return { bytes: hex(bytes), contentType: type, declared: core.declaredCharset(head, type),
      text: core.decodeBytes(new Uint8Array(bytes), type) };
  }),
});

// --- feeds ----------------------------------------------------------------------
const feedCases = [
  ['rss-full.xml', fixture('rss-full.xml'), BASE],
  ['rss-summary.xml', fixture('rss-summary.xml'), BASE],
  ['atom.xml', fixture('atom.xml'), BASE],
  ['no base', fixture('rss-full.xml'), ''],
  ['relative', '<rss><channel><language>de</language><item><title>T</title><link>/a/1</link>' +
    '<pubDate>Tue, 22 Dec 2026 08:30:00</pubDate></item><item><title>U</title><guid>g</guid>' +
    '<dc:date>2026-12-22T08:30:00</dc:date></item></channel></rss>', 'https://site.example/feeds/rss.xml'],
  ['atom relative', '<feed xml:lang="fr"><entry><title>E</title><link href="../post/2"/><id>i</id></entry></feed>',
    'https://blog.example/x/atom.xml'],
  ['rdf', '<?xml version="1.0"?><rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#" ' +
    'xmlns="http://purl.org/rss/1.0/" xmlns:dc="http://purl.org/dc/elements/1.1/"><channel rdf:about="https://r.example/">' +
    '<title>RDF Feed</title><language>en-gb</language></channel><item rdf:about="https://r.example/1"><title>One</title>' +
    '<link>https://r.example/1</link><dc:creator>Al</dc:creator><dc:date>2026-12-20T10:00:00+02:00</dc:date>' +
    '<description>Desc &amp; more</description></item><item rdf:about="https://r.example/2"><title>Two</title></item></rdf:RDF>', BASE],
  ['rdf no channel', '<rdf:RDF><item rdf:about="u1"><title>A</title></item><item><title>B</title></item></rdf:RDF>', BASE],
  ['guid permalink', '<rss><channel><title> Spaced \n Title </title><item><title>P</title><guid>https://g.example/p</guid></item>' +
    '<item><title>Q</title><guid isPermaLink="false">https://g.example/q</guid></item>' +
    '<item><title>R</title><guid isPermaLink="true">HTTPS://g.example/r</guid></item>' +
    '<item><title>S</title><guid>ftp://g.example/s</guid></item><item><title>T</title></item>' +
    '<item><guid> </guid><author>a@b.example (A)</author><dc:creator> </dc:creator><pubDate> </pubDate>' +
    '<dc:date>2026-12-01</dc:date></item></channel></rss>', BASE],
  ['atom kinds', '<?xml version="1.0"?><feed xmlns="http://www.w3.org/2005/Atom"><title type="text">K</title>' +
    '<entry><title type="html">&lt;b&gt;Bold&lt;/b&gt; &amp;amp; co</title><id> urn:x:1 </id>' +
    '<link rel="self" href="/self"/><link rel="alternate" type="text/html" href="/alt"/><link href="/plain"/>' +
    '<author><name> N </name><email>e</email></author><updated>2026-12-02T00:00:00Z</updated>' +
    '<summary type="html">&lt;p&gt;Sum&lt;/p&gt;</summary><content type="xhtml"><div xmlns="http://www.w3.org/1999/xhtml">' +
    '<p>X <b class="c">y</b> &amp; z</p></div></content></entry>' +
    '<entry><title>Plain &lt;t&gt;</title><link rel="enclosure" href="/enc"/><link rel="" href="/empty-rel"/>' +
    '<content type="text/html; charset=utf-8">&lt;p&gt;html&lt;/p&gt;</content><summary>&lt;i&gt;txt&lt;/i&gt;</summary></entry>' +
    '<entry><link rel="related" href="/only"/><content>a &lt; b</content></entry></feed>', 'https://atom.example/blog/feed'],
  ['bom', '\ufeff<rss><channel><title>BOM</title><item><title>x</title><guid>1</guid></item></channel></rss>', BASE],
  ['media title', '<rss xmlns:media="m"><channel><item><media:title>M</media:title><title>Real</title><guid>m1</guid>' +
    '<content:encoded>&lt;p&gt;escaped content&lt;/p&gt;</content:encoded></item>' +
    '<item><media:title>Only media</media:title><guid>m2</guid><content:encoded> </content:encoded></item></channel></rss>', BASE],
  ['not a feed', '<html><body>hi</body></html>', BASE],
  ['empty', '', BASE],
  ['text only', 'just text', BASE],
  ['rss no channel', '<rss><item><title>loose</title><guid>l</guid></item></rss>', BASE],
  ['permalink case', '<rss><channel><item><guid isPermaLink="FALSE">https://g.example/f</guid></item>' +
    '<item><guid isPermaLink=" false">https://g.example/s</guid></item></channel></rss>', BASE],
  ['idn base', '<rss><channel><item><link>../p/1</link></item><item><link>https://D\u00c9J\u00c0.example/x</link>' +
    '</item></channel></rss>', 'https://b\u00fccher.example/feeds/rss.xml'],
  ['long fields', '<rss><channel><title>' + 'T'.repeat(3000) + '</title><item><title>' + '\u00e9'.repeat(1500) +
    '</title><guid>' + 'g'.repeat(2100) + '</guid><link>https://x.example/' + 'p'.repeat(2100) + '</link>' +
    '<author>' + ' a '.repeat(1500) + '</author></item><item><link>https://x.example/' + 'q'.repeat(2000) + '</link>' +
    '<title>ok</title></item><item><guid isPermaLink="true">https://x.example/' + 'r'.repeat(2100) + '</guid></item>' +
    '</channel></rss>', BASE],
  ['atom long link', '<feed xml:lang="' + 'l'.repeat(2100) + '"><entry><link href="/' + 'a'.repeat(2100) + '"/><id>1</id>' +
    '<published>' + ' '.repeat(100) + '</published><updated>2026-12-01</updated></entry></feed>', BASE],
];
// Limit cases, stored as runs.
const bigFeeds = [
  ['250 items', [['<rss><channel>', 1], ['<item><guid>g</guid><title>t</title></item>', 250], ['</channel></rss>', 1]]],
  ['html cap', [['<rss><channel>', 1], ['<item><guid>a</guid><description>', 1], ['x', 400000], ['</description></item>', 1],
    ['<item><guid>b</guid><description>', 1], ['y', 400000], ['</description><content:encoded>', 1], ['z', 224287],
    ['</content:encoded></item><item><guid>c</guid><description>w</description></item>', 1], ['</channel></rss>', 1]]],
  ['html cap exact', [['<rss><channel>', 1], ['<item><guid>a</guid><description>', 1], ['x', 1048576],
    ['</description></item><item><guid>b</guid></item></channel></rss>', 1]]],
  ['truncated', [['<rss><channel>', 1], ['<item><guid>1</guid></item>', 3], ['<item><guid>cut</guid>', 1],
    ['<b/>', 62000], ['</item><item><guid>after</guid></item></channel></rss>', 1]]],
  ['truncated by attributes', [['<rss><channel><item><guid>1</guid></item><item><guid>2</guid>', 1],
    ['<b a=1 b=1 c=1 d=1 e=1 f=1 g=1 h=1 i=1 j=1 k=1 l=1 m=1 n=1 o=1 p=1 q=1 r=1 s=1 t=1/>', 3300],
    ['</item><item><guid>3</guid></item></channel></rss>', 1]]],
  ['truncated rdf', [['<rdf:RDF><channel><item><guid>c1</guid></item></channel><item><guid>r1</guid></item>', 1],
    ['<x/>', 62000], ['<item><guid>r2</guid></item></rdf:RDF>', 1]]],
  ['atom escaped cap', [['<feed><entry><id>1</id><content>', 1], ['&lt;', 200000], ['</content><summary type="xhtml">', 1],
    ['<p class="a">s &amp; t</p>', 30000], ['</summary></entry></feed>', 1]]],
  ['atom one big entry', [['<feed><entry><id>1</id><content type="html">', 1], ['a', 1048577],
    ['</content></entry></feed>', 1]]],
];
const feedResult = (feed) => ({ type: feed.type, title: feed.title, language: feed.language,
  items: feed.items.map((it) => ({ ...it, key: core.itemKey(it), body: core.itemBody(it), summaryOnly: core.summaryOnly(it) })) });
const summarise = (r) => ({ ...r, items: r.items.map((it) => {
  const out = { ...it };
  for (const k of ['summaryHtml', 'contentHtml', 'body']) out[k] = summary(it[k]);
  return out;
}) });
write('feeds.json', {
  cases: feedCases.map(([name, xml, base]) => {
    let feed;
    try { feed = core.parseFeed(xml, base || undefined); } catch (e) { return { name, xml, base, error: true }; }
    return { name, xml, base, ...feedResult(feed) };
  }),
  limits: bigFeeds.map(([name, runs]) => ({ name, runs, base: BASE, ...summarise(feedResult(core.parseFeed(build(runs), BASE))) })),
});

// --- articles -------------------------------------------------------------------
const para = (s) => '<p>' + s + ' ' + 'filler words to pass the length bar. '.repeat(3) + '</p>';
const sanitizeCases = [
  '<div>loose <b>text</b><br>more</div><a href="javascript:x">bad</a>',
  '<p>a &amp; b &lt; c &#x263A;</p>',
  '<html><head><title>T</title></head><body><h2>H</h2><ul><li>one<li>two</ul><p>p</p></body></html>',
  '<li>top li</li><li></li>text after<hr>tail',
  '<p><a href="  HTTPS://ok.example/x  ">ok</a> <a href="ftp://x">ftp</a> <a href="/rel">rel</a> <a>none</a></p>',
  '<table><tr><td>a<td>b</table><figure><img src=x><figcaption>cap</figcaption></figure><figcaption>c2</figcaption>',
  '<span> </span><em> </em><b>x</b>',
  '<pre>  code\n  kept  </pre><blockquote>q</blockquote><dl><dt>t<dd>d</dl>',
  '<p class="x" id="y" style="z">attrs gone</p><form><input value=v>gone</form><nav>gone</nav>',
  '<body>first</body><body>second</body>',
  'plain text only',
  '',
  '<p>\u0001ctl\u000b</p>',
  '<h1>a</h1><h7>b</h7><u>u</u><s>s</s><small>sm</small><sub>1</sub><sup>2</sup><code>c</code><i>i</i><strong>s</strong>',
  '<svg><text>no</text></svg><noscript>no</noscript><template>no</template><canvas>no</canvas><p>yes</p>',
];
const pageCases = [
  ['article.html', fixture('article.html')],
  ['og title', '<html><head><meta property="og:title" content=" OG  Title "><title>Page</title></head><body><article>' +
    para('One') + para('Two') + para('Three') + para('Four') + '</article></body></html>'],
  ['twitter title', '<html><head><meta name="twitter:title" content="TW"><title>Page</title></head><body><main>' +
    para('One') + para('Two') + para('Three') + para('Four') + para('Five') + '</main></body></html>'],
  ['too short', '<html><head><title>Short</title></head><body><p>Not much here.</p></body></html>'],
  ['junk pruned', '<html><body><div class="share-bar">' + para('Share') + para('Share') + para('Share') + para('Share') +
    para('Share') + para('Share') + '</div><div class="story">' + para('Story') + para('Story') + para('Story') + para('Story') +
    '</div><div id="comments">' + para('C') + para('C') + para('C') + para('C') + para('C') + para('C') + para('C') + '</div>' +
    '<div class="Related_Links">' + para('R') + para('R') + para('R') + para('R') + para('R') + para('R') + para('R') + '</div></body></html>'],
  ['links heavy', '<html><body><div id="a">' + ('<p><a href="https://x.example/">' + 'link text that is quite long indeed ' +
    'and more</a> tail words here</p>').repeat(8) + '</div><div id="b">' + para('B') + para('B') + para('B') + '</div></body></html>'],
  ['ties', '<html><body><div>' + para('X') + para('X') + '</div><div>' + para('X') + para('X') + '</div></body></html>'],
  ['role main', '<html><body><div role="main">' + para('M') + para('M') + para('M') + '</div><div>' + para('N') + para('N') +
    para('N') + para('N') + '</div></body></html>'],
  ['nested', '<html><body><section><div><div>' + para('D') + para('D') + '<blockquote>' + 'quoted text long enough to count here. '.repeat(4) +
    '</blockquote><pre>' + 'pre text long enough to count here too. '.repeat(4) + '</pre></div>' + para('S') + '</div></section></body></html>'],
  ['scripts', '<html><body><div><script>var x = "' + 'not text '.repeat(50) + '";</script>' + para('A') + para('A') + para('A') +
    para('A') + '<style>p{}</style></div></body></html>'],
  ['empty', ''],
  ['entities', '<html><head><title>A &amp; B &mdash; C</title></head><body><div>' + para('&eacute;t&eacute; &#x1F600; caf\u00e9') +
    para('more') + para('more') + para('more') + '</div></body></html>'],
];
const bigSanitize = [
  [['<p>a &amp; b</p>', 60000]],
  [['<p>', 1], ['<b>&amp;\u00e9</b>', 60000], ['</p>', 1]],
  [['x<br>', 200000]],
  [['<li>i</li>', 100000]],
  [['<div>', 100], ['<p>', 1], ['w ', 300000], ['</p>', 1]],
  [['<ul>', 1], ['<li><a href="https://e.example/&amp;">l</a></li>', 20000], ['</ul>', 1]],
  [['\u00e9', 300000]],
];
write('articles.json', {
  sanitize: sanitizeCases.map((s) => [s, core.sanitizeHtml(s)]),
  sanitizeLimits: bigSanitize.map((runs) => ({ runs, out: summary(core.sanitizeHtml(build(runs))) })),
  extract: pageCases.map(([name, html]) => ({ name, html, result: core.extractArticle(html) })),
});

// --- names and EPUBs --------------------------------------------------------------
const nameSeq = [
  ['Hello', '2026-12-22T08:30:00.000Z'], ['Hello', '2026-12-22T08:30:00.000Z'], ['HELLO', '2026-12-22T09:00:00.000Z'],
  ['hello', '2026-12-22'], ['', ''], ['', 'garbage'], ['\u00e9t\u00e9', '2026-12-01'], ['\u00c9T\u00c9', '2026-12-01'],
  ['A very long title that goes on and on and on, well past the sixty-four byte limit for names', '2026-12-23'],
  ['con', '2026-12-23'], ['a/b:c*d?', '2026-12-23'], ['...', '2026-12-23'], ['Hello', '2026-12-22T08:30:00.000Z'],
];
const taken = new Set(['2026-12-01 \u00c9t\u00e9.epub']);
const names = nameSeq.map(([title, date]) => {
  const before = [...taken];
  const name = core.articleFileName({ title, date }, taken);
  taken.add(name);
  return { title, date, taken: before, name };
});

const epubArticles = [];
for (const [file, base] of [['rss-full.xml', BASE], ['atom.xml', BASE], ['rss-summary.xml', BASE]]) {
  const feed = core.parseFeed(fixture(file), base);
  for (const item of feed.items) {
    let body = core.itemBody(item);
    if (file === 'rss-summary.xml') body = core.extractArticle(fixture('article.html')).html;
    epubArticles.push({ key: core.itemKey(item), title: item.title, author: item.author, date: item.date, link: item.link,
      feedName: feed.title, language: feed.language, bodyXhtml: body, fallbackText: '' });
  }
}
epubArticles.push(
  { key: 'k1', title: '', author: '', date: '', link: 'javascript:alert(1)', feedName: 'Feed <&>', language: '',
    bodyXhtml: '<p> </p>', fallbackText: '' },
  { key: 'k2', title: 'T "q" \'a\'', author: 'Au & Thor', date: 'not a date', link: 'HTTP://x.example/?a=1&b=2',
    feedName: '', language: 'de', bodyXhtml: '', fallbackText: 'Fallback <text> & more' },
  { key: 'k3', title: 'Epoch', author: '', date: '1970-01-01T00:00:00.000Z', link: '', feedName: 'F', language: '',
    bodyXhtml: '<p>x</p>', fallbackText: '' },
  { key: 'k4', title: 'Ctl\u0001', author: '\u0002', date: '2026-12-22T08:30:00.123Z', link: 'https://x.example/',
    feedName: '\u0003', language: 'en', bodyXhtml: '<p>y</p>', fallbackText: '' },
  { key: 'k5'.repeat(1100), title: '\u00e9'.repeat(1100), author: 'a'.repeat(2100), date: 'Tue, 22 Dec 2026 08:30:00 EST',
    link: 'https://x.example/' + 'l'.repeat(2100), feedName: 'f'.repeat(2100), language: 'x'.repeat(2100), bodyXhtml: '',
    fallbackText: '<'.repeat(70000) },
);
write('epub.json', {
  now: new Date().toISOString(),
  names,
  articles: epubArticles.map((a) => ({ article: a, files: core.buildEpubFiles(a).map((f) => [f.path, f.data]) })),
});
// --- the feed list and indexes (group 2's store is checked against these) -------
const feedsFiles = [
  '', '  \n', '{"format":1}', '{"format":2,"feeds":[]}', '{"format":"1"}',
  JSON.stringify({ format: 1, keep: 25, extra: { x: 1 }, feeds: [
    { name: ' A  Feed ', url: ' https://a.example/rss ', fullText: 1, other: 'kept' },
    { name: '', url: 'HTTP://b.example/x' },
    { url: 'ftp://c.example/' }, 'junk', null,
    { name: 'Dup', url: 'https://d.example/', folder: 'Dup' },
    { name: 'Dup', url: 'https://e.example/', folder: 'dup' },
    { name: 'Bad folder', url: 'https://f.example/', folder: 'a/b' },
    { name: '\u00a0nbsp\u00a0', url: '\u00a0https://g.example/' },
    { name: 'x'.repeat(100), url: 'https://h.example/', user: 'u', password: 'p' },
  ] }),
  JSON.stringify({ format: 1, keep: 7, feeds: [{ name: 'k', url: 'https://k.example/' }] }),
  // Raw text: JSON.parse makes "__proto__" an ordinary member, kept on write.
  '{"format":1,"__proto__":{"x":1},"feeds":[{"url":"https://p.example/","__proto__":"v"}]}',
  '{format:1,feeds:[]}', '{"format":1,"feeds":[],}', '\ufeff{"format":1,"keep":10}',
];
const longName = 'N'.repeat(78);
const folderSeq = { feeds: [] };
const folders = [];
for (let k = 0; k < 12; k++) {
  const folder = core.freeFolder(folderSeq, longName);
  folders.push(folder);
  folderSeq.feeds.push({ folder });
}
const addSeq = core.emptyFeeds();
const adds = [
  { name: 'One', url: 'https://one.example/rss' }, { name: 'Again', url: 'HTTPS://ONE.example/rss' },
  { name: '', url: ' https://two.example/a?b ' }, { name: 'One', url: 'https://three.example/' },
  { name: 'Ftp', url: 'ftp://x.example/' }, { name: 'con', url: 'https://four.example/' },
  { name: '\u00e9t\u00e9', url: 'https://five.example/' }, { name: '\u00c9T\u00c9', url: 'https://six.example/' },
].map((feed) => {
  const added = core.addFeed(addSeq, feed);
  return { feed, added, folder: added ? addSeq.feeds[addSeq.feeds.length - 1].folder : '' };
});
const parsedFeeds = (text) => {
  try {
    const f = core.parseFeedsFile(text);
    return { keep: f.keep, feeds: f.feeds.map(({ extra, ...rest }) => rest), ignored: f.ignored.length,
      serialized: core.serializeFeedsFile(f) };
  } catch (e) { return { error: e instanceof core.FormatError ? 'format' : 'bad' }; }
};
const FEED = 'https://idx.example/rss';
const indexTexts = ['', JSON.stringify({ format: 1, feed: 'HTTPS://IDX.example/rss', items: { a: { file: 'x.epub' }, b: 3,
  c: [1], __proto__: { file: 'p.epub' } } }), JSON.stringify({ format: 2 }), JSON.stringify({ format: 1, feed: 'https://other/' }),
  JSON.stringify({ format: 1, items: [] }),
  // Raw text, so "__proto__" is an ordinary member at every level.
  '{"format":1,"__proto__":{"y":2},"items":{"__proto__":{"file":"p.epub","__proto__":1},"k":{"file":"k.epub"}}}',
  // What JSON.parse refuses, the app refuses too.
  "{'format':1}", '{"format":1} x', '{"format":1,"items":{"a":{"title":"x\ny"}}}'];
const parsedIndex = (text) => {
  try { return { index: JSON.parse(JSON.stringify(core.parseIndex(text, FEED))) }; } catch (e) {
    return { error: e instanceof core.FormatError ? 'format' : 'bad' };
  }
};
// A keeping run: record six items, keep two, mark one kept, prune.
const steps = [];
const index = core.emptyIndex(FEED);
const items = [
  { guid: 'g1', title: 'One', date: '2026-12-20T00:00:00.000Z' }, { guid: 'g2', title: 'Two', date: '2026-12-22T00:00:00.000Z' },
  { guid: 'g3', title: 'Three', date: '' }, { link: 'https://l.example/4', title: 'Four', date: '2026-12-22T00:00:00.000Z' },
  { title: 'Five', date: '2026-12-21T00:00:00.000Z' }, { guid: 'g2', title: 'Dup', date: '2026-12-23T00:00:00.000Z' },
  { guid: '__proto__', title: 'Proto', date: '2026-12-19T00:00:00.000Z' },
];
const NOW_ISO = '2026-12-24T12:00:00.000Z';
const fresh = core.newItems(index, items);
steps.push({ step: 'newItems', keys: fresh.map((i) => i.key) });
fresh.forEach((it, k) => k < 5 ? core.recordItem(index, it, 'f' + k + '.epub', NOW_ISO) : core.recordSkipped(index, it, NOW_ISO));
index.items.g1.kept = true;
index.items.g2.file = '../evil.epub';
steps.push({ step: 'recorded', index: JSON.parse(JSON.stringify(index)), latest: core.latestTitles(index) });
steps.push({ step: 'applyKeeping', removed: core.applyKeeping(index, 2), index: JSON.parse(JSON.stringify(index)) });
steps.push({ step: 'newItems again', keys: core.newItems(index, items).map((i) => i.key) });
core.pruneIndex(index, items.slice(0, 3));
steps.push({ step: 'pruneIndex', index: JSON.parse(JSON.stringify(index)), latest: core.latestTitles(index) });
const many = core.emptyIndex(FEED);
const manyItems = Array.from({ length: core.MAX_REMOVED_ENTRIES + 5 }, (_, k) => ({ guid: 'm' + k,
  date: '2026-01-01T00:00:' + String(k % 60).padStart(2, '0') + '.000Z' }));
for (const it of manyItems) core.recordSkipped(many, it, NOW_ISO);
core.pruneIndex(many, manyItems);
steps.push({ step: 'pruneIndex bound', kept: Object.keys(many.items).sort() });
// Room in a full index: n file entries, m removed ones (r0 oldest).
const roomCases = [[2497, 3, 5], [2498, 2, 1], [2500, 0, 1], [10, 0, 3], [2490, 20, 15]].map(([n, m, needed]) => {
  const idx = core.emptyIndex(FEED);
  for (let k = 0; k < n; k++) idx.items['f' + k] = { file: 'f' + k + '.epub', date: '2026-01-01T00:00:00.000Z' };
  for (let k = 0; k < m; k++) {
    idx.items['r' + k] = { removed: true, date: '2026-02-' + String(k + 1).padStart(2, '0') + 'T00:00:00.000Z' };
  }
  const room = core.makeRoom(idx, needed);
  return { n, m, needed, room, removedLeft: Object.keys(idx.items).filter((k) => idx.items[k].removed) };
});
// Two entries naming one file: keeping deletes it only when none still does.
const sharedCases = [
  { keep: 1, items: { s1: { file: 'same.epub', date: '2026-12-01' }, s2: { file: 'same.epub', date: '2026-12-02' },
    s3: { file: 'other.epub', date: '2026-12-03' } } },
  { keep: 1, items: { s1: { file: 'same.epub', date: '2026-12-01' }, s3: { file: 'SAME.epub', date: '2026-12-03' } } },
].map((c) => {
  const idx = core.emptyIndex(FEED);
  for (const k of Object.keys(c.items)) idx.items[k] = Object.assign({}, c.items[k]);
  return { keep: c.keep, items: c.items, removed: core.applyKeeping(idx, c.keep) };
});
// A new article never takes a name the index already uses.
const namingIndex = core.emptyIndex(FEED);
namingIndex.items.old = { file: '2026-12-20 Same.epub', date: '2026-12-20T00:00:00.000Z' };
const naming = core.articleFileName({ title: 'Same', date: '2026-12-20T08:00:00.000Z' },
  new Set(core.takenNames(namingIndex, ['other.epub'])));
const opmlCases = [
  '<opml><body><outline text="A" xmlUrl=" https://a.example/rss "/><outline title="B" xmlurl="https://b.example/"/>' +
    '<outline text="Folder"><outline text="" xmlUrl="https://c.example/"/></outline><outline text="none"/></body></opml>',
  '\ufeff<opml><body><x:outline xmlUrl="https://d.example/"/></body></opml>', '', 'not xml',
];
// The status page (README.md) for feed lists, last-run texts and titles.
const readmeFeeds = (list) => JSON.stringify({ format: 1, keep: 50, feeds: list.map(([name, url], i) => ({
  name, url, user: '', password: '', fullText: false, folder: 'F' + i })) });
const manyTitles = Array.from({ length: 14 }, (_, i) => 'Title ' + i);
const longTitle = 'Ü'.repeat(31) + 'x';  // 63 bytes: the cut lands inside a character
const readmeCases = [
  { feeds: readmeFeeds([]), lastRun: '', latest: {} },
  { feeds: readmeFeeds([]), lastRun: '24/12/2026, 13:00:00', latest: {} },
  { feeds: readmeFeeds([['World', 'https://a.example/rss'], ['', 'https://b.example/atom']]),
    lastRun: '2026-12-24 12:00', latest: { 'https://a.example/rss': manyTitles, 'https://b.example/atom': [] } },
  { feeds: readmeFeeds([['Tech', 'https://c.example/']]), lastRun: 0,
    latest: { 'https://c.example/': ['', 'Caf\u00e9 \u2014 news'], 'https://gone.example/': ['Old'] } },
  { feeds: readmeFeeds([['Num', 'https://d.example/']]), lastRun: 42, latest: { 'https://d.example/': [7, null] } },
  { feeds: readmeFeeds(Array.from({ length: 32 }, (_, i) => ['Feed ' + i, 'https://e.example/' + i])),
    lastRun: 'later', latest: Object.fromEntries(Array.from({ length: 32 }, (_, i) =>
      ['https://e.example/' + i, Array.from({ length: 10 }, () => longTitle)])) },
].map((c) => {
  const text = core.statusReadme(core.parseFeedsFile(c.feeds), c.lastRun, c.latest);
  return Object.assign(c, Buffer.byteLength(text) > 4096 ? { summary: summary(text) } : { out: text });
});

write('store.json', {
  readme: readmeCases,
  feedsFiles: feedsFiles.map((text) => ({ text, result: parsedFeeds(text) })),
  freeFolder: { name: longName, folders },
  addFeed: adds,
  normalizeUrl: [' HTTPS://Ex.COM/Path?Q ', 'http://h', 'HTTP://H:80/a', 'ftp://X/y', 'https://', '', 'https://a.b?x#y',
    'https://user@HOST/'].map((u) => [u, core.normalizeUrl(u)]),
  parseIndex: indexTexts.map((text) => ({ text, result: parsedIndex(text) })),
  keeping: steps,
  opml: opmlCases.map((text) => [text, core.parseOpml(text)]),
  room: roomCases,
  shared: sharedCases,
  naming: { indexFile: '2026-12-20 Same.epub', listed: ['other.epub'], title: 'Same', date: '2026-12-20T08:00:00.000Z',
    name: naming },
  isArticleFile: ['a.epub', 'A.EPUB', '.a.epub', 'a/b.epub', 'a\\b.epub', 'a..b.epub', 'a.txt', '', 'x.epub.tmp',
    'Kept.epub\u0000x.epub', 'a\u007f.epub', 'tab\t.epub']
    .map((n) => [n, core.isArticleFile(n)]),
});
console.log('goldens written to ' + out);
