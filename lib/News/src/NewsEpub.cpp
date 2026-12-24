#if !defined(ARDUINO) || CROSSPDA_NEWS

#include "NewsEpub.h"

#include <cstdio>

#include "NewsArticle.h"
#include "NewsFeed.h"
#include "NewsInternal.h"

namespace news {

namespace {

// DOS date for 1980-01-01; the time is 00:00.
constexpr uint16_t kDosDate = (0 << 9) | (1 << 5) | 1;

// Zip fields are 32-bit offsets and 16-bit counts (no Zip64).
constexpr uint64_t kZipMaxOffset = 0xffffffffu;
constexpr size_t kZipMaxEntries = 0xffff;
constexpr size_t kLocalHeaderBytes = 30;
constexpr size_t kCentralHeaderBytes = 46;
constexpr size_t kEndRecordBytes = 22;

std::string_view sv(const Str& s) { return std::string_view(s.data(), s.size()); }

void esc(Str& out, const Str& s) { appendEscapedXml(out, sv(s)); }

}  // namespace

uint32_t crc32(std::string_view data, uint32_t crc) {
  // Four bits at a time: a 64-byte table instead of 1 KB.
  static constexpr uint32_t kTable[16] = {0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4,
                                          0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
                                          0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c};
  crc = ~crc;
  for (const char ch : data) {
    crc ^= static_cast<uint8_t>(ch);
    crc = (crc >> 4) ^ kTable[crc & 15];
    crc = (crc >> 4) ^ kTable[crc & 15];
  }
  return ~crc;
}

bool ZipWriter::put(const uint8_t* data, size_t size) {
  if (failed) return false;
  if (size && !sink.write(data, size)) failed = true;
  offset += size;
  return !failed;
}

bool ZipWriter::put16(uint16_t v) {
  const uint8_t b[2] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8)};
  return put(b, 2);
}

bool ZipWriter::put32(uint32_t v) {
  const uint8_t b[4] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
                        static_cast<uint8_t>(v >> 24)};
  return put(b, 4);
}

