// News plugin core: feed parsing, article extraction, EPUB files, the feed
// file and the per-feed index (plugins/news/FORMAT.md). No browser or device
// calls, so the same code runs in the plugin page and in Node tests.
(function (root, factory) {
  const core = factory();
  if (typeof module === 'object' && module.exports) module.exports = core;
  else root.NewsCore = core;
})(typeof self !== 'undefined' ? self : this, function () {
  'use strict';

  const FORMAT = 1;
  const MAX_FEEDS = 32;
  const KEEP_CHOICES = [10, 25, 50, 100, 0];  // 0: all
  const DEFAULT_KEEP = 50;
  const FEED_CAP = 512 * 1024;
  const PAGE_CAP = 1024 * 1024;
  const FOLDER_MAX_BYTES = 80;
  const TITLE_MAX_BYTES = 64;
  const INDEX_NAME = 'news-index.json';
  const MAX_DEPTH = 256;          // deeper elements are flattened into their parent
  const MAX_REMOVED_ENTRIES = 2000;  // "removed" index entries kept for de-duplication
  const MAX_INDEX_ENTRIES = 2500;    // entries in one index (the app's JSON reader has a fixed slot count)
  // Limits that keep a hostile feed or page within the device's memory
  // (FORMAT.md "Limits"); the firmware app applies the same ones.
  const MAX_NODES = 65536;        // elements and texts in one parse
  const MAX_ELEMENTS = MAX_NODES - 4096;
  const MAX_ATTRS = 65536;        // attributes in one parse
  const MAX_ELEMENT_ATTRS = 64;   // attributes kept per element
  const MAX_ITEMS = 200;          // items read from one feed
  const FIELD_MAX_BYTES = 2048;   // GUID, link, title, author, feed title and language
  const ITEMS_HTML_CAP = 1024 * 1024;  // summaries and contents of one feed, together
  const OUTPUT_CAP = 512 * 1024;  // markup written by serializing or sanitizing
  const FALLBACK_MAX_BYTES = 65536;

  class FormatError extends Error {}

  // --- text rules shared with the firmware app (FORMAT.md) ----------------
  // Whitespace is ASCII only: tab, LF, FF, CR, space.
  const clean = (s) => String(s || '').replace(/[\t\n\f\r ]+/g, ' ').replace(/^ | $/g, '');
  // Case folding is ASCII only, as FAT compares short names.
  const fold = (s) => String(s).replace(/[A-Z]/g, (c) => c.toLowerCase());

  // --- a small lenient XML/HTML parser -----------------------------------
  // Elements are {name, attrs, children}; text nodes are {text}. Names are
  // lower case; `local` drops a namespace prefix. Nesting deeper than
  // MAX_DEPTH is flattened, which bounds every recursive walk below.
  const VOID = new Set(['area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta',
    'param', 'source', 'track', 'wbr']);
  const RAW = new Set(['script', 'style', 'textarea', 'title']);
  const AUTO_CLOSE_P = new Set(['p', 'div', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'ul', 'ol', 'blockquote', 'pre',
    'table', 'section', 'article', 'hr', 'dl', 'figure', 'header', 'footer', 'nav', 'aside', 'main', 'form']);
  const ENTITIES = { amp: '&', lt: '<', gt: '>', quot: '"', apos: "'", nbsp: '\u00a0', hellip: '\u2026',
    mdash: '\u2014', ndash: '\u2013', lsquo: '\u2018', rsquo: '\u2019', ldquo: '\u201c', rdquo: '\u201d',
    copy: '\u00a9', reg: '\u00ae', trade: '\u2122', middot: '\u00b7', bull: '\u2022', eacute: '\u00e9',
    egrave: '\u00e8', agrave: '\u00e0', uuml: '\u00fc', ouml: '\u00f6', auml: '\u00e4', szlig: '\u00df',
    euro: '\u20ac', pound: '\u00a3', deg: '\u00b0', times: '\u00d7' };

  function decodeEntities(s) {
    return s.replace(/&(#x[0-9a-f]{1,8}|#[0-9]{1,9}|[a-z][a-z0-9]{0,31});/gi, (m, e) => {
      if (e[0] === '#') {
        const code = e[1] === 'x' || e[1] === 'X' ? parseInt(e.slice(2), 16) : parseInt(e.slice(1), 10);
        if (!code || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return '\ufffd';
        return String.fromCodePoint(code);
      }
      const v = ENTITIES[e.toLowerCase()];
      return v === undefined ? m : v;
    });
  }

  function parseAttrs(s) {
    const attrs = Object.create(null);
    let count = 0;
    const re = /([^\s=/]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g;
    let m;
    while ((m = re.exec(s))) {
      const v = m[2] !== undefined ? m[2] : m[3] !== undefined ? m[3] : m[4] !== undefined ? m[4] : '';
      const key = asciiLower(m[1]);
      if (!(key in attrs)) {
        if (count >= MAX_ELEMENT_ATTRS) continue;
        count++;
      }
      attrs[key] = decodeEntities(v);
    }
    return attrs;
  }
  // Tag and attribute names are case-folded as ASCII only.
  const asciiLower = (s) => s.replace(/[A-Z]/g, (c) => c.toLowerCase());

  // Past MAX_ELEMENTS nodes or MAX_ATTRS attributes the parse is cut: later
  // tags are skipped and their text joins the text before it where it can;
  // `doc.truncated` says so.
  function parseMarkup(src, html) {
    const doc = { name: '#doc', attrs: Object.create(null), children: [], truncated: false };
    const stack = [doc];
    const top = () => stack[stack.length - 1];
    let nodes = 1;
    let attrCount = 0;
    const addText = (t) => {
      if (!t) return;
      const kids = top().children;
      const last = kids[kids.length - 1];
      if (doc.truncated && last && last.text !== undefined) { last.text += t; return; }
      if (nodes >= MAX_NODES) { doc.truncated = true; return; }
      nodes++;
      kids.push({ text: t });
    };
    let i = 0;
    const n = src.length;
    while (i < n) {
      const lt = src.indexOf('<', i);
      if (lt < 0) { addText(decodeEntities(src.slice(i))); break; }
      if (lt > i) addText(decodeEntities(src.slice(i, lt)));
      if (src.startsWith('<!--', lt)) {
        const end = src.indexOf('-->', lt + 4);
        i = end < 0 ? n : end + 3;
      } else if (src.startsWith('<![CDATA[', lt)) {
        const end = src.indexOf(']]>', lt + 9);
        addText(src.slice(lt + 9, end < 0 ? n : end));
        i = end < 0 ? n : end + 3;
      } else if (src[lt + 1] === '!' || src[lt + 1] === '?') {
        const end = src.indexOf('>', lt);
        i = end < 0 ? n : end + 1;
      } else if (src[lt + 1] === '/') {
        const end = src.indexOf('>', lt);
        const name = asciiLower(src.slice(lt + 2, end < 0 ? n : end).trim());
        i = end < 0 ? n : end + 1;
        // The stack is at most MAX_DEPTH deep, so this scan is bounded.
        for (let k = stack.length - 1; k > 0; k--) {
          if (stack[k].name === name) { stack.length = k; break; }
        }
      } else if (/[a-zA-Z]/.test(src[lt + 1] || '')) {
        // Find the tag's end, skipping quoted attribute values.
        let j = lt + 1;
        let quote = '';
        while (j < n) {
          const c = src[j];
          if (quote) { if (c === quote) quote = ''; } else if (c === '"' || c === "'") quote = c;
          else if (c === '>') break;
          j++;
        }
        const body = src.slice(lt + 1, j);
        i = j + 1;
        const m = /^([^\s/>]+)/.exec(body);
        const name = asciiLower(m[1]);
        const selfClose = body.endsWith('/');
        let el = null;
        if (!doc.truncated && nodes < MAX_ELEMENTS) {
          el = { name, attrs: parseAttrs(body.slice(m[1].length, selfClose ? -1 : undefined)), children: [] };
          nodes++;
          const keys = Object.keys(el.attrs);
          const room = MAX_ATTRS - attrCount;
          if (keys.length > room) {
            for (const k of keys.slice(room)) delete el.attrs[k];
            doc.truncated = true;
          }
          attrCount += Math.min(keys.length, room);
          // HTML's implied ends: a block closes an open <p>, an <li> the last <li>.
          if (html && AUTO_CLOSE_P.has(name) && top().name === 'p') stack.pop();
          if (html && name === 'li' && top().name === 'li') stack.pop();
          top().children.push(el);
        } else {
          doc.truncated = true;  // the tag is skipped, its text kept
        }
        if (selfClose || (html && VOID.has(name))) continue;
        if (html && RAW.has(name)) {
          // Case-insensitive search from here only: linear over the input.
          const re = new RegExp('</' + name, 'gi');
          re.lastIndex = i;
          const found = re.exec(src);
          const close = found ? found.index : -1;
          const raw = src.slice(i, close < 0 ? n : close);
          if (raw && el) {
            if (nodes < MAX_NODES) {
              nodes++;
              el.children.push({ text: name === 'title' || name === 'textarea' ? decodeEntities(raw) : raw });
            } else {
              doc.truncated = true;
            }
          }
          const gt = close < 0 ? -1 : src.indexOf('>', close);
          i = gt < 0 ? n : gt + 1;
          continue;
        }
        if (el && stack.length <= MAX_DEPTH) stack.push(el);
      } else {
        addText('<');
        i = lt + 1;
      }
    }
    return doc;
  }

  const local = (name) => { const k = name.indexOf(':'); return k < 0 ? name : name.slice(k + 1); };
  function children(el, name) { return el.children.filter((c) => c.name && (local(c.name) === name || c.name === name)); }
  // An unprefixed match first, so media:title doesn't stand in for title.
  function child(el, name) {
    const all = children(el, name);
    return all.find((c) => c.name === name) || all[0] || null;
  }
  function findAll(el, pred, out = []) {
    for (const c of el.children || []) {
      if (!c.name) continue;
      if (pred(c)) out.push(c);
      findAll(c, pred, out);
    }
    return out;
  }
  function textOf(el) {
    if (!el) return '';
    if (el.text !== undefined) return el.text;
    if (el.name === 'script' || el.name === 'style') return '';
    return el.children.map(textOf).join('');
  }
  // True when `html` has no text outside tags (linear: no backtracking).
  function hasText(html) {
    return clean(String(html || '').replace(/<[^<>]*>/g, '')) !== '';
  }

  function escapeXml(s) {
    return String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&apos;' }[c]))
      // XML 1.0 forbids most control characters.
      .replace(/[\u0000-\u0008\u000b\u000c\u000e-\u001f\ufffe\uffff]/g, '');
  }

  // UTF-8 length of a string.
  function utf8Len(s) {
    let n = 0;
    for (let i = 0; i < s.length; i++) {
      const c = s.charCodeAt(i);
      if (c < 0x80) n += 1;
      else if (c < 0x800) n += 2;
      else if (c >= 0xd800 && c <= 0xdbff && i + 1 < s.length && (s.charCodeAt(i + 1) & 0xfc00) === 0xdc00) { n += 4; i++; }
      else n += 3;
    }
    return n;
  }

  // Markup written up to `cap` UTF-8 bytes (FORMAT.md "Limits"). An opening
  // tag goes in only if it and its closing tag fit, and the closing tag's
  // bytes are counted at once; text goes in character by character while it
  // fits. Once something doesn't fit, nothing more is written except the
  // closing tags already counted.
  class CappedWriter {
    constructor(cap) { this.cap = cap; this.bytes = 0; this.full = false; this.parts = []; }
    open(openTag, closeTag) {
      if (this.full) return false;
      const n = utf8Len(openTag) + utf8Len(closeTag);
      if (this.bytes + n > this.cap) { this.full = true; return false; }
      this.bytes += n;
      this.parts.push(openTag);
      return true;
    }
    close(closeTag) { this.parts.push(closeTag); }
    text(s) {
      if (this.full) return;
      const e = escapeXml(s);
      const n = utf8Len(e);
      if (this.bytes + n <= this.cap) { this.bytes += n; this.parts.push(e); return; }
      // Whole characters while they fit, each escaped as escapeXml does.
      let out = '';
      for (const ch of s) {
        const ce = escapeXml(ch);
        const cn = utf8Len(ce);
        if (this.bytes + cn > this.cap) break;
        this.bytes += cn;
        out += ce;
      }
      this.parts.push(out);
      this.full = true;
    }
    toString() { return this.parts.join(''); }
  }

  // The markup of each child of `el`, joined, up to `cap` bytes.
  function serializeChildren(el, cap) {
    const w = new CappedWriter(cap);
    const walk = (node) => {
      for (const c of node.children) {
        if (w.full) return;
        if (c.text !== undefined) { w.text(c.text); continue; }
        const attrs = Object.keys(c.attrs).map((k) => ' ' + k + '="' + escapeXml(c.attrs[k]) + '"').join('');
        const closeTag = '</' + c.name + '>';
        if (!w.open('<' + c.name + attrs + '>', closeTag)) return;
        walk(c);
        w.close(closeTag);
      }
    };
    walk(el);
    return w.toString();
  }
  // escapeXml(s) up to `cap` bytes, cut between characters.
  function escapeCapped(s, cap) {
    const w = new CappedWriter(cap);
    w.text(s);
    return w.toString();
  }

  // --- charsets ----------------------------------------------------------------
  // The declared charset of a feed or page: the Content-Type header, else the
  // XML declaration, else an HTML meta tag; '' when none.
  function declaredCharset(head, contentType) {
    const fromType = /charset\s*=\s*["']?([\w.:-]+)/i.exec(contentType || '');
    if (fromType) return fromType[1].toLowerCase();
    const s = String(head || '').slice(0, 2048);
    const xml = /^\s*<\?xml[^>]*encoding\s*=\s*["']([\w.:-]+)/i.exec(s);
    if (xml) return xml[1].toLowerCase();
    const meta = /<meta[^>]+charset\s*=\s*["']?([\w.:-]+)/i.exec(s);
    return meta ? meta[1].toLowerCase() : '';
  }
  // The charsets both the plugin and the app decode (FORMAT.md "Charset");
  // any other label is read as UTF-8.
  const CP1252_LABELS = ['ansi_x3.4-1968', 'ascii', 'cp1252', 'cp819', 'csisolatin1', 'ibm819', 'iso-8859-1',
    'iso-ir-100', 'iso8859-1', 'iso88591', 'iso_8859-1', 'iso_8859-1:1987', 'l1', 'latin1', 'us-ascii',
    'windows-1252', 'x-cp1252'];
  const LATIN9_LABELS = ['csisolatin9', 'iso-8859-15', 'iso8859-15', 'iso885915', 'iso_8859-15', 'l9'];
  const isUtf8 = (label) => !CP1252_LABELS.includes(label) && !LATIN9_LABELS.includes(label);

  // Bytes to text by their declared charset (UTF-8 when none or unsupported).
  function decodeBytes(bytes, contentType) {
    const head = new TextDecoder('windows-1252').decode(bytes.subarray(0, 2048));
    const label = declaredCharset(head, contentType);
    if (CP1252_LABELS.includes(label)) return new TextDecoder('windows-1252').decode(bytes);
    if (LATIN9_LABELS.includes(label)) return new TextDecoder('iso-8859-15').decode(bytes);
    return new TextDecoder('utf-8').decode(bytes);
  }

  // --- feeds ---------------------------------------------------------------
  // --- dates (FORMAT.md "Dates"): one grammar, no Date.parse, so every
  // browser and the firmware app read a date the same way.
  const MONTHS = ['january', 'february', 'march', 'april', 'may', 'june', 'july', 'august', 'september',
    'october', 'november', 'december'];
  const ZONES = { gmt: 0, ut: 0, utc: 0, z: 0, est: -5, edt: -4, cst: -6, cdt: -5, mst: -7, mdt: -6, pst: -8, pdt: -7 };
  const ISO_DATE = /^(\d{4})-(\d{2})-(\d{2})(?:[Tt ](\d{2}):(\d{2})(?::(\d{2})(?:[.,](\d+))?)? ?([Zz]|[+-]\d{2}(?::?\d{2})?)?)?$/;
  const RFC_DATE = /^(?:[A-Za-z]+,? )?(\d{1,2})[ -]([A-Za-z]+)[ -](\d{4}|\d{2})(?: (\d{1,2}):(\d{2})(?::(\d{2}))?(?: ?([A-Za-z]+|[+-]\d{2}:?\d{2}))?)?$/;

  function daysFromCivil(y, m, d) {
    y -= m <= 2 ? 1 : 0;
    const era = Math.floor(y / 400);
    const yoe = y - era * 400;
    const doy = Math.floor((153 * ((m + 9) % 12) + 2) / 5) + d - 1;
    return era * 146097 + yoe * 365 + Math.floor(yoe / 4) - Math.floor(yoe / 100) + doy - 719468;
  }
  const daysInMonth = (y, m) => m === 2 ? ((y % 4 === 0 && y % 100 !== 0) || y % 400 === 0 ? 29 : 28) :
    [4, 6, 9, 11].includes(m) ? 30 : 31;
  // A zone's offset in minutes: a name, "+hh:mm", "+hhmm" or "+hh"; NaN if unknown.
  function zoneMinutes(z) {
    if (!z) return 0;
    const name = z.toLowerCase();
    if (Object.prototype.hasOwnProperty.call(ZONES, name)) return ZONES[name] * 60;
    const m = /^([+-])(\d{2}):?(\d{2})?$/.exec(z);
    if (!m) return NaN;
    const h = Number(m[2]);
    const mi = Number(m[3] || 0);
    if (h > 23 || mi > 59) return NaN;
    return (m[1] === '-' ? -1 : 1) * (h * 60 + mi);
  }
  function composeMs(y, mo, d, h, mi, sec, ms, zone) {
    if (mo < 1 || mo > 12 || d < 1 || d > daysInMonth(y, mo) || h > 23 || mi > 59 || sec > 59) return NaN;
    const off = zoneMinutes(zone);
    if (Number.isNaN(off)) return NaN;
    return daysFromCivil(y, mo, d) * 86400000 + ((h * 60 + mi) * 60 + sec) * 1000 + ms - off * 60000;
  }
  // Milliseconds since 1970 for a feed date, or NaN.
  function parseDateMs(s) {
    const v = clean(s);
    if (v.length > 64) return NaN;
    let m = ISO_DATE.exec(v);
    if (m) {
      if (m[8] && m[4] === undefined) return NaN;
      const frac = m[7] ? Number((m[7] + '00').slice(0, 3)) : 0;
      return composeMs(Number(m[1]), Number(m[2]), Number(m[3]), Number(m[4] || 0), Number(m[5] || 0),
        Number(m[6] || 0), frac, m[8]);
    }
    m = RFC_DATE.exec(v);
    if (m) {
      const name = m[2].toLowerCase();
      const mo = MONTHS.findIndex((full) => full === name || (name.length === 3 && full.slice(0, 3) === name)) + 1;
      if (!mo) return NaN;
      let y = Number(m[3]);
      if (m[3].length === 2) y += y < 50 ? 2000 : 1900;
      return composeMs(y, mo, Number(m[1]), Number(m[4] || 0), Number(m[5] || 0), Number(m[6] || 0), 0, m[7]);
    }
    return NaN;
  }
  // ISO 8601 UTC with milliseconds, or '' when unreadable.
  function isoDate(s) {
    const t = parseDateMs(s);
    return Number.isNaN(t) ? '' : new Date(t).toISOString();
  }

  function resolveUrl(href, base) {
    const h = clean(href);
    if (!h) return '';
    try { return new URL(h, base || undefined).href; } catch (e) { return h; }
  }

  // Parses RSS 2.0, RSS 1.0 (RDF) or Atom. Links resolve against `baseUrl`
  // (the feed's address). Throws on anything else. Limits (FORMAT.md):
  // fields cut to FIELD_MAX_BYTES, at most MAX_ITEMS items, summaries and
  // contents up to ITEMS_HTML_CAP together, and the last item dropped when
  // the parse was cut.
  function parseFeed(xml, baseUrl) {
    const doc = parseMarkup(String(xml).replace(/^\ufeff/, ''), false);
    const rootEl = doc.children.find((c) => c.name);
    if (!rootEl) throw new Error('not a feed');
    const rootName = local(rootEl.name);
    const field = (v) => utf8Cut(v, FIELD_MAX_BYTES);
    // A link longer than FIELD_MAX_BYTES before resolving counts as missing.
    const link = (href) => {
      const h = clean(href);
      return h && utf8Len(h) <= FIELD_MAX_BYTES ? field(resolveUrl(h, baseUrl)) : '';
    };
    // Item elements in order, then the limits.
    const take = (els, read) => {
      if (doc.truncated) els = els.slice(0, -1);
      const items = [];
      let html = 0;
      for (const e of els.slice(0, MAX_ITEMS)) {
        const item = read(e);
        html += utf8Len(item.summaryHtml) + utf8Len(item.contentHtml);
        if (html > ITEMS_HTML_CAP) break;
        items.push(item);
      }
      return items;
    };
    if (rootName === 'feed') {
      // Atom's default type is text, so markup in it is shown, not used.
      const html = (el) => !el ? '' : (el.attrs.type === 'xhtml' ? serializeChildren(el, OUTPUT_CAP) :
        el.attrs.type === 'html' || /^text\/html/i.test(el.attrs.type || '') ? textOf(el) :
          escapeCapped(textOf(el), OUTPUT_CAP));
      const items = take(children(rootEl, 'entry'), (e) => {
        const links = children(e, 'link');
        const alt = links.find((l) => !l.attrs.rel || l.attrs.rel === 'alternate') || links[0];
        const titleEl = child(e, 'title');
        const title = titleEl && titleEl.attrs.type === 'html' ? textOf(parseMarkup(textOf(titleEl), true)) : textOf(titleEl);
        const author = child(e, 'author');
        return {
          guid: field(clean(textOf(child(e, 'id')))),
          link: alt ? link(alt.attrs.href) : '',
          title: field(clean(title)),
          author: author ? field(clean(textOf(child(author, 'name')))) : '',
          date: isoDate(textOf(child(e, 'published')) || textOf(child(e, 'updated'))),
          summaryHtml: html(child(e, 'summary')),
          contentHtml: html(child(e, 'content')),
        };
      });
      return { type: 'atom', title: field(clean(textOf(child(rootEl, 'title')))),
        language: field(clean(rootEl.attrs['xml:lang'])), items };
    }
    if (rootName !== 'rss' && rootName !== 'rdf') throw new Error('not a feed');
    const channel = child(rootEl, 'channel') || rootEl;
    const itemEls = children(channel, 'item').concat(rootName === 'rdf' ? children(rootEl, 'item') : []);
    const items = take(itemEls, (e) => {
      const guidEl = child(e, 'guid');
      const guidText = field(clean(textOf(guidEl)));
      const linkText = clean(textOf(child(e, 'link')));
      const itemLink = linkText ? link(linkText) :
        (guidEl && fold(guidEl.attrs.ispermalink || '') !== 'false' && /^https?:\/\//i.test(guidText) ? guidText : '');
      const encoded = e.children.find((c) => c.name === 'content:encoded');
      return {
        guid: guidText || field(clean(e.attrs['rdf:about'])),
        link: itemLink,
        title: field(clean(textOf(child(e, 'title')))),
        author: field(clean(textOf(child(e, 'creator')) || textOf(child(e, 'author')))),
        date: isoDate(textOf(child(e, 'pubdate')) || textOf(child(e, 'date'))),
        summaryHtml: textOf(child(e, 'description')),
        contentHtml: encoded ? textOf(encoded) : '',
      };
    });
    return { type: rootName === 'rss' ? 'rss' : 'rdf', title: field(clean(textOf(child(channel, 'title')))),
      language: field(clean(textOf(child(channel, 'language')))), items };
  }

  // The index key: the GUID, else the link, else the title and date.
  function itemKey(item) {
    return item.guid || item.link || ('title:' + (item.title || '') + '|' + (item.date || ''));
  }

  // --- HTML to safe XHTML (text only, D2) -----------------------------------
  const DROP = new Set(['script', 'style', 'nav', 'aside', 'form', 'iframe', 'noscript', 'svg', 'img', 'picture',
    'video', 'audio', 'button', 'input', 'select', 'textarea', 'header', 'footer', 'figure', 'canvas', 'object',
    'embed', 'template', 'head', 'title', 'meta', 'link']);
  const KEEP = new Set(['p', 'br', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'ul', 'ol', 'li', 'blockquote', 'pre',
    'code', 'em', 'i', 'strong', 'b', 'a', 'hr', 'sub', 'sup', 'dl', 'dt', 'dd', 'table', 'thead', 'tbody', 'tr',
    'td', 'th', 'figcaption', 'u', 's', 'small']);
  const BLOCK = new Set(['p', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'ul', 'ol', 'blockquote', 'pre', 'hr', 'dl',
    'table', 'figcaption']);
  const INLINE_VOID = new Set(['br', 'hr']);

  function sanitizeNode(el, out) {
    if (el.text !== undefined) { out.push({ text: el.text }); return; }
    const name = el.name;
    if (DROP.has(name)) return;
    const kids = [];
    for (const c of el.children) sanitizeNode(c, kids);
    if (!KEEP.has(name)) {
      // Unwrapped containers (div, section, span...) keep their content.
      for (const k of kids) out.push(k);
      return;
    }
    const attrs = Object.create(null);
    if (name === 'a') {
      const href = (el.attrs.href || '').trim();
      if (/^https?:\/\//i.test(href)) attrs.href = href;
    }
    out.push({ name, attrs, children: kids });
  }

  // Wraps loose inline content at the top level into <p>, dropping empty runs.
  function blockify(nodes) {
    const out = [];
    let run = [];
    const flush = () => {
      const p = { name: 'p', attrs: Object.create(null), children: run };
      if (clean(textOf(p))) out.push(p);
      run = [];
    };
    for (const n of nodes) {
      if (n.name && (BLOCK.has(n.name) || n.name === 'li')) {
        flush();
        out.push(n.name === 'li' ? { name: 'p', attrs: Object.create(null), children: n.children } : n);
      } else {
        run.push(n);
      }
    }
    flush();
    return out;
  }

  // Writes `el` as XHTML (br and hr self-closed) after `prefix`.
  function writeXhtml(w, el, prefix) {
    if (w.full) return;
    if (el.text !== undefined) { w.text(el.text); return; }
    if (INLINE_VOID.has(el.name)) { w.open(prefix + '<' + el.name + '/>', ''); return; }
    const attrs = Object.keys(el.attrs).map((k) => ' ' + k + '="' + escapeXml(el.attrs[k]) + '"').join('');
    const closeTag = '</' + el.name + '>';
    if (!w.open(prefix + '<' + el.name + attrs + '>', closeTag)) return;
    for (const c of el.children) {
      writeXhtml(w, c, '');
      if (w.full) break;
    }
    w.close(closeTag);
  }

  // Safe XHTML, one block per line, at most OUTPUT_CAP bytes.
  function sanitizeHtml(html) {
    const doc = parseMarkup(String(html || ''), true);
    const body = findAll(doc, (e) => e.name === 'body')[0] || doc;
    const nodes = [];
    for (const c of body.children) sanitizeNode(c, nodes);
    const w = new CappedWriter(OUTPUT_CAP);
    blockify(nodes).forEach((block, i) => writeXhtml(w, block, i ? '\n' : ''));
    return w.toString();
  }

  // --- readable article from a page ----------------------------------------
  // Text and link-text lengths of every element, in one post-order pass, so
  // scoring stays linear however paragraphs nest. Whitespace runs count once.
  function measure(doc) {
    const sizes = new Map();
    const visit = (el, inLink) => {
      let text = 0;
      let link = 0;
      for (const c of el.children) {
        if (c.text !== undefined) {
          const n = el.name === 'script' || el.name === 'style' ? 0 : clean(c.text).length;
          text += n;
          if (inLink) link += n;
        } else {
          const m = visit(c, inLink || c.name === 'a');
          text += m.text;
          link += m.link;
        }
      }
      const m = { text, link };
      sizes.set(el, m);
      return m;
    };
    visit(doc, false);
    return sizes;
  }
  // Readability-style: each paragraph credits its parent fully and its
  // grandparent by half, so the block that directly holds the text wins.
  function scoreBlocks(doc) {
    const sizes = measure(doc);
    const scores = new Map();
    const walk = (el, parent) => {
      for (const c of el.children) {
        if (!c.name) continue;
        if (c.name === 'p' || c.name === 'pre' || c.name === 'blockquote') {
          const { text, link } = sizes.get(c);
          if (text >= 25) {
            const value = text * (1 - Math.min(0.9, link / text));
            if (el !== doc) scores.set(el, (scores.get(el) || 0) + value);
            if (parent && parent !== doc) scores.set(parent, (scores.get(parent) || 0) + value / 2);
          }
        }
        walk(c, el);
      }
    };
    walk(doc, null);
    return scores;
  }

  // Returns { title, html } for the densest article block, or null.
  function extractArticle(pageHtml) {
    const doc = parseMarkup(String(pageHtml || ''), true);
    const og = findAll(doc, (e) => e.name === 'meta' && (e.attrs.property === 'og:title' || e.attrs.name === 'twitter:title'))[0];
    const titleEl = findAll(doc, (e) => e.name === 'title')[0];
    const title = utf8Cut(clean(og ? og.attrs.content : textOf(titleEl)), FIELD_MAX_BYTES);
    const prune = (el) => {
      el.children = el.children.filter((c) => !(c.name && DROP.has(c.name)) &&
        !(c.name && /(^|[\s_-])(comment|share|social|related|promo|advert|cookie|newsletter|sidebar|footer|menu)s?([\s_-]|$)/i
          .test((c.attrs.class || '') + ' ' + (c.attrs.id || ''))));
      for (const c of el.children) if (c.name) prune(c);
    };
    prune(doc);
    let best = null;
    for (const [el, raw] of scoreBlocks(doc)) {
      const bonus = el.name === 'article' || el.name === 'main' || el.attrs.role === 'main' ? 1.25 : 1;
      const score = raw * bonus;
      if (!best || score > best.score) best = { el, score };
    }
    if (!best || best.score < 200) return null;
    return { title, html: sanitizeHtml(serializeChildren(best.el, OUTPUT_CAP)) };
  }

  // --- names ----------------------------------------------------------------
  const RESERVED = /^(con|prn|aux|nul|com[1-9]|lpt[1-9])$/i;
  const encoder = new TextEncoder();

  function utf8Cut(s, maxBytes) {
    let bytes = 0;
    let out = '';
    for (const ch of s) {
      const b = encoder.encode(ch).length;
      if (bytes + b > maxBytes) break;
      bytes += b;
      out += ch;
    }
    return out;
  }

  // A FAT-safe single path component (FORMAT.md "Names").
  function safeName(name, maxBytes = FOLDER_MAX_BYTES) {
    let s = clean(String(name || '').replace(/[\\/:*?"<>|\u0000-\u001f\u007f]/g, ' '));
    s = utf8Cut(s, maxBytes).replace(/^[. ]+|[. ]+$/g, '');
    if (!s) s = 'Untitled';
    if (RESERVED.test(s.split('.')[0])) {
      s = '_' + s;
      if (utf8Len(s) > maxBytes) s = utf8Cut(s, maxBytes).replace(/[. ]+$/, '');
    }
    return s;
  }

  // The UTC calendar date of a feed date, else of now.
  function dateDay(date) {
    const t = parseDateMs(date);
    return (Number.isNaN(t) ? new Date() : new Date(t)).toISOString().slice(0, 10);
  }

  // "<yyyy-mm-dd> <title>.epub", " (2)" and on for a name in `taken`.
  function articleFileName(item, taken) {
    const base = dateDay(item.date || '') + ' ' + safeName(item.title || 'Untitled', TITLE_MAX_BYTES);
    const lower = new Set([...taken].map(fold));
    for (let k = 1; ; k++) {
      const name = base + (k === 1 ? '' : ' (' + k + ')') + '.epub';
      if (!lower.has(fold(name))) return name;
    }
  }

  // A name the plugin may delete: one path component ending in .epub.
  function isArticleFile(name) {
    return typeof name === 'string' && /\.epub$/i.test(name) && !/[\\/\u0000-\u001f\u007f]/.test(name) &&
      !name.includes('..') && !name.startsWith('.');
  }

  // A plain copy of an object's own members. Object.assign({}, o) would
  // drop a member named "__proto__" (it sets the prototype instead), and
  // unknown members must be written back unchanged, whatever their names.
  function ownCopy(o) {
    const out = {};
    for (const k of Object.keys(o || {})) {
      Object.defineProperty(out, k, { value: o[k], enumerable: true, writable: true, configurable: true });
    }
    return out;
  }

  // --- feed file -------------------------------------------------------------
  function emptyFeeds() { return { format: FORMAT, keep: DEFAULT_KEEP, feeds: [], ignored: [], unknown: {} }; }

  function normalizeUrl(u) {
    const s = clean(u);
    const m = /^(https?):\/\/([^/?#]+)(.*)$/i.exec(s);
    return m ? fold(m[1]) + '://' + fold(m[2]) + m[3] : s;
  }

  // The folder a new feed gets: its file-safe name, " (2)" and on when
  // another feed already has it; the name is cut so the whole folder name
  // stays within FOLDER_MAX_BYTES.
  function freeFolder(feeds, name, except) {
    const used = new Set(feeds.feeds.filter((f) => f !== except).map((f) => fold(f.folder || '')));
    for (let k = 1; ; k++) {
      const suffix = k === 1 ? '' : ' (' + k + ')';
      const folder = safeName(name, FOLDER_MAX_BYTES - suffix.length) + suffix;
      if (!used.has(fold(folder))) return folder;
    }
  }

  function parseFeedsFile(text) {
    text = String(text || '').replace(/^\ufeff/, '');  // as Response.text() does
    if (!clean(text)) return emptyFeeds();
    const data = JSON.parse(text);
    if (typeof data.format !== 'number' || data.format > FORMAT) {
      throw new FormatError('feeds.json format ' + data.format + ' is newer than this plugin understands');
    }
    const out = emptyFeeds();
    out.keep = KEEP_CHOICES.includes(data.keep) ? data.keep : DEFAULT_KEEP;
    out.unknown = data;  // fields this version doesn't know, written back unchanged
    for (const f of Array.isArray(data.feeds) ? data.feeds : []) {
      const valid = f && typeof f.url === 'string' && /^https?:\/\//i.test(clean(f.url));
      if (!valid || out.feeds.length >= MAX_FEEDS) { out.ignored.push(f); continue; }
      out.feeds.push({
        name: clean(f.name) || clean(f.url),
        url: clean(f.url),
        user: typeof f.user === 'string' ? f.user : '',
        password: typeof f.password === 'string' ? f.password : '',
        fullText: !!f.fullText,
        folder: typeof f.folder === 'string' && f.folder === safeName(f.folder) ? f.folder : '',
        extra: f,
      });
    }
    // Feeds without a folder (or with one another feed took) get one now.
    for (const f of out.feeds) {
      if (!f.folder || out.feeds.some((g) => g !== f && g.folder && fold(g.folder) === fold(f.folder) &&
        out.feeds.indexOf(g) < out.feeds.indexOf(f))) {
        f.folder = '';
        f.folder = freeFolder(out, f.name, f);
      }
    }
    return out;
  }

  function serializeFeedsFile(feeds) {
    const base = ownCopy(feeds.unknown);
    base.format = FORMAT;
    base.keep = feeds.keep;
    base.feeds = feeds.feeds.map((f) => Object.assign(ownCopy(f.extra), {
      name: f.name, url: f.url, user: f.user || '', password: f.password || '', fullText: !!f.fullText,
      folder: f.folder,
    })).concat(feeds.ignored || []);
    return JSON.stringify(base, null, 2) + '\n';
  }

  // Adds a feed unless its URL is already there; returns true if added.
  function addFeed(feeds, feed) {
    if (feeds.feeds.length >= MAX_FEEDS) return false;
    const url = clean(feed.url);
    if (!/^https?:\/\//i.test(url)) return false;
    if (feeds.feeds.some((f) => normalizeUrl(f.url) === normalizeUrl(url))) return false;
    const name = clean(feed.name) || url;
    feeds.feeds.push({ name, url, user: feed.user || '', password: feed.password || '', fullText: !!feed.fullText,
      folder: freeFolder(feeds, name) });
    return true;
  }

  // The feeds of an OPML file: [{name, url}].
  function parseOpml(text) {
    const doc = parseMarkup(String(text || '').replace(/^\ufeff/, ''), false);
    return findAll(doc, (e) => local(e.name) === 'outline' && clean(e.attrs.xmlurl))
      .map((o) => ({ name: clean(o.attrs.text || o.attrs.title) || clean(o.attrs.xmlurl), url: clean(o.attrs.xmlurl) }));
  }

  // --- requests -----------------------------------------------------------------
  function origin(u) { try { return new URL(u).origin; } catch (e) { return ''; } }
  function utf8B64(text) {
    const bytes = encoder.encode(text);
    let bin = '';
    for (let i = 0; i < bytes.length; i += 0x8000) bin += String.fromCharCode.apply(null, bytes.subarray(i, i + 0x8000));
    return btoa(bin);
  }
  // Headers for a request to `url` for `feed`: its login only on the feed's
  // own origin (scheme, host and port), never to article links elsewhere.
  function requestHeaders(feed, url) {
    if (!feed.user || !origin(url) || origin(url) !== origin(feed.url)) return {};
    return { Authorization: 'Basic ' + utf8B64(feed.user + ':' + (feed.password || '')) };
  }
  // A redirect the relay loop may follow: never from https to http.
  function redirectAllowed(from, to) {
    try { return !(new URL(from).protocol === 'https:' && new URL(to).protocol !== 'https:'); } catch (e) { return false; }
  }

  // --- per-feed index ---------------------------------------------------------
  // Items are a null-prototype map, so a GUID like "__proto__" is just a key.
  function emptyIndex(feedUrl) { return { format: FORMAT, feed: feedUrl, items: Object.create(null) }; }

  function parseIndex(text, feedUrl) {
    text = String(text || '').replace(/^\ufeff/, '');  // as Response.text() does
    if (!clean(text)) return emptyIndex(feedUrl);
    const data = JSON.parse(text);
    if (typeof data.format !== 'number' || data.format > FORMAT) {
      throw new FormatError('index format ' + data.format + ' is newer than this plugin understands');
    }
    if (data.feed && normalizeUrl(data.feed) !== normalizeUrl(feedUrl)) {
      throw new Error('its folder holds another feed\'s articles (' + data.feed + ')');
    }
    // Entries that aren't objects are dropped (written back without them).
    const items = Object.create(null);
    if (data.items && typeof data.items === 'object' && !Array.isArray(data.items)) {
      for (const k of Object.keys(data.items)) {
        const v = data.items[k];
        if (v && typeof v === 'object' && !Array.isArray(v)) items[k] = v;
      }
    }
    data.items = items;
    if (!data.feed) data.feed = feedUrl;
    return data;
  }

  // Newest first; equal dates by key, in code unit order.
  // Code unit order, not localeCompare, so every browser and the app agree.
  const cmp = (x, y) => (x < y ? -1 : x > y ? 1 : 0);
  const byDateDesc = (a, b) => cmp(String(b.date || ''), String(a.date || '')) || cmp(a.key, b.key);

  // Items of a parsed feed not yet in the index, newest first.
  function newItems(index, items) {
    const seen = new Set();
    return items.filter((it) => {
      const key = itemKey(it);
      if (index.items[key] || seen.has(key)) return false;
      seen.add(key);
      return true;
    }).map((it) => Object.assign({ key: itemKey(it) }, it)).sort(byDateDesc);
  }

  function recordItem(index, item, file, now) {
    index.items[itemKey(item)] = { file, title: item.title || '', date: item.date || now, link: item.link || '',
      read: false, kept: false, added: now };
  }
  // An item past "keep" in a refresh: noted so it isn't fetched later just
  // to be removed.
  function recordSkipped(index, item, now) {
    index.items[itemKey(item)] = { title: item.title || '', date: item.date || now, link: item.link || '',
      read: false, kept: false, added: now, removed: true };
  }

  // Applies "keep the newest N" (0: all): returns the files to delete and
  // marks their entries removed. Kept articles are never removed and don't
  // count. Only plain article names are returned for deletion.
  function applyKeeping(index, keep) {
    if (!keep) return [];
    const entries = Object.keys(index.items).map((key) => Object.assign(ownCopy(index.items[key]), { key }))
      .filter((v) => v.file && !v.kept).sort(byDateDesc);
    const gone = entries.slice(keep);
    for (const v of gone) {
      const entry = Object.assign(ownCopy(index.items[v.key]), { removed: true, kept: false });
      delete entry.file;
      index.items[v.key] = entry;
    }
    // A file another entry still names stays (case-folded, as FAT compares).
    const named = new Set(Object.keys(index.items).map((key) => index.items[key].file)
      .filter((f) => typeof f === 'string').map(fold));
    const remove = [];
    for (const v of gone) {
      if (!isArticleFile(v.file) || named.has(fold(v.file))) continue;
      named.add(fold(v.file));  // once
      remove.push(v.file);
    }
    return remove;
  }

  // Makes room for `needed` new entries within MAX_INDEX_ENTRIES by dropping
  // the oldest removed entries; returns how many fit (may be fewer).
  function makeRoom(index, needed) {
    const keys = Object.keys(index.items);
    let room = MAX_INDEX_ENTRIES - keys.length;
    if (room >= needed) return needed;
    const removed = keys.map((key) => Object.assign(ownCopy(index.items[key]), { key }))
      .filter((v) => v.removed).sort(byDateDesc);
    while (room < needed && removed.length) {
      delete index.items[removed.pop().key];
      room++;
    }
    return Math.max(room, 0);
  }

  // Names a new article must not take: those in the folder and every file
  // the index names, so keeping never deletes a file two entries share.
  function takenNames(index, listed) {
    const out = listed.slice();
    for (const key of Object.keys(index.items)) {
      if (typeof index.items[key].file === 'string') out.push(index.items[key].file);
    }
    return out;
  }

  // Drops removed entries the feed no longer carries, and the oldest removed
  // ones past MAX_REMOVED_ENTRIES, so the index stays bounded.
  function pruneIndex(index, items) {
    const live = new Set(items.map(itemKey));
    const removed = [];
    for (const key of Object.keys(index.items)) {
      const v = index.items[key];
      if (!v.removed) continue;
      if (!live.has(key)) delete index.items[key];
      else removed.push(Object.assign(ownCopy(v), { key }));
    }
    removed.sort(byDateDesc);
    for (const v of removed.slice(MAX_REMOVED_ENTRIES)) delete index.items[v.key];
  }

  // Titles of the articles on the card, newest first.
  function latestTitles(index) {
    return Object.keys(index.items).map((key) => Object.assign(ownCopy(index.items[key]), { key }))
      .filter((v) => v.file).sort(byDateDesc).map((v) => v.title);
  }

  // --- EPUB -------------------------------------------------------------------
  // The files of an article EPUB in order: mimetype first, stored (the zip
  // writer must store it uncompressed).
  // Text fields are cut to FIELD_MAX_BYTES and the fallback text to
  // FALLBACK_MAX_BYTES; `bodyXhtml` is sanitizeHtml() output, already capped.
  function buildEpubFiles(article) {
    const cut = (v) => utf8Cut(String(v || ''), FIELD_MAX_BYTES);
    const title = cut(article.title) || 'Untitled';
    const feedName = cut(article.feedName);
    const author = cut(article.author);
    const id = 'news:' + cut(article.key);
    const date = cut(article.date) || new Date().toISOString();
    const source = [escapeXml(feedName), escapeXml(author), escapeXml(dateDay(date))].filter(Boolean).join(' \u00b7 ');
    const link = /^https?:\/\//i.test(article.link || '') ? cut(article.link) : '';
    const fallback = utf8Cut(String(article.fallbackText || ''), FALLBACK_MAX_BYTES);
    const body = hasText(article.bodyXhtml) ? article.bodyXhtml : '<p>' + escapeXml(fallback || 'No text.') + '</p>';
    const chapter =
      '<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n' +
      '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">\n<head><title>' +
      escapeXml(title) + '</title></head>\n<body>\n<h1>' + escapeXml(title) + '</h1>\n<p><small>' + source +
      (link ? '<br/><a href="' + escapeXml(link) + '">' + escapeXml(link) + '</a>' : '') + '</small></p>\n' +
      body + '\n</body>\n</html>\n';
    const opf =
      '<?xml version="1.0" encoding="utf-8"?>\n' +
      '<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="uid">\n' +
      '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">\n' +
      '<dc:identifier id="uid">' + escapeXml(id) + '</dc:identifier>\n' +
      '<dc:title>' + escapeXml(title) + '</dc:title>\n' +
      '<dc:creator>' + escapeXml(author || feedName) + '</dc:creator>\n' +
      '<dc:publisher>' + escapeXml(feedName) + '</dc:publisher>\n' +
      '<dc:date>' + escapeXml(date) + '</dc:date>\n' +
      (link ? '<dc:source>' + escapeXml(link) + '</dc:source>\n' : '') +
      '<dc:language>' + escapeXml(cut(article.language) || 'en') + '</dc:language>\n' +
      '<meta property="dcterms:modified">' + new Date(parseDateMs(date) || Date.now()).toISOString().replace(/\.\d+Z$/, 'Z') + '</meta>\n' +
      '</metadata>\n<manifest>\n' +
      '<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>\n' +
      '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>\n' +
      '<item id="article" href="article.xhtml" media-type="application/xhtml+xml"/>\n' +
      '</manifest>\n<spine toc="ncx">\n<itemref idref="article"/>\n</spine>\n</package>\n';
    const nav =
      '<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n' +
      '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">\n<head><title>' +
      escapeXml(title) + '</title></head>\n<body>\n<nav epub:type="toc"><ol><li><a href="article.xhtml">' +
      escapeXml(title) + '</a></li></ol></nav>\n</body>\n</html>\n';
    const ncx =
      '<?xml version="1.0" encoding="utf-8"?>\n' +
      '<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">\n<head><meta name="dtb:uid" content="' +
      escapeXml(id) + '"/></head>\n<docTitle><text>' + escapeXml(title) + '</text></docTitle>\n' +
      '<navMap><navPoint id="p1" playOrder="1"><navLabel><text>' + escapeXml(title) +
      '</text></navLabel><content src="article.xhtml"/></navPoint></navMap>\n</ncx>\n';
    const container =
      '<?xml version="1.0" encoding="utf-8"?>\n' +
      '<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">\n' +
      '<rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles>\n' +
      '</container>\n';
    return [
      { path: 'mimetype', data: 'application/epub+zip', store: true },
      { path: 'META-INF/container.xml', data: container },
      { path: 'OEBPS/content.opf', data: opf },
      { path: 'OEBPS/nav.xhtml', data: nav },
      { path: 'OEBPS/toc.ncx', data: ncx },
      { path: 'OEBPS/article.xhtml', data: chapter },
    ];
  }

  // Article body XHTML for an item: its full content, else the summary.
  function itemBody(item) {
    return sanitizeHtml(item.contentHtml || item.summaryHtml || '');
  }
  // True when the item carries only a summary (no full content).
  function summaryOnly(item) {
    return !hasText(item.contentHtml);
  }

  // --- on-device status page (README.md, shown under Home > Plugins) --------
  function statusReadme(feeds, lastRun, latestByFeed) {
    const lines = ['# News', '', 'Articles are in the Library, folder /News, one folder per feed.',
      'Refresh and feed editing: open the device\'s web page (File transfer), then Plugins > News.', ''];
    if (lastRun) lines.push('Last refresh: ' + lastRun, '');
    if (!feeds.feeds.length) lines.push('No feeds yet. Add them on the web page.');
    for (const f of feeds.feeds) {
      lines.push('## ' + f.name);
      const latest = (latestByFeed && latestByFeed[f.url]) || [];
      if (!latest.length) lines.push('(no articles yet)');
      for (const t of latest.slice(0, 10)) lines.push('- ' + t);
      lines.push('');
    }
    let out = lines.join('\n');
    if (encoder.encode(out).length > 15 * 1024) out = utf8Cut(out, 15 * 1024) + '\n...';
    return out;
  }

  return {
    FORMAT, MAX_FEEDS, KEEP_CHOICES, DEFAULT_KEEP, FEED_CAP, PAGE_CAP, INDEX_NAME, MAX_DEPTH, MAX_REMOVED_ENTRIES,
    MAX_INDEX_ENTRIES, makeRoom, takenNames,
    MAX_NODES, MAX_ELEMENTS, MAX_ATTRS, MAX_ELEMENT_ATTRS, MAX_ITEMS, FIELD_MAX_BYTES, ITEMS_HTML_CAP, OUTPUT_CAP,
    FALLBACK_MAX_BYTES, parseDateMs, resolveUrl, serializeChildren, utf8Len,
    FormatError, clean, fold, parseMarkup, decodeEntities, declaredCharset, decodeBytes, isUtf8, isoDate, parseFeed,
    itemKey, sanitizeHtml, extractArticle, hasText, safeName, utf8Cut, articleFileName, isArticleFile, dateDay,
    emptyFeeds, normalizeUrl, freeFolder, parseFeedsFile, serializeFeedsFile, addFeed, parseOpml, origin, utf8B64,
    requestHeaders, redirectAllowed, emptyIndex, parseIndex, newItems, recordItem, recordSkipped, applyKeeping,
    pruneIndex, latestTitles, buildEpubFiles, itemBody, summaryOnly, statusReadme, escapeXml,
  };
});
