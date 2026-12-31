#include <PimAgenda.h>
#include <PimCategories.h>
#include <PimEventTime.h>
#include <PimRecurrence.h>
#include <PimTimeZone.h>
#include <PimTimeline.h>
#include <gtest/gtest.h>

#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;
using Kind = AgendaEntry::Kind;

namespace {

// Sunday 13 December 2026, 11:30 (spec "Today at 11:30"); the tests run in UTC.
constexpr uint32_t kToday = 20261213;
constexpr uint32_t kTomorrow = 20261214;
constexpr uint32_t kYesterday = 20261212;
constexpr uint16_t kNow = 11 * 60 + 30;
const FixedOffsetTime kUtc;

constexpr int16_t hm(int hour, int minute) { return static_cast<int16_t>(hour * 60 + minute); }
int64_t at(uint32_t date, int hour, int minute) { return kUtc.join(date, static_cast<uint16_t>(hm(hour, minute))); }

struct Agenda {
  store_test::Device device;
  store_test::Device::Session s{device};
  AgendaFilter filter;
  PVector<Alarm> alarms;
  PVector<ReadingOpen> reading;
  const LocalTime* zone = &kUtc;
  uint32_t today = kToday;

  Agenda() { device.clock.now = at(kToday, 11, 30); }

  RecordId create(Item item, int64_t when) {
    device.clock.now = when;
    EXPECT_TRUE(s.store.createItem(item));
    device.clock.now = at(kToday, 11, 30);
    return item.id;
  }

  // startMinute < 0: all day.
  RecordId event(const char* title, uint32_t date, int startMinute, int64_t made = 0, uint32_t endDate = 0,
                 const char* rule = nullptr) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.startDate = date;
    if (endDate != 0) e.endDate = endDate;
    if (startMinute < 0) {
      e.allDay = true;
    } else {
      e.startTime = static_cast<uint16_t>(startMinute);
      e.endTime = static_cast<uint16_t>(startMinute + 30);
    }
    if (rule != nullptr) e.repeatRule = rule;
    return create(e, made != 0 ? made : at(20261201, 9, 0));
  }

  RecordId task(const char* title, uint32_t due, int64_t made = 0) {
    Item t = store_test::withRoles(title, kRoleTask);
    if (due != 0) t.dueDate = due;
    return create(t, made != 0 ? made : at(20261201, 9, 0));
  }

  // A task with a time: a task that is also an event.
  RecordId timedTask(const char* title, uint32_t date, int startMinute) {
    Item t = store_test::withRoles(title, kRoleTask | kRoleEvent);
    t.dueDate = date;
    t.startDate = date;
    t.startTime = static_cast<uint16_t>(startMinute);
    t.endTime = static_cast<uint16_t>(startMinute + 30);
    return create(t, at(20261201, 9, 0));
  }

  RecordId doneTask(const char* title, uint32_t due, int64_t doneAt) {
    Item t = store_test::withRoles(title, kRoleTask);
    t.dueDate = due;
    const RecordId id = create(t, at(20261201, 9, 0));
    EXPECT_TRUE(s.store.getItem(id, t));
    t.done = true;
    t.completedAt = doneAt;
    device.clock.now = doneAt;
    EXPECT_TRUE(s.store.saveItem(t));
    device.clock.now = at(kToday, 11, 30);
    return id;
  }

  RecordId note(const char* title, int64_t made) { return create(store_test::withRoles(title, kRoleNote), made); }

  RecordId contact(const char* name, int64_t made, uint32_t birthday = 0) {
    Item c = store_test::withRoles(name, kRoleContact);
    c.firstName = name;
    if (birthday != 0) c.birthday = birthday;
    return create(c, made);
  }

  void alarm(int hour, int minute, uint8_t days, const char* label = "") {
    Alarm a;
    a.minute = static_cast<uint16_t>(hm(hour, minute));
    a.days = days;
    a.label = label;
    alarms.push_back(a);
  }

  void read(const char* title, int64_t when) {
    ReadingOpen open;
    open.time = when;
    open.path = "/Books/book.epub";
    open.title = title;
    reading.push_back(open);
  }

  std::vector<AgendaEntry> day(uint32_t date, AgendaStats* stats = nullptr) const {
    AgendaDay in;
    in.date = date;
    in.today = today;
    in.nowMinute = kNow;
    in.alarms = &alarms;
    in.reading = &reading;
    PVector<AgendaEntry> out;
    buildAgendaDay(s.store, EventTimes(*zone, nullptr), filter, in, out, stats);
    return {out.begin(), out.end()};
  }
};

size_t countOf(const std::vector<AgendaEntry>& entries, const RecordId& id) {
  size_t n = 0;
  for (const AgendaEntry& e : entries) n += e.item == id ? 1 : 0;
  return n;
}

size_t countKind(const std::vector<AgendaEntry>& entries, Kind kind) {
  size_t n = 0;
  for (const AgendaEntry& e : entries) n += e.kind == kind ? 1 : 0;
  return n;
}

constexpr uint8_t kDaily = 0x7F;

}  // namespace

