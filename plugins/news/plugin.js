// News: feeds edited here, Refresh fetches them through the device and saves
// each new article as an EPUB in /News/<feed folder>/ (plugins/news/FORMAT.md).
// Works on any CrossPoint firmware with plugins; the CrossPDA News app reads
// and writes the same files.
CrossPoint.registerPlugin(async (container, api) => {
  const DIR = String(api.dir || '/plugins/news').replace(/\/+$/, '');
  const FEEDS_PATH = DIR + '/feeds.json';
  const LOCK_FILE = 'refresh.lock';
  const STATUS_FILE = 'status.json';
  const NEWS_ROOT = '/News';
  const REQUEST_MS = 45000;
  // Well under the job queue's 10-minute lease and the lock's staleness, so a
  // queued refresh is never run twice: every request is also cut to the time left.
  const RUN_MS = 8 * 60 * 1000;
  const LOCK_STALE_MS = 10 * 60 * 1000;
  // The relay holds a body in device memory (64 KB cap): feeds seen larger
  // than this go to /api/fetch, which streams to the SD card.
  const LARGE_BODY = 20 * 1024;
  const LARGE_KEY = 'news.largeFeeds';
  const LARGE_MAX = 64;

  // news-core.js is loaded next to this script; registerPlugin had to be called synchronously.
  if (typeof NewsCore === 'undefined') {
    await new Promise((resolve, reject) => {
      const s = document.createElement('script');
      s.src = api.pluginFile('news-core.js');
      s.onload = resolve;
      s.onerror = () => reject(new Error('news-core.js did not load'));
      document.body.appendChild(s);
    });
  }
  const core = NewsCore;

  // --- small helpers ---------------------------------------------------------
  const el = (tag, attrs, ...kids) => {
    const e = document.createElement(tag);
    for (const [k, v] of Object.entries(attrs || {})) {
      if (k === 'on') for (const [ev, fn] of Object.entries(v)) e.addEventListener(ev, fn);
      else if (k === 'text') e.textContent = v;
      else if (v !== false && v != null) e.setAttribute(k, v === true ? '' : v);
    }
    for (const k of kids) if (k != null) e.append(k);
    return e;
  };
  // The run's deadline (none outside a refresh); every request is cut to it.
  let runDeadline = Infinity;
  const withTimeout = (p, own, what) => {
    const ms = Math.min(own, runDeadline - Date.now());
    if (ms <= 0) return Promise.reject(new Error('time limit'));
    let timer;
    return Promise.race([p, new Promise((_, rej) => { timer = setTimeout(() => rej(new Error(what + ' timed out')), ms); })])
      .finally(() => clearTimeout(timer));
  };

  async function readBytes(url) {
    const r = await fetch(url, { cache: 'no-store' });
    if (r.status === 404) return null;
    if (!r.ok) throw new Error(url + ' ' + r.status);
    return new Uint8Array(await r.arrayBuffer());
  }
  async function readText(url) {
    const b = await readBytes(url);
    return b == null ? null : new TextDecoder('utf-8').decode(b);
  }
  const readSd = (path) => readText('/download?path=' + encodeURIComponent(path));
  const writeSmall = (path, text) => api.writeFile(path, core.utf8B64(text));
  async function postForm(path, fields) {
    const r = await fetch(path, { method: 'POST', body: new URLSearchParams(fields) });
    return { ok: r.ok, status: r.status, text: await r.text() };
  }
  const deletePaths = (paths) => paths.length ? postForm('/delete', { paths: JSON.stringify(paths) }) : null;
  async function listDir(path) {
    const r = await fetch('/api/files?path=' + encodeURIComponent(path), { cache: 'no-store' });
    if (!r.ok) return [];
    const list = await r.json();
    return Array.isArray(list) ? list : [];
  }
  // /api/files answers [] for a missing folder too, so always ask /mkdir and
  // accept "Folder already exists".
  async function ensureDir(parent, name) {
    const path = (parent === '/' ? '' : parent) + '/' + name;
    const r = await postForm('/mkdir', { name, path: parent });
    if (!r.ok && !/already exists/i.test(r.text)) throw new Error('cannot create ' + path + ' (' + r.status + ')');
    return path;
  }
  // /upload has no size cap (plugin-fs stops at 256 KB). With overwrite it
  // writes <name>.part and removes the original before renaming, so a failure
  // in between can leave only the .part (readIndex looks there).
  async function uploadFile(dir, name, blob, overwrite) {
    const form = new FormData();
    form.append('file', blob, name);
    const r = await fetch('/upload?path=' + encodeURIComponent(dir) + (overwrite ? '&overwrite=1' : ''),
      { method: 'POST', body: form });
    if (!r.ok) throw new Error('upload ' + name + ': ' + r.status + ' ' + (await r.text()).slice(0, 120));
  }
  async function readIndex(dir, feedUrl) {
    let text = await readSd(dir + '/' + core.INDEX_NAME);
    if (text == null) text = await readSd(dir + '/' + core.INDEX_NAME + '.part');
    return core.parseIndex(text, feedUrl);
  }
  const writeIndex = (dir, index) =>
    uploadFile(dir, core.INDEX_NAME, new Blob([JSON.stringify(index)], { type: 'application/json' }), true);
  async function ensureJszip() {
    if (typeof JSZip !== 'undefined') return;
    await new Promise((resolve, reject) => {
      const s = document.createElement('script');
      s.src = '/js/jszip.min.js';
      s.onload = resolve;
      s.onerror = () => reject(new Error('JSZip did not load'));
      document.head.appendChild(s);
    });
  }

  // Feeds known to be too large for the relay; a bounded list.
  const largeFeeds = () => { try { return JSON.parse(localStorage.getItem(LARGE_KEY) || '[]'); } catch (e) { return []; } };
  function markLarge(url, large) {
    const list = largeFeeds().filter((u) => u !== url);
    if (large) list.push(url);
    localStorage.setItem(LARGE_KEY, JSON.stringify(list.slice(-LARGE_MAX)));
  }

  // Streams `url` to a temp file of its own in the plugin folder (a timed-out
  // call can't write into the next one's), at most `cap` bytes, then reads
  // and removes it. Returns the bytes.
  let tempCount = 0;
  async function sdGet(feed, url, cap) {
    const name = 'fetch-' + Date.now().toString(36) + '-' + (tempCount++) + '.tmp';
    const dest = DIR + '/' + name;
    try {
      const r = await withTimeout(fetch('/api/fetch', { method: 'POST', headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ plugin: api.name, url, dest, headers: core.requestHeaders(feed, url), offset: 0,
          maxBytes: cap + 1 }) }), REQUEST_MS * 2, 'download');
      const result = await r.json().catch(() => ({}));
      if (result.complete === false && !result.error) throw new Error('too large');
      if (!r.ok || result.error) throw new Error(result.error || 'HTTP ' + r.status);
      if (result.status && result.status !== 200) throw new Error('HTTP ' + result.status);
      if (result.bytes > cap) throw new Error('too large');
      const bytes = await readBytes(api.pluginFile(name));
      if (bytes == null) throw new Error('download missing');
      return bytes;
    } finally {
      deletePaths([dest, dest + '.part']);
    }
  }

  // A feed through the device: the relay for small ones (following up to 5
  // redirects, which it doesn't, never from https to http), else sdGet,
  // whose /api/fetch follows redirects itself (https to http included; the
  // login still goes only to the feed's origin).
  // A feed declaring another charset than UTF-8 is fetched as bytes.
  async function getFeed(feed) {
    const url = feed.url;
    if (!largeFeeds().includes(url)) {
      let target = url;
      for (let hop = 0; hop < 6; hop++) {
        let res;
        try {
          res = await withTimeout(api.relay('GET', target, core.requestHeaders(feed, target), ''), REQUEST_MS, 'request');
        } catch (e) {
          if (e && e.status === 502) break;  // too large or failed: try streaming once
          throw e;
        }
        if (res.status >= 300 && res.status < 400) {
          const loc = (res.headers.find(([k]) => k.toLowerCase() === 'location') || [])[1];
          if (!loc) throw new Error('redirect without location');
          const next = new URL(loc, target).href;
          if (!core.redirectAllowed(target, next)) throw new Error('redirect from https to http refused');
          target = next;
          continue;
        }
        if (res.status !== 200) throw new Error('HTTP ' + res.status);
        const type = (res.headers.find(([k]) => k.toLowerCase() === 'content-type') || [])[1] || '';
        if (!core.isUtf8(core.declaredCharset(res.body, type))) break;  // decode from bytes instead
        if (res.body.length > core.FEED_CAP) throw new Error('too large');
        markLarge(url, res.body.length > LARGE_BODY);
        return res.body;
      }
    }
    const bytes = await sdGet(feed, url, core.FEED_CAP);
    markLarge(url, bytes.length > LARGE_BODY);
    return core.decodeBytes(bytes, '');
  }

  // --- feed file and status -------------------------------------------------------
  let feeds = core.emptyFeeds();
  let loadError = '';
  try {
    feeds = core.parseFeedsFile(await readText(api.pluginFile('feeds.json')));
  } catch (e) {
    loadError = String(e.message || e);
  }
  let status = { lastRun: '', latest: {} };
  try { status = Object.assign(status, JSON.parse((await readText(api.pluginFile(STATUS_FILE))) || '{}')); } catch (e) { /* none yet */ }
  if (!status.latest || typeof status.latest !== 'object' || Array.isArray(status.latest)) status.latest = {};

  const saveFeeds = () => writeSmall(FEEDS_PATH, core.serializeFeedsFile(feeds));
  // Keeps the last run and latest titles across feed edits (they're only
  // replaced by a refresh); titles of removed feeds are dropped.
  async function saveStatus() {
    const urls = new Set(feeds.feeds.map((f) => f.url));
    for (const u of Object.keys(status.latest || {})) if (!urls.has(u)) delete status.latest[u];
    try {
      await writeSmall(DIR + '/' + STATUS_FILE, JSON.stringify(status));
      await writeSmall(DIR + '/README.md', core.statusReadme(feeds, status.lastRun, status.latest));
    } catch (e) { /* the status page is a convenience */ }
  }

  // --- refresh -------------------------------------------------------------------
  async function refreshFeed(feed, report, deadline) {
    const parsed = core.parseFeed(await getFeed(feed), feed.url);
    const dir = await ensureDir(await ensureDir('/', NEWS_ROOT.slice(1)), feed.folder);
    const index = await readIndex(dir, feed.url);
    const unseen = core.newItems(index, parsed.items);
    // The index holds at most MAX_INDEX_ENTRIES; what doesn't fit waits.
    const fresh = unseen.slice(0, core.makeRoom(index, unseen.length));
    const full = fresh.length < unseen.length;
    const now = new Date().toISOString();
    // Never more new ones than the feed keeps; the rest are noted, not fetched.
    const take = feeds.keep ? fresh.slice(0, feeds.keep) : fresh;
    for (const item of feeds.keep ? fresh.slice(feeds.keep) : []) core.recordSkipped(index, item, now);
    const taken = new Set(core.takenNames(index, (await listDir(dir)).map((f) => f.name)));
    let added = 0;
    let removed = 0;
    try {
      for (const item of take) {
        if (Date.now() > deadline) break;
        report('  ' + (item.title || item.link));
        let body = core.itemBody(item);
        if (feed.fullText && core.summaryOnly(item) && /^https?:\/\//i.test(item.link)) {
          try {
            const page = core.extractArticle(core.decodeBytes(await sdGet(feed, item.link, core.PAGE_CAP), ''));
            if (page && page.html) body = page.html;
          } catch (e) { report('    (full text: ' + (e.message || e) + '; summary kept)'); }
        }
        const zip = new JSZip();
        for (const f of core.buildEpubFiles({ key: item.key, title: item.title, author: item.author, date: item.date,
          link: item.link, feedName: feed.name, language: parsed.language, bodyXhtml: body })) {
          zip.file(f.path, f.data, { compression: f.store ? 'STORE' : 'DEFLATE' });
        }
        const blob = await zip.generateAsync({ type: 'blob', mimeType: 'application/epub+zip' });
        const name = core.articleFileName(item, taken);
        await uploadFile(dir, name, blob, false);
        taken.add(name);
        core.recordItem(index, item, name, now);
        added++;
        // Save as we go, so a stopped refresh doesn't fetch these again.
        if (added % 5 === 0) await writeIndex(dir, index);
      }
      const remove = core.applyKeeping(index, feeds.keep).map((f) => dir + '/' + f);
      if (remove.length) await deletePaths(remove);
      removed = remove.length;
      core.pruneIndex(index, parsed.items);
    } finally {
      // Whatever happened, the articles already saved are in the index.
      await writeIndex(dir, index);
    }
    return { added, removed, full, latest: core.latestTitles(index).slice(0, 10) };
  }

  // One refresh at a time across pages: a lock file with its start time and
  // a random token, renewed as the run goes, stale after the job queue's
  // lease (or when dated in the future). Written, then read back to confirm
  // it is ours, which narrows the race between two pages.
  const lockToken = Math.random().toString(36).slice(2) + Date.now().toString(36);
  const writeLock = () => writeSmall(DIR + '/' + LOCK_FILE, JSON.stringify({ started: Date.now(), token: lockToken }));
  async function readLock() {
    try { return JSON.parse((await readText(api.pluginFile(LOCK_FILE))) || 'null'); } catch (e) { return null; }
  }
  async function takeLock() {
    const held = await readLock();
    const age = held ? Date.now() - Number(held.started) : NaN;
    if (held && held.token !== lockToken && age >= 0 && age < LOCK_STALE_MS) throw new Error('another refresh is running');
    await writeLock();
    const mine = await readLock();
    if (!mine || mine.token !== lockToken) throw new Error('another refresh is running');
  }

  let running = false;
  async function refreshAll(report) {
    if (running) throw new Error('a refresh is already running');
    running = true;
    try {
      await takeLock();
      const deadline = Date.now() + RUN_MS;
      runDeadline = deadline;
      const summary = { added: 0, failed: [] };
      try {
        await ensureJszip();
        // Temp files a timed-out download left behind.
        const stale = (await listDir(DIR)).filter((f) => /^fetch-.*\.tmp(\.part)?$/.test(f.name)).map((f) => DIR + '/' + f.name);
        await deletePaths(stale);
        for (const feed of feeds.feeds) {
          if (Date.now() > deadline) { summary.failed.push(feed.name + ': time limit'); continue; }
          await writeLock().catch(() => {});  // still running
          report(feed.name + '...');
          try {
            const r = await refreshFeed(feed, report, deadline);
            summary.added += r.added;
            status.latest[feed.url] = r.latest;
            report(feed.name + ': ' + r.added + ' new' + (r.removed ? ', ' + r.removed + ' old removed' : ''));
            if (r.full) {
              summary.failed.push(feed.name + ': index full');
              report(feed.name + ': index full (' + core.MAX_INDEX_ENTRIES + ' entries); keep fewer articles');
            }
          } catch (e) {
            summary.failed.push(feed.name + ': ' + (e.message || e));
            report(feed.name + ': failed (' + (e.message || e) + ')');
          }
        }
        status.lastRun = new Date().toLocaleString();
        await saveStatus();
      } finally {
        runDeadline = Infinity;
        await deletePaths([DIR + '/' + LOCK_FILE]);
      }
      return summary;
    } finally {
      running = false;
    }
  }

  // A hub or script can start a refresh through the job queue; results stay
  // under the queue's 192-byte limit.
  api.registerAction('refresh', async () => {
    // An unreadable or newer feeds.json is never refreshed or overwritten.
    // Thrown, so the queue reports the job as failed with this message.
    if (loadError) throw new Error('feeds.json: ' + loadError.slice(0, 120));
    const s = await refreshAll(() => {});
    return { added: s.added, failed: s.failed.length };
  });

  // --- page ------------------------------------------------------------------------
  container.replaceChildren();
  const log = el('pre', { style: 'white-space:pre-wrap;max-height:16em;overflow:auto;font-size:0.85em' });
  const listBox = el('div');
  const say = (line) => { log.textContent += line + '\n'; log.scrollTop = log.scrollHeight; };

  const form = {
    name: el('input', { type: 'text', placeholder: 'Name' }),
    url: el('input', { type: 'url', placeholder: 'https://example.com/feed.xml' }),
    user: el('input', { type: 'text', placeholder: 'User name (optional)', autocomplete: 'off' }),
    password: el('input', { type: 'password', placeholder: 'Password (optional)', autocomplete: 'new-password' }),
    fullText: el('input', { type: 'checkbox' }),
  };
  let editing = -1;

  function renderList() {
    listBox.replaceChildren();
    if (!feeds.feeds.length) listBox.append(el('p', { text: 'No feeds yet.' }));
    feeds.feeds.forEach((f, i) => {
      listBox.append(el('div', { class: 'setting-row', style: 'display:flex;gap:8px;align-items:center;margin:4px 0' },
        el('span', { style: 'flex:1;min-width:0;overflow-wrap:anywhere' },
          el('strong', { text: f.name }), el('br'),
          el('small', { text: f.url + ' \u00b7 /News/' + f.folder + (f.fullText ? ' \u00b7 full text' : '') })),
        el('button', { type: 'button', text: 'Edit', on: { click: () => startEdit(i) } }),
        el('button', { type: 'button', text: 'Remove', on: { click: async () => {
          if (!confirm('Remove ' + f.name + '? Its saved articles stay in /News/' + f.folder + '.')) return;
          feeds.feeds.splice(i, 1);
          await saveFeeds(); await saveStatus(); renderList();
        } } })));
    });
  }
  function startEdit(i) {
    editing = i;
    const f = feeds.feeds[i];
    form.name.value = f.name; form.url.value = f.url; form.user.value = f.user;
    form.password.value = f.password; form.fullText.checked = f.fullText;
    saveBtn.textContent = 'Save feed';
  }
  function clearForm() {
    editing = -1;
    for (const k of ['name', 'url', 'user', 'password']) form[k].value = '';
    form.fullText.checked = false;
    saveBtn.textContent = 'Add feed';
  }
  const saveBtn = el('button', { type: 'button', text: 'Add feed', on: { click: async () => {
    // FORMAT.md: ASCII whitespace only, as every reader of feeds.json collapses it.
    const feed = { name: core.clean(form.name.value), url: core.clean(form.url.value), user: form.user.value,
      password: form.password.value, fullText: form.fullText.checked };
    if (!/^https?:\/\//i.test(feed.url)) { alert('The feed address must start with http:// or https://'); return; }
    if (editing >= 0) {
      const other = feeds.feeds.find((f, i) => i !== editing && core.normalizeUrl(f.url) === core.normalizeUrl(feed.url));
      if (other) { alert('That feed is already in the list.'); return; }
      // A renamed feed keeps its folder, so its articles aren't fetched again.
      Object.assign(feeds.feeds[editing], feed, { name: feed.name || feed.url });
    } else if (!core.addFeed(feeds, feed)) {
      alert(feeds.feeds.length >= core.MAX_FEEDS ? 'At most ' + core.MAX_FEEDS + ' feeds.' : 'That feed is already in the list.');
      return;
    }
    await saveFeeds(); await saveStatus(); clearForm(); renderList();
  } } });

  const keepSel = el('select', { on: { change: async () => { feeds.keep = Number(keepSel.value); await saveFeeds(); } } },
    ...core.KEEP_CHOICES.map((n) => el('option', { value: String(n), text: n ? String(n) : 'All' })));
  keepSel.value = String(feeds.keep);

  const opmlInput = el('input', { type: 'file', accept: '.opml,.xml,text/xml', on: { change: async () => {
    const file = opmlInput.files[0];
    if (!file) return;
    const found = core.parseOpml(core.decodeBytes(new Uint8Array(await file.arrayBuffer()), ''));
    let added = 0;
    for (const f of found) if (core.addFeed(feeds, f)) added++;
    await saveFeeds(); await saveStatus(); renderList();
    say('OPML: ' + found.length + ' feeds found, ' + added + ' added.');
    opmlInput.value = '';
  } } });

  const refreshBtn = el('button', { type: 'button', text: 'Refresh', on: { click: async () => {
    refreshBtn.disabled = true;
    log.textContent = '';
    try {
      const s = await refreshAll(say);
      say('Done: ' + s.added + ' new article' + (s.added === 1 ? '' : 's') + '.' +
        (s.failed.length ? '\nFailed:\n' + s.failed.map((f) => '  ' + f).join('\n') : ''));
    } catch (e) {
      say('Refresh stopped: ' + (e.message || e));
    } finally {
      refreshBtn.disabled = false;
    }
  } } });

  container.append(
    el('h2', { text: 'News' }),
    loadError ? el('p', { style: 'color:#c0392b', text: 'feeds.json could not be read (' + loadError +
      '). Changes are not saved, so the file is not damaged.' }) : null,
    el('p', { text: 'Articles are saved as books in /News, one folder per feed. Keep this page open while refreshing.' }),
    el('h3', { text: 'Feeds' }),
    listBox,
    el('div', { style: 'display:grid;gap:6px;max-width:32em' }, form.name, form.url, form.user, form.password,
      el('label', {}, form.fullText, ' Fetch the full article when the feed has only a summary'),
      el('small', { text: 'Passwords are stored unencrypted on the SD card (feeds.json). They are sent only to the feed\'s own site.' }),
      el('div', { style: 'display:flex;gap:8px' }, saveBtn, el('button', { type: 'button', text: 'Clear', on: { click: clearForm } }))),
    el('p', {}, 'Keep per feed: ', keepSel),
    el('p', {}, 'Import an OPML file: ', opmlInput),
    el('p', {}, refreshBtn),
    log);
  renderList();
  if (loadError) { saveBtn.disabled = true; refreshBtn.disabled = true; opmlInput.disabled = true; keepSel.disabled = true; }
});
