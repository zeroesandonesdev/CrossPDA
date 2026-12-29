#pragma once

#if CROSSPDA_PIM

#include <PimSettingsRows.h>

#include <functional>

#include "PimScreen.h"
#include "PimTransfer.h"

// The organiser's own settings pages (Settings > Organiser, Organiser
// buttons, Typing, Agenda view, Weather, Security, Calendar, Launcher), saved in the
// store. Rows with choices open a popup; Notebook for highlights opens the
// notebook picker. The static helpers also serve the Organiser buttons and
// Typing rows shown in Settings > Controls and General (design D40).
class PimSettingsScreen final : public PimScreen {
 public:
  PimSettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::SettingsPage page);

  static constexpr size_t kChoiceTextSize = 32;
  static const char* rowLabel(pim::ui::SettingRow row);
  // The current choice's text, in `buffer` when it has to be built.
  static const char* currentChoice(pim::ui::SettingRow row, char (&buffer)[kChoiceTextSize]);
  // Rows that open a page (Organiser buttons, Typing, Learned words, Agenda
  // view, Calendar, Categories, Launcher, weather places) open it; false for other rows.
  static bool openPage(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::SettingRow row);
  // The row's choices in `screen`'s popup; `onChoice` runs on the loop task.
  static void showChoices(PimScreen& screen, pim::ui::SettingRow row, std::function<void(int)> onChoice);
  // Saves choice `index` of `row` in the store (logged if it fails).
  static void saveChoice(pim::ui::SettingRow row, int index);
  // An Automatic sync mode's name (SyncSettings::mode), for the Sync screen too.
  static const char* autoSyncText(uint8_t mode);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;
  // Previous and Next turn the page on a page with more rows than fit.
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;

  void openRow(pim::ui::SettingRow row);
  void editOwnerInfo();
  // Import and Export (specs pim-import, pim-export; PimTransfer).
  void chooseImport();
  void chooseExport();
  void chooseExportFormat(pim_transfer::ExportScope scope, const pim::RecordId& id);
  // Notebook for highlights: the notebook picker with None ("Default");
  // the choice is saved on return.
  void pickNotebook();
  void pickWordList();
  // Loop task: the highlights notebook's name for its row.
  void loadNotebookNames();
  // Agenda view > Notebooks: the notebooks shown. Saved at once.
  void chooseTimelineNotebooks();
  // Agenda view > Categories: page `page` of a kind's ticked list, line
  // `current` highlighted.
  void chooseAgendaCategories(pim::ui::AgendaKind kind, size_t page, int current);
  // Loop task: the Categories rows' text.
  void loadCategoriesText();
  // A Calendar view row: show or hide it, or move it in the view row.
  void chooseCalendarView(uint8_t view);
  // A Launcher row: show or hide the app, or move it.
  void chooseLauncherApp(pim::ui::LauncherApp app);
  // The PIN row (spec pim-security): set, change or remove it.
  void choosePin();
  // Automatic sync: the four modes, then a warning to confirm (D14).
  void chooseAutoSync();
  // Loop task: the timeline notebooks' row text.
  void loadNotebooksText();
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  // The page's name, without the page number title() adds.
  const char* pageTitle() const;
  // Shows the page holding `row`, if listed.
  void showPageOf(pim::ui::SettingRow row);

  pim::ui::SettingsPage page;
  // Under RenderLock: the page shown, and the rows that fit on one (set on entering).
  uint8_t shownPage = 0;
  uint8_t perPage = pim::ui::kSettingRowsPerPage;
  mutable char titleText[48] = "";  // render task: title() with the page
  // Read by the render task under RenderLock.
  pim::PString highlightNotebookName;                  // the chosen notebook, or the default one
  pim::PString notebooksText;                          // empty: every notebook
  pim::PString categoriesText[pim::ui::kAgendaKinds];  // by AgendaKind; empty: every category
};

#endif  // CROSSPDA_PIM