// Spec "Today at 11:30": the 8:00 alarm, the 9:00 task, the note made at
// 10:00, the contact made at 10:30, the book read at 11:00, the floating
// tasks, the 12:30 event and the 21:00 event, in that order.
TEST(PimAgenda, TodayAtHalfPastEleven) {
  Agenda a;
  a.alarm(8, 0, kDaily, "Wake");
  const RecordId task9 = a.timedTask("Call the bank", kToday, hm(9, 0));
  const RecordId note = a.note("Shopping", at(kToday, 10, 0));
  const RecordId contact = a.contact("Ann", at(kToday, 10, 30));
  a.read("Persuasion", at(kToday, 11, 0));
  const RecordId float1 = a.task("Post a letter", kToday);
  const RecordId float2 = a.task("Water plants", kToday);
  const RecordId lunch = a.event("Lunch", kToday, hm(12, 30));
  const RecordId film = a.event("Film", kToday, hm(21, 0));
  const RecordId later = a.event("Dentist", kTomorrow, hm(12, 0), at(kToday, 10, 0));  // made today for tomorrow

  const std::vector<AgendaEntry> today = a.day(kToday);
  ASSERT_EQ(today.size(), 9u);
  EXPECT_EQ(today[0].kind, Kind::Alarm);
  EXPECT_EQ(today[0].minute, hm(8, 0));
  EXPECT_EQ(today[1].item, task9);
  EXPECT_EQ(today[1].minute, hm(9, 0));
  EXPECT_EQ(today[2].item, note);
  EXPECT_EQ(today[2].kind, Kind::Note);
  EXPECT_EQ(today[2].minute, hm(10, 0));
  EXPECT_EQ(today[3].item, contact);
  EXPECT_EQ(today[3].kind, Kind::Contact);
  EXPECT_EQ(today[3].minute, hm(10, 30));
  EXPECT_EQ(today[4].kind, Kind::Reading);
  EXPECT_EQ(today[4].minute, hm(11, 0));
  EXPECT_STREQ(a.reading[today[4].index].title.c_str(), "Persuasion");
  for (int i : {5, 6}) {
    EXPECT_EQ(today[i].kind, Kind::Task);
    EXPECT_TRUE(today[i].floating);
    EXPECT_EQ(today[i].minute, static_cast<int16_t>(kNow));
  }
  EXPECT_TRUE((today[5].item == float1 && today[6].item == float2) ||
              (today[5].item == float2 && today[6].item == float1));
  EXPECT_EQ(today[7].item, lunch);
  EXPECT_EQ(today[8].item, film);
  EXPECT_EQ(countOf(today, later), 0u);
}

// Spec "Later": tomorrow's alarm, timed task and events in time order.
TEST(PimAgenda, Later) {
  Agenda a;
  a.alarm(8, 0, kDaily);
  a.alarm(6, 0, 0x01);  // Mondays only: tomorrow
  a.alarm(7, 0, 0x40);  // Sundays only: not tomorrow
  const RecordId task10 = a.timedTask("Report", kTomorrow, hm(10, 0));
  const RecordId noon = a.event("Dentist", kTomorrow, hm(12, 0));
  const RecordId three = a.event("Meeting", kTomorrow, hm(15, 0));
  const RecordId due = a.task("Bins", kTomorrow);
  const std::vector<AgendaEntry> tomorrow = a.day(kTomorrow);
  ASSERT_EQ(tomorrow.size(), 6u);
  EXPECT_EQ(tomorrow[0].item, due);  // no time: the top of the day
  EXPECT_EQ(tomorrow[0].minute, -1);
  EXPECT_FALSE(tomorrow[0].floating);
  EXPECT_EQ(tomorrow[1].kind, Kind::Alarm);
  EXPECT_EQ(tomorrow[1].minute, hm(6, 0));
  EXPECT_EQ(tomorrow[2].kind, Kind::Alarm);
  EXPECT_EQ(tomorrow[2].minute, hm(8, 0));
  EXPECT_EQ(tomorrow[3].item, task10);
  EXPECT_EQ(tomorrow[4].item, noon);
  EXPECT_EQ(tomorrow[5].item, three);
}

// Spec "Earlier": yesterday's tasks, notes and contacts made, reading and
// events in time order. Alarms are not listed for past days.
TEST(PimAgenda, Earlier) {
  Agenda a;
  a.alarm(8, 0, kDaily);
  const RecordId done = a.doneTask("Pay rent", kYesterday, at(kYesterday, 9, 0));
  const RecordId note = a.note("Ideas", at(kYesterday, 9, 30));
  const RecordId contact = a.contact("Bob", at(kYesterday, 13, 27));
  a.read("Emma", at(kYesterday, 14, 0));
  const RecordId talk = a.event("Talk", kYesterday, hm(17, 30));
  const RecordId late = a.event("Late show", kYesterday, hm(21, 0));
  const std::vector<AgendaEntry> earlier = a.day(kYesterday);
  ASSERT_EQ(earlier.size(), 6u);
  EXPECT_EQ(earlier[0].item, done);
  EXPECT_EQ(earlier[0].kind, Kind::TaskDone);
  EXPECT_EQ(earlier[0].minute, hm(9, 0));
  EXPECT_EQ(earlier[1].item, note);
  EXPECT_EQ(earlier[2].item, contact);
  EXPECT_EQ(earlier[2].minute, hm(13, 27));
  EXPECT_EQ(earlier[3].kind, Kind::Reading);
  EXPECT_EQ(earlier[3].minute, hm(14, 0));
  EXPECT_EQ(earlier[4].item, talk);
  EXPECT_EQ(earlier[5].item, late);
  // The done task is not on today's page.
  EXPECT_EQ(countOf(a.day(kToday), done), 0u);
}

