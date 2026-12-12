#include <PimDateFormat.h>
#include <PimEventTime.h>
#include <PimRecurrence.h>
#include <PimTimeline.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <vector>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;
using Kind = TimelineRow::Kind;

namespace {

// Wednesday 6 January 2027, 11:40; the tests run in UTC.
constexpr uint32_t kToday = 20270106;
constexpr uint16_t kNow = 11 * 60 + 40;
const FixedOffsetTime kUtc;

int64_t at(uint32_t date, int hour, int minute) { return kUtc.join(date, static_cast<uint16_t>(hour * 60 + minute)); }

struct Timeline {
  store_test::Device device;
  store_test::Device::Session s{device};
  TimelineFilter filter;

  Timeline() { device.clock.now = at(kToday, 11, 40); }

  RecordId create(Item item, int64_t when) {
    device.clock.now = when;
    EXPECT_TRUE(s.store.createItem(item));
    device.clock.now = at(kToday, 11, 40);
    return item.id;
  }

  RecordId save(Item item, int64_t when) {
    device.clock.now = when;
    EXPECT_TRUE(s.store.saveItem(item));
    device.clock.now = at(kToday, 11, 40);
    return item.id;
  }

  // startMinute < 0: all day. endDate 0: one day.
  RecordId event(const char* title, uint32_t date, int startMinute, const char* rule = nullptr, uint32_t endDate = 0,
                 const RecordId& notebook = RecordId{}) {
    Item e = store_test::withRoles(title, kRoleEvent);
    e.startDate = date;
    if (endDate != 0) e.endDate = endDate;
    if (startMinute < 0) {
      e.allDay = true;
    } else {
      e.startTime = static_cast<uint16_t>(startMinute);
      e.endTime = static_cast<uint16_t>(startMinute + 60);
    }
    if (rule != nullptr) e.repeatRule = rule;
    e.notebook = notebook;
    return create(e, at(20261201, 9, 0));
  }

  RecordId task(const char* title, uint32_t due, const RecordId& notebook = RecordId{}) {
    Item t = store_test::withRoles(title, kRoleTask);
    if (due != 0) t.dueDate = due;
    t.notebook = notebook;
    return create(t, at(20261201, 9, 0));
  }

  TimelinePage page(const TimelineKey& anchor, bool forward, uint16_t rows = 12, TimelineStats* stats = nullptr) const {
    TimelineRequest request;
    request.anchor = anchor;
    request.forward = forward;
    request.maxRows = rows;
    request.today = kToday;
    request.nowMinute = kNow;
    TimelinePage out;
    buildTimelinePage(s.store, EventTimes(kUtc, nullptr), filter, request, out, stats);
    return out;
  }

  // Every entry from Now to the end of the reach, paging forward.
  std::vector<TimelineRow> allAhead(uint16_t rows = 12) const { return pageAll(nowKey(), true, rows); }

  // Every entry from Now back to the start of the reach, oldest first.
  std::vector<TimelineRow> allBehind(uint16_t rows = 12) const { return pageAll(nowKey(), false, rows); }

  std::vector<TimelineRow> pageAll(TimelineKey anchor, bool forward, uint16_t rows) const {
    std::vector<TimelineRow> out;
    for (int i = 0; i < 200; ++i) {
      const TimelinePage p = page(anchor, forward, rows);
      std::vector<TimelineRow> entries;
      for (const TimelineRow& r : p.rows) {
        if (r.kind != Kind::DayHeader) entries.push_back(r);
      }
      out.insert(forward ? out.end() : out.begin(), entries.begin(), entries.end());
      if (forward ? !p.moreAfter || p.reachesNow : !p.moreBefore || p.reachesNow) break;
      anchor = forward ? p.last : p.first;
    }
    return out;
  }
};

size_t countOf(const std::vector<TimelineRow>& rows, const RecordId& id) {
  size_t n = 0;
  for (const TimelineRow& r : rows) n += r.key.item == id ? 1 : 0;
  return n;
}

std::vector<TimelineKey> keysOf(const PVector<TimelineRow>& rows) {
  std::vector<TimelineKey> out;
  for (const TimelineRow& r : rows) out.push_back(r.key);
  return out;
}

std::vector<TimelineKey> keysOf(const std::vector<TimelineRow>& rows) {
  std::vector<TimelineKey> out;
  for (const TimelineRow& r : rows) out.push_back(r.key);
  return out;
}

}  // namespace

// Spec pim-item-screens: private records stay off the timeline until shown.
TEST(PimTimeline, PrivateEntriesShowOnlyWhenShown) {
  Timeline t;
  const RecordId lunch = t.event("Lunch", kToday, 13 * 60);
  Item secret = store_test::withRoles("Interview", kRoleEvent);
  secret.startDate = kToday;
  secret.startTime = 15 * 60;
  secret.endTime = 16 * 60;
  secret.isPrivate = true;
  const RecordId hidden = t.create(secret, at(20261201, 9, 0));
  const std::vector<TimelineRow> before = t.allAhead();
  EXPECT_EQ(countOf(before, lunch), 1u);
  EXPECT_EQ(countOf(before, hidden), 0u);
  t.s.store.setPrivateShown(true);
  EXPECT_EQ(countOf(t.allAhead(), hidden), 1u);
}

