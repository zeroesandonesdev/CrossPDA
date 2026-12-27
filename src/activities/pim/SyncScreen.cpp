#if CROSSPDA_PIM

#include "SyncScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimDateFormat.h>
#include <PimRecurrence.h>

#include <cstdio>
#include <cstring>

#include "PimEditorActivity.h"
#include "PimNavigation.h"
#include "PimRowText.h"
#include "PimService.h"
#include "PimSettingsScreen.h"
#if CROSSPDA_NEWS
#include "activities/news/NewsFetch.h"
#include "activities/news/NewsShelf.h"
#endif

namespace fui = freeink::ui;
using pim_sync_job::Failure;
using pim_sync_job::Kind;
using pim_sync_job::Stage;
using SyncOutcome = pim::sync::SyncResult::Outcome;
using PairOutcome = pim::sync::PairResult::Outcome;

bool SyncScreen::startOnOpen = false;

namespace {

constexpr unsigned long kPollMs = 250;
constexpr size_t kAddressMax = 63;

const char* refusalText(const pim::sync::Refusal refusal) {
  using pim::sync::Refusal;
  switch (refusal) {
    case Refusal::NotOpen:
      return tr(STR_PIM_SYNC_NO_STORE);
    case Refusal::NotPaired:
      return tr(STR_PIM_SYNC_NOT_PAIRED);
    case Refusal::Busy:
      return tr(STR_PIM_SYNC_BUSY);
    case Refusal::RadioInUse:
      return tr(STR_PIM_SYNC_RADIO_BUSY);
    case Refusal::LowBattery:
      return tr(STR_PIM_SYNC_LOW_BATTERY);
    case Refusal::NoWifi:
      return tr(STR_PIM_SYNC_NEEDS_WIFI);
    case Refusal::NoMemory:
    case Refusal::None:
      break;
  }
  return tr(STR_PIM_SYNC_NO_MEMORY);
}

const char* failureText(const Failure failure) {
  switch (failure) {
    case Failure::WifiFailed:
      return tr(STR_PIM_SYNC_NO_WIFI);
    case Failure::NotFound:
      return tr(STR_PIM_SYNC_NOT_FOUND);
    case Failure::NoConnection:
      return tr(STR_PIM_SYNC_NO_CONNECTION);
    case Failure::Handshake:
      return tr(STR_PIM_SYNC_NOT_PAIRED);
    case Failure::NeedsUpdating:
      return tr(STR_PIM_SYNC_NEEDS_UPDATE);
    case Failure::NoMemory:
      return tr(STR_PIM_SYNC_NO_MEMORY);
    case Failure::Cancelled:
      return tr(STR_PIM_SYNC_CANCELLED);
    case Failure::None:
      break;
  }
  return tr(STR_PIM_SYNC_FAILED);
}

// Protocol "Abort codes": what the user is told. `byHub`: the hub sent it.
void abortText(const pim::sync::AbortCode code, const bool byHub, const char* hub, char* out, const size_t size) {
  using pim::sync::AbortCode;
  const char* text = tr(STR_PIM_SYNC_FAILED);
  switch (code) {
    case AbortCode::Busy:
      text = tr(STR_PIM_SYNC_HUB_BUSY);
      break;
    case AbortCode::ProtocolVersion:
    case AbortCode::FormatVersion:
      text = tr(STR_PIM_SYNC_NEEDS_UPDATE);
      break;
    case AbortCode::LooksCopied:
      text = tr(STR_PIM_SYNC_LOOKS_COPIED);
      break;
    case AbortCode::NotPaired:
      text = tr(STR_PIM_SYNC_NOT_PAIRED);
      break;
    case AbortCode::CantStore:
      text = tr(STR_PIM_SYNC_CANT_STORE);
      break;
    case AbortCode::ClockAhead:
      // The hub refused our entries: our clock is ahead; we refused its.
      std::snprintf(out, size, byHub ? tr(STR_PIM_SYNC_OUR_CLOCK_FORMAT) : tr(STR_PIM_SYNC_THEIR_CLOCK_FORMAT), hub);
      return;
    default:
      break;
  }
  std::snprintf(out, size, "%s", text);
}

// "Today 09:14", "Yesterday", "3 days ago" or "Never".
void lastSyncText(const int64_t ms, char* out, const size_t size) {
  uint32_t today = 0;
  uint32_t nowSeconds = 0;
  if (ms <= 0) {
    std::snprintf(out, size, "%s", tr(STR_NEVER));
    return;
  }
  uint32_t date = 0;
  uint32_t seconds = 0;
  PimService::localTime(ms, date, seconds);
  if (!PIM_SERVICE.localNow(today, nowSeconds)) today = date;
  const int32_t days = pim::dayNumber(today) - pim::dayNumber(date);
  if (days <= 0) {
    char time[16];
    pim::ui::formatTime(time, sizeof(time), static_cast<uint16_t>(seconds / 60), pim_rows::clock24h(),
                        pim::ui::kEnglishDateNames);
    std::snprintf(out, size, "%s %s", tr(STR_PIM_TODAY), time);
  } else if (days == 1) {
    std::snprintf(out, size, "%s", tr(STR_PIM_YESTERDAY));
  } else {
    std::snprintf(out, size, tr(STR_PIM_SYNC_DAYS_AGO_FORMAT), static_cast<unsigned>(days));
  }
}

}  // namespace

