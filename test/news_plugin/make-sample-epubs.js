// Writes article EPUBs from the fixtures, as the plugin would, for a check in
// the emulator's reader. Usage: node test/news_plugin/make-sample-epubs.js <out dir>
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const ROOT = path.join(__dirname, '..', '..');
const core = require(path.join(ROOT, 'plugins/news/news-core.js'));
const JSZip = require(path.join(ROOT, 'src/network/html/js/jszip.min.js'));

async function main(out) {
  fs.mkdirSync(out, { recursive: true });
  const taken = new Set();
  for (const name of ['rss-full.xml', 'atom.xml', 'rss-summary.xml']) {
    const feed = core.parseFeed(fs.readFileSync(path.join(__dirname, 'fixtures', name), 'utf8'));
    for (const item of feed.items) {
      let body = core.itemBody(item);
      if (name === 'rss-summary.xml') {
        body = core.extractArticle(fs.readFileSync(path.join(__dirname, 'fixtures', 'article.html'), 'utf8')).html;
      }
      const zip = new JSZip();
      for (const f of core.buildEpubFiles({ key: core.itemKey(item), title: item.title, author: item.author,
        date: item.date, link: item.link, feedName: feed.title, bodyXhtml: body })) {
        zip.file(f.path, f.data, { compression: f.store ? 'STORE' : 'DEFLATE' });
      }
      const file = core.articleFileName(item, taken);
      taken.add(file);
      fs.writeFileSync(path.join(out, file), await zip.generateAsync({ type: 'nodebuffer' }));
      console.log(path.join(out, file));
    }
  }
}
main(process.argv[2] || 'news-samples').catch((e) => { console.error(e); process.exit(1); });