// Spec "Event made for tomorrow": not on today's page; on tomorrow's at 12:00.
TEST(PimAgenda, EventMadeForTomorrow) {
  Agenda a;
  const RecordId dentist = a.event("Dentist", kTomorrow, hm(12, 0), at(kToday, 10, 0));
  EXPECT_EQ(countOf(a.day(kToday), dentist), 0u);
  const std::vector<AgendaEntry> tomorrow = a.day(kTomorrow);
  ASSERT_EQ(tomorrow.size(), 1u);
  EXPECT_EQ(tomorrow[0].item, dentist);
  EXPECT_EQ(tomorrow[0].minute, hm(12, 0));
}

// Spec "Floating task": after the 11:00 entries, before the 12:30 event,
// even when something else is at 11:30 itself; the oldest due first.
TEST(PimAgenda, FloatingTaskAtTheCurrentTime) {
  Agenda a;
  a.read("Persuasion", at(kToday, 11, 0));
  const RecordId lunch = a.event("Lunch", kToday, hm(12, 30));
  const RecordId atNow = a.event("Call", kToday, kNow);
  Item carried = store_test::withRoles("Old floating", kRoleTask);
  carried.dueDate = 20261210;
  carried.floating = true;
  const RecordId old = a.create(carried, at(20261201, 9, 0));
  const RecordId fresh = a.task("Today's", kToday);
  const std::vector<AgendaEntry> today = a.day(kToday);
  ASSERT_EQ(today.size(), 5u);
  EXPECT_EQ(today[0].kind, Kind::Reading);
  EXPECT_EQ(today[1].item, atNow);
  EXPECT_EQ(today[2].item, old);
  EXPECT_EQ(today[2].dueDate, 20261210u);
  EXPECT_EQ(today[3].item, fresh);
  EXPECT_EQ(today[4].item, lunch);
}

// Spec "Read in the morning".
TEST(PimAgenda, ReadInTheMorning) {
  Agenda a;
  a.read("Persuasion", at(kToday, 11, 0));
  a.read("Emma", at(kYesterday, 23, 59));
  const std::vector<AgendaEntry> today = a.day(kToday);
  ASSERT_EQ(today.size(), 1u);
  EXPECT_EQ(today[0].kind, Kind::Reading);
  EXPECT_EQ(today[0].minute, hm(11, 0));
  EXPECT_STREQ(a.reading[today[0].index].title.c_str(), "Persuasion");
}

// Spec "Three days back": the earliest page is three days ago; None stops
// at today; the stored 30 and 90 day timeline defaults read as 7.
TEST(PimAgenda, Reach) {
  TimelineSettings settings;
  AgendaFilter filter = agendaFilter(settings);
  EXPECT_EQ(filter.daysBack, 7);
  EXPECT_EQ(filter.daysAhead, 7);
  settings.daysBack = 3;
  settings.daysAhead = 0;
  filter = agendaFilter(settings);
  EXPECT_EQ(firstAgendaDay(kToday, filter), 20261210u);
  EXPECT_EQ(lastAgendaDay(kToday, filter), kToday);
  // Earlier from today four times: the fourth would pass the first day.
  uint32_t day = kToday;
  int moved = 0;
  for (int tap = 0; tap < 4; ++tap) {
    if (day > firstAgendaDay(kToday, filter)) {
      day = addDays(day, -1);
      ++moved;
    }
  }
  EXPECT_EQ(moved, 3);
  EXPECT_EQ(day, 20261210u);
  filter.daysBack = 200;  // set directly: still 7 at most
  EXPECT_EQ(firstAgendaDay(kToday, filter), 20261206u);
}

// Spec "Hide edited notes"; contacts are still listed.
TEST(PimAgenda, HideEditedNotes) {
  Agenda a;
  a.note("Shopping", at(kToday, 10, 0));
  const RecordId contact = a.contact("Ann", at(kToday, 10, 30));
  EXPECT_EQ(countKind(a.day(kToday), Kind::Note), 1u);
  a.filter.notes = false;
  const std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countKind(today, Kind::Note), 0u);
  EXPECT_EQ(countOf(today, contact), 1u);
}

// Tasks: All, Completed only, Due only.
TEST(PimAgenda, TaskChoices) {
  Agenda a;
  const RecordId due = a.task("Due", kToday);
  const RecordId done = a.doneTask("Done", kToday, at(kToday, 9, 0));
  std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countOf(today, due), 1u);
  EXPECT_EQ(countOf(today, done), 1u);
  a.filter.dueTasks = false;  // Completed only
  today = a.day(kToday);
  EXPECT_EQ(countOf(today, due), 0u);
  EXPECT_EQ(countOf(today, done), 1u);
  a.filter.dueTasks = true;
  a.filter.completedTasks = false;  // Due only
  today = a.day(kToday);
  EXPECT_EQ(countOf(today, due), 1u);
  EXPECT_EQ(countOf(today, done), 0u);
}

