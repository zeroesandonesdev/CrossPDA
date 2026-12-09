#pragma once

#if CROSSPDA_PIM

#include <PimDateFormat.h>
#include <PimTaskEdit.h>

#include <atomic>

#include "PimRecordScreen.h"

// One event (spec pim-item-screens "Opening a record shows its content
// first"): title, day, time, repeat, location, due date if also a task,
// notes and linked items. Details as design D22 "As built (4.7)".
class EventViewScreen final : public PimRecordScreen {
 public:
  // `date`: the occurrence opened, for a repeating event (0 = its start).
  EventViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                  pim::ui::AppSlot app, uint32_t date);

 protected:
  const char* title() const override;
  void onNew() override;
  void onDetails() override;
  void reload() override { load(); }
  void onEnterScreen() override;
  void buildContent(UiScreen& screen, freeink::ui::Rect content) override;
  void renderOverlay() override { drawn = true; }

 private:
  static constexpr freeink::ui::ActionId kTitleAction = kFirstScreenAction;

  // Loop task: reads the event, then swaps its texts in under RenderLock.
  void load();
  enum class EditPart : uint8_t { Title, Date, Time, Repeat, Location, AddNote };  // Details order
  static const char* partLabel(EditPart part);
  void edit(EditPart part);
  void editDate();
  void typeStartDate();
  // Moves the event (the whole series until 4.8) and shows its new start.
  void moveTo(uint32_t date);
  void editTime();
  void editLocation();
  static void onEvent(const freeink::ui::ActionEvent& event, void* user);

  uint32_t occurrence;  // loop task; 0 after the date moves
  // Read by the render task under RenderLock.
  pim::PString eventTitle;
  pim::PString eventBody;
  char dayText[pim::ui::kDateTextSize] = "";
  char timeText[2 * pim::ui::kDateTextSize + 16] = "";
  const char* repeatText = "";  // a translated string, or "" if it doesn't repeat
  pim::PString locationText;
  char dueText[pim::ui::kDateTextSize + 32] = "";  // also a task: "Due Mon 7 Dec"
  std::atomic<bool> drawn{false};
  // Loop task.
  uint32_t shownDate = 0;  // the occurrence shown; edits change the whole series until 4.8
  uint16_t startTime = 0;
  uint16_t endTime = 0;
  bool timed = false;
  pim::ui::RepeatChoice repeat = pim::ui::RepeatChoice::None;
};

#endif  // CROSSPDA_PIM
