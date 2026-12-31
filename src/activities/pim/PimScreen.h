#pragma once

#if CROSSPDA_PIM

#include <PimButtons.h>
#include <PimClock.h>
#include <PimFrameLayout.h>
#include <PimList.h>
#include <PimWake.h>

#include <atomic>

#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"

// Base of every organiser screen (design D1): draws the fixed frame from
// spec pim-appearance and routes its taps. The action bar starts with Back
// (design D28); subclasses fill the content area and name up to three more
// actions.
//
// title(), actionCount(), actionLabel() and buildContent() run on the render
// task; change what they read under RenderLock and return pointers that stay
// valid. The frame takes 1 of the 6 handlers and up to 10 of the 36 tap
// areas (UiAppHost), leaving 26 for the content.
//
// The status strip redraws on its own when the minute or a mark changes
// (design D7, D8): the whole screen is rebuilt but only the strip is pushed
// to the panel. Any other update request redraws the whole screen. The
// battery level is redrawn with the minute, not when it changes. A new day
// redraws the whole screen.
class PimScreen : public Activity, protected UiAppHost {
 public:
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  void requestUpdate(bool immediate = false) override;
  void requestUpdateAndWait() override;
  // Only the status strip opens the control centre (design D6).
  int controlCentreTapBand() const override { return pim::ui::kStatusStripHeight; }
  bool usesOrganiserButtons() const override { return true; }
  bool usesOrganiserDoubleTap() const override;
  // Call before the screen is shown: its first draw is a cleaning refresh
  // whatever the refresh setting (after waking, to clear the sleep image).
  void cleanFirstDraw() { cleanFirst = true; }
  // Call before the screen is shown, when it is pushed over another activity
  // (Share, and what is opened from it): Back then closes it, back to that
  // activity, and nothing on it leaves that activity: the app strip is off,
  // button actions other than page turns and the Home gesture do nothing.
  // Screens it pushes are opened over too (startActivityForResult()).
  void openOver() override { openedOver = true; }
  bool handleHomeGesture() override { return openedOver; }
  // A choice popup over this screen (CrossPoint's OptionPopup). While it is
  // open it takes every input; onSelect runs on the loop task. Loop task.
  void showOptions(const char* title, const char* const* labels, int count, int current,
                   std::function<void(int)> onSelect);
  // Greys what is drawn in `rect` by clearing every other pixel: the SDK
  // draws disabled icons and labels black on this renderer. Render task.
  void greyOut(freeink::ui::Rect rect) const;