SyncScreen::SyncScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimSync", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* SyncScreen::title() const { return mode == Mode::Advanced ? tr(STR_PIM_SYNC_ADVANCED) : tr(STR_PIM_SYNC); }

void SyncScreen::onEnterScreen() {
  pim_sync_job::setSyncScreenOpen(true);  // a background sync stops while this shows
  app.on(kRowAction, &SyncScreen::onRowEvent, this);
  const bool syncNow = startOnOpen;
  startOnOpen = false;         // one opening only, used or not
  if (pim_sync_job::busy()) {  // not normally reached: the screen holds the device while it runs
    RenderLock lock;
    mode = Mode::Busy;
    shownSent = UINT32_MAX;
    return;
  }
  if (pim_sync_job::state() == pim_sync_job::State::Done) pim_sync_job::finish();
  showList(Mode::List);
  if (syncNow && !pairingIds.empty()) startJob(pim_sync_job::Request{});
}

void SyncScreen::onExit() {
  pim_sync_job::setSyncScreenOpen(false);
  PimScreen::onExit();
}

void SyncScreen::showList(const Mode listMode) {
  pim::PVector<RowInfo> built;
  pim::PVector<pim::RecordId> ids;
  const bool open = PIM_SERVICE.isOpen();
  const bool writable = open && PIM_SERVICE.store().writable();
  if (listMode == Mode::List) {
    const pim::PVector<pim::Pairing>* pairings = open ? &PIM_SERVICE.store().syncPeers().pairings() : nullptr;
    const size_t count = pairings ? pairings->size() : 0;
    RowInfo now{Row::SyncNow, 0, pim::PString(tr(STR_PIM_SYNC_NOW)), pim::PString(), count > 0};
    built.push_back(now);
    built.push_back(RowInfo{Row::Wait, 0, pim::PString(tr(STR_PIM_SYNC_WAIT)), pim::PString(), count > 0});
    for (size_t i = 0; i < count && i < kMaxPairingRows; ++i) {
      const pim::Pairing& p = (*pairings)[i];
      char when[40];
      lastSyncText(p.lastSession, when, sizeof(when));
      built.push_back(RowInfo{Row::Pairing, static_cast<uint8_t>(ids.size()), p.name, pim::PString(when), true});
      ids.push_back(p.id);
    }
    built.push_back(RowInfo{Row::Pair, 0, pim::PString(tr(STR_PIM_SYNC_PAIR)), pim::PString(), writable});
    built.push_back(RowInfo{Row::AutoSync, 0, pim::PString(tr(STR_PIM_AUTO_SYNC)),
                            pim::PString(PimSettingsScreen::autoSyncText(PIM_SERVICE.settings().sync.mode)), open});
    built.push_back(RowInfo{Row::Advanced, 0, pim::PString(tr(STR_PIM_SYNC_ADVANCED)), pim::PString(">"), true});
  } else {
    built.push_back(RowInfo{Row::WithAddress, 0, pim::PString(tr(STR_PIM_SYNC_WITH_ADDRESS)), pim::PString(),
                            writable && PIM_SERVICE.store().syncPeers().pairings().size() > 0});
    built.push_back(RowInfo{Row::ResetIdentity, 0, pim::PString(tr(STR_PIM_SYNC_RESET_ID)), pim::PString(), writable});
    built.push_back(RowInfo{Row::Restore, 0, pim::PString(tr(STR_PIM_SYNC_RESTORE)), pim::PString(">"), writable});
  }
  {
    RenderLock lock;
    mode = listMode;
    rows.swap(built);
    lineCount = 0;
    bigText.clear();
    showsTryAgain = false;
    matchable = false;
    cancelling = false;
  }
  pairingIds.swap(ids);
  requestUpdate();
}