// Spec pim-timeline "Opening Today": Now first, then later entries for today, then tomorrow's.
TEST(PimTimeline, OpeningToday) {
  Timeline t;
  const RecordId morning = t.event("Stand-up", kToday, 9 * 60);
  const RecordId lunch = t.event("Lunch", kToday, 13 * 60);
  const RecordId tomorrow = t.event("Dentist", 20270107, 9 * 60);

  const TimelinePage p = t.page(nowKey(), true);
  ASSERT_EQ(p.rows.size(), 4u);
  EXPECT_EQ(p.rows[0].kind, Kind::DayHeader);
  EXPECT_EQ(p.rows[0].key.date, kToday);
  EXPECT_EQ(p.rows[1].key.item, lunch);
  EXPECT_EQ(p.rows[2].kind, Kind::DayHeader);
  EXPECT_EQ(p.rows[2].key.date, 20270107u);
  EXPECT_EQ(p.rows[3].key.item, tomorrow);
  EXPECT_FALSE(p.moreAfter);  // nothing else within reach

  // The stand-up has started: it is in the past, just above Now.
  const TimelinePage back = t.page(nowKey(), false);
  ASSERT_EQ(back.rows.size(), 2u);
  EXPECT_EQ(back.rows[1].key.item, morning);
  EXPECT_EQ(back.rows[1].key.side, 0);
}

// An all-day event today is ahead of Now, not behind it.
TEST(PimTimeline, AllDayTodayIsAhead) {
  Timeline t;
  const RecordId holiday = t.event("Holiday", kToday, -1);
  ASSERT_EQ(countOf(t.allAhead(), holiday), 1u);
  EXPECT_EQ(countOf(t.allBehind(), holiday), 0u);
  EXPECT_EQ(t.allAhead()[0].key.minute, -1);
}

// Spec pim-timeline "Empty day": Saturday's next header is Monday.
TEST(PimTimeline, EmptyDaysAreSkipped) {
  Timeline t;
  const RecordId saturday = t.event("Match", 20270109, 10 * 60);
  const RecordId monday = t.event("Work", 20270111, 9 * 60);
  const TimelinePage first = t.page(nowKey(), true, 2);
  ASSERT_EQ(first.rows.size(), 2u);
  EXPECT_EQ(first.rows[1].key.item, saturday);
  EXPECT_TRUE(first.moreAfter);

  const TimelinePage next = t.page(first.last, true, 2);
  ASSERT_EQ(next.rows.size(), 2u);
  EXPECT_EQ(next.rows[0].kind, Kind::DayHeader);
  EXPECT_EQ(next.rows[0].key.date, 20270111u);
  EXPECT_EQ(next.rows[1].key.item, monday);
}

// A page that stops part way through a day starts the next page with that day's header.
TEST(PimTimeline, SplitDayRepeatsItsHeader) {
  Timeline t;
  for (int i = 0; i < 3; ++i) t.event("Match", 20270109, (9 + i) * 60);
  const TimelinePage first = t.page(nowKey(), true, 3);
  ASSERT_EQ(first.rows.size(), 3u);  // header and two matches
  const TimelinePage next = t.page(first.last, true, 3);
  ASSERT_EQ(next.rows.size(), 2u);
  EXPECT_EQ(next.rows[0].kind, Kind::DayHeader);
  EXPECT_EQ(next.rows[0].key.date, 20270109u);
  EXPECT_EQ(next.rows[1].key.minute, 11 * 60);
}

// Spec pim-timeline "Busy note": five edits yesterday, one entry at the last.
TEST(PimTimeline, BusyNoteShowsOnceAtLastEdit) {
  Timeline t;
  const RecordId note = t.create(store_test::withRoles("Plan", kRoleNote), at(20270105, 8, 0));
  for (int i = 1; i <= 5; ++i) {
    Item item = store_test::fetch(t.s.store, note);
    item.body = std::string(static_cast<size_t>(i), 'x').c_str();
    t.save(item, at(20270105, 8 + i, 15));
  }
  const std::vector<TimelineRow> past = t.allBehind();
  ASSERT_EQ(past.size(), 1u);
  EXPECT_EQ(past[0].kind, Kind::Note);
  EXPECT_EQ(past[0].key.date, 20270105u);
  EXPECT_EQ(past[0].key.minute, 13 * 60 + 15);
}