// A note edited on a later day is listed only at its last change.
TEST(PimAgenda, NoteAtItsLatestChange) {
  Agenda a;
  const RecordId id = a.note("Plan", at(kYesterday, 9, 0));
  Item note;
  ASSERT_TRUE(a.s.store.getItem(id, note));
  note.body = "Changed";
  a.device.clock.now = at(kToday, 8, 15);
  ASSERT_TRUE(a.s.store.saveItem(note));
  EXPECT_EQ(countOf(a.day(kYesterday), id), 0u);
  const std::vector<AgendaEntry> today = a.day(kToday);
  ASSERT_EQ(countOf(today, id), 1u);
  EXPECT_EQ(today[0].minute, hm(8, 15));
}

// Alarms: repeating ones on their weekdays, a one-time one on the day it
// will ring, none that are off, none on past days.
TEST(PimAgenda, Alarms) {
  Agenda a;
  a.alarm(12, 0, 0);  // once, still ahead today
  a.alarm(7, 0, 0);   // once, passed: rings tomorrow
  a.alarm(9, 0, kDaily);
  a.alarms.back().on = false;
  std::vector<AgendaEntry> today = a.day(kToday);
  ASSERT_EQ(countKind(today, Kind::Alarm), 1u);
  EXPECT_EQ(today[0].minute, hm(12, 0));
  const std::vector<AgendaEntry> tomorrow = a.day(kTomorrow);
  ASSERT_EQ(countKind(tomorrow, Kind::Alarm), 1u);
  EXPECT_EQ(tomorrow[0].minute, hm(7, 0));
  EXPECT_EQ(countKind(a.day(addDays(kToday, 2)), Kind::Alarm), 0u);
  a.alarm(6, 0, kDaily);
  EXPECT_EQ(countKind(a.day(kYesterday), Kind::Alarm), 0u);
}

// Birthdays and anniversaries at the top of the day; a repeating event on
// each of its days; a multi-day event on each day it covers.
TEST(PimAgenda, BirthdaysRepeatsAndLongEvents) {
  Agenda a;
  const RecordId ann = a.contact("Ann", at(20261101, 9, 0), 19801214);
  const RecordId gym = a.event("Gym", kYesterday, hm(7, 0), 0, 0, "FREQ=DAILY");
  const RecordId trip = a.event("Trip", kYesterday, -1, 0, kTomorrow);
  const std::vector<AgendaEntry> tomorrow = a.day(kTomorrow);
  ASSERT_EQ(tomorrow.size(), 3u);
  EXPECT_EQ(tomorrow[0].item, trip);
  EXPECT_EQ(tomorrow[0].dayIndex, 2u);
  EXPECT_EQ(tomorrow[0].dayCount, 3u);
  EXPECT_EQ(tomorrow[1].item, ann);
  EXPECT_EQ(tomorrow[1].kind, Kind::Birthday);
  EXPECT_EQ(tomorrow[2].item, gym);
  EXPECT_EQ(tomorrow[2].minute, hm(7, 0));
  a.filter.birthdays = false;
  EXPECT_EQ(countOf(a.day(kTomorrow), ann), 0u);
  EXPECT_EQ(countOf(a.day(kToday), gym), 1u);
}

// Only the chosen notebooks (and those below them) are listed.
TEST(PimAgenda, Notebooks) {
  Agenda a;
  RecordId work{};
  ASSERT_TRUE(a.s.store.createNotebook("Work", RecordId{}, work));
  Item inWork = store_test::withRoles("Work note", kRoleNote);
  inWork.notebook = work;
  const RecordId workNote = a.create(inWork, at(kToday, 9, 0));
  const RecordId other = a.note("Home note", at(kToday, 9, 5));
  a.filter.notebooks.push_back(work);
  const std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countOf(today, workNote), 1u);
  EXPECT_EQ(countOf(today, other), 0u);
}

// Private records stay off the Agenda until shown.
TEST(PimAgenda, PrivateEntriesShowOnlyWhenShown) {
  Agenda a;
  Item secret = store_test::withRoles("Interview", kRoleEvent);
  secret.startDate = kToday;
  secret.startTime = 15 * 60;
  secret.endTime = 16 * 60;
  secret.isPrivate = true;
  const RecordId hidden = a.create(secret, at(20261201, 9, 0));
  Item diary = store_test::withRoles("Diary", kRoleNote);
  diary.isPrivate = true;
  const RecordId note = a.create(diary, at(kToday, 9, 0));
  EXPECT_EQ(countOf(a.day(kToday), hidden), 0u);
  EXPECT_EQ(countOf(a.day(kToday), note), 0u);
  a.s.store.setPrivateShown(true);
  EXPECT_EQ(countOf(a.day(kToday), hidden), 1u);
  EXPECT_EQ(countOf(a.day(kToday), note), 1u);
}