void SyncScreen::setLines(std::initializer_list<const char*> list) {
  RenderLock lock;
  lineCount = 0;
  for (const char* line : list) {
    if (line == nullptr || lineCount >= kMaxLines) continue;
    lines[lineCount++] = pim::PString(line);
  }
}

void SyncScreen::startJob(const pim_sync_job::Request& request) {
  lastRequest = request;
#if CROSSPDA_NEWS
  // A News refresh has the radio and its own TLS heap: it stops first.
  if (news_fetch::busy()) {
    {
      RenderLock lock;
      mode = Mode::Busy;
      rows.clear();
    }
    setLines({tr(STR_NEWS_STOPPING)});
    requestUpdateAndWait();
    news_shelf::stopRefresh(news_shelf::kStopWaitMs);
  }
#endif
  const pim::sync::Refusal refusal = pim_sync_job::start(request);
  if (refusal != pim::sync::Refusal::None) {
    showList(Mode::List);
    showMessage(tr(STR_PIM_SYNC), refusalText(refusal));
    return;
  }
  {
    RenderLock lock;
    mode = Mode::Busy;
    rows.clear();
    bigText.clear();
    matchable = false;
    cancelling = false;
    showsTryAgain = false;
  }
  shownStage = Stage::Joining;
  shownSent = UINT32_MAX;
  shownSyncs = 0;
  waitIdle = false;
  waitShown = false;
  setLines({tr(STR_CONNECTING_SAVED_WIFI)});
  app.clearTapFlash();
  requestUpdate();
}

void SyncScreen::loop() {
  if (mode == Mode::Busy && millis() - lastPoll >= kPollMs) {
    lastPoll = millis();
    pollJob();
  }
  PimScreen::loop();
}

