#pragma once

#if CROSSPDA_PIM

#include <PimNoteEdit.h>
#include <PimNoteLayout.h>

#include <string>

#include "PimRecordScreen.h"

// One note (spec pim-item-screens "Opening a record shows its content
// first", pim-text-entry "Markdown is shown lightly formatted"): the title,
// where a shared note came from and its linked items, then the formatted
// body, a page at a time (Previous and Next), on faint ruled lines. Tapping
// the title edits it; tapping the body opens it in the note editor with the
// caret at the tapped place, or below the text with empty lines down to it
// (spec "Tapping text places the caret").
// Tapping the first line of a checklist item ticks or unticks its box and
// saves the note. The page is kept in the history as a source offset, so
// Back returns to the same text after an edit. Details offers the same
// edits.
class NoteViewScreen final : public PimRecordScreen {
 public:
  NoteViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                 pim::ui::AppSlot app);

 protected:
  const char* title() const override;
  void onNew() override;
  void onDetails() override;
  void reload() override { load(); }
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  bool onButtonAction(pim::ui::ButtonAction action) override;

 private:
  static constexpr freeink::ui::ActionId kBoxAction = kFirstScreenAction;
  static constexpr freeink::ui::ActionId kTitleAction = kFirstScreenAction + 1;
  static constexpr freeink::ui::ActionId kBodyAction = kFirstScreenAction + 2;
  static constexpr uint8_t kMaxBoxes = 12;  // checklist items per page, within UiAppHost's tap areas

  // Loop task: reads the note, then swaps it in under RenderLock.
  void load();
  // Under RenderLock: shows `note`, keeping the page.
  void show(pim::Item& note, bool ok);
  void toggleBox(uint32_t block);
  enum class EditPart : uint8_t { Title, Body };
  // offset: Body only, the source byte the caret starts at (UINT32_MAX: the end).
  void edit(EditPart part, uint32_t offset = UINT32_MAX, int emptyLines = 0);
  void editBody();
  // The body editor, opened where the routed tap was.
  void editAtTap();
  // Keeps both texts if the note changed while the editor was open (a sync).
  void saveEdit(const std::string& text);
  void turnPage(uint32_t to);
  void drawLine(const pim::ui::LaidLine& line, int16_t left, int16_t top);
  static void onBoxEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onTitleEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onBodyEvent(const freeink::ui::ActionEvent& event, void* user);

  // Read by the render task under RenderLock.
  pim::PString noteTitle;
  pim::PString body;
  char source[96] = "";
  pim::ui::ParsedMarkdown parsed;
  uint32_t page = 0;
  bool layoutDirty = true;     // set by the loop task: lay out again
  uint32_t restoreOffset = 0;  // the history's page to show first, as a source offset
  // Loop task: what the open editor started from.
  pim::ui::NoteOpened opened;
  // Render task: laid out page by page as pages are shown.
  pim::ui::NoteLayout layout;
  // Written by the render task: where the body's text and the page start on screen.
  int16_t bodyLeft = 0;
  int16_t pageTop = 0;
  int16_t bodyStartY = 0;
};

#endif  // CROSSPDA_PIM