bool ZipWriter::add(std::string_view path, std::string_view data) {
  // The entry, and later its central record and the end record, must stay
  // within 32-bit offsets.
  const uint64_t need = uint64_t{kLocalHeaderBytes} + path.size() + data.size();
  if (failed || path.size() > 0xffff || entries.size() >= kZipMaxEntries || data.size() > kZipMaxOffset ||
      need > kZipMaxOffset - offset) {
    failed = true;
    return false;
  }
  Entry e;
  e.path.assign(path.data(), path.size());
  e.crc = crc32(data);
  e.size = static_cast<uint32_t>(data.size());
  e.offset = static_cast<uint32_t>(offset);
  put32(0x04034b50);
  put16(10);  // version needed: stored
  put16(0);   // flags
  put16(0);   // method: stored
  put16(0);   // time
  put16(kDosDate);
  put32(e.crc);
  put32(e.size);
  put32(e.size);
  put16(static_cast<uint16_t>(path.size()));
  put16(0);  // extra
  put(reinterpret_cast<const uint8_t*>(path.data()), path.size());
  put(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  if (failed) return false;
  entries.push_back(std::move(e));
  return true;
}

bool ZipWriter::finish() {
  if (failed) return false;
  uint64_t central = kEndRecordBytes;
  for (const Entry& e : entries) central += kCentralHeaderBytes + e.path.size();
  if (central > kZipMaxOffset - offset) {
    failed = true;
    return false;
  }
  const uint64_t start = offset;
  for (const Entry& e : entries) {
    put32(0x02014b50);
    put16(20);  // made by
    put16(10);  // needed
    put16(0);
    put16(0);
    put16(0);
    put16(kDosDate);
    put32(e.crc);
    put32(e.size);
    put32(e.size);
    put16(static_cast<uint16_t>(e.path.size()));
    put16(0);  // extra
    put16(0);  // comment
    put16(0);  // disk
    put16(0);  // internal attributes
    put32(0);  // external attributes
    put32(e.offset);
    put(reinterpret_cast<const uint8_t*>(e.path.data()), e.path.size());
  }
  const uint64_t size = offset - start;
  put32(0x06054b50);
  put16(0);
  put16(0);
  put16(static_cast<uint16_t>(entries.size()));
  put16(static_cast<uint16_t>(entries.size()));
  put32(static_cast<uint32_t>(size));
  put32(static_cast<uint32_t>(start));
  put16(0);
  return !failed;
}

Str dateDay(std::string_view iso, int64_t nowMs) {
  int64_t ms = 0;
  if (!parseDateMs(iso, ms)) ms = nowMs;
  return isoFromMs(ms).substr(0, 10);
}

Str articleFileName(std::string_view title, std::string_view date, const Vec<Str>& taken, int64_t nowMs) {
  Str base = dateDay(date, nowMs);
  base.push_back(' ');
  base.append(safeName(title.empty() ? std::string_view("Untitled") : title, kTitleMaxBytes));
  // Folded once; the loop compares each candidate against them.
  Vec<Str> folded;
  folded.reserve(taken.size());
  for (const Str& t : taken) folded.push_back(fold(sv(t)));
  for (unsigned k = 1;; k++) {
    Str name = base;
    if (k > 1) {
      char buf[16];
      std::snprintf(buf, sizeof(buf), " (%u)", k);
      name.append(buf);
    }
    name.append(".epub");
    const Str candidate = fold(sv(name));
    bool clash = false;
    for (const Str& t : folded) {
      if (t == candidate) {
        clash = true;
        break;
      }
    }
    if (!clash) return name;
  }
}

bool buildEpubFiles(const Article& a, int64_t nowMs, EpubFile (&files)[kEpubFileCount]) {
  if (!headroom()) return false;
  // Text fields cut to kFieldMaxBytes, the fallback to kFallbackMaxBytes.
  auto cut = [](const Str& s) { return utf8Cut(sv(s), kFieldMaxBytes); };
  const Str cutTitle = cut(a.title);
  const Str title = cutTitle.empty() ? Str("Untitled") : cutTitle;
  const Str feedName = cut(a.feedName);
  const Str author = cut(a.author);
  const Str language = cut(a.language);
  Str id("news:");
  id.append(cut(a.key));
  const Str cutDate = cut(a.date);
  const Str date = cutDate.empty() ? isoFromMs(nowMs) : cutDate;
  const Str day = dateDay(sv(date), nowMs);
  // feedName · author · day, empty parts left out.
  Str source;
  for (const Str* part : {&feedName, &author, &day}) {
    const Str e = escapeXml(sv(*part));
    if (e.empty()) continue;
    if (!source.empty()) source.append(" \xc2\xb7 ");
    source.append(e);
  }
  const Str link = isHttpUrl(sv(a.link)) ? cut(a.link) : Str();
  const Str fallback = utf8Cut(sv(a.fallbackText), kFallbackMaxBytes);
  const bool body = hasText(sv(a.bodyXhtml));

  // The chapter holds the body (sanitizeHtml() caps it at kOutputCap) or the
  // escaped fallback; the other files only the cut fields.
  const size_t fields = 6 * (2 * title.size() + 2 * link.size()) + source.size() + 1024;
  Str& chapter = files[5].data;
  chapter.clear();
  if (!tryReserve(chapter, fields + (body ? a.bodyXhtml.size() : 6 * fallback.size()))) return false;
  Str& opf = files[2].data;
  opf.clear();
  const size_t opfBytes = 6 * (id.size() + title.size() + 2 * feedName.size() + author.size() + date.size() +
                               link.size() + language.size()) +
                          1024;
  // The other files and the pieces below are small: 64 KB of room covers them.
  if (!tryReserve(opf, opfBytes) || !headroom()) return false;

  chapter.append(
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE html>\n"
      "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\">\n<head><title>");
  esc(chapter, title);
  chapter.append("</title></head>\n<body>\n<h1>");
  esc(chapter, title);
  chapter.append("</h1>\n<p><small>");
  chapter.append(source);
  if (!link.empty()) {
    chapter.append("<br/><a href=\"");
    esc(chapter, link);
    chapter.append("\">");
    esc(chapter, link);
    chapter.append("</a>");
  }
  chapter.append("</small></p>\n");
  if (body) {
    chapter.append(a.bodyXhtml);
  } else {
    chapter.append("<p>");
    esc(chapter, fallback.empty() ? Str("No text.") : fallback);
    chapter.append("</p>");
  }
  chapter.append("\n</body>\n</html>\n");

  int64_t when = 0;
  if (!parseDateMs(sv(date), when) || when == 0) when = nowMs;  // JavaScript: parseDateMs(date) || Date.now()
  Str modified = isoFromMs(when);
  const size_t dot = modified.rfind('.');
  if (dot != Str::npos) modified = modified.substr(0, dot) + "Z";

  opf.append(
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
      "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"uid\">\n"
      "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
      "<dc:identifier id=\"uid\">");
  esc(opf, id);
  opf.append("</dc:identifier>\n<dc:title>");
  esc(opf, title);
  opf.append("</dc:title>\n<dc:creator>");
  esc(opf, author.empty() ? feedName : author);
  opf.append("</dc:creator>\n<dc:publisher>");
  esc(opf, feedName);
  opf.append("</dc:publisher>\n<dc:date>");
  esc(opf, date);
  opf.append("</dc:date>\n");
  if (!link.empty()) {
    opf.append("<dc:source>");
    esc(opf, link);
    opf.append("</dc:source>\n");
  }
  opf.append("<dc:language>");
  esc(opf, language.empty() ? Str("en") : language);
  opf.append("</dc:language>\n<meta property=\"dcterms:modified\">");
  opf.append(modified);
  opf.append(
      "</meta>\n</metadata>\n<manifest>\n"
      "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>\n"
      "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>\n"
      "<item id=\"article\" href=\"article.xhtml\" media-type=\"application/xhtml+xml\"/>\n"
      "</manifest>\n<spine toc=\"ncx\">\n<itemref idref=\"article\"/>\n</spine>\n</package>\n");

  Str& nav = files[3].data;
  nav.clear();
  nav.append(
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE html>\n"
      "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\">\n<head><title>");
  esc(nav, title);
  nav.append("</title></head>\n<body>\n<nav epub:type=\"toc\"><ol><li><a href=\"article.xhtml\">");
  esc(nav, title);
  nav.append("</a></li></ol></nav>\n</body>\n</html>\n");

  Str& ncx = files[4].data;
  ncx.clear();
  ncx.append(
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
      "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\">\n<head><meta name=\"dtb:uid\" "
      "content=\"");
  esc(ncx, id);
  ncx.append("\"/></head>\n<docTitle><text>");
  esc(ncx, title);
  ncx.append("</text></docTitle>\n<navMap><navPoint id=\"p1\" playOrder=\"1\"><navLabel><text>");
  esc(ncx, title);
  ncx.append("</text></navLabel><content src=\"article.xhtml\"/></navPoint></navMap>\n</ncx>\n");

  files[0].path = "mimetype";
  files[0].data = "application/epub+zip";
  files[1].path = "META-INF/container.xml";
  files[1].data =
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
      "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
      "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>"
      "</rootfiles>\n</container>\n";
  files[2].path = "OEBPS/content.opf";
  files[3].path = "OEBPS/nav.xhtml";
  files[4].path = "OEBPS/toc.ncx";
  files[5].path = "OEBPS/article.xhtml";
  return true;
}

bool writeEpub(const Article& article, int64_t nowMs, ZipSink& sink) {
  EpubFile files[kEpubFileCount];
  if (!buildEpubFiles(article, nowMs, files)) return false;
  ZipWriter zip(sink);
  for (const EpubFile& f : files) {
    if (!zip.add(f.path, sv(f.data))) return false;
  }
  return zip.finish();
}

}  // namespace news

#endif
