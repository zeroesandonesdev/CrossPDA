#include "PimAgendaPages.h"

#include <PimRecurrence.h>

#include <algorithm>
#include <utility>

namespace pim::ui {

namespace {

constexpr int kPageBias = 512;  // anchor pages: -511 to 511
constexpr int64_t kPageSpan = 2 * kPageBias;

AgendaLine dayLine(const uint32_t date) {
  AgendaLine line;
  line.kind = AgendaLine::Kind::Day;
  line.date = date;
  return line;
}

AgendaLine entryLine(const AgendaEntry& entry, const uint32_t date) {
  AgendaLine line;
  line.kind = AgendaLine::Kind::Entry;
  line.date = date;
  line.entry = entry;
  return line;
}

}  // namespace

size_t agendaDayLines(const PVector<AgendaEntry>& entries, const uint32_t date, const bool today,
                      const uint16_t nowMinute, PVector<AgendaLine>& out) {
  out.push_back(dayLine(date));
  if (!today) {
    for (const AgendaEntry& entry : entries) out.push_back(entryLine(entry, date));
    return out.size();
  }
  const auto before = [nowMinute](const AgendaEntry& entry) {
    return entry.minute >= 0 && !entry.floating && entry.minute < static_cast<int16_t>(nowMinute);
  };
  for (const AgendaEntry& entry : entries) {
    if (before(entry)) out.push_back(entryLine(entry, date));
  }
  const size_t now = out.size();
  for (const AgendaEntry& entry : entries) {
    if (entry.minute < 0) out.push_back(entryLine(entry, date));
  }
  AgendaLine nowLine;
  nowLine.kind = AgendaLine::Kind::Now;
  nowLine.date = date;
  out.push_back(nowLine);
  for (const AgendaEntry& entry : entries) {
    if (entry.minute >= 0 && !before(entry)) out.push_back(entryLine(entry, date));
  }
  return now;
}

void AgendaTimeline::reset(const uint32_t today, const uint16_t nowMinute, const uint32_t firstDay,
                           const uint32_t lastDay, const size_t rows, const size_t pastRows, DayReader read) {
  read_ = std::move(read);
  lines_.clear();
  future_.clear();
  past_.clear();
  today_ = today;
  nowMinute_ = nowMinute;
  firstDay_ = std::min(firstDay, today);
  lastDay_ = std::max(lastDay, today);
  rows_ = std::max<size_t>(rows, 2);
  pastRows_ = std::max<size_t>(pastRows, 2);
  daysRead_ = 0;
  if (today == 0 || !read_) return;
  readFirst_ = readLast_ = today;
  read_(today, scratch_);
  ++daysRead_;
  nowAt_ = agendaDayLines(scratch_, today, true, nowMinute, lines_);
}

void AgendaTimeline::readDay(const uint32_t date, const bool append) {
  read_(date, scratch_);
  ++daysRead_;
  if (append) {
    agendaDayLines(scratch_, date, false, 0, lines_);
    return;
  }
  PVector<AgendaLine> day;
  agendaDayLines(scratch_, date, false, 0, day);
  const size_t added = day.size();
  day.insert(day.end(), std::make_move_iterator(lines_.begin()), std::make_move_iterator(lines_.end()));
  lines_.swap(day);
  nowAt_ += added;
  for (Span& span : future_) {
    span.first += added;
    span.end += added;
  }
  for (Span& span : past_) {
    span.first += added;
    span.end += added;
  }
}

void AgendaTimeline::readAfter(const size_t index, const size_t count) {
  while (lines_.size() < index + count && readLast_ < lastDay_) {
    readLast_ = addDays(readLast_, 1);
    readDay(readLast_, true);
  }
}

bool AgendaTimeline::readBefore() {
  if (readFirst_ <= firstDay_) return false;
  readFirst_ = addDays(readFirst_, -1);
  readDay(readFirst_, false);
  return true;
}

bool AgendaTimeline::forwardPage(const size_t first, Span& page) {
  readAfter(first, rows_ + 1);  // one more, to see what follows the page
  if (first >= lines_.size()) return false;
  const size_t header = lines_[first].kind == AgendaLine::Kind::Day ? 0 : 1;
  size_t count = std::min(rows_ - header, lines_.size() - first);
  // A date line doesn't end a page when its day goes on: it moves on with it.
  const size_t next = first + count;
  if (count > 1 && lines_[next - 1].kind == AgendaLine::Kind::Day && next < lines_.size() &&
      lines_[next].kind != AgendaLine::Kind::Day) {
    --count;
  }
  page.first = first;
  page.end = first + count;
  return true;
}

bool AgendaTimeline::backwardPage(const size_t end, Span& page) {
  // Counted from the last line: reading an earlier day moves every index.
  const size_t tail = lines_.size() - end;
  size_t skip = 0;  // a date line just before `end` whose day goes on there
  if (end > 0 && end < lines_.size() && lines_[end - 1].kind == AgendaLine::Kind::Day &&
      lines_[end].kind != AgendaLine::Kind::Day) {
    skip = 1;
  }
  size_t taken = 0;
  for (;;) {
    const size_t stop = lines_.size() - tail - skip;
    if (stop == taken) {  // no line left before the page
      if (!readBefore()) break;
      continue;
    }
    const size_t candidate = stop - taken - 1;
    const size_t need = taken + 1 + (lines_[candidate].kind == AgendaLine::Kind::Day ? 0 : 1);
    if (need > pastRows_) break;
    ++taken;
  }
  if (taken == 0) return false;
  page.end = lines_.size() - tail - skip;
  page.first = page.end - taken;
  return true;
}

void AgendaTimeline::keepNowOnPage(Span& page) {
  size_t now = nowAt_;
  while (now < lines_.size() && lines_[now].kind != AgendaLine::Kind::Now) ++now;
  if (now < page.end || now >= lines_.size()) return;
  // Too many all-day entries: the page starts later, under a repeated date
  // line, and ends at the Now line; the entries left out go on page -1.
  forwardPage(now + 2 - rows_, page);
}

bool AgendaTimeline::reach(const int page) {
  if (lines_.empty()) return false;
  if (page >= 0) {
    while (future_.size() <= static_cast<size_t>(page)) {
      Span next;
      const size_t first = future_.empty() ? nowAt_ : future_.back().end;
      if (!forwardPage(first, next)) return false;
      if (future_.empty()) keepNowOnPage(next);
      future_.push_back(next);
    }
    return true;
  }
  const auto wanted = static_cast<size_t>(-page);
  while (past_.size() < wanted) {
    Span next;
    if (past_.empty() && !reach(0)) return false;
    const size_t end = past_.empty() ? future_[0].first : past_.back().first;
    if (!backwardPage(end, next)) return false;
    past_.push_back(next);
  }
  return true;
}

bool AgendaTimeline::hasPage(const int page) { return reach(page); }

bool AgendaTimeline::entryPassed(const uint16_t from, const uint16_t to) const {
  for (const AgendaLine& line : lines_) {
    if (line.kind != AgendaLine::Kind::Entry || line.date != today_ || line.entry.floating) continue;
    const int16_t minute = line.entry.minute;
    if (minute >= static_cast<int16_t>(from) && minute < static_cast<int16_t>(to)) return true;
  }
  return false;
}

int AgendaTimeline::show(int page, PVector<AgendaLine>& out) {
  out.clear();
  if (lines_.empty()) return 0;
  while (page > 0 && !reach(page)) --page;
  while (page < 0 && !reach(page)) ++page;
  if (!reach(page)) return 0;
  const Span& span = page >= 0 ? future_[static_cast<size_t>(page)] : past_[static_cast<size_t>(-page - 1)];
  if (span.first < span.end && lines_[span.first].kind != AgendaLine::Kind::Day) {
    AgendaLine header = dayLine(lines_[span.first].date);
    header.repeated = true;
    out.push_back(header);
  }
  for (size_t i = span.first; i < span.end; ++i) out.push_back(lines_[i]);
  return page;
}

int64_t agendaAnchor(const uint32_t today, const int page) {
  if (today == 0 || page == 0) return 0;
  const int kept = std::clamp(page, -(kPageBias - 1), kPageBias - 1);
  return static_cast<int64_t>(today) * kPageSpan + (kept + kPageBias);
}

void agendaPlace(const int64_t anchor, uint32_t& today, int& page) {
  if (anchor <= 0) {
    today = 0;
    page = 0;
    return;
  }
  today = static_cast<uint32_t>(anchor / kPageSpan);
  page = static_cast<int>(anchor % kPageSpan) - kPageBias;
}

}  // namespace pim::ui
