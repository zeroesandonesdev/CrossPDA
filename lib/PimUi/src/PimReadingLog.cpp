#include "PimReadingLog.h"

#include <PimMemory.h>

#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace pim::ui {

namespace {

constexpr const char* kLogDir = "/CrossPDA";
// A log far past the trim size was not written by this code: start again.
constexpr uint64_t kMaxReadBytes = 4 * kReadingLogTrimBytes;

// Passes each complete line (without its newline) to `onLine`. An overlong
// line is skipped, and an unfinished last line (a cut write) is ignored.
template <typename OnLine>
class LineSink final : public ReadSink {
 public:
  explicit LineSink(OnLine onLine) : onLine(onLine) {}
  bool onData(const uint8_t* data, const size_t len) override {
    for (size_t i = 0; i < len; ++i) {
      const char c = static_cast<char>(data[i]);
      if (c == '\n') {
        if (!overlong) onLine(line, length);
        length = 0;
        overlong = false;
      } else if (length < sizeof(line)) {
        line[length++] = c;
      } else {
        overlong = true;
      }
    }
    return true;
  }

 private:
  OnLine onLine;
  char line[kReadingLineMax];
  size_t length = 0;
  bool overlong = false;
};

template <typename OnLine>
bool forEachLine(FileSystem& fs, const uint64_t size, OnLine onLine) {
  if (size == 0) return true;
  uint8_t chunk[256];
  LineSink<OnLine> sink(onLine);
  return fs.readRange(kReadingLogPath, 0, size, chunk, sizeof(chunk), sink);
}

// Copies the bytes read into a buffer.
class CopySink final : public ReadSink {
 public:
  CopySink(uint8_t* out, const size_t size) : out(out), size(size) {}
  bool onData(const uint8_t* data, const size_t len) override {
    const size_t take = len < size - used ? len : size - used;
    std::memcpy(out + used, data, take);
    used += take;
    return used < size;
  }
  size_t used = 0;

 private:
  uint8_t* out;
  size_t size;
};

// Rewrites the log with only the lines from the last kReadingKeepMs, and at
// most half the trim size of them (the newest), so a busy week can't keep the
// file at its limit. True if the file was rewritten (or removed), with its
// new size in `size`; false if it was left as it was.
bool trim(FileSystem& fs, uint64_t& size, const int64_t nowMs) {
  if (size > kMaxReadBytes) {
    fs.remove(kReadingLogPath);
    size = 0;
    return true;
  }
  PsramBuffer buffer(static_cast<size_t>(size));
  if (!buffer.ok()) return false;  // left as it is; the append still goes ahead
  CopySink copy(buffer.data(), buffer.size());
  uint8_t chunk[256];
  if (!fs.readRange(kReadingLogPath, 0, size, chunk, sizeof(chunk), copy)) return false;
  char* text = reinterpret_cast<char*>(buffer.data());
  size_t kept = 0;
  size_t start = 0;
  for (size_t i = 0; i < copy.used; ++i) {
    if (text[i] != '\n') continue;
    ReadingOpen open;
    if (parseReadingLine(text + start, i - start, open) && open.time >= nowMs - kReadingKeepMs) {
      std::memmove(text + kept, text + start, i + 1 - start);
      kept += i + 1 - start;
    }
    start = i + 1;
  }
  size_t from = 0;
  while (kept - from > kReadingLogTrimBytes / 2) {
    const void* newline = std::memchr(text + from, '\n', kept - from);
    from = static_cast<const char*>(newline) - text + 1;
  }
  if (!fs.truncate(kReadingLogPath, 0)) return false;
  if (kept > from && !fs.append(kReadingLogPath, buffer.data() + from, kept - from)) {
    fs.truncate(kReadingLogPath, 0);
    size = 0;
    return true;
  }
  size = kept - from;
  return true;
}

}  // namespace