// Spec pim-timeline "Completed task": under yesterday at 18:30, done.
TEST(PimTimeline, CompletedTaskAtCompletionTime) {
  Timeline t;
  const RecordId id = t.task("Order cones", 20270110);
  Item done = store_test::fetch(t.s.store, id);
  setDone(done, true, at(20270105, 18, 30));
  t.save(done, at(20270105, 18, 30));

  const std::vector<TimelineRow> past = t.allBehind();
  ASSERT_EQ(past.size(), 1u);
  EXPECT_EQ(past[0].kind, Kind::TaskDone);
  EXPECT_EQ(past[0].key.date, 20270105u);
  EXPECT_EQ(past[0].key.minute, 18 * 60 + 30);
  EXPECT_EQ(countOf(t.allAhead(), id), 0u);  // done: not on its due date

  // An edit after completion doesn't move a task that isn't a note.
  Item edited = store_test::fetch(t.s.store, id);
  edited.title = "Order more cones";
  t.save(edited, at(20270105, 20, 0));
  const std::vector<TimelineRow> after = t.allBehind();
  ASSERT_EQ(after.size(), 1u);
  EXPECT_EQ(after[0].key.minute, 18 * 60 + 30);
}

// Owner decision 2026-12-11: a note that is a done task shows once, as done,
// at the later of its edit and completion; a note that is an event shows as the event only.
TEST(PimTimeline, NoteThatIsTaskOrEventShowsOnce) {
  Timeline t;
  Item both = store_test::withRoles("Write report", kRoleNote | kRoleTask);
  const RecordId id = t.create(both, at(20270104, 9, 0));
  Item done = store_test::fetch(t.s.store, id);
  setDone(done, true, at(20270104, 17, 0));
  t.save(done, at(20270104, 17, 0));
  Item edited = store_test::fetch(t.s.store, id);
  edited.body = "Final";
  t.save(edited, at(20270105, 10, 0));

  Item meeting = store_test::withRoles("Meeting notes", kRoleNote | kRoleEvent);
  meeting.startDate = 20270105;
  meeting.startTime = 14 * 60;
  meeting.endTime = 15 * 60;
  const RecordId meetingId = t.create(meeting, at(20270105, 16, 0));

  const std::vector<TimelineRow> past = t.allBehind();
  ASSERT_EQ(countOf(past, id), 1u);
  ASSERT_EQ(countOf(past, meetingId), 1u);
  for (const TimelineRow& r : past) {
    if (r.key.item == id) {
      EXPECT_EQ(r.kind, Kind::TaskDone);
      EXPECT_EQ(r.key.date, 20270105u);  // the later edit
      EXPECT_EQ(r.key.minute, 10 * 60);
    } else {
      EXPECT_EQ(r.kind, Kind::Event);
      EXPECT_EQ(r.key.minute, 14 * 60);
    }
  }

  // Not done: a note at its edit.
  Item reopened = store_test::fetch(t.s.store, id);
  setDone(reopened, false, 0);
  t.save(reopened, at(20270105, 12, 0));
  const std::vector<TimelineRow> again = t.allBehind();
  ASSERT_EQ(countOf(again, id), 1u);
  for (const TimelineRow& r : again) {
    if (r.key.item == id) {
      EXPECT_EQ(r.kind, Kind::Note);
    }
  }
}

// Spec pim-timeline "Weekly training": every Saturday within a 90-day reach.
TEST(PimTimeline, WeeklyTrainingEverySaturdayInReach) {
  Timeline t;
  const RecordId training = t.event("Training", 20261205, 13 * 60, "FREQ=WEEKLY;BYDAY=SA");
  const std::vector<TimelineRow> ahead = t.allAhead();
  const uint32_t end = addDays(kToday, 90);
  size_t saturdays = 0;
  for (uint32_t d = kToday; d <= end; d = addDays(d, 1)) saturdays += weekdayOf(d) == 5 ? 1 : 0;
  EXPECT_EQ(countOf(ahead, training), saturdays);
  for (const TimelineRow& r : ahead) {
    EXPECT_EQ(weekdayOf(r.key.date), 5);
    EXPECT_EQ(r.occurrence, r.key.date);
    EXPECT_EQ(r.dayCount, 1);
  }
}

