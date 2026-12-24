#if CROSSPDA_NEWS

#include "NewsStatus.h"

#include <I18n.h>

#include <cstdio>

namespace news_status {

namespace {

using news_fetch::State;

// The last refusal, until a refresh starts.
State refused = State::Idle;

const char* refusalText(const State state) {
  switch (state) {
    case State::Busy:
      return tr(STR_NEWS_RADIO_BUSY);
    case State::LowBattery:
      return tr(STR_NEWS_LOW_BATTERY);
    case State::NoWifi:
      return tr(STR_NEWS_NEEDS_WIFI);
    case State::NoMemory:
      return tr(STR_NEWS_NO_MEMORY);
    case State::Idle:
    case State::Running:
    case State::Done:
      break;
  }
  return nullptr;
}

const char* runErrorText(const news::RunError error) {
  switch (error) {
    case news::RunError::FeedsUnreadable:
      return tr(STR_NEWS_FEEDS_UNREADABLE);
    case news::RunError::FeedsNewer:
      return tr(STR_NEWS_FEEDS_NEWER);
    case news::RunError::NoFeeds:
      return tr(STR_NEWS_NO_FEEDS);
    case news::RunError::NoWifi:
      return tr(STR_NEWS_NO_WIFI_JOINED);
    case news::RunError::ClockUnset:
      return tr(STR_NEWS_CLOCK_UNSET);
    case news::RunError::Locked:
      return tr(STR_NEWS_LOCKED);
    case news::RunError::NoMemory:
      return tr(STR_NEWS_NO_MEMORY);
    case news::RunError::None:
    case news::RunError::Cancelled:
      break;
  }
  return nullptr;
}

// A failed feed's reason, in `buffer` when it needs the HTTP status.
const char* feedErrorText(const news::FeedResult& feed, char* buffer, const size_t size) {
  switch (feed.error) {
    case news::FeedError::Fetch:
      if (feed.status <= 0) return tr(STR_NEWS_ERR_NO_CONNECTION);
      snprintf(buffer, size, tr(STR_NEWS_ERR_HTTP_FORMAT), feed.status);
      return buffer;
    case news::FeedError::TooLarge:
      return tr(STR_NEWS_ERR_TOO_LARGE);
    case news::FeedError::Redirect:
      return tr(STR_NEWS_ERR_REDIRECT);
    case news::FeedError::NotFeed:
      return tr(STR_NEWS_ERR_NOT_FEED);
    case news::FeedError::Index:
      return tr(STR_NEWS_ERR_INDEX);
    case news::FeedError::OtherFeed:
      return tr(STR_NEWS_ERR_OTHER_FEED);
    case news::FeedError::Write:
      return tr(STR_NEWS_ERR_WRITE);
    case news::FeedError::NoMemory:
      return tr(STR_NEWS_ERR_NO_MEMORY);
    case news::FeedError::TimeLimit:
      return tr(STR_NEWS_ERR_TIME_LIMIT);
    case news::FeedError::Cancelled:
      return tr(STR_NEWS_ERR_CANCELLED);
    case news::FeedError::IndexFull:
      return tr(STR_NEWS_ERR_INDEX_FULL);
    case news::FeedError::None:
      break;
  }
  return nullptr;
}

// "3 new articles. Failed: BBC (HTTP 404), Blog (not a feed)".
void resultText(const news::RunResult& run, pim::PString& out) {
  char line[64];
  if (run.error == news::RunError::Cancelled) {
    snprintf(line, sizeof(line), tr(STR_NEWS_CANCELLED_FORMAT), static_cast<unsigned>(run.added));
  } else if (run.added == 0) {
    snprintf(line, sizeof(line), "%s", tr(STR_NEWS_NONE_NEW));
  } else if (run.added == 1) {
    snprintf(line, sizeof(line), "%s", tr(STR_NEWS_ADDED_ONE));
  } else {
    snprintf(line, sizeof(line), tr(STR_NEWS_ADDED_FORMAT), static_cast<unsigned>(run.added));
  }
  out = line;
  bool first = true;
  for (const news::FeedResult& feed : run.feeds) {
    // A cancelled run's unfinished feeds aren't failures.
    if (feed.error == news::FeedError::None || feed.error == news::FeedError::Cancelled) continue;
    char reason[24];
    const char* why = feedErrorText(feed, reason, sizeof(reason));
    if (first) {
      out.append(". ");
      out.append(tr(STR_NEWS_FAILED));  // "Failed:"
      out.append(" ");
    } else {
      out.append(", ");
    }
    first = false;
    out.append(feed.name.data(), feed.name.size());
    if (why != nullptr) {
      out.append(" (");
      out.append(why);
      out.append(")");
    }
  }
}

}  // namespace

State startRefresh() {
  const State state = news_fetch::start();
  refused = state == State::Running ? State::Idle : state;
  return state;
}

void statusText(pim::PString& out) {
  out.clear();
  const State state = news_fetch::state();
  if (state == State::Running) {
    refused = State::Idle;
    const news_fetch::Progress progress = news_fetch::progress();
    char line[64];
    if (progress.feeds == 0) {
      snprintf(line, sizeof(line), "%s", tr(STR_NEWS_REFRESHING));
    } else {
      snprintf(line, sizeof(line), tr(STR_NEWS_REFRESHING_FORMAT), static_cast<unsigned>(progress.feed + 1),
               static_cast<unsigned>(progress.feeds));
    }
    out = line;
    return;
  }
  if (const char* why = refusalText(refused)) {
    out = why;
    return;
  }
  if (state != State::Done) return;
  const news::RunResult& run = news_fetch::lastResult();
  if (const char* why = runErrorText(run.error)) {
    out = why;
    return;
  }
  resultText(run, out);
}

const char* shelfText(const news_shelf::Status status) {
  using news_shelf::Status;
  switch (status) {
    case Status::Busy:
      return tr(STR_NEWS_BUSY);
    case Status::PluginBusy:
      return tr(STR_NEWS_PLUGIN_BUSY);
    case Status::Unreadable:
      return tr(STR_NEWS_UNREADABLE);
    case Status::Newer:
      return tr(STR_NEWS_NEWER);
    case Status::Installing:
      return tr(STR_NEWS_INSTALLING);
    case Status::BadUrl:
      return tr(STR_NEWS_BAD_URL);
    case Status::Duplicate:
      return tr(STR_NEWS_DUPLICATE);
    case Status::Full:
      return tr(STR_NEWS_FULL);
    case Status::NotFound:
      return tr(STR_NEWS_CHANGED);
    case Status::WriteFailed:
      return tr(STR_PIM_NOT_SAVED);
    case Status::NoMemory:
      return tr(STR_NEWS_OUT_OF_MEMORY);
    case Status::Ok:
      break;
  }
  return "";
}

}  // namespace news_status

#endif  // CROSSPDA_NEWS