void SyncScreen::pollJob() {
  if (pim_sync_job::state() != pim_sync_job::State::Running) {
    showResult();
    return;
  }
  pim_sync_job::serviceHold(!popupShown());  // Wait: the store for each session, never under a popup
  Stage stage = pim_sync_job::stage();
  uint32_t sent = 0;
  uint32_t received = 0;
  pim_sync_job::progress(sent, received);
  pim::PString waitHub;
  const uint16_t syncs = pim_sync_job::waitInfo(waitHub);
  const bool waitJob = lastRequest.kind == Kind::Wait;
  // Waiting lets the sleep timer run outside sessions: stop() sends Abort 7 and waits for store writes.
  waitIdle = waitJob && stage != Stage::Exchanging;
  const bool reconnecting = stage == Stage::Joining || stage == Stage::Finding || stage == Stage::Connecting;
  if (waitJob && waitShown && reconnecting) stage = shownStage;  // keeps the last wait text: no repaint
  if (stage == Stage::Waiting || stage == Stage::Unreachable || stage == Stage::NoWifi || stage == Stage::Exchanging) {
    waitShown = waitJob;
  }
  if (stage == shownStage && sent == shownSent && received == shownReceived && syncs == shownSyncs) return;
  const bool stageChanged = stage != shownStage || shownSent == UINT32_MAX;
  shownStage = stage;
  shownSent = sent;
  shownReceived = received;
  shownSyncs = syncs;
  const char* stopping = cancelling ? tr(STR_PIM_SYNC_STOPPING) : nullptr;
  switch (stage) {
    case Stage::Joining:
      setLines({tr(STR_CONNECTING_SAVED_WIFI), stopping});
      break;
    case Stage::Finding:
      setLines({lastRequest.kind == Kind::Pair ? tr(STR_PIM_SYNC_LOOKING) : tr(STR_PIM_SYNC_FINDING), stopping});
      break;
    case Stage::Connecting:
      setLines({tr(STR_CONNECTING), stopping});
      break;
    case Stage::Waiting: {
      char waiting[120];
      char done[48];
      char counts[48];
      if (waitHub.empty()) {
        std::snprintf(waiting, sizeof(waiting), "%s", tr(STR_PIM_SYNC_WAITING));
      } else {
        std::snprintf(waiting, sizeof(waiting), tr(STR_PIM_SYNC_WAITING_FORMAT), waitHub.c_str());
      }
      std::snprintf(done, sizeof(done), tr(STR_PIM_SYNC_WAIT_SYNCS_FORMAT), static_cast<unsigned>(syncs));
      std::snprintf(counts, sizeof(counts), tr(STR_PIM_SYNC_COUNTS_FORMAT), static_cast<unsigned>(sent),
                    static_cast<unsigned>(received));
      setLines(
          {waiting, tr(STR_PIM_SYNC_WAIT_HINT), syncs > 0 ? done : nullptr, syncs > 0 ? counts : nullptr, stopping});
      break;
    }
    case Stage::Unreachable:
      setLines({tr(STR_PIM_SYNC_UNREACHABLE), stopping});
      break;
    case Stage::NoWifi:
      setLines({tr(STR_PIM_SYNC_NO_WIFI), tr(STR_PIM_SYNC_RETRYING), stopping});
      break;
    case Stage::Exchanging: {
      char counts[48];
      std::snprintf(counts, sizeof(counts), tr(STR_PIM_SYNC_COUNTS_FORMAT), static_cast<unsigned>(sent),
                    static_cast<unsigned>(received));
      setLines({counts, stopping});
      break;
    }
    case Stage::Choosing: {
      if (!stageChanged) break;
      pim_sync_job::FoundHub found[pim_sync_job::kMaxFound];
      const size_t n = pim_sync_job::found(found, pim_sync_job::kMaxFound);
      pim::PVector<RowInfo> built;
      for (size_t i = 0; i < n; ++i) {
        built.push_back(
            RowInfo{Row::Found, static_cast<uint8_t>(i), found[i].name, pim::PString(found[i].address), true});
      }
      built.push_back(RowInfo{Row::Address, 0, pim::PString(tr(STR_PIM_SYNC_ENTER_ADDRESS)), pim::PString(), true});
      {
        RenderLock lock;
        rows.swap(built);
      }
      setLines({n == 0 ? tr(STR_PIM_SYNC_NONE_FOUND) : nullptr});
      break;
    }
    case Stage::Code: {
      if (!stageChanged) break;
      pim::PString hub;
      const uint32_t code = pim_sync_job::code(hub);
      char digits[12];
      std::snprintf(digits, sizeof(digits), "%03u %03u", static_cast<unsigned>(code / 1000),
                    static_cast<unsigned>(code % 1000));
      {
        RenderLock lock;
        rows.clear();
        bigText = pim::PString(digits);
        matchable = true;
      }
      setLines({hub.c_str(), tr(STR_PIM_SYNC_CHECK_CODE), nullptr, nullptr, tr(STR_PIM_SYNC_CODE_HINT)});
      break;
    }
  }
  if (stage != Stage::Choosing && stage != Stage::Code) {
    RenderLock lock;
    rows.clear();
    bigText.clear();
    matchable = false;
  }
  requestUpdate();
}