// Owner decision 2026-12-11: a multi-day event is under each of its days,
// with which day it is; one that started earlier shows on today.
TEST(PimTimeline, MultiDayEvents) {
  Timeline t;
  const RecordId camp = t.event("Camp", 20270108, -1, nullptr, 20270110);  // all day, Fri-Sun
  const RecordId trip = t.event("Trip", 20270105, 18 * 60, nullptr, 20270107);
  const RecordId fair = t.event("Fair", 20270104, -1, nullptr, 20270106);

  const std::vector<TimelineRow> ahead = t.allAhead();
  ASSERT_EQ(countOf(ahead, camp), 3u);
  for (const TimelineRow& r : ahead) {
    if (r.key.item != camp) continue;
    EXPECT_EQ(r.dayCount, 3);
    EXPECT_EQ(r.dayIndex, static_cast<uint16_t>(r.key.date - 20270108));
    EXPECT_EQ(r.occurrence, 20270108u);
    EXPECT_EQ(r.key.minute, -1);
  }
  // The all-day fair's last day is today, ahead of Now.
  ASSERT_EQ(countOf(ahead, fair), 1u);
  // The trip's later days: today (under way, so past) and tomorrow.
  ASSERT_EQ(countOf(ahead, trip), 1u);
  const std::vector<TimelineRow> past = t.allBehind();
  ASSERT_EQ(countOf(past, trip), 2u);
  ASSERT_EQ(countOf(past, fair), 2u);
  for (const TimelineRow& r : past) {
    if (r.key.item != trip) continue;
    EXPECT_EQ(r.key.minute, r.dayIndex == 0 ? 18 * 60 : -1);
    EXPECT_EQ(r.dayCount, 3);
  }

  // Overlapping occurrences of a daily three-day series keep distinct keys.
  Timeline d;
  const RecordId series = d.event("Shift", 20270107, -1, "FREQ=DAILY", 20270109);
  const std::vector<TimelineRow> rows = d.allAhead();
  std::vector<TimelineKey> keys = keysOf(rows);
  for (size_t i = 1; i < keys.size(); ++i) EXPECT_TRUE(keys[i - 1] < keys[i]);
  size_t onNinth = 0;
  for (const TimelineRow& r : rows) onNinth += r.key.item == series && r.key.date == 20270109 ? 1 : 0;
  EXPECT_EQ(onNinth, 3u);
}

// Spec pim-timeline "Undated task"; open tasks on their due date, a repeating
// one on its next date only; overdue ones on today, oldest first (owner decision 2026-12-11).
TEST(PimTimeline, TasksOnTheirDueDate) {
  Timeline t;
  const RecordId undated = t.task("Someday", 0);
  const RecordId due = t.task("Tax", 20270120);
  const RecordId late = t.task("Late", 20270104);
  const RecordId later = t.task("Later", 20270105);
  const RecordId oldest = t.task("Oldest", 20261220);
  Item bins = store_test::withRoles("Bins", kRoleTask);
  bins.dueDate = 20270112;  // none missed yet
  bins.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  const RecordId binsId = t.create(bins, at(20270101, 9, 0));
  const RecordId allDay = t.event("Holiday", kToday, -1);

  const std::vector<TimelineRow> ahead = t.allAhead();
  EXPECT_EQ(countOf(ahead, undated), 0u);
  EXPECT_EQ(countOf(ahead, due), 1u);
  EXPECT_EQ(countOf(ahead, binsId), 1u);
  // Today: the all-day event, then overdue tasks oldest first.
  ASSERT_GE(ahead.size(), 4u);
  EXPECT_EQ(ahead[0].key.item, allDay);
  EXPECT_EQ(ahead[1].key.item, oldest);
  EXPECT_EQ(ahead[2].key.item, late);
  EXPECT_EQ(ahead[3].key.item, later);
  for (int i = 1; i <= 3; ++i) {
    EXPECT_EQ(ahead[i].kind, Kind::TaskDue);
    EXPECT_EQ(ahead[i].key.date, kToday);
    EXPECT_LT(ahead[i].dueDate, kToday);
  }
  for (const TimelineRow& r : ahead) {
    if (r.key.item == due) {
      EXPECT_EQ(r.key.date, 20270120u);
    }
    if (r.key.item == binsId) {
      EXPECT_EQ(r.key.date, 20270112u);  // the first Tuesday
    }
  }
  EXPECT_EQ(countOf(t.allBehind(), undated), 0u);
}

// Spec pim-timeline: birthdays and anniversaries as all-day entries.
TEST(PimTimeline, BirthdaysAndAnniversaries) {
  Timeline t;
  Item bob = store_test::withRoles("Bob Smith", kRoleContact);
  bob.birthday = 19800120;
  bob.anniversary = 315;
  const RecordId id = t.create(bob, at(20270101, 9, 0));
  const std::vector<TimelineRow> ahead = t.allAhead();
  ASSERT_EQ(ahead.size(), 2u);
  EXPECT_EQ(ahead[0].kind, Kind::Birthday);
  EXPECT_EQ(ahead[0].key.date, 20270120u);
  EXPECT_EQ(ahead[0].key.minute, -1);
  EXPECT_EQ(ahead[1].kind, Kind::Anniversary);
  EXPECT_EQ(ahead[1].key.date, 20270315u);
  EXPECT_EQ(ahead[1].key.item, id);

  t.filter.birthdays = false;
  EXPECT_TRUE(t.allAhead().empty());
}

