#if CROSSPDA_PIM

#include "ProjectViewScreen.h"

#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "PimService.h"
#include "ProjectText.h"

namespace fui = freeink::ui;

ProjectViewScreen::ProjectViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const pim::RecordId& project, const pim::ui::AppSlot app)
    : PimRecordScreen("PimProjectView", renderer, mappedInput, app, project) {}

const char* ProjectViewScreen::title() const {
  if (!found) return tr(STR_PIM_PROJECTS);
  return name.empty() ? tr(STR_PIM_UNTITLED) : name.c_str();
}

void ProjectViewScreen::load() {
  pim::Item card;
  const bool ok =
      PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, card) && card.has(pim::kRoleProject) && !card.trashedAt;
  char text[kLines][kValueSize] = {};
  if (ok) {
    snprintf(text[0], kValueSize, "%s", project_text::statusText(card.shownProjectStatus()));
    snprintf(text[1], kValueSize, "%s", project_text::priorityText(card.shownProjectPriority()));
    project_text::dateText(card.projectStart.value_or(0), tr(STR_PIM_PROJECT_NO_DATE), text[2], kValueSize);
    project_text::dateText(card.projectTarget.value_or(0), tr(STR_PIM_PROJECT_NO_DATE), text[3], kValueSize);
  }
  {
    RenderLock lock;
    found = ok;
    name.swap(card.title);
    memcpy(values, text, sizeof(values));
  }
  requestUpdate();
}

int16_t ProjectViewScreen::drawSummary(UiScreen& screen, const fui::Rect area) {
  const char* const labels[kLines] = {tr(STR_PIM_PROJECT_STATUS), tr(STR_PIM_PRIORITY), tr(STR_PIM_PROJECT_START_DATE),
                                      tr(STR_PIM_PROJECT_TARGET_DATE)};
  const int16_t bodyHeight = screen.target().lineHeight(screen.theme().bodyText.font);
  const auto lineStep = static_cast<int16_t>(std::max<int16_t>(bodyHeight, kMinLineHeight) + kViewGap);
  auto y = static_cast<int16_t>(area.y + kViewTop);
  for (size_t i = 0; i < kLines; ++i, y = static_cast<int16_t>(y + lineStep)) {
    drawLabelled(screen, fui::Rect{area.x, y, area.width, lineStep}, labels[i], values[i]);
  }
  return static_cast<int16_t>(y - area.y);
}

void ProjectViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(content, tr(STR_PIM_PROJECT_GONE), style);
    return;
  }
  drawSummary(screen, content);
}

#endif  // CROSSPDA_PIM