// Try again is offered after a failure, never after the user's own cancel.
bool SyncScreen::failed() const {
  const pim_sync_job::Outcome& out = pim_sync_job::outcome();
  if (out.failure != Failure::None) return out.failure != Failure::Cancelled;
  if (out.kind == Kind::Wait && !out.lastSyncStands) return false;  // a later wait went well
  if (out.kind == Kind::Pair) {
    const pim::sync::PairResult& p = out.pair;
    const bool userCancelled =
        p.outcome == PairOutcome::Cancelled && !p.byHub && p.reason == pim::sync::pair_cancel::kUser;
    return p.outcome != PairOutcome::Paired && !userCancelled;
  }
  return out.sync.outcome != SyncOutcome::Done && out.sync.outcome != SyncOutcome::Cancelled;
}

void SyncScreen::showResult() {
  const pim_sync_job::Outcome& out = pim_sync_job::outcome();
  const char* hub = out.hubName.empty() ? tr(STR_PIM_SYNC) : out.hubName.c_str();
  char first[200];
  char counts[48];
  char conflicts[48];
  char restored[48];
  const char* l[kMaxLines] = {};
  const bool leftWaiting = out.kind == Kind::Wait && out.waitEnd == pim::sync::WaitResult::Outcome::Left;
  if (out.failure == Failure::Cancelled && out.kind == Kind::Pair) {
    l[0] = tr(STR_PIM_SYNC_PAIR_CANCELLED);
  } else if (out.failure == Failure::Cancelled && out.kind == Kind::Wait) {
    l[0] = tr(STR_PIM_SYNC_WAIT_STOPPED);
  } else if (leftWaiting && !out.lastSyncStands) {  // the last session failed, but waiting went on
    l[0] = tr(STR_PIM_SYNC_WAIT_STOPPED);
    std::snprintf(counts, sizeof(counts), tr(STR_PIM_SYNC_WAIT_SYNCS_FORMAT), static_cast<unsigned>(out.syncs));
    l[1] = counts;
  } else if (out.failure != Failure::None) {
    l[0] = failureText(out.failure);
  } else if (out.kind == Kind::Pair) {
    const pim::sync::PairResult& p = out.pair;
    switch (p.outcome) {
      case PairOutcome::Paired:
        std::snprintf(first, sizeof(first), tr(STR_PIM_SYNC_PAIRED_FORMAT), hub);
        l[0] = first;
        break;
      case PairOutcome::Cancelled:
        switch (p.reason) {
          case pim::sync::pair_cancel::kCodesDiffer:
            l[0] = tr(STR_PIM_SYNC_CODES_DIFFER);
            break;
          case pim::sync::pair_cancel::kTimeout:
            l[0] = tr(STR_PIM_SYNC_PAIR_TIMEOUT);
            break;
          case pim::sync::pair_cancel::kUser:
            l[0] = tr(STR_PIM_SYNC_PAIR_CANCELLED);
            break;
          default:
            l[0] = tr(STR_PIM_SYNC_PAIR_FAILED);
            break;
        }
        break;
      case PairOutcome::VersionDiffers:
        l[0] = tr(STR_PIM_SYNC_NEEDS_UPDATE);
        break;
      case PairOutcome::StoreFailed:
        l[0] = tr(STR_PIM_SYNC_CANT_STORE);
        break;
      case PairOutcome::Lost:
        l[0] = tr(STR_PIM_SYNC_NO_CONNECTION);
        break;
    }
  } else {
    const pim::sync::SyncResult& r = out.sync;
    size_t n = 0;
    if (leftWaiting) l[n++] = tr(STR_PIM_SYNC_WAIT_STOPPED);  // then the last session's result
    switch (r.outcome) {
      case SyncOutcome::Done:
        l[n++] = tr(STR_PIM_SYNC_FINISHED);
        break;
      case SyncOutcome::Cancelled:
        l[n++] = tr(STR_PIM_SYNC_CANCELLED);
        break;
      case SyncOutcome::HubRefused:
      case SyncOutcome::DeviceRefused:
        abortText(r.code, r.outcome == SyncOutcome::HubRefused, hub, first, sizeof(first));
        l[n++] = first;
        break;
      case SyncOutcome::Lost:
        l[n++] = tr(STR_PIM_SYNC_LOST);
        break;
    }
    // Counts after a finished sync, or once records moved.
    if (r.outcome == SyncOutcome::Done || r.sent > 0 || r.received > 0) {
      std::snprintf(counts, sizeof(counts), tr(STR_PIM_SYNC_COUNTS_FORMAT), static_cast<unsigned>(r.sent),
                    static_cast<unsigned>(r.received));
      l[n++] = counts;
    }
    if (r.conflicts > 0) {
      std::snprintf(conflicts, sizeof(conflicts), tr(STR_PIM_SYNC_CONFLICTS_FORMAT),
                    static_cast<unsigned>(r.conflicts));
      l[n++] = conflicts;
    }
    if (r.restored > 0) {
      std::snprintf(restored, sizeof(restored), tr(STR_PIM_SYNC_RESTORED_FORMAT), static_cast<unsigned>(r.restored));
      l[n++] = restored;
    }
    if (r.clockSet && n < kMaxLines) l[n++] = tr(STR_PIM_SYNC_CLOCK_SET);
  }
  const bool tryAgain = failed();
  pim_sync_job::finish();  // sets the strip's mark and releases the store
  {
    RenderLock lock;
    mode = Mode::Result;
    rows.clear();
    bigText.clear();
    matchable = false;
    cancelling = false;
    showsTryAgain = tryAgain;
    lineCount = 0;
    for (const char* line : l) {
      if (line != nullptr) lines[lineCount++] = pim::PString(line);
    }
  }
  app.clearTapFlash();
  requestUpdate();
}

void SyncScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::ThemeTokens& theme = screen.theme();
  const int16_t lineHeight = pim::ui::kMinTouchSize;
  if (!rows.empty()) {
    fui::ListItem items[kMaxPairingRows + 5];
    const size_t count =
        rows.size() < sizeof(items) / sizeof(items[0]) ? rows.size() : sizeof(items) / sizeof(items[0]);
    // Found computers: the name with the address under it, so a long name fits.
    const bool twoLine = rows[0].row == Row::Found;
    const int16_t rowHeight = twoLine ? static_cast<int16_t>(lineHeight * 3 / 2) : lineHeight;
    for (size_t i = 0; i < count; ++i) {
      items[i].label = rows[i].label.c_str();
      const char* value = rows[i].value.empty() ? nullptr : rows[i].value.c_str();
      if (rows[i].row == Row::Found) {
        items[i].subtitle = value;
      } else {
        items[i].value = value;
      }
      items[i].enabled = rows[i].enabled;
      items[i].actionValue = static_cast<int16_t>(i);
    }
    fui::ListProps props;
    props.items = items;
    props.count = static_cast<uint16_t>(count);
    props.action = kRowAction;
    props.inputMask = fui::InputTouch;
    props.labelText = theme.bodyText;
    props.subtitleText = theme.smallText;
    props.valueText = theme.bodyText;
    props.rowHeight = rowHeight;
    props.rowGap = 0;
    props.separatorPaint = fui::Paint::solid(fui::Color::White);  // as the Settings pages
    props.textGap = 20;
    props.scrollIndicator = false;
    const fui::Rect top = screen.body();
    screen.list(props, static_cast<int16_t>(count * rowHeight));
    // The SDK draws disabled labels black on this renderer: grey them here.
    for (size_t i = 0; i < count; ++i) {
      if (!items[i].enabled) {
        greyOut(fui::Rect{top.x, static_cast<int16_t>(top.y + rowHeight * i), top.width, rowHeight});
      }
    }
    screen.takeTop(lineHeight / 2);
  }
  fui::TextStyle style = theme.bodyText;
  style.align = rows.empty() ? fui::TextAlign::Center : fui::TextAlign::Left;
  // Six lines: a clock message with a 64-byte computer name.
  style.maxLines = 6;
  if (rows.empty() && bigText.empty()) screen.takeTop(lineHeight);  // a little air above messages
  for (size_t i = 0; i < lineCount; ++i) {
    if (i == 2 && !bigText.empty()) {  // the code sits between its two lines
      fui::TextStyle large = theme.titleText;
      large.align = fui::TextAlign::Center;
      screen.target().text(screen.takeTop(lineHeight * 2), bigText.c_str(), large);
    }
    if (lines[i].empty()) continue;
    // Each line gets the height it wraps to, plus a gap.
    const int16_t width = screen.body().width;
    const int16_t height = fui::measureWrappedText(screen.target(), lines[i].c_str(), style, width).height;
    const fui::Rect r = screen.takeTop(static_cast<int16_t>(height + lineHeight / 3));
    screen.target().text(fui::Rect{r.x, r.y, r.width, height}, lines[i].c_str(), style);
  }
}