size_t formatReadingLine(const int64_t time, const char* path, const char* title, char* out, const size_t size) {
  if (path == nullptr || path[0] == '\0' || std::strpbrk(path, "\t\r\n") != nullptr || time <= 0) return 0;
  const int head = std::snprintf(out, size, "%" PRId64 "\t%s\t", time, path);
  if (head <= 0 || static_cast<size_t>(head) >= size) return 0;
  size_t length = static_cast<size_t>(head);
  // The title, cut to kReadingTitleMax bytes before a character's start.
  size_t take = title != nullptr ? std::strlen(title) : 0;
  if (take > kReadingTitleMax) {
    take = kReadingTitleMax;
    while (take > 0 && (static_cast<uint8_t>(title[take]) & 0xC0) == 0x80) --take;
  }
  if (length + take + 1 >= size) return 0;
  for (size_t i = 0; i < take; ++i) {
    const char c = title[i];
    out[length++] = c == '\t' || c == '\r' || c == '\n' ? ' ' : c;
  }
  out[length++] = '\n';
  out[length] = '\0';
  return length;
}

bool parseReadingLine(const char* line, const size_t length, ReadingOpen& out) {
  size_t i = 0;
  int64_t time = 0;
  while (i < length && line[i] >= '0' && line[i] <= '9') {
    if (time > (INT64_MAX - 9) / 10) return false;
    time = time * 10 + (line[i] - '0');
    ++i;
  }
  if (i == 0 || i >= length || line[i] != '\t' || time <= 0) return false;
  const size_t pathStart = ++i;
  while (i < length && line[i] != '\t') ++i;
  if (i == pathStart || i >= length) return false;
  out.time = time;
  out.path.assign(line + pathStart, i - pathStart);
  out.title.assign(line + i + 1, length - i - 1);
  return true;
}

bool recordReading(FileSystem& fs, const int64_t nowMs, const char* path, const char* title) {
  // One buffer: the new line (after a byte for a newline that ends a cut
  // line), then the log's tail.
  PsramBuffer buffer(2 * kReadingLineMax + 2);
  if (!buffer.ok()) return false;
  char* line = reinterpret_cast<char*>(buffer.data()) + 1;
  size_t length = formatReadingLine(nowMs, path, title, line, kReadingLineMax + 1);
  if (length == 0) return false;
  if (!fs.makeDirs(kLogDir)) return false;
  uint64_t size = 0;
  if (fs.exists(kReadingLogPath) && !fs.fileSize(kReadingLogPath, size)) return false;

  bool cutLine = false;  // the log ends without a newline
  if (size > 0) {
    uint8_t* tail = buffer.data() + kReadingLineMax + 2;
    const uint64_t offset = size > kReadingLineMax ? size - kReadingLineMax : 0;
    CopySink copy(tail, kReadingLineMax);
    uint8_t chunk[128];
    if (!fs.readRange(kReadingLogPath, offset, size - offset, chunk, sizeof(chunk), copy) || copy.used == 0) {
      return false;
    }
    cutLine = tail[copy.used - 1] != '\n';
    // The last line, unless a cut write follows it: from after the newline before it.
    const size_t end = copy.used;
    if (!cutLine) {
      size_t start = end - 1;
      while (start > 0 && tail[start - 1] != '\n') --start;
      ReadingOpen last;
      if (parseReadingLine(reinterpret_cast<const char*>(tail) + start, end - 1 - start, last) && last.path == path) {
        const int64_t gap = nowMs - last.time;
        if (gap >= 0 && gap < kReadingMergeMs) return true;  // the same reading
      }
    }
  }

  if (size + length + 1 > kReadingLogTrimBytes) {
    if (trim(fs, size, nowMs)) cutLine = false;  // a rewritten log holds whole lines
  }
  if (cutLine) {
    *--line = '\n';
    ++length;
  }
  if (fs.append(kReadingLogPath, reinterpret_cast<const uint8_t*>(line), length)) return true;
  if (fs.exists(kReadingLogPath)) fs.truncate(kReadingLogPath, size);  // no half line
  return false;
}

bool loadReading(FileSystem& fs, const int64_t fromMs, const int64_t toMs, PVector<ReadingOpen>& out) {
  out.clear();
  if (!fs.exists(kReadingLogPath)) return true;
  uint64_t size = 0;
  if (!fs.fileSize(kReadingLogPath, size) || size > kMaxReadBytes) return false;
  return forEachLine(fs, size, [&](const char* line, const size_t length) {
    ReadingOpen open;
    if (parseReadingLine(line, length, open) && open.time >= fromMs && open.time < toMs) out.push_back(open);
  });
}

}  // namespace pim::ui