// 29 February falls on the 28th in a common year (shared with the Calendar).
TEST(PimTimeline, LeapDayBirthday) {
  Timeline t;
  Item leap = store_test::withRoles("Leap", kRoleContact);
  leap.birthday = 229;
  const RecordId id = t.create(leap, at(20270101, 9, 0));
  t.filter.daysAhead = 365;
  std::vector<TimelineRow> ahead = t.allAhead();
  ASSERT_EQ(countOf(ahead, id), 1u);
  EXPECT_EQ(ahead[0].key.date, 20270228u);
  EXPECT_EQ(yearlyDate(229, 2028), 20280229u);
  EXPECT_EQ(yearlyDate(229, 2027), 20270228u);
  EXPECT_EQ(yearlyDate(1301, 2027), 0u);
  EXPECT_EQ(yearlyDate(1200, 2027), 0u);
}

// Spec pim-timeline "Coaching only": that notebook and those below it, for every kind.
TEST(PimTimeline, CoachingOnly) {
  Timeline t;
  RecordId coaching;
  RecordId juniors;
  RecordId work;
  ASSERT_TRUE(t.s.store.createNotebook("Coaching", RecordId{}, coaching));
  ASSERT_TRUE(t.s.store.createNotebook("Juniors", coaching, juniors));
  ASSERT_TRUE(t.s.store.createNotebook("Work", RecordId{}, work));
  Item a = store_test::withRoles("Drills", kRoleNote);
  a.notebook = coaching;
  Item b = store_test::withRoles("Squad", kRoleNote);
  b.notebook = juniors;
  Item c = store_test::withRoles("Budget", kRoleNote);
  c.notebook = work;
  const RecordId drills = t.create(a, at(20270105, 9, 0));
  const RecordId squad = t.create(b, at(20270105, 10, 0));
  const RecordId budget = t.create(c, at(20270105, 11, 0));
  const RecordId session = t.event("Session", 20270108, 18 * 60, nullptr, 0, juniors);
  const RecordId review = t.event("Review", 20270108, 9 * 60, nullptr, 0, work);
  const RecordId kit = t.task("Order kit", 20270109, coaching);
  const RecordId report = t.task("Report", 20270109, work);
  Item parent = store_test::withRoles("Parent", kRoleContact);
  parent.birthday = 120;
  parent.notebook = juniors;
  Item client = store_test::withRoles("Client", kRoleContact);
  client.birthday = 121;
  client.notebook = work;
  const RecordId parentId = t.create(parent, at(20270101, 9, 0));
  const RecordId clientId = t.create(client, at(20270101, 9, 0));

  t.filter.notebooks.push_back(coaching);
  const std::vector<TimelineRow> past = t.allBehind();
  EXPECT_EQ(countOf(past, drills), 1u);
  EXPECT_EQ(countOf(past, squad), 1u);
  EXPECT_EQ(countOf(past, budget), 0u);
  const std::vector<TimelineRow> ahead = t.allAhead();
  EXPECT_EQ(countOf(ahead, session), 1u);
  EXPECT_EQ(countOf(ahead, review), 0u);
  EXPECT_EQ(countOf(ahead, kit), 1u);
  EXPECT_EQ(countOf(ahead, report), 0u);
  EXPECT_EQ(countOf(ahead, parentId), 1u);
  EXPECT_EQ(countOf(ahead, clientId), 0u);

  // A notebook that no longer exists is ignored; with none left, all show.
  RecordId gone{};
  gone[0] = 0xEE;
  t.filter.notebooks.clear();
  t.filter.notebooks.push_back(gone);
  EXPECT_EQ(countOf(t.allAhead(), review), 1u);
  t.filter.notebooks.push_back(coaching);
  EXPECT_EQ(countOf(t.allAhead(), review), 0u);
}

// Spec pim-timeline "Hide edited notes".
TEST(PimTimeline, HideEditedNotes) {
  Timeline t;
  t.create(store_test::withRoles("Plan", kRoleNote), at(20270105, 9, 0));
  const RecordId match = t.event("Match", 20270104, 10 * 60);
  t.filter.notes = false;
  const std::vector<TimelineRow> past = t.allBehind();
  ASSERT_EQ(past.size(), 1u);
  EXPECT_EQ(past[0].key.item, match);

  t.filter.pastEvents = false;
  EXPECT_TRUE(t.allBehind().empty());
}

// Trashed items are left out everywhere.
TEST(PimTimeline, TrashedItemsStayOut) {
  Timeline t;
  const RecordId note = t.create(store_test::withRoles("Plan", kRoleNote), at(20270105, 9, 0));
  const RecordId match = t.event("Match", 20270109, 10 * 60);
  const RecordId tax = t.task("Tax", 20270110);
  Item bob = store_test::withRoles("Bob", kRoleContact);
  bob.birthday = 120;
  const RecordId bobId = t.create(bob, at(20270101, 9, 0));
  for (const RecordId& id : {note, match, tax, bobId}) ASSERT_TRUE(t.s.store.trashItem(id));
  EXPECT_TRUE(t.allBehind().empty());
  EXPECT_TRUE(t.allAhead().empty());
}

