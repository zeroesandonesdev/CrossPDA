#if CROSSPDA_PIM

#include "RestoreScreen.h"

#include <I18n.h>
#include <Logging.h>

#include <cstdio>
#include <cstring>

#include "PimService.h"

namespace fui = freeink::ui;

namespace {

constexpr int16_t kHintLines = 4;
constexpr int16_t kHintInset = 40;  // lines the text up with the row labels

// "2026-12-24-221000.log" as "2026-12-24 22:10", "(before update)" added
// for -update.log.
pim::PString backupLabel(const pim::PString& name) {
  const char* s = name.c_str();
  if (name.size() < 17) return name;
  char text[64];
  const bool update = std::strstr(s, "-update") != nullptr;
  std::snprintf(text, sizeof(text), "%.10s %.2s:%.2s%s%s%s", s, s + 11, s + 13, update ? " (" : "",
                update ? tr(STR_PIM_RESTORE_BEFORE_UPDATE) : "", update ? ")" : "");
  return pim::PString(text);
}

// "48 KB" or "1.2 MB". An item count would need a scan of the whole backup.
pim::PString sizeText(const uint64_t bytes) {
  char text[16];
  if (bytes < 1000 * 1024) {
    std::snprintf(text, sizeof(text), "%u KB", static_cast<unsigned>((bytes + 1023) / 1024));
  } else {
    const uint64_t tenths = (bytes * 10 + 512 * 1024) / (1024 * 1024);
    std::snprintf(text, sizeof(text), "%u.%u MB", static_cast<unsigned>(tenths / 10),
                  static_cast<unsigned>(tenths % 10));
  }
  return pim::PString(text);
}

}  // namespace

RestoreScreen::RestoreScreen(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : PimScreen("PimRestore", renderer, mappedInput, pim::ui::AppSlot::Today) {}

const char* RestoreScreen::title() const {
  if (!picking) return tr(STR_PIM_RESTORE);
  return latestMode ? tr(STR_PIM_RESTORE_LATEST) : tr(STR_PIM_RESTORE_BACKUP);
}

void RestoreScreen::onEnterScreen() { app.on(kRowAction, &RestoreScreen::onRowEvent, this); }

void RestoreScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  const fui::ThemeTokens& theme = screen.theme();
  fui::ListProps props;
  props.action = kRowAction;
  props.inputMask = fui::InputTouch;
  props.labelText = theme.bodyText;
  props.valueText = theme.bodyText;
  props.rowHeight = pim::ui::kMinTouchSize;
  props.rowGap = 0;
  props.separatorPaint = fui::Paint::solid(fui::Color::White);  // as the Settings pages
  props.scrollIndicator = false;
  if (restoring) {
    fui::TextStyle style = theme.bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(content, tr(STR_PIM_RESTORING), style);
    return;
  }
  if (picking) {
    if (labels.empty()) {
      fui::TextStyle style = theme.bodyText;
      style.align = fui::TextAlign::Center;
      screen.target().text(content, tr(STR_PIM_RESTORE_NONE), style);
      return;
    }
    fui::ListItem items[kMaxBackups];
    const size_t count = labels.size() < kMaxBackups ? labels.size() : kMaxBackups;
    for (size_t i = 0; i < count; ++i) {
      items[i].label = labels[i].c_str();
      items[i].value = sizes[i].empty() ? nullptr : sizes[i].c_str();
      items[i].actionValue = static_cast<int16_t>(i);
    }
    props.items = items;
    props.count = static_cast<uint16_t>(count);
    screen.list(props);
    return;
  }
  // The two modes, each a row with its explanation under it.
  fui::TextStyle hint = theme.smallText;
  hint.maxLines = kHintLines;
  const int16_t hintHeight = static_cast<int16_t>(kHintLines * pim::ui::kMinTouchSize * 2 / 3);
  const StrId labelIds[2] = {StrId::STR_PIM_RESTORE_LATEST, StrId::STR_PIM_RESTORE_BACKUP};
  const StrId hintIds[2] = {StrId::STR_PIM_RESTORE_LATEST_HINT, StrId::STR_PIM_RESTORE_BACKUP_HINT};
  for (int i = 0; i < 2; ++i) {
    fui::ListItem item;
    item.label = I18n::getInstance().get(labelIds[i]);
    item.value = ">";
    item.actionValue = static_cast<int16_t>(i);
    props.items = &item;
    props.count = 1;
    screen.list(props, pim::ui::kMinTouchSize);
    fui::Rect area = screen.takeTop(hintHeight, pim::ui::kMinTouchSize / 2);
    area.x = static_cast<int16_t>(area.x + kHintInset);
    area.width = static_cast<int16_t>(area.width - 2 * kHintInset);
    screen.target().text(area, I18n::getInstance().get(hintIds[i]), hint);
  }
}

