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
    const re = /([^\s=/]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g;
    let m;
    while ((m = re.exec(s))) {
      const v = m[2] !== undefined ? m[2] : m[3] !== undefined ? m[3] : m[4] !== undefined ? m[4] : '';
      attrs[m[1].toLowerCase()] = decodeEntities(v);
    }
    return attrs;
  }

  function parseMarkup(src, html) {
    const doc = { name: '#doc', attrs: Object.create(null), children: [] };
    const stack = [doc];
    const top = () => stack[stack.length - 1];
    const addText = (t) => { if (t) top().children.push({ text: t }); };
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
        const name = src.slice(lt + 2, end < 0 ? n : end).trim().toLowerCase();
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
        const name = m[1].toLowerCase();
        const selfClose = body.endsWith('/');
        const el = { name, attrs: parseAttrs(body.slice(m[1].length, selfClose ? -1 : undefined)), children: [] };
        // HTML's implied ends: a block closes an open <p>, an <li> the last <li>.
        if (html && AUTO_CLOSE_P.has(name) && top().name === 'p') stack.pop();
        if (html && name === 'li' && top().name === 'li') stack.pop();
        top().children.push(el);
        if (selfClose || (html && VOID.has(name))) continue;
        if (html && RAW.has(name)) {
          // Case-insensitive search from here only: linear over the input.
          const re = new RegExp('</' + name, 'gi');
          re.lastIndex = i;
          const found = re.exec(src);
          const close = found ? found.index : -1;
          const raw = src.slice(i, close < 0 ? n : close);
          if (raw) el.children.push({ text: name === 'title' || name === 'textarea' ? decodeEntities(raw) : raw });
          const gt = close < 0 ? -1 : src.indexOf('>', close);
          i = gt < 0 ? n : gt + 1;
          continue;
        }
        if (stack.length <= MAX_DEPTH) stack.push(el);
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
  function serialize(el) {
    if (el.text !== undefined) return escapeXml(el.text);
    const inner = el.children.map(serialize).join('');
    if (el.name === '#doc') return inner;
    const attrs = Object.keys(el.attrs).map((k) => ' ' + k + '="' + escapeXml(el.attrs[k]) + '"').join('');
    return '<' + el.name + attrs + '>' + inner + '</' + el.name + '>';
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
  const isUtf8 = (label) => !label || label === 'utf-8' || label === 'utf8';

  // Bytes to text by their declared charset (UTF-8 when none or unknown).
  function decodeBytes(bytes, contentType) {
    const head = new TextDecoder('latin1').decode(bytes.subarray(0, 2048));
    const label = declaredCharset(head, contentType);
    if (!isUtf8(label)) {
      try { return new TextDecoder(label).decode(bytes); } catch (e) { /* unknown label: UTF-8 */ }
    }
    return new TextDecoder('utf-8').decode(bytes);
  }

  // --- feeds ---------------------------------------------------------------
  // ISO 8601 UTC, or '' when unreadable. A date without a zone is UTC.
  function isoDate(s) {
    let v = clean(s);
    if (!v) return '';
    if (/^\d{4}-\d{2}-\d{2}T[\d:.]+$/.test(v)) v += 'Z';
    else if (/^[A-Za-z]{3},? /.test(v) || /^\d{1,2} [A-Za-z]{3} \d{4}/.test(v)) {
      if (!/([+-]\d{4}|\b(GMT|UTC|UT|Z|[ECMP][SD]T))$/i.test(v)) v += ' GMT';
    }
    const t = Date.parse(v);
    return Number.isFinite(t) ? new Date(t).toISOString() : '';
  }

  function resolveUrl(href, base) {
    const h = clean(href);
    if (!h) return '';
    try { return new URL(h, base || undefined).href; } catch (e) { return h; }
  }

  // Parses RSS 2.0, RSS 1.0 (RDF) or Atom. Links resolve against `baseUrl`
  // (the feed's address). Throws on anything else.
  function parseFeed(xml, baseUrl) {
    const doc = parseMarkup(String(xml).replace(/^\ufeff/, ''), false);
    const rootEl = doc.children.find((c) => c.name);
    if (!rootEl) throw new Error('not a feed');
    const rootName = local(rootEl.name);
    if (rootName === 'feed') {
      const items = children(rootEl, 'entry').map((e) => {
        const links = children(e, 'link');
        const alt = links.find((l) => !l.attrs.rel || l.attrs.rel === 'alternate') || links[0];
        const content = child(e, 'content');
        const summary = child(e, 'summary');
        // Atom's default type is text, so markup in it is shown, not used.
        const html = (el) => !el ? '' : (el.attrs.type === 'xhtml' ? el.children.map(serialize).join('') :
          el.attrs.type === 'html' || /^text\/html/i.test(el.attrs.type || '') ? textOf(el) : escapeXml(textOf(el)));
        const titleEl = child(e, 'title');
        const title = titleEl && titleEl.attrs.type === 'html' ? textOf(parseMarkup(textOf(titleEl), true)) : textOf(titleEl);
        const author = child(e, 'author');
        return {
          guid: clean(textOf(child(e, 'id'))),
          link: alt ? resolveUrl(alt.attrs.href, baseUrl) : '',
          title: clean(title),
          author: author ? clean(textOf(child(author, 'name'))) : '',
          date: isoDate(textOf(child(e, 'published')) || textOf(child(e, 'updated'))),
          summaryHtml: html(summary),
          contentHtml: html(content),
        };
      });
      return { type: 'atom', title: clean(textOf(child(rootEl, 'title'))), language: clean(rootEl.attrs['xml:lang']), items };
    }
    if (rootName !== 'rss' && rootName !== 'rdf') throw new Error('not a feed');
    const channel = child(rootEl, 'channel') || rootEl;
    const itemEls = children(channel, 'item').concat(rootName === 'rdf' ? children(rootEl, 'item') : []);
    const items = itemEls.map((e) => {
      const guidEl = child(e, 'guid');
      const guidText = clean(textOf(guidEl));
      const linkText = clean(textOf(child(e, 'link')));
      const link = linkText ? resolveUrl(linkText, baseUrl) :
        (guidEl && guidEl.attrs.ispermalink !== 'false' && /^https?:\/\//i.test(guidText) ? guidText : '');
      const encoded = e.children.find((c) => c.name === 'content:encoded');
      return {
        guid: guidText || clean(e.attrs['rdf:about']),
        link,
        title: clean(textOf(child(e, 'title'))),
        author: clean(textOf(child(e, 'creator')) || textOf(child(e, 'author'))),
        date: isoDate(textOf(child(e, 'pubdate')) || textOf(child(e, 'date'))),
        summaryHtml: textOf(child(e, 'description')),
        contentHtml: encoded ? textOf(encoded) : '',
      };
    });
    return { type: rootName === 'rss' ? 'rss' : 'rdf', title: clean(textOf(child(channel, 'title'))),
      language: clean(textOf(child(channel, 'language'))), items };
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

  function serializeXhtml(el) {
    if (el.text !== undefined) return escapeXml(el.text);
    if (INLINE_VOID.has(el.name)) return '<' + el.name + '/>';
    const attrs = Object.keys(el.attrs).map((k) => ' ' + k + '="' + escapeXml(el.attrs[k]) + '"').join('');
    return '<' + el.name + attrs + '>' + el.children.map(serializeXhtml).join('') + '</' + el.name + '>';
  }

  function sanitizeHtml(html) {
    const doc = parseMarkup(String(html || ''), true);
    const body = findAll(doc, (e) => e.name === 'body')[0] || doc;
    const nodes = [];
    for (const c of body.children) sanitizeNode(c, nodes);
    return blockify(nodes).map(serializeXhtml).join('\n');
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
    const title = clean(og ? og.attrs.content : textOf(titleEl));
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
    return { title, html: sanitizeHtml(best.el.children.map(serialize).join('')) };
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
    if (RESERVED.test(s.split('.')[0])) s = '_' + s;
    return s;
  }

  function dateDay(iso) {
    const t = Date.parse(iso);
    return (Number.isFinite(t) ? new Date(t) : new Date()).toISOString().slice(0, 10);
  }

  // "<yyyy-mm-dd> <title>.epub", " (2)" and on for a name in `taken`.
  function articleFileName(item, taken) {
    const base = dateDay(item.date) + ' ' + safeName(item.title || 'Untitled', TITLE_MAX_BYTES);
    const lower = new Set([...taken].map(fold));
    for (let k = 1; ; k++) {
      const name = base + (k === 1 ? '' : ' (' + k + ')') + '.epub';
      if (!lower.has(fold(name))) return name;
    }
  }

  // A name the plugin may delete: one path component ending in .epub.
  function isArticleFile(name) {
    return typeof name === 'string' && /\.epub$/i.test(name) && !/[\\/]/.test(name) && !name.includes('..') &&
      !name.startsWith('.');
  }

  // --- feed file -------------------------------------------------------------
  function emptyFeeds() { return { format: FORMAT, keep: DEFAULT_KEEP, feeds: [], ignored: [], unknown: {} }; }

  function normalizeUrl(u) {
    const s = clean(u);
    const m = /^(https?):\/\/([^/?#]+)(.*)$/i.exec(s);
    return m ? fold(m[1]) + '://' + fold(m[2]) + m[3] : s;
  }

  // The folder a new feed gets: its file-safe name, " (2)" and on when
  // another feed already has it.
  function freeFolder(feeds, name, except) {
    const used = new Set(feeds.feeds.filter((f) => f !== except).map((f) => fold(f.folder || '')));
    const base = safeName(name, FOLDER_MAX_BYTES - 4);
    for (let k = 1; ; k++) {
      const folder = base + (k === 1 ? '' : ' (' + k + ')');
      if (!used.has(fold(folder))) return folder;
    }
  }

  function parseFeedsFile(text) {
    if (!text || !String(text).trim()) return emptyFeeds();
    const data = JSON.parse(text);
    if (typeof data.format !== 'number' || data.format > FORMAT) {
      throw new FormatError('feeds.json format ' + data.format + ' is newer than this plugin understands');
    }
    const out = emptyFeeds();
    out.keep = KEEP_CHOICES.includes(data.keep) ? data.keep : DEFAULT_KEEP;
    out.unknown = data;  // fields this version doesn't know, written back unchanged
    for (const f of Array.isArray(data.feeds) ? data.feeds : []) {
      const valid = f && typeof f.url === 'string' && /^https?:\/\//i.test(f.url.trim());
      if (!valid || out.feeds.length >= MAX_FEEDS) { out.ignored.push(f); continue; }
      out.feeds.push({
        name: String(f.name || '').trim() || f.url.trim(),
        url: f.url.trim(),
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
    const base = Object.assign({}, feeds.unknown || {});
    base.format = FORMAT;
    base.keep = feeds.keep;
    base.feeds = feeds.feeds.map((f) => Object.assign({}, f.extra || {}, {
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
    const name = String(feed.name || '').trim() || url;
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
    if (!text || !String(text).trim()) return emptyIndex(feedUrl);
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
  const byDateDesc = (a, b) => (b.date || '').localeCompare(a.date || '') || (a.key < b.key ? -1 : a.key > b.key ? 1 : 0);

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
    const entries = Object.keys(index.items).map((key) => Object.assign({ key }, index.items[key]))
      .filter((v) => v.file && !v.kept).sort(byDateDesc);
    const remove = [];
    for (const v of entries.slice(keep)) {
      const entry = Object.assign({}, index.items[v.key], { removed: true, kept: false });
      delete entry.file;
      index.items[v.key] = entry;
      if (isArticleFile(v.file)) remove.push(v.file);
    }
    return remove;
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
      else removed.push(Object.assign({ key }, v));
    }
    removed.sort(byDateDesc);
    for (const v of removed.slice(MAX_REMOVED_ENTRIES)) delete index.items[v.key];
  }

  // Titles of the articles on the card, newest first.
  function latestTitles(index) {
    return Object.keys(index.items).map((key) => Object.assign({ key }, index.items[key]))
      .filter((v) => v.file).sort(byDateDesc).map((v) => v.title);
  }

  // --- EPUB -------------------------------------------------------------------
  // The files of an article EPUB in order: mimetype first, stored (the zip
  // writer must store it uncompressed).
  function buildEpubFiles(article) {
    const title = article.title || 'Untitled';
    const id = 'news:' + article.key;
    const date = article.date || new Date().toISOString();
    const source = [escapeXml(article.feedName), article.author ? escapeXml(article.author) : '',
      escapeXml(dateDay(date))].filter(Boolean).join(' \u00b7 ');
    const link = /^https?:\/\//i.test(article.link || '') ? article.link : '';
    const body = hasText(article.bodyXhtml) ? article.bodyXhtml :
      '<p>' + escapeXml(article.fallbackText || 'No text.') + '</p>';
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
      '<dc:creator>' + escapeXml(article.author || article.feedName) + '</dc:creator>\n' +
      '<dc:publisher>' + escapeXml(article.feedName) + '</dc:publisher>\n' +
      '<dc:date>' + escapeXml(date) + '</dc:date>\n' +
      (link ? '<dc:source>' + escapeXml(link) + '</dc:source>\n' : '') +
      '<dc:language>' + escapeXml(article.language || 'en') + '</dc:language>\n' +
      '<meta property="dcterms:modified">' + new Date(Date.parse(date) || Date.now()).toISOString().replace(/\.\d+Z$/, 'Z') + '</meta>\n' +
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
    FormatError, clean, fold, parseMarkup, decodeEntities, declaredCharset, decodeBytes, isUtf8, isoDate, parseFeed,
    itemKey, sanitizeHtml, extractArticle, hasText, safeName, utf8Cut, articleFileName, isArticleFile, dateDay,
    emptyFeeds, normalizeUrl, freeFolder, parseFeedsFile, serializeFeedsFile, addFeed, parseOpml, origin, utf8B64,
    requestHeaders, redirectAllowed, emptyIndex, parseIndex, newItems, recordItem, recordSkipped, applyKeeping,
    pruneIndex, latestTitles, buildEpubFiles, itemBody, summaryOnly, statusReadme, escapeXml,
  };
});