// Spec "Paging ahead": a day reads only its own time-index entries, so a
// long history doesn't slow a page.
TEST(PimAgenda, DayReadsOnlyItsOwnEntries) {
  Agenda a;
  for (int d = 1; d <= 30; ++d) {
    for (int n = 0; n < 5; ++n) a.note("Old", at(addDays(kToday, -d), 9, n));
  }
  a.note("Today", at(kToday, 9, 0));
  AgendaStats stats;
  const std::vector<AgendaEntry> today = a.day(kToday, &stats);
  EXPECT_EQ(today.size(), 1u);
  EXPECT_LE(stats.timedVisited, 4u);  // two queries of today; the 150 older notes are not read
}

TEST(PimAgenda, Parts) {
  // Fits: one part.
  AgendaPart part = agendaPart(5, 6, 0);
  EXPECT_EQ(part.first, 0u);
  EXPECT_EQ(part.count, 5u);
  EXPECT_FALSE(part.earlier);
  EXPECT_EQ(part.more, 0u);
  // 14 entries in 6 lines: 5 + More; Earlier + 4 + More; Earlier + 5.
  part = agendaPart(14, 6, 0);
  EXPECT_EQ(part.count, 5u);
  EXPECT_EQ(part.more, 9u);
  part = agendaPart(14, 6, 1);
  EXPECT_TRUE(part.earlier);
  EXPECT_EQ(part.first, 5u);
  EXPECT_EQ(part.count, 4u);
  EXPECT_EQ(part.more, 5u);
  part = agendaPart(14, 6, 2);
  EXPECT_EQ(part.first, 9u);
  EXPECT_EQ(part.count, 5u);
  EXPECT_EQ(part.more, 0u);
  EXPECT_EQ(agendaPart(14, 6, 9).first, 9u);  // past the last: the last
  // Fewer than 3 lines count as 3.
  EXPECT_EQ(agendaPart(4, 1, 0).count, 2u);
}

// Calendar parity: a carried floating task is on today only, not on the
// days around it; a repeating task is on its latest missed date and its
// dates from today, not on earlier missed ones; an overdue task that is not
// floating is on its own day and on today at the current minute.
TEST(PimAgenda, TasksFollowTheCalendar) {
  Agenda a;
  Item carried = store_test::withRoles("Floating", kRoleTask);
  carried.dueDate = 20261210;
  carried.floating = true;
  const RecordId floating = a.create(carried, at(20261201, 9, 0));
  Item daily = store_test::withRoles("Call the bank", kRoleTask);
  daily.dueDate = 20261208;
  daily.repeatRule = "FREQ=DAILY";
  const RecordId repeat = a.create(daily, at(20261201, 9, 0));
  const RecordId overdue = a.task("Overdue", 20261210);

  const std::vector<AgendaEntry> today = a.day(kToday);
  for (const RecordId& id : {floating, repeat, overdue}) EXPECT_EQ(countOf(today, id), 1u);
  // An undated task is listed on today only (UndatedTasksOnToday).
  for (const AgendaEntry& e : today) {
    EXPECT_TRUE(e.floating);
    EXPECT_EQ(e.minute, static_cast<int16_t>(kNow));
  }
  // The oldest due first: both carried from the 10th, then today's repeat.
  ASSERT_EQ(today.size(), 3u);
  EXPECT_EQ(today[2].item, repeat);
  EXPECT_EQ(today[2].dueDate, kToday);

  const std::vector<AgendaEntry> yesterday = a.day(kYesterday);
  EXPECT_EQ(countOf(yesterday, floating), 0u);
  EXPECT_EQ(countOf(yesterday, repeat), 1u);  // its latest missed date
  EXPECT_EQ(countOf(yesterday, overdue), 0u);
  EXPECT_EQ(countOf(a.day(20261211), repeat), 0u);  // an earlier missed date
  const std::vector<AgendaEntry> tenth = a.day(20261210);
  EXPECT_EQ(countOf(tenth, overdue), 1u);  // its own day, too
  EXPECT_FALSE(tenth.empty() || tenth[0].floating);
  const std::vector<AgendaEntry> tomorrow = a.day(kTomorrow);
  EXPECT_EQ(countOf(tomorrow, floating), 0u);
  EXPECT_EQ(countOf(tomorrow, overdue), 0u);
  EXPECT_EQ(countOf(tomorrow, repeat), 1u);
}