void RestoreScreen::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<RestoreScreen*>(user);
  self->app.clearTapFlash();
  if (!self->picking) {
    if (event.value == 0 || event.value == 1) self->pickBackup(event.value == 0);
    return;
  }
  if (event.value >= 0 && static_cast<size_t>(event.value) < self->names.size()) self->restore(event.value);
}

void RestoreScreen::pickBackup(const bool latest) {
  pim::PVector<pim::PString> found;
  pim::PVector<pim::PString> shown;
  pim::PVector<pim::PString> bytes;
  if (PIM_SERVICE.isOpen()) {
    found = PIM_SERVICE.store().backups();
    if (found.size() > kMaxBackups) found.resize(kMaxBackups);
    for (const pim::PString& name : found) {
      shown.push_back(backupLabel(name));
      uint64_t size = 0;
      bytes.push_back(PIM_SERVICE.store().backupSize(name, size) ? sizeText(size) : pim::PString());
    }
  }
  {
    RenderLock lock;
    picking = true;
    latestMode = latest;
    names.swap(found);
    labels.swap(shown);
    sizes.swap(bytes);
  }
  requestUpdate();
}

bool RestoreScreen::onBack() {
  if (!picking) return false;
  {
    RenderLock lock;
    picking = false;
  }
  requestUpdate();
  return true;
}

void RestoreScreen::restore(const size_t index) {
  const pim::PString name = names[index];
  const char* question = latestMode ? tr(STR_PIM_RESTORE_CONFIRM_LATEST) : tr(STR_PIM_RESTORE_CONFIRM_BACKUP);
  confirmAction(title(), question, tr(STR_PIM_RESTORE), [this, name] {
    uint32_t date = 0;
    uint32_t seconds = 0;
    if (!PIM_SERVICE.isOpen() || !PIM_SERVICE.store().writable()) {
      showMessage(title(), tr(STR_PIM_SYNC_NO_STORE));
      return;
    }
    if (!PIM_SERVICE.localNow(date, seconds)) {  // the safety backup is named by date
      showMessage(title(), tr(STR_PIM_RESTORE_NO_CLOCK));
      return;
    }
    {
      RenderLock lock;
      restoring = true;
    }
    requestUpdateAndWait();
    PIM_SERVICE.saveLearnedWordsNow();
    // On the loop task: the screen shows only "Restoring..." meanwhile. The
    // time is logged to measure on hardware (HANDOVER.md).
    const unsigned long started = millis();
    const auto mode = latestMode ? pim::PimStore::RestoreMode::Latest : pim::PimStore::RestoreMode::FromBackup;
    PIM_SERVICE.storeGate().endBackgroundSessions();  // a background sync ends, not pauses
    const pim::PimStore::RestoreStatus status = PIM_SERVICE.store().restoreBackup(name, date, seconds, mode);
    LOG_INF("PIM", "Restore %s (%s): status %u in %lu ms", name.c_str(), latestMode ? "latest" : "backup",
            static_cast<unsigned>(status), millis() - started);
    if (status != pim::PimStore::RestoreStatus::Refused) PIM_SERVICE.reloadAfterStoreChange();
    const char* text = tr(STR_PIM_RESTORE_DONE);
    switch (status) {
      case pim::PimStore::RestoreStatus::Refused:
        text = tr(STR_PIM_RESTORE_REFUSED);
        break;
      case pim::PimStore::RestoreStatus::Unfinished:
        text = tr(STR_PIM_RESTORE_UNFINISHED);
        break;
      case pim::PimStore::RestoreStatus::Uncompacted:
        text = tr(STR_PIM_RESTORE_UNCOMPACTED);
        break;
      case pim::PimStore::RestoreStatus::Done:
        break;
    }
    {
      RenderLock lock;
      picking = false;
      restoring = false;
    }
    showMessage(title(), text);
  });
}

#endif  // CROSSPDA_PIM