uint8_t SyncScreen::actionCount() const {
  switch (mode) {
    case Mode::Busy:
      return matchable ? 2 : 1;
    case Mode::Result:
      return showsTryAgain ? 2 : 1;
    default:
      return 0;
  }
}

const char* SyncScreen::actionLabel(const uint8_t index) const {
  if (mode == Mode::Busy) return index == 0 ? tr(STR_CANCEL) : tr(STR_PIM_SYNC_MATCH);
  return index == 0 ? tr(STR_DONE) : tr(STR_PIM_SYNC_TRY_AGAIN);
}

void SyncScreen::onAction(const uint8_t index) {
  app.clearTapFlash();
  if (mode == Mode::Busy) {
    if (index == 1 && matchable) {
      pim_sync_job::confirmCode(true);
      RenderLock lock;
      matchable = false;  // asked once
    } else {
      pim_sync_job::cancel();
      RenderLock lock;
      cancelling = true;
      shownSent = UINT32_MAX;  // redraw with the stopping line
    }
    requestUpdate();
    return;
  }
  if (mode == Mode::Result) {
    if (index == 1 && showsTryAgain) {
      startJob(lastRequest);
    } else {
      showList(Mode::List);
    }
  }
}

bool SyncScreen::onBack() {
  switch (mode) {
    case Mode::Busy:
      onAction(0);  // Cancel
      return true;
    case Mode::Result:
    case Mode::Advanced:
      showList(Mode::List);
      return true;
    case Mode::List:
      break;
  }
  return false;
}

bool SyncScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (mode == Mode::Busy) return true;  // nothing else opens
  if (action == pim::ui::ButtonAction::Sync) {
    if (mode != Mode::Result && !pairingIds.empty()) startJob(pim_sync_job::Request{});
    return true;
  }
  return false;
}

void SyncScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<SyncScreen*>(user);
  if (event.value < 0 || static_cast<size_t>(event.value) >= self->rows.size()) return;
  const RowInfo row = self->rows[event.value];
  if (!row.enabled) return;
  self->app.clearTapFlash();
  self->onRow(row);
}

void SyncScreen::onRow(const RowInfo& row) {
  switch (row.row) {
    case Row::SyncNow:
      startJob(pim_sync_job::Request{});
      return;
    case Row::Wait: {
      pim_sync_job::Request request;
      request.kind = Kind::Wait;
      startJob(request);
      return;
    }
    case Row::Pairing:
      pairingMenu(row.index);
      return;
    case Row::Pair: {
      pim_sync_job::Request request;
      request.kind = Kind::Pair;
      startJob(request);
      return;
    }
    case Row::AutoSync:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenSyncSettings);
      return;
    case Row::Advanced:
      showList(Mode::Advanced);
      return;
    case Row::WithAddress:
      chooseComputer();
      return;
    case Row::ResetIdentity:
      resetIdentity();
      return;
    case Row::Restore:
      PimNavigation::openScreen(renderer, mappedInput, PimNavigation::kScreenRestore);
      return;
    case Row::Found:
      pim_sync_job::choose(row.index);
      return;
    case Row::Address:
      typeAddress(Kind::Pair, pim::RecordId{}, pim::PString());
      return;
  }
}