// Spec "Undated task on today": undone tasks with no due date are on today
// at the current time, after the dated ones, by priority then title; not on
// other days; done, private and filtered ones follow the usual rules.
TEST(PimAgenda, UndatedTasksOnToday) {
  Agenda a;
  a.read("Persuasion", at(kToday, 11, 0));
  const RecordId lunch = a.event("Lunch", kToday, hm(12, 30));
  const RecordId dated = a.task("Dated", kToday);
  Item low = store_test::withRoles("Alpha", kRoleTask);
  low.priority = 3;
  const RecordId alpha = a.create(low, at(20261201, 9, 0));
  const RecordId zulu = a.task("Zulu", 0);    // priority 1
  const RecordId bravo = a.task("Bravo", 0);  // priority 1
  Item doneUndated = store_test::withRoles("Done", kRoleTask);
  doneUndated.done = true;
  doneUndated.completedAt = at(20261201, 10, 0);
  const RecordId done = a.create(doneUndated, at(20261201, 9, 0));
  Item hidden = store_test::withRoles("Secret", kRoleTask);
  hidden.isPrivate = true;
  const RecordId secret = a.create(hidden, at(20261201, 9, 0));

  const std::vector<AgendaEntry> today = a.day(kToday);
  ASSERT_EQ(today.size(), 6u);
  EXPECT_EQ(today[0].kind, Kind::Reading);
  EXPECT_EQ(today[1].item, dated);
  EXPECT_EQ(today[2].item, bravo);
  EXPECT_EQ(today[3].item, zulu);
  EXPECT_EQ(today[4].item, alpha);
  for (int i : {2, 3, 4}) {
    EXPECT_TRUE(today[i].floating);
    EXPECT_EQ(today[i].minute, static_cast<int16_t>(kNow));
  }
  EXPECT_EQ(today[5].item, lunch);
  EXPECT_EQ(countOf(today, done), 0u);
  EXPECT_EQ(countOf(today, secret), 0u);
  for (uint32_t other : {kYesterday, kTomorrow}) EXPECT_EQ(countOf(a.day(other), zulu), 0u);
  a.filter.dueTasks = false;  // Completed only
  EXPECT_EQ(countOf(a.day(kToday), zulu), 0u);
}

// Day bounds follow the device's zone across a daylight-saving change:
// London's clocks go forward at 01:00 UTC on Sunday 28 March 2027.
TEST(PimAgenda, DayBoundsInTheDevicesZone) {
  PosixZone rule;
  ASSERT_TRUE(parsePosixZone("GMT0BST,M3.5.0/1,M10.5.0", rule));
  const ZoneTime london(rule);
  Agenda a;
  a.zone = &london;
  a.today = 20270329;
  const RecordId early = a.note("Early", at(20270328, 0, 30));     // 00:30 GMT on the 28th
  const RecordId late = a.note("Late", at(20270328, 23, 30));      // 00:30 BST on the 29th
  const RecordId before = a.note("Before", at(20270327, 23, 59));  // the 27th
  a.read("Persuasion", at(20270328, 23, 0));                       // 00:00 BST on the 29th
  const std::vector<AgendaEntry> sunday = a.day(20270328);
  ASSERT_EQ(sunday.size(), 1u);
  EXPECT_EQ(sunday[0].item, early);
  EXPECT_EQ(sunday[0].minute, hm(0, 30));
  const std::vector<AgendaEntry> monday = a.day(20270329);
  ASSERT_EQ(monday.size(), 2u);
  EXPECT_EQ(monday[0].kind, Kind::Reading);
  EXPECT_EQ(monday[0].minute, 0);
  EXPECT_EQ(monday[1].item, late);
  EXPECT_EQ(monday[1].minute, hm(0, 30));
  EXPECT_EQ(countOf(a.day(20270327), before), 1u);
}

namespace {

// Gives `item` the category `name` at `when`, so its latest change stays there.
void categorise(Agenda& a, const RecordId& item, const char* name, int64_t when) {
  a.device.clock.now = when;
  EXPECT_TRUE(setCategory(a.s.store, item, PString(name)));
  a.device.clock.now = at(kToday, 11, 30);
}

AgendaCategories only(std::initializer_list<RecordId> tags, bool none = false) {
  AgendaCategories c;
  c.none = none;
  for (const RecordId& t : tags) c.tags.push_back(t);
  return c;
}

AgendaCategories& categoriesOf(Agenda& a, AgendaKind kind) { return a.filter.categories[static_cast<uint8_t>(kind)]; }

}  // namespace

// Spec "Tasks by Home and Work": only tasks in those categories, due or
// done; other kinds are not filtered by it.
TEST(PimAgenda, TasksByHomeAndWork) {
  Agenda a;
  const int64_t made = at(20261201, 9, 0);
  const RecordId home = a.task("Bins", kToday);
  const RecordId work = a.task("Report", kToday);
  const RecordId shop = a.task("Milk", kToday);
  const RecordId plain = a.task("Plain", kToday);
  const RecordId undated = a.task("Someday", 0);
  const RecordId done = a.doneTask("Filed", kToday, at(kToday, 10, 0));
  const RecordId event = a.event("Market", kToday, hm(15, 0));
  categorise(a, home, "Home", made);
  categorise(a, work, "Work", made);
  categorise(a, shop, "Shop", made);
  categorise(a, undated, "Shop", made);
  categorise(a, done, "Shop", at(kToday, 10, 0));
  categorise(a, event, "Shop", made);
  categoriesOf(a, AgendaKind::Tasks) =
      only({a.s.store.findTag(PString("Home")), a.s.store.findTag(PString("Work"))});
  const std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countOf(today, home), 1u);
  EXPECT_EQ(countOf(today, work), 1u);
  EXPECT_EQ(countOf(today, shop), 0u);
  EXPECT_EQ(countOf(today, plain), 0u);
  EXPECT_EQ(countOf(today, undated), 0u);
  EXPECT_EQ(countOf(today, done), 0u);
  EXPECT_EQ(countOf(today, event), 1u);  // events: All
}