// Spec pim-timeline "Default reach": paging stops at entries 30 days ago.
TEST(PimTimeline, DefaultReach) {
  Timeline t;
  const RecordId inside = t.create(store_test::withRoles("Old", kRoleNote), at(addDays(kToday, -30), 9, 0));
  const RecordId outside = t.create(store_test::withRoles("Older", kRoleNote), at(addDays(kToday, -31), 9, 0));
  const RecordId far = t.event("Far", addDays(kToday, 91), 9 * 60);
  const std::vector<TimelineRow> past = t.allBehind();
  EXPECT_EQ(countOf(past, inside), 1u);
  EXPECT_EQ(countOf(past, outside), 0u);
  EXPECT_EQ(countOf(t.allAhead(), far), 0u);

  const TimelinePage oldest = t.page(nowKey(), false);
  EXPECT_FALSE(oldest.moreBefore);
  EXPECT_FALSE(oldest.reachesNow);
}

// Paging forward through the past stops at Now and never shows the future.
TEST(PimTimeline, ForwardThroughThePastStopsAtNow) {
  Timeline t;
  for (int i = 1; i <= 10; ++i) t.create(store_test::withRoles("Log", kRoleNote), at(addDays(kToday, -i), 9, 0));
  t.event("Lunch", kToday, 13 * 60);
  t.event("Later", 20270108, 9 * 60);

  // From the start of the reach to Now: the same rows as back from Now.
  TimelineKey start;
  start.side = 0;
  start.date = addDays(kToday, -30);
  const std::vector<TimelineRow> forward = t.pageAll(start, true, 5);
  const std::vector<TimelineRow> backward = t.allBehind(5);
  EXPECT_EQ(forward.size(), 10u);
  EXPECT_EQ(keysOf(forward), keysOf(backward));

  // The last past page stops at Now with no future rows.
  TimelineKey recent;
  recent.side = 0;
  recent.date = addDays(kToday, -2);
  const TimelinePage p = t.page(recent, true, 12);
  EXPECT_TRUE(p.reachesNow);
  EXPECT_TRUE(p.moreAfter);
  for (const TimelineRow& r : p.rows) EXPECT_EQ(r.key.side, 0);
}

// Spec pim-timeline "Back to now" and "Open and return": the history keeps the
// request's anchor; one call with it and the same direction rebuilds the page.
TEST(PimTimeline, AnchorsRebuildThePage) {
  Timeline t;
  for (int i = 0; i < 20; ++i) t.event("Shift", addDays(kToday, i + 1), 9 * 60);
  for (int i = 1; i <= 20; ++i) t.create(store_test::withRoles("Log", kRoleNote), at(addDays(kToday, -i), 9, 0));

  // A later page: the history keeps the anchor it was built from.
  const TimelinePage opening = t.page(nowKey(), true, 6);
  const TimelinePage second = t.page(opening.last, true, 6);
  ASSERT_EQ(second.rows.size(), 6u);
  const ScrollAnchor kept = toAnchor(opening.last);
  EXPECT_EQ(fromAnchor(kept), opening.last);
  EXPECT_EQ(keysOf(t.page(fromAnchor(kept), true, 6).rows), keysOf(second.rows));

  // The first page on each side: Now packs to a zero anchor.
  EXPECT_EQ(toAnchor(nowKey()).time, 0);
  EXPECT_EQ(fromAnchor(ScrollAnchor{}), nowKey());
  EXPECT_EQ(keysOf(t.page(fromAnchor(toAnchor(nowKey())), true, 6).rows), keysOf(opening.rows));
  const TimelinePage firstPast = t.page(nowKey(), false, 6);
  EXPECT_EQ(keysOf(t.page(fromAnchor(toAnchor(nowKey())), false, 6).rows), keysOf(firstPast.rows));

  // A past page further back.
  const TimelinePage olderPast = t.page(firstPast.first, false, 6);
  ASSERT_FALSE(olderPast.rows.empty());
  EXPECT_EQ(keysOf(t.page(fromAnchor(toAnchor(firstPast.first)), false, 6).rows), keysOf(olderPast.rows));

  // Back from the first future page reaches Now.
  const TimelinePage up = t.page(opening.first, false, 6);
  EXPECT_TRUE(up.rows.empty());
  EXPECT_TRUE(up.reachesNow);
}

// Every kind of key survives the anchor packing.
TEST(PimTimeline, AnchorPackingRoundTrips) {
  TimelineKey key;
  key.item[0] = 9;
  for (uint8_t side : {0, 1}) {
    for (uint32_t date : {19700102u, 20270106u, 20991231u}) {
      for (int16_t minute : {-2, -1, 0, 1439}) {
        for (uint8_t order : {0, 6}) {
          for (uint32_t sub : {0u, 3u, 20000u}) {
            key.side = side;
            key.date = date;
            key.minute = minute;
            key.order = order;
            key.sub = sub;
            EXPECT_EQ(fromAnchor(toAnchor(key)), key);
            EXPECT_GT(toAnchor(key).time, 0);
          }
        }
      }
    }
  }
}

