#pragma once

#if CROSSPDA_PIM

#include <PimSettingsRows.h>

#include <functional>

#include "PimScreen.h"

// The organiser's own settings pages (Settings > Organiser, Organiser
// buttons, Typing), saved in the store. Rows with choices open a popup;
// Notebook for highlights opens the notebook picker. The static helpers
// also serve the organiser rows shown in Settings' General and Controls
// (design D37).
class PimSettingsScreen final : public PimScreen {
 public:
  PimSettingsScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::SettingsPage page);

  static constexpr size_t kChoiceTextSize = 32;
  static const char* rowLabel(pim::ui::SettingRow row);
  // The current choice's text, in `buffer` when it has to be built.
  static const char* currentChoice(pim::ui::SettingRow row, char (&buffer)[kChoiceTextSize]);
  // Rows that open a page (Organiser buttons, Typing, Learned words, Today
  // and its two sub-pages, Calendar, Weather, Security) open it; false for
  // other rows.
  static bool openPage(GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::SettingRow row);
  // The row's choices in `screen`'s popup; `onChoice` runs on the loop task.
  static void showChoices(PimScreen& screen, pim::ui::SettingRow row, std::function<void(int)> onChoice);
  // Saves choice `index` of `row` in the store (logged if it fails).
  static void saveChoice(pim::ui::SettingRow row, int index);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void onEnterScreen() override;

 private:
  static constexpr freeink::ui::ActionId kRowAction = kFirstScreenAction;

  void openRow(pim::ui::SettingRow row);
  void editOwnerInfo();
  // Notebook for highlights: the notebook picker with None ("Default");
  // the choice is saved on return.
  void pickNotebook();
  void pickWordList();
  // Loop task: the highlights notebook's name for its row.
  void loadNotebookNames();
  // Today > Widgets and Today > Timeline (owner, 2026-12-11): a widget's
  // choices, and the timeline's notebooks. Changes are saved at once.
  void chooseWidgetAction(pim::ui::WidgetKind widget);
  static const char* widgetValue(pim::ui::WidgetKind widget, char (&buffer)[kChoiceTextSize]);
  void chooseWidgetOption(pim::ui::WidgetKind widget);
  static const char* widgetOption(pim::ui::WidgetKind widget, char (&buffer)[kChoiceTextSize]);
  void chooseTimelineNotebooks();
  // Timeline > Categories: page `page` of a kind's ticked list, line
  // `current` highlighted.
  void chooseAgendaCategories(pim::ui::AgendaKind kind, size_t page, int current);
  // Loop task: the Categories rows' text.
  void loadCategoriesText();
  // A Calendar view row: show or hide it, or move it in the view row.
  void chooseCalendarView(uint8_t view);
  // The PIN row (spec pim-security): set, change or remove it.
  void choosePin();
  // Loop task: the timeline notebooks' row text.
  void loadNotebooksText();
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::ui::SettingsPage page;
  // Read by the render task under RenderLock.
  pim::PString highlightNotebookName;  // the chosen notebook, or the default one
  pim::PString notebooksText;          // empty: every notebook
  pim::PString categoriesText[pim::ui::kAgendaKinds];  // by AgendaKind; empty: every category
};

#endif  // CROSSPDA_PIM