// Spec "Contacts by Work only", "Birthday of a filtered-out contact".
TEST(PimAgenda, ContactsByWorkOnly) {
  Agenda a;
  const RecordId ann = a.contact("Ann", at(kToday, 9, 0), 19801214);
  const RecordId bob = a.contact("Bob", at(kToday, 9, 30), 19751214);
  categorise(a, ann, "Work", at(kToday, 9, 0));
  categorise(a, bob, "Home", at(kToday, 9, 30));
  const RecordId note = a.note("Home note", at(kToday, 10, 0));
  categorise(a, note, "Home", at(kToday, 10, 0));
  categoriesOf(a, AgendaKind::Contacts) = only({a.s.store.findTag(PString("Work"))});
  const std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countOf(today, ann), 1u);
  EXPECT_EQ(countOf(today, bob), 0u);
  EXPECT_EQ(countOf(today, note), 1u);  // notes: All
  const std::vector<AgendaEntry> tomorrow = a.day(kTomorrow);
  EXPECT_EQ(countOf(tomorrow, ann), 1u);  // her birthday
  EXPECT_EQ(countOf(tomorrow, bob), 0u);  // his follows Contacts
}

// Spec "None shows uncategorised"; a filter whose categories are all gone
// shows everything.
TEST(PimAgenda, NoneShowsUncategorised) {
  Agenda a;
  const RecordId plain = a.note("Plain", at(kToday, 9, 0));
  const RecordId work = a.note("Work note", at(kToday, 9, 30));
  categorise(a, work, "Work", at(kToday, 9, 30));
  const RecordId workTag = a.s.store.findTag(PString("Work"));
  categoriesOf(a, AgendaKind::Notes) = only({}, true);
  std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countOf(today, plain), 1u);
  EXPECT_EQ(countOf(today, work), 0u);
  categoriesOf(a, AgendaKind::Notes) = only({workTag}, true);
  today = a.day(kToday);
  EXPECT_EQ(countOf(today, plain), 1u);
  EXPECT_EQ(countOf(today, work), 1u);
  RecordId gone{};
  gone[0] = 0x5A;
  categoriesOf(a, AgendaKind::Notes) = only({gone});
  today = a.day(kToday);
  EXPECT_EQ(countOf(today, plain), 1u);
  EXPECT_EQ(countOf(today, work), 1u);
}

// A task that is also an event is filtered as a task (tasks-without-notebooks
// D6, which replaces "follows Events" of pim-apps-ui D28's per-kind filters);
// agendaFilter() takes the stored categories.
TEST(PimAgenda, TimedTaskFollowsTasks) {
  Agenda a;
  const RecordId call = a.timedTask("Call", kToday, hm(14, 0));
  categorise(a, call, "Work", at(20261201, 9, 0));
  const RecordId workTag = a.s.store.findTag(PString("Work"));
  TimelineSettings settings;
  settings.categories[static_cast<uint8_t>(AgendaKind::Events)] = only({}, true);
  a.filter = agendaFilter(settings);
  EXPECT_EQ(countOf(a.day(kToday), call), 1u);
  categoriesOf(a, AgendaKind::Tasks) = only({}, true);
  EXPECT_EQ(countOf(a.day(kToday), call), 0u);
  categoriesOf(a, AgendaKind::Tasks) = only({workTag});
  EXPECT_EQ(countOf(a.day(kToday), call), 1u);
}

// The emulator report of 2026-12-16 (Tasks set to one category showed
// nothing): undated and overdue tasks in the ticked category are listed on
// today, others are not.
TEST(PimAgenda, TickedCategoryKeepsUndatedAndOverdueTasks) {
  Agenda a;
  const int64_t made = at(20261201, 9, 0);
  const RecordId bank = a.task("Call the bank", 0);
  const RecordId fence = a.task("Fix fence", kYesterday);
  const RecordId loft = a.task("Sort the loft", 0);
  categorise(a, bank, "h", made);
  categorise(a, fence, "h", made);
  categoriesOf(a, AgendaKind::Tasks) = only({a.s.store.findTag(PString("h"))});
  const std::vector<AgendaEntry> today = a.day(kToday);
  ASSERT_EQ(today.size(), 2u);
  EXPECT_EQ(today[0].item, fence);  // overdue, then undated
  EXPECT_EQ(today[1].item, bank);
  EXPECT_EQ(countOf(today, loft), 0u);
}

// A subtask takes its parent's category (D40) and so follows it; an
// anniversary follows Contacts as a birthday does.
TEST(PimAgenda, SubtasksAndAnniversaries) {
  Agenda a;
  const int64_t made = at(20261201, 9, 0);
  const RecordId fence = a.task("Fix fence", kToday);
  const RecordId posts = a.task("Buy posts", kToday);
  const RecordId other = a.task("Other", kToday);
  ASSERT_TRUE(a.s.store.addSubtask(fence, posts, RecordId{}));
  a.device.clock.now = made;
  ASSERT_TRUE(setCategoryWithSubtasks(a.s.store, fence, PString("Home")));
  a.device.clock.now = at(kToday, 11, 30);
  categoriesOf(a, AgendaKind::Tasks) = only({a.s.store.findTag(PString("Home"))});
  std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countOf(today, fence), 1u);
  EXPECT_EQ(countOf(today, posts), 1u);
  EXPECT_EQ(countOf(today, other), 0u);

  Item couple = store_test::withRoles("Sam", kRoleContact);
  couple.firstName = "Sam";
  couple.anniversary = 20101214;
  const RecordId sam = a.create(couple, at(20261101, 9, 0));
  categorise(a, sam, "Home", at(20261101, 9, 0));
  categoriesOf(a, AgendaKind::Contacts) = only({}, true);
  EXPECT_EQ(countKind(a.day(kTomorrow), Kind::Anniversary), 0u);
  categoriesOf(a, AgendaKind::Contacts) = only({a.s.store.findTag(PString("Home"))});
  EXPECT_EQ(countKind(a.day(kTomorrow), Kind::Anniversary), 1u);
}