// FixedOffsetTime: dates and minutes either side of local midnight, -12:00 to +14:00.
TEST(PimTimeline, FixedOffsetRoundTrips) {
  for (int32_t offset = -720; offset <= 840; offset += 15) {
    const FixedOffsetTime zone(offset);
    for (uint32_t date : {20270101u, 20280229u, 20271231u}) {
      const int64_t midnight = zone.join(date, 0);
      uint32_t d = 0;
      uint16_t m = 0;
      zone.split(midnight, d, m);
      EXPECT_EQ(d, date);
      EXPECT_EQ(m, 0);
      zone.split(midnight + 60 * 1000, d, m);
      EXPECT_EQ(d, date);
      EXPECT_EQ(m, 1);
      zone.split(midnight - 60 * 1000, d, m);
      EXPECT_EQ(d, addDays(date, -1));
      EXPECT_EQ(m, 1439);
      EXPECT_EQ(zone.join(addDays(date, -1), 1439), midnight - 60 * 1000);
    }
  }
  EXPECT_EQ(FixedOffsetTime(60).join(20270101, 60), at(20270101, 0, 0));
}

// Spec pim-timeline "Paging far ahead": a page reads only windows near its
// anchor, so a page a year ahead costs the same as the first.
TEST(PimTimeline, PagesReadOnlyNearbyEntries) {
  Timeline t;
  t.filter.daysBack = 365;
  t.filter.daysAhead = 365;
  t.event("Daily", 20261201, 8 * 60, "FREQ=DAILY");
  // A note every day for the past year.
  for (int i = 1; i <= 365; ++i) t.create(store_test::withRoles("Log", kRoleNote), at(addDays(kToday, -i), 20, 0));

  TimelineStats firstStats;
  t.page(nowKey(), true, 12, &firstStats);
  TimelineKey farAnchor;
  farAnchor.date = addDays(kToday, 300);
  TimelineStats farStats;
  const TimelinePage far = t.page(farAnchor, true, 12, &farStats);
  ASSERT_EQ(far.rows.size(), 12u);
  EXPECT_LE(farStats.windows, firstStats.windows + 1);
  EXPECT_LE(farStats.windows, 2u);

  // Each note has two index entries (created, changed); each window reads
  // the index twice (done tasks, then notes). The whole index is 730+.
  constexpr size_t kPerWindow = 2 * 2 * 7;
  TimelineStats pastStats;
  const TimelinePage past = t.page(nowKey(), false, 12, &pastStats);
  ASSERT_GE(past.rows.size(), 10u);  // whole days only: a header and two entries
  EXPECT_LE(pastStats.windows, 2u);
  EXPECT_LE(pastStats.timedVisited, pastStats.windows * kPerWindow);
  TimelineKey oldAnchor;
  oldAnchor.side = 0;
  oldAnchor.date = addDays(kToday, -300);
  TimelineStats oldStats;
  const TimelinePage old = t.page(oldAnchor, false, 12, &oldStats);
  ASSERT_GE(old.rows.size(), 10u);
  EXPECT_LE(oldStats.windows, 2u);
  EXPECT_LE(oldStats.timedVisited, oldStats.windows * kPerWindow);
}

// A nearly empty year: windows double after each empty one, up to 56 days,
// so the whole reach takes 9 windows, not 52.
TEST(PimTimeline, SparseReachTakesFewWindows) {
  Timeline t;
  t.filter.daysBack = 365;
  t.filter.daysAhead = 365;
  const RecordId far = t.event("Far", addDays(kToday, 360), 9 * 60);
  const RecordId old = t.create(store_test::withRoles("Old", kRoleNote), at(addDays(kToday, -360), 9, 0));

  TimelineStats ahead;
  const TimelinePage a = t.page(nowKey(), true, 12, &ahead);
  ASSERT_EQ(a.rows.size(), 2u);
  EXPECT_EQ(a.rows[1].key.item, far);
  EXPECT_LE(ahead.windows, 9u);  // 7, 14, 28, then 56 days a window

  TimelineStats behind;
  const TimelinePage b = t.page(nowKey(), false, 12, &behind);
  ASSERT_EQ(b.rows.size(), 2u);
  EXPECT_EQ(b.rows[1].key.item, old);
  EXPECT_LE(behind.windows, 9u);
  // Two items (the note, and the event made a month ago) with two index entries each, read twice.
  EXPECT_LE(behind.timedVisited, 8u);
  std::printf("sparse: ahead %u windows, behind %u windows, %zu index entries visited\n", ahead.windows, behind.windows,
              behind.timedVisited);
}

