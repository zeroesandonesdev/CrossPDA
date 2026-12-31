#pragma once

#if CROSSPDA_PIM

#include <I18n.h>
#include <PimProjects.h>

#include <atomic>

#include "PimRecordScreen.h"
#include "TaskRows.h"

// One project (pim-projects D11), laid out as the other record views: the
// tabs, then on the Overview the name, the summary lines and the
// description, then the members in a section per group (D9); each member
// tab lists one group with its app's rows. Left and Right turn the pages.
class ProjectViewScreen final : public PimRecordScreen {
 public:
  ProjectViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& project,
                    pim::ui::AppSlot app);

 protected:
  const char* title() const override { return tr(STR_PIM_PROJECTS); }
  void onNew() override;
  void onDetails() override;
  void reload() override { load(); }
  void onEnterScreen() override;
  void deleteEffectSentence(char* out, size_t size) const override;
  bool onButtonAction(pim::ui::ButtonAction action) override;
  void editPart(uint8_t part) override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  int64_t pageAnchorTime() const override;
  void restorePageAnchor(int64_t time) override;
  void pageTurned() override { readCompanies(); }
  void renderOverlay() override {
    PimRecordScreen::renderOverlay();
    drawn = true;
  }

 private:
  // Details lines and the view's field taps; the summary lines are in this order.
  enum Part : uint8_t { kStatusPart, kPriorityPart, kStartPart, kTargetPart, kTitlePart, kDescriptionPart };
  // The tabs: Overview, then one per ProjectGroup (kTasksTab + the group).
  static constexpr uint8_t kTabs = 5;
  static constexpr uint8_t kOverview = 0;
  static constexpr uint8_t kTasksTab = 1;
  static constexpr uint8_t kContactsTab = kTasksTab + static_cast<uint8_t>(pim::ui::ProjectGroup::Contacts);
  // A tab's field tap: kFirstTab + the tab.
  static constexpr int16_t kFirstTab = 8;
  static_assert(kFirstTab > kDescriptionPart, "tab taps share kFieldAction with the parts");
  // The history anchor's time: the tab above the page (pageAnchorTime()).
  static constexpr int kTabShift = 16;
  static constexpr int64_t kPageMask = 0xFFFF;
  // Value: an index into `rows`, or on the Tasks tab into `tasks`.
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kFieldAction = kFirstScreenAction + 1;  // value: a Part or a tab
  static constexpr freeink::ui::ActionId kTickAction = kFirstScreenAction + 2;   // value: an index into `tasks`
  static constexpr size_t kLines = 4;                                            // the summary's
  static constexpr size_t kValueSize = 32;
  static constexpr size_t kDetailSize = pim::ui::kDateTextSize + 16;

  // One member row of the Overview, its text made when the project is read.
  struct Row {
    pim::RecordId id{};
    uint32_t date = 0;  // events: the occurrence the view opens on
    pim::PString title;
    char detail[kDetailSize] = "";  // a task's due or missed date, an event's date and time or "Earlier"
    bool linked = false;            // a note with links, marked as in the Notes list
    pim::PString company;           // contacts: read only for the Contacts tab's page (readCompanies())
  };
  // The Events, Notes or Contacts tab's page, for fillListRow().
  struct ListPage {
    const ProjectViewScreen* view;
    size_t first;  // the page's first index in `rows`
    bool contacts;
  };

  // Loop task: reads the project and its groups (D9), then swaps them in
  // under RenderLock.
  void load();
  // The project `delta` places away in the Projects list, in this view's place.
  void openNeighbour(int delta);
  void newMember(int choice);
  void joinProject(const pim::RecordId& member);
  void editStatus();
  void editPriority();
  // Sets the start or target date (0: none); a target before the start is refused.
  void saveDate(bool target, uint32_t date);
  void editDescription();
  // `group`: a ProjectGroup, whose role opens the item.
  void showRowMenu(const pim::RecordId& id, size_t group, uint32_t date);
  void showTab(uint8_t shown);
  // The member tab's paging for `count` rows, from the frame (either task).
  pim::ui::TabPages tabPaging(size_t count, bool taskTab) const;
  // Loop task: the companies of the contacts on the Contacts tab's page.
  void readCompanies();
  static void fillListRow(void* context, uint16_t index, freeink::ui::ListItem& item);
  void drawTabs(UiScreen& screen, freeink::ui::Rect row);
  void drawRow(UiScreen& screen, const Row& row, freeink::ui::Rect rect);
  // A member tab under the tabs, from `top`, with its own pages.
  void drawMemberTab(UiScreen& screen, freeink::ui::Rect content, int16_t top);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onFieldEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onTickEvent(const freeink::ui::ActionEvent& event, void* user);

  // Loop task only: what Details starts from.
  pim::ProjectStatus status = pim::ProjectStatus::NotStarted;
  pim::ProjectPriority priority = pim::ProjectPriority::Medium;
  uint32_t startDate = 0;
  uint32_t targetDate = 0;

  // Written by the loop task under RenderLock; read by the render task.
  pim::PString name;
  pim::PString description;
  char values[kLines][kValueSize] = {};
  pim::PVector<Row> rows;                                   // the groups' rows one after another
  size_t groupStart[pim::ui::kProjectGroupCount + 1] = {};  // each group's first row in `rows`
  pim::PVector<TaskRowView> tasks;                          // the Tasks tab: members' open tasks, nested
  uint8_t tab = kOverview;                                  // kTasksTab + a ProjectGroup for a member tab
  // Render task only: this drawing's pages.
  pim::PVector<pim::ui::OverviewPage> pages;
  // Taps are ignored until the rows and lines they were drawn from are shown.
  std::atomic<bool> drawn{false};
};

#endif  // CROSSPDA_PIM