void SyncScreen::pairingMenu(const uint8_t index) {
  if (index >= pairingIds.size()) return;
  menuLabels[0] = tr(STR_PIM_SYNC_NOW);
  menuLabels[1] = tr(STR_PIM_SYNC_REMOVE_PAIRING);
  const pim::RecordId id = pairingIds[index];
  for (const RowInfo& row : rows) {
    if (row.row == Row::Pairing && row.index == index) menuTitle = row.label;  // the popup keeps the title's pointer
  }
  showOptions(menuTitle.c_str(), menuLabels, 2, 0, [this, id](const int choice) {
    if (choice == 0) {
      pim_sync_job::Request request;
      request.pairing = id;
      startJob(request);
      return;
    }
    if (choice != 1) return;
    confirmAction(menuTitle.c_str(), tr(STR_PIM_SYNC_REMOVE_CONFIRM), tr(STR_PIM_REMOVE), [this, id] {
      PIM_SERVICE.storeGate().endBackgroundSessions();  // one still running ends at its next step
      if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().syncPeers().removePairing(id)) {
        showMessage(tr(STR_PIM_SYNC), tr(STR_PIM_SYNC_CANT_STORE));
      }
      showList(Mode::List);
    });
  });
}

// Computer address: with more than one pairing the computer is picked
// first, as the typed address is tried with that pairing's key only.
void SyncScreen::chooseComputer() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::PVector<pim::Pairing>& pairings = PIM_SERVICE.store().syncPeers().pairings();
  if (pairings.empty()) return;
  if (pairings.size() == 1) {
    typeAddress(Kind::Sync, pairings[0].id, pairings[0].address);
    return;
  }
  const size_t count = pairings.size() < kMaxPairingRows ? pairings.size() : kMaxPairingRows;
  menuNames.clear();
  for (size_t i = 0; i < count; ++i) menuNames.push_back(pairings[i].name);
  for (size_t i = 0; i < count; ++i) menuLabels[i] = menuNames[i].c_str();
  showOptions(tr(STR_PIM_SYNC_ADDRESS), menuLabels, static_cast<int>(count), 0, [this](const int choice) {
    if (choice < 0 || !PIM_SERVICE.isOpen()) return;
    const pim::PVector<pim::Pairing>& list = PIM_SERVICE.store().syncPeers().pairings();
    if (static_cast<size_t>(choice) >= list.size()) return;
    typeAddress(Kind::Sync, list[choice].id, list[choice].address);
  });
}

void SyncScreen::typeAddress(const Kind kind, const pim::RecordId pairing, const pim::PString& remembered) {
  auto keyboard = makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, tr(STR_PIM_SYNC_ADDRESS),
                                                       std::string(remembered.c_str()), PimEditorActivity::Mode::Title,
                                                       kAddressMax, false);
  if (!keyboard) {
    LOG_ERR("SYNC", "OOM: address keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, kind, pairing](const ActivityResult& result) {
    if (result.isCancelled) return;  // Pair: the job still waits in Stage::Choosing
    const std::string& text = std::get<KeyboardResult>(result.data).text;
    if (text.find_first_not_of(" \t") == std::string::npos) return;
    char host[24];
    uint16_t port = 0;
    if (!pim::sync::splitAddress(text.c_str(), host, sizeof(host), port, 1)) {
      showMessage(tr(STR_PIM_SYNC_ADDRESS), tr(STR_PIM_SYNC_ADDRESS_BAD));
      return;
    }
    if (kind == Kind::Pair) {
      pim_sync_job::chooseAddress(text.c_str());
      return;
    }
    // A good session stores the address with the pairing (protocol "Done").
    pim_sync_job::Request request;
    request.pairing = pairing;
    std::snprintf(request.address, sizeof(request.address), "%s", text.c_str());
    startJob(request);
  });
}

void SyncScreen::resetIdentity() {
  confirmAction(tr(STR_PIM_SYNC_RESET_ID), tr(STR_PIM_SYNC_RESET_CONFIRM), tr(STR_PIM_SYNC_RESET), [this] {
    if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().resetSyncIdentity()) {
      showMessage(tr(STR_PIM_SYNC_RESET_ID), tr(STR_PIM_SYNC_RESET_FAILED));
      return;
    }
    PIM_SERVICE.setStatusMark(pim::ui::StatusMark::SyncFailed, false);
    showList(Mode::List);
  });
}

#endif  // CROSSPDA_PIM