// Owner decision 2026-12-11: a repeating task's missed date shows overdue on
// today (the store's missed rule, as in the Calendar); its next date doesn't show.
TEST(PimTimeline, MissedRepeatingTaskOnToday) {
  Timeline t;
  Item bins = store_test::withRoles("Bins", kRoleTask);
  bins.dueDate = 20261229;
  bins.repeatRule = "FREQ=WEEKLY;BYDAY=TU";
  const RecordId id = t.create(bins, at(20261201, 9, 0));
  const std::vector<TimelineRow> ahead = t.allAhead();
  ASSERT_EQ(countOf(ahead, id), 1u);
  EXPECT_EQ(ahead[0].key.date, kToday);
  EXPECT_EQ(ahead[0].dueDate, 20270105u);  // the latest missed Tuesday
  EXPECT_EQ(ahead[0].key.order, 3);        // overdue

  // Ticked: the next Tuesday.
  ASSERT_TRUE(t.s.store.handleTaskOccurrence(id, kToday, true));
  const std::vector<TimelineRow> after = t.allAhead();
  ASSERT_EQ(countOf(after, id), 1u);
  EXPECT_EQ(after[0].key.date, 20270112u);
  EXPECT_EQ(after[0].dueDate, 20270112u);
}

// Owner decision 2026-12-11: with its done or event rows filtered out, a note shows as a note.
TEST(PimTimeline, NoteFallsBackWhenItsRowsAreHidden) {
  Timeline t;
  const RecordId task = t.create(store_test::withRoles("Report", kRoleNote | kRoleTask), at(20270104, 9, 0));
  Item done = store_test::fetch(t.s.store, task);
  setDone(done, true, at(20270104, 17, 0));
  t.save(done, at(20270104, 17, 0));
  Item meeting = store_test::withRoles("Meeting notes", kRoleNote | kRoleEvent);
  meeting.startDate = 20270108;
  meeting.startTime = 14 * 60;
  meeting.endTime = 15 * 60;
  const RecordId event = t.create(meeting, at(20270105, 16, 0));

  t.filter.completedTasks = false;
  t.filter.pastEvents = false;
  t.filter.futureEvents = false;
  const std::vector<TimelineRow> past = t.allBehind();
  ASSERT_EQ(past.size(), 2u);
  EXPECT_EQ(past[0].key.item, task);
  EXPECT_EQ(past[0].kind, Kind::Note);
  EXPECT_EQ(past[0].key.minute, 17 * 60);  // its last edit
  EXPECT_EQ(past[1].key.item, event);
  EXPECT_EQ(past[1].kind, Kind::Note);
  EXPECT_EQ(past[1].key.minute, 16 * 60);
  EXPECT_TRUE(t.allAhead().empty());

  // With future events shown, the event note is its event row only.
  t.filter.futureEvents = true;
  EXPECT_EQ(countOf(t.allBehind(), event), 0u);
  EXPECT_EQ(countOf(t.allAhead(), event), 1u);
  // With notes hidden too, the done task doesn't show.
  t.filter.notes = false;
  EXPECT_EQ(countOf(t.allBehind(), task), 0u);
}

// A long gap, then five daily series: a window holds at most a page of rows.
TEST(PimTimeline, DenseWindowStaysBounded) {
  Timeline t;
  t.filter.daysAhead = 365;
  for (int i = 0; i < 5; ++i) t.event("Daily", addDays(kToday, 200), (8 + i) * 60, "FREQ=DAILY");
  TimelineStats stats;
  const TimelinePage p = t.page(nowKey(), true, 12, &stats);
  ASSERT_EQ(p.rows.size(), 12u);
  EXPECT_EQ(p.rows[0].key.date, addDays(kToday, 200));
  EXPECT_EQ(p.rows[1].key.minute, 8 * 60);
  EXPECT_LE(stats.maxCandidates, 12u);
  EXPECT_LE(stats.maxOccurrences, 5u * 56);
  std::printf("dense: %u windows, at most %zu occurrences and %zu candidates in a window\n", stats.windows,
              stats.maxOccurrences, stats.maxCandidates);
}

// 300 notes imported in one minute: a window still holds at most a page, and
// paging shows each once.
TEST(PimTimeline, BulkImportStaysBounded) {
  Timeline t;
  for (int i = 0; i < 300; ++i) t.create(store_test::withRoles("Imported", kRoleNote), at(20270105, 9, 0));
  TimelineStats stats;
  const TimelinePage p = t.page(nowKey(), false, 12, &stats);
  EXPECT_EQ(p.rows.size(), 12u);
  EXPECT_LE(stats.maxCandidates, 12u);
  const std::vector<TimelineRow> all = t.allBehind();
  EXPECT_EQ(all.size(), 300u);
  std::vector<TimelineKey> keys = keysOf(all);
  for (size_t i = 1; i < keys.size(); ++i) EXPECT_TRUE(keys[i - 1] < keys[i]);
}
