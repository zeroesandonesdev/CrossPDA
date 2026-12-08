#if CROSSPDA_PIM

#include "TaskRows.h"

#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "PimListIcons.h"

namespace fui = freeink::ui;

namespace {

const fui::BitmapRef kLinkMark = fui::bitmapFromIcon(icon_pim_link_20);

constexpr int16_t kSide = 16;    // row padding at both ends
constexpr int16_t kIndent = 28;  // per subtask level
constexpr int16_t kBox = 24;
constexpr int16_t kGap = 10;

}  // namespace

bool fillTaskRow(const pim::PimStore& store, const pim::ui::TaskRow& task, const pim::ui::DateOrder order,
                 TaskRowView& out) {
  const pim::ItemSummary* summary = store.summary(task.id);
  if (summary == nullptr) return false;
  out.task = task;
  out.title = summary->title;
  out.linked = false;
  for (const pim::PimStore::LinkView& link : store.linksOf(task.id)) {
    if (link.type == pim::LinkType::Attached) out.linked = true;  // not tags or subtasks
  }
  out.due[0] = '\0';
  if (task.due != 0) {
    char date[pim::ui::kDateTextSize];
    pim::ui::formatDate(date, sizeof(date), task.due, pim::ui::DateStyle::DayMonth, order, pim::ui::kEnglishDateNames);
    if (task.missed) {
      snprintf(out.due, sizeof(out.due), tr(STR_PIM_MISSED_FORMAT), date);
    } else {
      snprintf(out.due, sizeof(out.due), "%s", date);
    }
  }
  out.progress[0] = '\0';
  if (task.progress.subtasks > 0) {
    snprintf(out.progress, sizeof(out.progress), "%u/%u", static_cast<unsigned>(task.progress.done),
             static_cast<unsigned>(task.progress.subtasks));
  }
  return true;
}

fui::Rect drawTaskRow(const PimScreen& owner, UiAppHost::UiScreen& screen, const TaskRowView& row,
                      const fui::Rect rect, const uint8_t indent) {
  auto& target = screen.target();
  const fui::TextStyle body = screen.theme().bodyText;
  const fui::TextStyle small = screen.theme().smallText;
  const int16_t bodyHeight = target.lineHeight(body.font);
  const int16_t smallHeight = target.lineHeight(small.font);
  const auto bodyY = static_cast<int16_t>(rect.y + (rect.height - bodyHeight) / 2);
  const auto smallY = static_cast<int16_t>(rect.y + (rect.height - smallHeight) / 2);
  const pim::ui::TaskRow& task = row.task;

  auto x = static_cast<int16_t>(rect.x + kSide + indent * kIndent);
  const fui::Rect box{x, static_cast<int16_t>(rect.y + (rect.height - kBox) / 2), kBox, kBox};
  target.stroke(box, fui::Paint::solid(fui::Color::Black), 2);
  if (task.done) {
    const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
    const fui::Point a{static_cast<int16_t>(box.x + 5), static_cast<int16_t>(box.y + kBox / 2)};
    const fui::Point b{static_cast<int16_t>(box.x + kBox / 2 - 1), static_cast<int16_t>(box.y + kBox - 6)};
    const fui::Point c{static_cast<int16_t>(box.x + kBox - 5), static_cast<int16_t>(box.y + 5)};
    target.line(a, b, 3, ink);
    target.line(b, c, 3, ink);
  }
  const bool tickable = pim::ui::taskTickable(task);
  if (!tickable) owner.greyOut(box);
  x = static_cast<int16_t>(x + kBox + kGap);

  const char priority[2] = {static_cast<char>('0' + std::min<uint8_t>(task.priority, 9)), '\0'};
  target.text(fui::Rect{x, bodyY, 18, bodyHeight}, priority, body);
  x = static_cast<int16_t>(x + 18 + kGap);

  auto right = static_cast<int16_t>(rect.x + rect.width - kSide);
  const auto rightText = [&](const char* text) {
    const int16_t width = target.measureText(small.font, text, small).width;
    right = static_cast<int16_t>(right - width);
    target.text(fui::Rect{right, smallY, width, smallHeight}, text, small);
    right = static_cast<int16_t>(right - kGap - 4);
  };
  if (row.due[0]) rightText(row.due);
  if (row.progress[0]) rightText(row.progress);
  if (row.linked) {
    right = static_cast<int16_t>(right - kLinkMark.width);
    target.bitmap(fui::Rect{right, static_cast<int16_t>(rect.y + (rect.height - kLinkMark.height) / 2),
                            static_cast<int16_t>(kLinkMark.width), static_cast<int16_t>(kLinkMark.height)},
                  kLinkMark, fui::BitmapMode::Center);
    right = static_cast<int16_t>(right - kGap);
  }
  const char* title = row.title.empty() ? tr(STR_PIM_UNTITLED) : row.title.c_str();
  if (right > x) target.text(fui::Rect{x, bodyY, static_cast<int16_t>(right - x), bodyHeight}, title, body);

  if (!tickable) return fui::Rect{};
  return fui::Rect{rect.x, rect.y, static_cast<int16_t>(box.x + kBox + kGap - rect.x), rect.height};
}

#endif  // CROSSPDA_PIM
