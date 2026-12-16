#pragma once

// The reading log (spec pim-timeline "Reading sessions are recorded", design
// D40): when books were opened, for the Agenda. `/CrossPDA/reading.log` has
// one line per opening, "<UTC ms>\t<book path>\t<title>\n", oldest first.
// Opening the same book again within 30 minutes of its last line adds
// nothing. A write that would take the file past kReadingLogTrimBytes first
// drops lines older than the Agenda's longest reach, so the file stays
// small. Writes happen only when a book opens, never on a page turn.
#include <PimFileSystem.h>
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

constexpr const char* kReadingLogPath = "/CrossPDA/reading.log";
constexpr int64_t kReadingMergeMs = 30LL * 60 * 1000;
// Seven days back (the longest reach) and today.
constexpr int64_t kReadingKeepMs = 8LL * 24 * 60 * 60 * 1000;
constexpr size_t kReadingLogTrimBytes = 8192;
constexpr size_t kReadingLineMax = 512;
constexpr size_t kReadingTitleMax = 80;  // bytes, cut at a character

struct ReadingOpen {
  int64_t time = 0;  // UTC ms
  PString path;
  PString title;
};

// "<time>\t<path>\t<title>\n" in `out`; returns its length, or 0 if it
// doesn't fit or the path is empty or holds a tab or line break. Tabs and
// line breaks in the title become spaces; it is cut to kReadingTitleMax.
size_t formatReadingLine(int64_t time, const char* path, const char* title, char* out, size_t size);
// One line without its newline; false if it is not a reading line.
bool parseReadingLine(const char* line, size_t length, ReadingOpen& out);

// Records an opening at `nowMs`, unless the log's last line is the same
// book opened less than kReadingMergeMs before. False on bad input (no
// clock, a bad path) or a write error.
bool recordReading(FileSystem& fs, int64_t nowMs, const char* path, const char* title);
// The openings in [fromMs, toMs), in file order. A missing log is empty.
bool loadReading(FileSystem& fs, int64_t fromMs, int64_t toMs, PVector<ReadingOpen>& out);

}  // namespace pim::ui
