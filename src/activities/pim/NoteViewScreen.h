#pragma once

#if CROSSPDA_PIM

#include <PimNoteLayout.h>

#include <string>

#include "PimScreen.h"

// One note (spec pim-item-screens "Opening a record shows its
// content first", pim-text-entry "Markdown is shown lightly formatted"): the
// title, where a shared note came from, then the formatted body, a page at a
// time (Previous and Next). Tapping the first line of a checklist item ticks
// or unticks its box and saves the note. The page is kept in the history as
// a source offset, so Back returns to the same text after an edit. Edit
// changes the title or adds a line with the keyboard (until task 7.2).
class NoteViewScreen final : public PimScreen {
 public:
  NoteViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                 pim::ui::AppSlot app);

 protected:
  const char* title() const override;
  bool filtersByNotebook() const override { return false; }
  uint8_t actionCount() const override { return 4; }
  const char* actionLabel(uint8_t index) const override;
  bool actionEnabled(uint8_t index) const override;
  void onAction(uint8_t index) override;
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  static constexpr freeink::ui::ActionId kBoxAction = kFirstScreenAction;
  static constexpr uint8_t kMaxBoxes = 12;  // checklist items per page, within UiAppHost's 24 tap areas

  // Loop task: reads the note, then swaps it in under RenderLock.
  void load();
  // Under RenderLock: shows `note`, keeping the page.
  void show(pim::Item& note, bool ok);
  void toggleBox(uint32_t block);
  enum class EditPart : uint8_t { Title, AddLine, Body };
  void edit(EditPart part);
  void saveEdit(EditPart part, const std::string& text);
  void turnPage(uint32_t to);
  void drawLine(const pim::ui::LaidLine& line, int16_t left, int16_t top) const;
  void drawMarker(const pim::ui::LaidLine& line, int16_t left, int16_t top) const;
  static void onBoxEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::RecordId item;
  pim::RecordId notebook;  // loop task: where New puts a note
  // Read by the render task under RenderLock.
  bool found = false;
  pim::PString noteTitle;
  pim::PString body;
  char source[96] = "";
  pim::ui::ParsedMarkdown parsed;
  uint32_t page = 0;
  bool layoutDirty = true;     // set by the loop task: lay out again
  uint32_t restoreOffset = 0;  // the history's page to show first, as a source offset
  // Render task: laid out page by page as pages are shown.
  pim::ui::NoteLayout layout;
};

#endif  // CROSSPDA_PIM