 protected:
  PimScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput, pim::ui::AppSlot app);

  // Activity's, but what a screen opened over pushes is opened over too.
  void startActivityForResult(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler) {
    if (openedOver && activity) activity->openOver();
    Activity::startActivityForResult(std::move(activity), std::move(resultHandler));
  }

  // Action ids below this are the frame's; subclasses use this and above.
  static constexpr freeink::ui::ActionId kFirstScreenAction = 16;

  virtual const char* title() const = 0;  // never null
  // Draws the content area. The screen's layout area is already narrowed to
  // `content`. Register content handlers in onEnterScreen().
  virtual void buildContent(UiScreen& screen, freeink::ui::Rect content) {}
  virtual void onEnterScreen() {}
  // The screen's own actions, after Back unless showsBack() is false; those
  // that don't fit in pim::ui::kMaxActions slots are not drawn (and logged).
  // The Launcher, the root of the history, has no Back (design D40).
  virtual bool showsBack() const { return true; }
  static constexpr size_t kSearchMax = 64;  // typed search length
  virtual uint8_t actionCount() const { return 0; }
  virtual const char* actionLabel(uint8_t index) const { return ""; }
  // A disabled action is greyed and ignores taps.
  virtual bool actionEnabled(uint8_t /*index*/) const { return true; }
  // -1 or 1: the action is drawn as a left or right arrow, not its label.
  virtual int8_t actionArrow(uint8_t /*index*/) const { return 0; }
  virtual void onAction(uint8_t index) {}  // clear the tap flash first if it leaves the screen
  // Whether the title row shows the notebook picker (spec pim-navigation),
  // and what it says: the notebook, or All. Tasks puts its category filter
  // there instead (design D28), and the Calendar its Events / Tasks switch
  // (D36). Render task, like title().
  virtual bool filtersByNotebook() const { return true; }
  virtual const char* pickerLabel() const;
  // A tap on that slot. Here: opens the notebook picker, which changes
  // PIM_SERVICE.currentNotebook(appSlot()); onNotebookChanged() then runs on
  // the loop task. Tasks opens its category filter and the Calendar switches
  // mode instead, leaving the notebook alone.
  virtual void onNotebookPicker();
  virtual void onNotebookChanged() {}
  // A sync worker changed the store under this screen (background sync):
  // rebuild what was read from it. Lists rebuild as for a notebook change;
  // editors keep what is being typed. Loop task.
  virtual void onStoreChanged() { onNotebookChanged(); }
  // The notebook picker screen for this app (what onNotebookPicker() does
  // here). Loop task.
  void openNotebookPicker();
  // Notes (spec pim-navigation "Notebooks button and category filter"): a
  // Notebooks button left of the right slot, naming the notebook shown, that
  // opens the notebook picker; the right slot is then the category filter.
  virtual bool showsNotebooksButton() const { return false; }
  // Whether a tap on the title tab calls onTitleTap() (render task); the
  // Calendar's date opens the date picker there (spec "Calendar action bar").
  virtual bool titleTappable() const { return false; }
  virtual void onTitleTap() {}  // loop task
  // Lists filtered by category (design D40): the right slot's label (render
  // task), and its popup: All, None, the categories, paged with Previous and
  // Next (loop task; onNotebookChanged() runs after a choice).
  const char* categoryLabel() const;
  void pickCategoryFilter(size_t page = 0);
  // Spec pim-navigation "Creating inside a filter": gives a new item made in
  // this screen's app the category its list is filtered to. Loop task.
  void takeFilterCategory(const pim::RecordId& id);
  // A timer duration as a notice and the Clock show it: "25 min", or
  // "1:30" when it isn't whole minutes.
  static void timerDurationText(uint32_t seconds, char* out, size_t size);
  // Asks for a strip redraw when the minute or marks change; loop() calls it
  // first. A screen whose loop() returns early calls it itself.
  void checkStrip();
  // A small content area redrawn on its own, as the strip is, for a running
  // stopwatch or timer: requestLiveUpdate() (loop task) asks for it, and if
  // nothing else changed only liveArea() is pushed to the panel (with the
  // strip in the same push if it is due too). These pushes have their own
  // count (RefreshPolicy::onLivePush), so they never make the next tap
  // flash. Render task, after buildContent(); false: redraw the whole screen.
  virtual bool liveArea(freeink::ui::Rect& /*out*/) const { return false; }
  void requestLiveUpdate();
  // Drawn over the finished frame, on the render task (after the popup's
  // owner screen has drawn; the popup itself is drawn last).
  virtual void renderOverlay() {}
  // A wrapped message of up to six lines with an OK button; `onOk` runs when
  // OK is chosen. Loop task.
  void showMessage(const char* title, const char* message, std::function<void()> onOk = nullptr);
  // The choice popup itself, for code that drives an OptionPopup (CrossPoint's
  // settings rows). Create it before the screen is shown.
  OptionPopup& choicePopup();
  void ensurePopup();  // creates the popup, kept inside the content band
  // Whether a choice popup is open over this screen (loop task).
  bool popupShown() const { return popup && popup->isActive(); }
  // A Cancel (or `cancelLabel`) / `confirmLabel` popup with a wrapped
  // message of up to six lines; `onConfirm` runs on the loop task.
  void confirmAction(const char* title, const char* message, const char* confirmLabel, std::function<void()> onConfirm,
                     const char* cancelLabel = nullptr);
  // New and Quick note: the note editor, then the note in `notebook`, opened
  // in its view. Nothing is created if the editor is cancelled or the title is empty.
  // With `attachTo`, the note joins that project (`link` JoinProject,
  // pim-projects D11), otherwise is attached to that item, and is opened in
  // this screen's app, as linked items are (Link, New); without, made in
  // Notes it takes the list's category.
  enum class NewLink : uint8_t { Attach, JoinProject };
  void newNote(const pim::RecordId& notebook, const pim::RecordId& attachTo = pim::RecordId{},
               NewLink link = NewLink::Attach);
  // Search (design D34): the keyboard (with `again`, holding the last query),
  // then the results with `firstRole`'s group first (0: none), or with
  // `onlyFirst` only that group; with `again` they replace the current
  // results and keep the last search's groups.
  void startSearch(uint8_t firstRole, bool again = false, bool onlyFirst = false);
  // This screen's Search action and the mapped Search button.
  virtual void searchHere() { startSearch(searchRoleOf(appSlot())); }
  // The search keyboard, starting with `start`; `onQuery` gets the text
  // unless it is cancelled or blank. With `needsStore` (organiser records),
  // nothing happens while the store is closed.
  void askSearchText(const pim::PString& start, std::function<void(const pim::PString&)> onQuery,
                     bool needsStore = true);
  // The role whose group comes first when searching from `app`'s screens.
  static uint8_t searchRoleOf(pim::ui::AppSlot app);
  // New task: the keyboard, then the task in `notebook` (last subtask of
  // `parent` if given, with its category; with `attachTo`, joining that
  // project or attached to that item, as `link` says),
  // opened in its view in this screen's app. A top-level task made in Tasks
  // with no `attachTo`, or with `fromList` (the Tasks list's New joining
  // its chosen project, pim-projects D17), takes the list's category.
  void newTask(const pim::RecordId& notebook, const pim::RecordId& parent = pim::RecordId{},
               const pim::RecordId& attachTo = pim::RecordId{}, NewLink link = NewLink::Attach, bool fromList = false);
  // New contact (design D29): the first name, then the last name (either
  // may be empty, not both), in `notebook` (made in Contacts, with the list's
  // category); then `onCreated` with its id.
  void newContact(const pim::RecordId& notebook, std::function<void(const pim::RecordId&)> onCreated);
  // New project (pim-projects D11, D18): the title, then a project with no
  // notebook and no dates; then `onCreated`
  // with its id. Nothing is made if the keyboard is cancelled or left blank.
  void newProject(std::function<void(const pim::RecordId&)> onCreated);
  // Ticks or unticks `task` (for a repeating task, completes its missed or
  // next date), then calls `reload`. After the last open subtask, offers to
  // tick the parent (spec "Last subtask done"). Loop task.
  void tickTask(const pim::ui::TaskRow& task, std::function<void()> reload);
  // The date picker (DatePickerScreen), starting at `initial` (YYYYMMDD; 0
  // for today); `onDate` gets the date tapped, and is not called on Back.
  // Loop task.
  void pickDate(const char* title, uint32_t initial, std::function<void(uint32_t)> onDate);
  // A time: the hour, then its minutes (00, 15, 30, 45, and `current`'s own
  // if it is another), owner 2026-12-09; `step` (a divisor of 60, at least
  // 5) gives other steps. `current` (minutes from midnight) is offered
  // first. Loop task.
  void pickTime(const char* title, uint16_t current, std::function<void(uint16_t)> onTime, uint8_t step = 15);
  // Spec "New in the Calendar": types a title, then (if `start` is
  // negative) picks the start time, makes an appointment an hour long
  // (ending by 23:59) on `date` in `notebook` (with `attachTo`, joining
  // that project or attached to that item, as `link` says) and opens its view.
  void newAppointment(uint32_t date, const pim::RecordId& notebook, int start = -1,
                      const pim::RecordId& attachTo = pim::RecordId{}, NewLink link = NewLink::Attach);
  // The book read last whose file is still there, as Books' Continue
  // reading picks it: false if none. Used by the Open reader action.
  static bool bookBeingRead(std::string& path, std::string& title);
  // With a PIN set, the PIN pad titled `title`; `onRight` runs once the PIN
  // is entered. With none, `onRight` runs at once. Loop task.
  void askPin(const char* title, std::function<void()> onRight);
  // New PIN, then Confirm, then saved; `onSaved` runs if it was. `notice`
  // shows on the New PIN pad. Loop task.
  void chooseNewPin(std::function<void()> onSaved, const char* notice = nullptr);
  // Shows private records (after askPin()) or hides them, then `onChanged`.
  void togglePrivate(std::function<void()> onChanged);
  // True if content rows take long presses (they need fui::InputLongPress).
  // A long press elsewhere on the screen then counts as a tap.
  virtual bool usesLongPress() const { return false; }
  // A long press that no control takes, at (x, y). Return true if used;
  // otherwise it counts as a tap. Loop task.
  virtual bool onLongPressAt(int16_t /*x*/, int16_t /*y*/) { return false; }
  // After a touch reached a control or the frame (the action bar, a row).
  virtual void onTouchRouted() {}
  // While true, each touch frame (held frames too) goes to takeTouch()
  // before the controls; return true there to take it (a selection's
  // handles). Loop task.
  virtual bool wantsTouchFirst() const { return false; }
  virtual bool takeTouch(const freeink::ui::InputSnapshot& /*snap*/) { return false; }
  // Back: return true if handled; otherwise the screen history goes back
  // (or, opened over another activity, the screen closes).
  virtual bool onBack() { return false; }
  // Whether the Back action is live: a screen whose onBack() acts must say
  // so here. By default, whether the history has a screen behind this one.
  // Render task, like actionCount().
  virtual bool backEnabled() const;
  // False: the app strip is drawn empty and takes no taps (the lock screen,
  // and screens opened over another activity, which it would close).
  virtual bool appStripLive() const { return !openedOver; }
  // False: the status strip shows no marks, only the date, time and battery
  // (the lock screen). Render task.
  virtual bool showsStatusMarks() const { return true; }
  pim::ui::AppSlot appSlot() const { return currentApp; }
  bool isOpenedOver() const { return openedOver; }
  // Whether the strip shows this screen's app slot selected. Screens under the
  // Launcher (Clock, Settings, ...) share the first slot's app but are not
  // Today, so only Today itself selects it.
  virtual bool highlightsAppSlot() const { return currentApp != pim::ui::AppSlot::Today; }
  // Runs a button action, or an action bar entry that means the same.
  void runButtonAction(pim::ui::ButtonAction action);
  // A button action (design D5). Return true if handled; otherwise the frame
  // does what it can (going home, the book actions) and ignores the rest.
  virtual bool onButtonAction(pim::ui::ButtonAction action) { return false; }
  // A Left or Right hold, before its mapped action. Return true to use it
  // instead (the Calendar pages with it).
  virtual bool onSideHold(bool /*right*/) { return false; }

 private:
  // Created on first use, so screens without choices don't pay for it.
  std::unique_ptr<OptionPopup> popup;
  // The same for every screen (design D4): Today, or an app's list if it exists.
  void onAppSlot(pim::ui::AppSlot slot);
  // On any organiser screen, once a second: shows the notice of a timer that
  // has ended or an alarm or snooze that is due (spec pim-clock "Alarms and
  // timers notify on screen"). Skipped while a popup is open, so the notice
  // waits for it to close. No heap until a notice shows.
  void checkClockDue();
  void armNoticeFlash();
  void timerNotice();
  void alarmNotice(const pim::ui::DueAlarm& due);
  void eventNotice(const pim::ui::EventAlarm& due, const pim::ui::LocalTime& device);
  // The Back button and the Back action: onBack(), else the history.
  void goBack();
  // The action for this frame's button presses, or None; offers Left and
  // Right holds to onSideHold() first.
  pim::ui::ButtonAction pressedButtonAction();
  static void frameScreen(UiScreen& screen, void* user);
  void buildFrame(UiScreen& screen);
  void buildStatusStrip(UiScreen& screen, freeink::ui::Rect strip);
  // What the strip would show now, as pim::ui::statusStripKey.
  static uint32_t currentStripKey();
  static void onFrameEvent(const freeink::ui::ActionEvent& event, void* user);

  pim::ui::AppSlot currentApp;
  bool historyBehind = false;  // set on entry: the history has a screen behind this one
  uint32_t seenStoreRows = 0;  // PimService::storeRows() the screen was built from
  bool openedOver = false;     // see openOver()
  // Loop task: the UTC second of the last clock check.
  int64_t lastDueSecond = 0;
  // A notice's frontlight flash (spec pim-clock): armed by the loop, marked
  // drawn by render() once the notice is pushed, then flashed by the loop.
  static constexpr uint8_t kNoticeFlashNone = 0;
  static constexpr uint8_t kNoticeFlashArmed = 1;
  static constexpr uint8_t kNoticeFlashDrawn = 2;
  std::atomic<uint8_t> noticeFlash{kNoticeFlashNone};
  // Loop task: when it last compared the strip with the clock.
  unsigned long lastStripCheck = 0;
  // The key last asked for, so a slow refresh isn't requested twice.
  uint32_t requestedStripKey = 0;
  // Set by the loop's strip check; a render with only this pushes the strip.
  std::atomic<bool> stripTick{false};
  // Set by requestLiveUpdate(); like stripTick, for liveArea().
  std::atomic<bool> liveTick{false};
  // Set by requestUpdate(), so a tick can't hide this screen's own changes.
  std::atomic<bool> fullRedraw{true};
  // Render task: the strip key being drawn, and the screen visit drawn last
  // (ActivityManager::visit(); a change means another screen was shown).
  uint32_t buildingStripKey = 0;
  uint32_t renderedVisit = 0;
  bool drawnBefore = false;
  bool cleanFirst = false;
  // Written by the render task once the strip is on the panel.
  std::atomic<uint32_t> drawnStripKey{0};
};

#endif  // CROSSPDA_PIM