// "Work" and "work" from two copies are one category: ticking either
// shows items with both, and liveAgendaCategories() keeps it once, as the
// tag findTag() picks.
TEST(PimAgenda, CaseDuplicateCategoriesAreOne) {
  store_test::Device device;
  device.clock.now = at(kToday, 9, 0);
  RecordId a, b, first, other;
  {
    store_test::Device::Session s(device);
    Item ia = store_test::withRoles("A", kRoleNote);
    Item ib = store_test::withRoles("B", kRoleNote);
    ASSERT_TRUE(s.store.createItem(ia));
    ASSERT_TRUE(s.store.createItem(ib));
    a = ia.id;
    b = ib.id;
    ASSERT_TRUE(s.store.tagItem(a, PString("Work")));
    first = s.store.findTag(PString("Work"));
  }
  {  // Another copy made its own "work" and tagged B with it.
    VersionClock versions(device.clock);
    Log log(device.card, versions, device.random);
    log.open();
    Tag tag;
    tag.id = first;
    tag.id[0] ^= 0x80;
    tag.name = PString("work");
    other = tag.id;
    Link link;
    link.id = first;
    link.id[1] ^= 0x55;
    link.from = b;
    link.to = tag.id;
    link.type = static_cast<uint8_t>(LinkType::HasTag);
    Entry entry;
    ASSERT_TRUE(encodeTag(tag, entry));
    ASSERT_TRUE(log.append(entry));
    ASSERT_TRUE(encodeLink(link, entry));
    ASSERT_TRUE(log.append(entry));
  }
  store_test::Device::Session s(device);
  const RecordId shown = s.store.findTag(PString("WORK"));
  const RecordId hidden = shown == first ? other : first;  // the one findTag() doesn't pick
  AgendaCategories stored = only({hidden, shown});
  RecordId gone{};
  gone[3] = 0x77;
  stored.tags.push_back(gone);
  const AgendaCategories live = liveAgendaCategories(s.store, stored);
  EXPECT_EQ(live.tags, (PVector<RecordId>{shown}));
  EXPECT_TRUE(liveAgendaCategories(s.store, only({gone})).all());

  AgendaFilter filter;
  filter.categories[static_cast<uint8_t>(AgendaKind::Notes)] = only({hidden});
  AgendaDay day;
  day.date = kToday;
  day.today = kToday;
  day.nowMinute = kNow;
  PVector<AgendaEntry> out;
  buildAgendaDay(s.store, EventTimes(kUtc, nullptr), filter, day, out);
  const std::vector<AgendaEntry> entries(out.begin(), out.end());
  EXPECT_EQ(countOf(entries, a), 1u);
  EXPECT_EQ(countOf(entries, b), 1u);
}

// tasks-without-notebooks D6: a task, and a task and event, are in no
// notebook, so the timeline notebooks don't hide them; the task categories
// still apply. A plain event outside the notebooks stays hidden.
TEST(PimAgenda, TasksShowWhateverTheNotebooks) {
  Agenda a;
  RecordId work{};
  ASSERT_TRUE(a.s.store.createNotebook("Work", RecordId{}, work));
  const RecordId pay = a.task("Pay rent", kToday);
  const RecordId call = a.timedTask("Call plumber", kToday, hm(14, 0));
  const RecordId gym = a.event("Gym", kToday, hm(7, 0));  // in the default notebook
  a.filter.notebooks.push_back(work);
  std::vector<AgendaEntry> today = a.day(kToday);
  EXPECT_EQ(countOf(today, pay), 1u);
  EXPECT_EQ(countOf(today, call), 1u);
  EXPECT_EQ(countOf(today, gym), 0u);
  categorise(a, pay, "Home", at(20261201, 9, 0));
  categorise(a, call, "Work", at(20261201, 9, 0));
  // The task with a time follows the task categories, not the event ones.
  categoriesOf(a, AgendaKind::Tasks) = only({a.s.store.findTag(PString("Work"))});
  categoriesOf(a, AgendaKind::Events) = only({a.s.store.findTag(PString("Home"))});
  today = a.day(kToday);
  EXPECT_EQ(countOf(today, pay), 0u);
  EXPECT_EQ(countOf(today, call), 1u);
  categoriesOf(a, AgendaKind::Tasks) = only({a.s.store.findTag(PString("Home"))});
  categoriesOf(a, AgendaKind::Events) = only({a.s.store.findTag(PString("Work"))});
  today = a.day(kToday);
  EXPECT_EQ(countOf(today, pay), 1u);
  EXPECT_EQ(countOf(today, call), 0u);
}
