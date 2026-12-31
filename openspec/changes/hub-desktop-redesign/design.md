# Design: hub-desktop-redesign

Owner decisions of 2026-12-26, taken screen by screen in an OpenSpec explore
session after the owner sent three Palm Desktop screenshots (a day view with
small months and an Address / To Do side list, a tabbed New Address window, a
To Do table with a details pane). Each decision below names the owner's
choice; the options offered are listed where they matter. Items marked
*(default, owner to review)* were drafted afterwards with the defaults stated
and can change without changing the approach. Motivation and scope:
`proposal.md`; requirements: `specs/hub-app/spec.md` and
`specs/pim-sync/spec.md`.

## Context

- **The desktop app today** (`hub/desktop`, hub-sync groups 9-10): a sidebar
  (Notes, Tasks, Calendar, Contacts, Sync), list and editor panes, Compose
  Multiplatform 1.13, light and dark from the system. Colours already sit in
  one place (`LocalPalette` in `AppWindow.kt`); sizes, fonts, spacing and
  layouts are written inside each screen. Store work runs on `AppModel`'s
  worker under the server's `storeLock`; saves send typed fields with
  per-field baselines (hub-sync 9.2), so a sync never loses typed text.
- **Sync today** (`docs/pim-sync-protocol.md`): the device is the TLS-PSK
  client and starts every session; the hub listens (TCP 47321, UDP discovery
  47320). The hub takes its one-session lock and runs every Hello check when
  Hello arrives (`HubSync.hello`: D10 copy ID, D16 "looks copied", Inbox
  adoption). Keepalive every 10 s while busy, idle close after 30 s.
- **The device during a sync** (hub-sync D12): the sync worker owns the store
  (`PimService::holdForSync`), the Sync screen is the only screen, the loop
  task's alarm check, learned-word saves and wake planning skip the store.
  `PimStore` is not safe for two tasks at once.
- **Device limits** (X4 Pro, ESP32-S3): a TLS session holds about 40 KB of
  internal heap (`PimSyncJob.cpp` logs it after the handshake); the reader
  needs internal heap too. Flash: `x4pro` is 6,261,582 B, 95,410 B under the
  97% limit. USB power is visible through `HalGPIO::isUsbConnected()` and
  `wasUsbStateChanged()` (`lib/hal/HalGPIO.h`). The battery percentage comes
  from `HalPowerManager`.
- **Device Agenda** (pim-apps-ui D40, 24.4, 24.5): one continuous timeline of
  days around now; entries are alarms, timed tasks, events, birthdays and
  anniversaries, notes and contacts at their create or edit time, books read
  (`/CrossPDA/reading.log`), today's floating tasks at the current time, and a
  weather line. Reach and category filters live in settings area 3. Only
  settings areas 1 and 13 sync (hub-sync D13); alarms are area 2.

## Goals / Non-Goals

**Goals:**
- One window that reads like a classic desktop organiser, on today's styling.
- Any later change of look or arrangement touches one layer only.
- A sync the user can start from the desktop, and automatic sync whose cost
  the user chooses knowingly.
- Sync safety exactly as in hub-sync: no typed text lost, per-field merge
  unchanged.

**Non-Goals:**
- No record-format or merge changes; no new fields (Palm's name prefix,
  middle name, suffix, photo, second address, instant messaging, web address,
  Expense and Install are left out).
- Skin files do not change layouts.
- No hub-to-device connection: the device always connects.
- No timer wakes from deep sleep for sync: an asleep device does nothing.
- No change to device screens other than Sync and its settings.

## Decisions

### D1. Start screen: the Agenda, with a setting

Owner: the app opens on the desktop equivalent of the device's Agenda timeline
by default; **Tools > Options > Start in** offers Agenda, Calendar, Contacts,
Tasks, Notes. Desktop-only setting (the device chooses its own start through
its Home button mapping). Offered: Calendar Day (Palm's start), last used
app, Notes (today's start).

**Icon bar** order follows the device's app strip: Agenda, Calendar,
Contacts, Tasks, Notes; below a gap, Sync, with a badge while a device is
waiting or connected live.

### D2. The Agenda: one scrolling timeline

Owner: **one panel for now** (offered: timeline plus Palm's side panel;
device-style pages). A full-width timeline that scrolls continuously through
the reach's days and opens with now in view; **[<] / Now / [>]** jump a day,
like the device's arrows. Each day starts with a date line; rows show time,
an icon for the kind, the title and a short detail (events: time range and
place; tasks: category and priority); private items show a lock and are
hidden when private items are hidden; today's undated tasks sit under the
"now" line, as on the device; past days are muted.

Entries are the device's, from the synced store: events, birthdays and
anniversaries, timed tasks, today's floating tasks, notes and contacts at
their create or edit time. **Device-only, not shown:** clock alarms (settings
area 2, not synced), books read (the card's `reading.log`), the weather line
(until hub-sync group 14 brings weather from the hub). **Reach** (days back and
forward) and **category filters** are desktop settings (Options > Agenda),
because area 3 does not sync. The side panel can be added later as a
one-line layout change (D4).

### D3. Rows: single click selects, double-click opens

Owner (my recommendation accepted): everywhere a list or timeline shows
items, a single click selects (the status bar shows the item's details;
Delete, Copy and the right-click menu act on it), double-click or Enter opens
(an edit window for events, tasks and contacts; the Notes screen for a note),
and a task's checkbox ticks it off at once. Offered: single click opens, as on
the touch screen; rejected because a mouse opens things by accident and a row
could not be selected without opening it.

### D4. The interface is built in layers

Owner: the app must be easy to modify and reskin later. Five layers, each
using only the ones below it:

```
SKIN        colours (light/dark), fonts, text sizes, spacing, corners,
            row height, icon set
COMPONENTS  icon bar, toolbar, status bar, table, timeline row, small
            month, edit window, tabs, buttons, alphabet strip
PANELS      Agenda timeline, small months, side list, task table, contact
            table, notebook tree, note list, note pane, sync log, ...
            (each stands alone and gets its data and actions passed in)
LAYOUTS     a screen is an arrangement of panels, written in one place
            (Agenda = [timeline]; later [timeline | months + side list])
MODEL       AppModel, store, sync (unchanged)
```

Components read sizes and colours only from the skin; panels and layouts
contain no colours, font sizes or fixed sizes. A source test fails if a
colour or a text size literal appears outside the skin and components
packages. Packages: `ui/skin`, `ui/components`, `ui/panels`, `ui/layouts`;
`AppModel` stays the model.

**Why:** a new look edits the skin; adding the Agenda's side panel edits one
layout line; moving the icon bar touches one component. Without the rule,
each later change would go through every screen.

### D5. Skins: built-in skins and user skin files, look only

Owner: **both** (offered: in code only; files only), and skin files change
the **look only** (offered: look and layout).

- **Built-in skins** in code: Light and Dark, and "System" following the OS
  setting as now. Type-checked; always available.
- **User skin files:** `<skins>/<name>/skin.json` with optional SVG icons and
  font files beside it; `<skins>` is `%APPDATA%\CrossPDA\skins` on Windows
  and `skins/` under the store folder elsewhere. Picked in **Tools > Options
  > Skin**. A file names a built-in **base** and lists only what it changes
  (colours by role, font family and sizes, spacing, corner radius, row
  height, icon files by icon name); everything else comes from the base.
  Unknown keys are ignored; a bad value falls back to the base's for that key;
  an unreadable or missing file falls back to the base skin with a notice in
  the status bar, so the app always opens. Skins are read at start and when
  picked; no live reload.
- **Why look only:** a bad file can make the app look wrong but cannot break
  how it works; panels never need to cope with an arrangement a file
  invents. Layouts stay one place in code (D4), so moving them into files
  later is contained.
- The skin format is documented in `hub/README.md` with a sample skin.

### D6. Calendar: hour grid with the side panel

Owner: **A** (hour grid plus side panel; offered B, hour grid only).

- **Day:** Go to... (date picker), Today, previous and next day; an all-day row
  (all-day events, birthdays, anniversaries) over an hour grid with event
  boxes (title, time, place); on the right two small months (the shown month
  and the next; days with items in bold; a click shows that day) and below
  them a **Tasks | Contacts** list with a category filter and Look up. Tasks:
  due on the shown day plus overdue. Contacts: all, filtered by Look up. New
  event and Edit event buttons.
- **Week, Month, Year** tabs along the bottom; Year (twelve small months,
  days with items marked) is desktop-only. In Week, Month and Year a click
  picks a day and a double-click opens it in Day. *(default, owner to review)*
  Week: seven hour-grid columns with the all-day row; Month: a grid of days
  with titles and "+N more"; Year: as above.
- The device's **Events / Tasks switch** stays: in Tasks the grid shows tasks
  by due day (timed tasks at their time, the rest in the all-day row).

### D7. Tasks: table and an optional details pane

Owner: the details pane is **on by default and the user can turn it off**
(Hide details, View > Details pane; remembered).

Table columns: done, priority (1-5), title, due, category, private lock;
subtasks indented under their parent and collapsible. Category filter, the
device's Show filter, Sort by (priority then due, due then priority, title,
manual order) and column-header sorting. Right-click: Cut, Copy, Paste,
Delete, New task, New subtask, Edit, Change category, Mark done; on several
selected rows where it makes sense. The details pane shows dates, repeat,
tags, linked items and the start of the note.

### D8. Contacts: sortable table, alphabet strip, optional pane

Owner: column sorting and an alphabet strip on the right were the owner's own
additions.

- Table: Name ("Last, First"), Primary (the first phone, else the first
  email, with its label), Category. Header click sorts and a second click
  reverses; an arrow marks the sorted column. Name sorts by last name.
- **Alphabet strip** on the table's right edge: A-Z and # (digits and
  symbols); letters with no contact are greyed; when the window is too short
  for 27 letters it shows groups (ABC, DEF, ...). A click jumps to the first
  listed contact starting with that letter or group, within what the
  category filter and Look up leave; when another column is sorted, it
  switches back to the name sort first.
- **Type to jump** when the table has focus ("sh" goes to Shah), as Windows
  lists do.
- Details pane as for Tasks (on by default, can be turned off).
- **Edit window** (as in the mock-up): Name (first, last, company, job
  title); Contact info (phone and email rows with label and value; the
  radio marks the primary row, which moves it to the top, because the record
  format has no primary marker and the device treats the first phone as
  primary); tabs Address (one address), Dates (birthday, anniversary), Custom
  (the four store-wide labels), Note; on the side Category, Tags..., Private,
  Links...; buttons OK, Cancel, New, Delete.

### D9. Notes: three columns, View and Edit

Owner: **three columns** — notebooks on the left, the note list in the
middle, the note on the right — and the note can be shown **rendered**.
Notes **open in Edit by default** (owner; my recommendation was View).

- **Notebook tree:** All notes on top, then the store's notebooks nested as on
  the device; expand and collapse; right-click New notebook, New notebook
  inside, Rename, Move, Delete; dragging notes onto a notebook moves them.
  Selecting a notebook lists its notes and its sub-notebooks' notes.
- **Note list:** title, changed, category; header sorting; Look up within
  the selected notebook; the custom order (Move up / Move down, drag) as
  hub-sync 9.2 keeps it.
- **Note pane** with a **View | Edit** switch (and Ctrl+E). Edit is today's
  editor (plain Markdown with light styling and the Bold / Heading / List /
  Checkbox toolbar). View renders the Markdown the device writes: bold,
  italic, headings, bullet and numbered lists, checkboxes, links, attachment
  links as named links; unknown Markdown is shown as text. Checkboxes can be
  ticked in View and save at once through the same per-field save as Edit
  (only the changed line's state changes in the body). Double-clicking text
  in View switches to Edit.
- No alphabet strip in Notes (Contacts only).

### D10. Edit windows for events, tasks and contacts

Events, tasks and contacts open in an **edit window** with OK and Cancel;
notes edit in place (long writing; hub-sync spec *Long writing is comfortable
on the desktop*). Sync safety is unchanged: the window takes each field's
baseline when it opens; OK saves only the fields changed against those
baselines through the existing save calls, so short fields stay newest-wins
and a body changed by a sync meanwhile keeps the synced text with the typed
text in a conflict note (hub-sync D7). A sync never waits for an open window
and the window does not reload under the user. Closing with changes asks
Save or Discard. An item deleted by a sync while open is handled as the
editors do now. *(default, owner to review)* Event window: title, all day,
start and end, time zone, location, repeat (Only this date / All dates on
saving a repeating event, as on the device), reminders, category and tags,
private, links, note tab. Task window: title, done, due date and time,
priority, repeat, subtask of, category and tags, private, links, note tab.
Links in an edit window are part of the draft like every other field (group 4
review, 2026-12-26): added and removed links are saved on OK and dropped on
Cancel. They belong to the whole item, so on a repeating event a change to
them offers only All dates, as private and tags do.

### D11. Frame: menus, toolbar, status bar, shortcuts

- **Menus:** File (New, Back up..., Restore..., Exit); Edit (Cut, Copy, Paste,
  Delete, Select all, Find...); View (Day, Week, Month, Year in Calendar;
  Details pane; Show / Hide private items); Tools (PIN..., Notebooks...,
  Options...); Sync (Sync now, Pair a device..., Sync page); Help (About,
  Firewall note).
- **Toolbar:** New, Delete, Cut, Copy, Paste, Find, private on/off; on the
  right Sync now with the waiting device's name, greyed with a hint when none
  waits.
  (D19, 2026-12-28: labelled buttons New, Delete, Cut, Copy, Paste, Find,
  Private, Today; Find as D19 describes.)
- **Status bar:** state (Ready, Saved, "Syncing with X4 Pro: 120 of 300",
  errors), the selected item's details, "3 of 41" for lists, the waiting or
  live device or the last sync time, today's date.
- *(default, owner to review)* **Shortcuts:** Ctrl+1-5 Agenda, Calendar,
  Contacts, Tasks, Notes; Ctrl+6 Projects and Ctrl+7 Sync page (pim-projects
  6.1, 2026-12-31: Sync moved from Ctrl+6 when Projects came after Notes); Ctrl+N new; Enter open; Ctrl+E
  edit (the View | Edit switch in Notes); Delete; Ctrl+F find; Ctrl+T today
  or now; Alt+Left / Alt+Right previous and next day; Ctrl+D details pane;
  F9 Sync now.
- *(default, owner to review)* **Options window:** General (Start in, Skin,
  details panes); Agenda (reach back and forward 0-7 days, categories);
  Sync (Sync automatically). Stored in `options.json` in the store folder,
  desktop-only.

### D12. Sync page and sync log

Owner: a sync log, as Palm Desktop's HotSync log.

- Paired devices with state (Waiting, Live, Syncing, Not connected), last
  result, a Sync now button each, Remove; Pair a device...; a progress bar
  while a sync runs (editing goes on; edits during a session are queued and
  saved after it, hub-sync D12). Backup and Restore move here and stay in the
  File menu.
- **Sync log:** the last 100 syncs, desktop-only (`sync-log.json` in the
  store folder): date, device, how it started (device, Sync now, automatic),
  sent, received, conflicts, and any error in plain words. A click lists the
  conflict notes that sync made (the hub records their IDs when it creates
  them); a double-click opens one.

### D13. Sync now: the device waits, the desktop says Go

Owner: the desktop's Sync now syncs **a paired device that is waiting**; on
the device Sync > **Wait for computer**. Offered: the device syncing itself on
a timer (then rejected; automatic sync, D14, came later as user options).

1. Wait for computer joins Wi-Fi, finds the chosen desktop as Sync does,
   opens the normal TLS-PSK session and sends **Wait** (`0x09`, device to
   hub) instead of Hello.
2. The hub keeps the connection as **waiting**. It is not a session: it takes
   neither the one-session lock nor the store lock, queues no desktop edits,
   and other devices may sync meanwhile. Both sides send Keepalive every 10 s
   and close after 30 s of silence.
3. **Go** (`0x0A`, hub to device) asks the device to start: it answers with
   its normal Hello, built at that moment, and the session runs exactly as a
   device-started one (Abort 1 if another session runs). While waiting the
   device may also send Hello on its own (D14). A Go that arrives after the
   device sent Hello is ignored.
   *As built (group 9, 2026-12-26), two additions on the hub:* the device must
   answer Go with Hello within 30 s, even while sending Keepalive, or the hub
   closes the connection so Sync now moves on; and the hub holds Go back while
   any session runs and sends Go to one device at a time, so Abort 1 answers a
   Go-started Hello only in a race with a device-started sync.
4. After the session the device opens a new connection and waits again. Back,
   Cancel or the device's sleep timer ends waiting: Abort 7, then close. A hub
   that closes just closes; the device shows "Computer not reachable" and
   retries every 30 s.
5. One waiting connection per pairing; a new Wait replaces the old one. Only
   paired devices get past TLS, so the number is bounded.

**Why separate Wait and Go instead of a flag in Hello** (the first draft):
the hub takes the session lock and runs every Hello check when Hello arrives.
A Hello held for minutes would either hold that lock the whole time,
blocking other devices and queuing desktop edits, or move the checks to Sync
now time on a vector minutes old. With Wait and Go, Hello and everything after
it stay unchanged and the hub's waiting code never touches the store. An old
hub answers Wait with Abort 8 (unexpected message), which the device shows as
"Update the desktop app or the firmware." (the existing
`STR_PIM_SYNC_NEEDS_UPDATE`). The protocol version stays 1: Wait and Go are
new optional messages.

**Notes for the device (group 10),** from the group 9 reviews:
- A session started from waiting must skip a Go that arrives while it waits
  for the hub's Hello (a Go can cross the device's own Hello).
- Waiting runs in its own mode that still allows the sleep timer: the device
  sends Abort 7 before it sleeps. (The first draft of this note also said
  waiting would not block other screens; see "As built" below.)
- The keepalive send clock is separate from the receive clock (sending a
  Keepalive must not count as hearing from the hub).
- "Update the desktop app or the firmware." only when Abort 8 answers the
  first Wait of a connection; a later Abort 8 is a plain sync failure.
- Measure internal heap over a long wait with several Go cycles (owner
  check, with the device).

*As built (group 10, 2026-12-26):*
- The store is held only for each session: after Go the sync worker asks the
  Sync screen for the hold (granted within 5 s, well inside the hub's 30 s
  for Hello), and after the session the screen reloads the organiser and
  releases it. Between sessions alarms, timers and backups run as usual.
  No hold is granted while a popup (an alarm, timer or event notice) is open,
  and clock changes are refused while the store is held. If no hold comes
  within 5 s the device answers Go with Abort 6 and waits again after 30 s.
- The Sync screen stays in front while waiting, so other screens are still
  blocked; Back, Cancel or the sleep timer ends waiting. Group 11 lifts this
  with the store lock (D15).
- The sleep timer runs everywhere in waiting except during a session,
  including the 30 s retry while the computer is not reachable.
- Modem sleep is on while waiting and during the retry delay, and off for the
  handshake and the session.
- A Wi-Fi network that can't be joined again shows "Could not connect to
  Wi-Fi." with "Trying again in 30 seconds."; a computer that can't be
  reached shows "Computer not reachable. Trying again in 30 seconds."
- Leaving shows "Stopped waiting." with the last session's result, unless a
  later wait went well after a session that didn't finish: then only the
  number of syncs, and the failed mark is left as it was.

**Rejected:** a hub-to-device UDP nudge (the device would have to listen;
WSL2 cannot receive from the LAN and the emulator at `127.0.0.1` would miss
it; it would need its own authentication); the device polling the hub by UDP
(its own HMAC, and still a new TLS session per sync).

### D14. Automatic sync: four user options with warnings

Owner: all of these are **user options**, each with an appropriate warning
(offered as three levels, of which the owner took all, plus Off). Device:
**Settings > Sync > Automatic sync**.

| Option | Behaviour | Warning when chosen |
| --- | --- | --- |
| Off (default) | Sync, or Wait for computer, by hand | — |
| When plugged in | Live while on USB power; nothing on battery | "Syncs only while charging." |
| Plugged in + on battery | Live on USB power; on battery, a sync every 15, 30 or 60 minutes while awake, a few seconds after an edit, and on waking | "Uses some battery: about X% a day at 30 minutes." (X measured on the X4 Pro, task 12) |
| Always live | Live whenever the device is awake, on battery too | "Keeps Wi-Fi on while the device is awake. The battery may last about a day instead of weeks." |

The warning shows once, when the option is chosen, with OK and Cancel; the
current mode is shown on the Sync screen. **Desktop:** Options > Sync > **Sync
automatically**, on by default (it costs nothing unless a device is
connected).

**Mechanism.**
- **Live** means a background Wait connection (D13) held by the sync worker
  while the device is awake, without the Sync screen. The desktop sends Go
  about 5 seconds after its last change (it debounces store changes; Sync
  automatically on); the device sends Hello itself about 5 seconds after its
  own last edit. Either way a normal session runs, then the device waits
  again.
- **On battery with an interval:** no held connection. The worker joins
  Wi-Fi, syncs, and drops Wi-Fi every N minutes while awake, a few seconds
  after an edit, and once after waking from sleep.
- **USB power:** the mode follows `HalGPIO::isUsbConnected()` and its
  change edge. *(default, owner to review)* While plugged in with a live mode,
  the sleep timer does not put the device into deep sleep (deep sleep would
  drop Wi-Fi); the power button still sleeps it and ends the connection.
  On battery the sleep timer works as now, and sleeping ends any connection;
  an asleep device does nothing (no timer wakes).
- **Pauses** (all modes; owner may change): while a **book is open** the live
  connection closes and comes back when the book is closed, because the
  reader needs the internal heap the TLS session holds; while a News or
  weather refresh runs it waits (one TLS session at a time, the existing
  radio-owner guard); if internal heap after the handshake is below the
  sync job's guard, the connection is not kept and the next trigger tries
  again.
- **Background syncs allow edits** (revises hub-sync D12 for these syncs):
  see D15. A sync the user starts on the Sync screen keeps its progress
  screen and blocks edits as now. **Exception (owner, 2026-12-27):** the
  first sync after pairing (`lastSession == 0`) is always a foreground sync,
  as today right after pairing: it can compact the whole store (the ID-list
  deletions) and take several seconds on the card. Background syncs start
  only after it has completed.

**Why this shape:** the device stays the connecting side (works over every
path, D13); the cost is chosen by the user knowingly; reading, the device's
main job, is protected.

*As built (11.2, 2026-12-27):* the controller is
`pim_sync_job::serviceBackground()`, once per loop pass; the pause policy is
all there (owner, 2026-12-27: "everywhere but books"):
- **Stops at once:** an open book, the exclusive-storage loop, the Sync
  screen, a closed or read-only store, and any screen that takes the radio
  or the card: USB Drive, the web server, Wi-Fi selection (also Settings >
  Network), OTA update, font download, the OPDS catalog and the plugin hub
  install (`CatalogActivity`), Calibre connect, KOReader sync and KOReader
  login, and clock sync. Those screens call `pim_sync_job::radioTaken(true)`
  in `onEnter`, which stops the job synchronously (up to 3 s, longer while a
  store step runs) before USB Drive starts or the screen touches Wi-Fi, and
  keeps it stopped until `onExit` (a count, so nested screens work).
- **Stops after 45 s** (`kPauseGraceMs`): a News or weather refresh, the
  lock screen. Nothing starts meanwhile.
- **Radio owners** (`src/network/RadioOwner.h`): sync, News and weather
  record that they use the radio; the last one to end turns it off, and
  only if a job joined it (a live job that rejoins Wi-Fi itself counts). A
  screen that takes the radio clears that.
- **USB** (`UsbPower`): a change counts after 10 s stable. Where USB is
  read from the charge state (`HalGPIO::usbInferredFromCharging`, the X4
  Pro), charge termination at 95 % or more stays "plugged in" for live sync
  until the percentage drops below where it latched or charging restarts.
  The sleep timer uses the debounced signal without the latch. Not
  handled: a boot or wake while full on the charger reads as unplugged on
  the X4 Pro, whose charge status pin reads the same for "full" and
  "unplugged" (only the Picco's charger reports "complete").
- **Triggers on battery:** an edit, 5 s after the last one, at most once a
  minute and not after a failure until the interval passed; the interval
  (15, 30 or 60 min, from the last try); a wake, only when the last session
  is an interval old by the clock and not within an interval of a failed
  try. **Back-off:** a refused or failed session (anything but Done or
  Cancelled once a session ran, a wait the hub refused, an unreachable hub,
  a refused start) waits the interval on battery, 5 min in live mode.
- A manual Sync, Pair or Wait ends a background job first (3 s).

*As built (11.3, 2026-12-27):* Settings > Sync (a fourth organiser page
after Security, `PimSettingsScreen` page `Sync`, saved in area 14 through
`PimService::setSync`) has Automatic sync (Off, When plugged in, Plugged in
and on battery, Always live) and, only with Plugged in and on battery, "On
battery, sync every" 15, 30 or 60 min. The Sync screen shows the mode in an
Automatic sync row that opens the page. Choosing a mode other than Off (and
other than the current one) shows its warning with Cancel / OK; Cancel keeps
the old mode. Warnings as built (each adds what the table above leaves out,
without a number that has not been measured):
- When plugged in: "Syncs only while plugged in. Wi-Fi then stays on, and
  the sleep timer usually does not put the device to sleep." "Usually":
  on the X4 Pro, once charging ends near full, live sync stays on through
  the full-charge latch but the sleep timer runs again (it uses the
  debounced charge signal without the latch).
- Plugged in and on battery: "Uses some battery. On battery it joins Wi-Fi
  to sync at the interval while awake, after edits and after waking. While
  charging, Wi-Fi stays on." Kept short so it fits the popup at large font
  sizes. The "about X% a day" figure waits for task 12.1.
- Always live: the table's text.
Strings are English only, as for every other `STR_PIM_*` key (no other
language file has any). `CMD:PIMAUTOSYNC` stays as a test hook. `setSync`
refuses while a foreground sync holds the store, as `setClock` does. On screen the option reads "Plugged in + battery": the full name was cut off in the choices popup on the emulator.

*As built (11.4, 2026-12-27), desktop:* Tools > Options > Sync >
"Sync automatically", on by default. `HubSync.onLocalChange` fires after an
`edit` that wrote an entry of the desktop's own (`Log.ownWrites` moved: an
item, setting or deletion; not a compaction, backup or read), including an
edit queued during a session when it is written. Sessions never fire it, so
what a sync merges can't start another sync (no ping-pong).
`AutoSyncGo` (`hub/shared/.../net/AutoSyncGo.kt`) restarts a 5 s timer at
each such change; when it runs, and the option is on, `HubServer.syncNow`
queues Go for every waiting device with `SessionStart.Automatic`, under the
Sync now rules (one device at a time, none while a session runs). A Sync now
for a device already queued automatically counts as Sync now. The sync log
shows "Automatic", and the status bar's last sync adds ", automatic". Gaps:
a device that is reconnecting (between its session and its next Wait) when
the timer runs misses that Go and gets the change at its next sync or the
next desktop change; a change made just before a device's own session
starts may get one extra (empty) automatic sync. A Sync now asked for a
device that is queued, or whose automatic Go is already out, is logged as
Sync now (nothing is reordered; only the label changes). A restore
through the window counts as a change, so waiting devices get it in one
automatic sync (not a loop: merges never count). The headless test hub
(`HeadlessHub.kt`) runs the same `AutoSyncGo`; a file named `auto-off`
in its folder turns it off.

### D15. Sharing the device store with a background sync

A background session runs on the sync worker while the user goes on using
organiser screens on the loop task, and `PimStore` is not safe for two tasks.
Chosen: **a store lock**. The worker takes it for each step that touches the
store (building an outgoing batch, applying a received batch, the ID-list
deletions, saving the vectors) and releases it between steps; the loop task
takes it for every store call (reads for drawing and saves). An edit or a
redraw waits at most one step.

**Lock point (spike, done).** The session calls `SyncHost::storeStep(true)`
before each step that reads or writes the store and `storeStep(false)` after
it; no step spans a network send or receive (`lib/PimSync`, `StoreStep`).
The hook is **fallible**: if `storeStep(true)` returns false, the session
touches the store no more and ends Cancelled (an Abort goes to the hub; the
next session finishes the work). The firmware job only times the steps for
now (`longest store step` in the job log) and returns true; 11.2 takes the
lock there.

**What sending must not claim.** Because the store can change between
steps, the sender takes its send list and its own vector together in one
step, with each listed record's version and origin, and End carries that
vector, not the vector at the end. A batch carries only the version chosen
then: a record whose version or origin changed since is skipped and goes
next session, and a record removed meanwhile
(compacted, so the hub already holds it) is skipped. Otherwise an acked
batch or End would raise the hub's vector past records never sent
(`docs/pim-sync-protocol.md`, What to send).

**Measured (host, spike run of 2026-12-27; `PimSyncTest`, wall-clock):**

| Case | Steps | Longest store step | Longest loop wait |
| --- | --- | --- | --- |
| 160 notes each way, ~64 KB batches, a reader/writer thread under the lock | 16 | 0.47 ms | 0.49 ms |
| one ~1 MB entry each way, 0 other items | 6 | 4.75 ms | — |
| one ~1 MB entry each way, 2,000 other items | 6 | 4.87 ms | — |

Under ThreadSanitizer, with the reader thread, no data race was reported.

**Card estimates (not measured; upper bounds until the device's `longest
store step` log line is read, which is wall-clock and includes
preemption):** the host time is RAM-only; on the device a step's time is
dominated by card writes and syncs.
- Receiving a 64 KB batch: one append of up to 64 KB plus the vector and
  pairing saves, so 2-3 card syncs at 5-30 ms each, plus 64 KB at 1-2 MB/s,
  plus 5-15 ms CPU: **about 50-170 ms**.
- Reading a 64 KB batch to send: up to 32 reads by ID: **about 50-120 ms**.
- Receiving a ~1 MiB entry: **about 0.6-1.2 s**; sending one: **about
  0.3-0.5 s**.
- The first-session ID-list deletions compact the whole log: seconds; this
  is why the first sync after pairing stays in the foreground (D14).

**Owner decisions (2026-12-27):** a rare pause of about 1 s for a ~1 MB item
is accepted, with no chunked writes; the screen shows a short "Syncing a
large item…" line while such a step runs (11.2). The first sync after
pairing stays a foreground sync (D14).

**Rejected:** queuing device edits until the session ends, as the desktop
does (the loop task still reads the store while the worker writes it:
drawing would race the index updates); a copy of the store for drawing
(RAM); applying a large entry in parts (more format and recovery code for a
rare case; the owner accepted the pause). **Risk:** this is the riskiest
piece of the change: 137 `PIM_SERVICE.store()` uses in 28 screen files, 16
in `PimService.cpp`, and `PimStore&` passed in 22 files, all on the loop
task. No screen keeps a store pointer, and a grep of the render paths
(`render()`, `renderUi()`, `renderOverlay()`, `buildFrame()` and every
`buildContent()`) found no store reads: they draw from rows loaded on the
loop task. They do read `PIM_SERVICE.settings()` and `refreshPolicy()`,
which are memory copies changed only on the loop task.

*As built (11.2, 2026-12-27):*

- **Gate.** `PimService` owns one FreeRTOS recursive mutex (about 80 B,
  made once, never freed) behind `pim::sync::StoreLock`
  (`lib/PimSync/include/PimStoreGate.h`). If it can't be made, no sync job
  starts (`start()` refuses NoMemory). The loop task takes it once per loop
  pass (`PimService::LoopPass` at the top of `loop()`) and gives it before
  each delay: the exclusive-storage delays, the RenderLock retry and the
  trailing delay, then `taskYIELD()` so a waiting worker runs first. Sleep
  holds it with a `GateHold` across `stop()`. A background worker takes it
  per store step in 50 ms timed slices (`takeForStep`) and gives up on
  cancel, stop (sleep, takeover, a screen that takes the radio) or a new
  generation; the session then ends Cancelled with Abort 7.
- **Foreground jobs skip the gate.** Sync, Pair and Wait-for-computer
  sessions hold the store (`holdForSync`), so the loop leaves the store
  alone and `LoopPass` takes no gate while `syncHeld()`. `holdForSync` now
  means only that; the gate guards the data. `serviceHold` stays for Wait
  for computer (follow-up 2026-12-27: fold it into the gate). The session's
  `storeWriting` hook is removed; the job instead flags each foreground
  (ungated) store step, and `stop()` waits past its time while one runs and
  lets no new one start, so a sleep never cuts a write. Background steps
  need no flag: `stop()` is called holding the gate.
- **Lock order:** store gate → `RenderLock` → `StorageLock`. The render task
  never takes the gate and never reads the store. Grep of 2026-12-27: no
  `PIM_SERVICE.store()`, `syncPeers()` or `lib/PimUi` store helper
  (`notesUnder`, `taskRows`, `subtaskRows`, `notebookPickerRows`, ...) in the
  bodies of any `render*`, `draw*`, `buildFrame`, `buildContent` or
  `liveArea` in `src/activities/pim` and `src/activities/news` (callees not
  traced). The one store write under `RenderLock` is `setPrivateShown`
  (loop task, holding the gate, so the order holds).
- **Counters** (`StoreGate`): a *generation* (restore, import and pairing
  removal call `endBackgroundSessions()`; a background job ends at its next
  step or wait poll); a *change* count, raised after every applied batch
  and at the session's end (`SyncHost::storeChanged`), so the loop reloads
  and screens refresh during a session (`PimService::checkStoreChanges` at
  the top of each pass and after sleep's stop; `PimScreen::onStoreChanged`;
  record and note views reload); an *edit* count, raised by a loop pass in
  which this copy's own version and the item content both moved (real item
  writes; settings writes, including areas 1 and 13, and `setPrivateShown`
  do not count). Edits are marked sent only when a session ends Done, up
  to the count read at Hello.
- **Edit while a view was open.** A note editor saves over the stored note
  only if it still holds the text the editor opened with (an emptied note
  is then saved empty, as before); otherwise the typed text becomes a new
  plain note (note role only) in the stored note's notebook with its
  private mark, even if it was trashed, or the screen's if it was purged,
  and the user is told (`pim::ui::saveNoteEdit`). An emptied note that
  changed meanwhile is kept, with a message. A record title typed over a
  title that changed meanwhile is not saved (message). So it is for every
  typed contact field (names, company, job title, phones and emails,
  address parts, postcode, custom fields) and an event's location: the field
  is written only if it still holds what the editor opened with
  (`pim::ui::typedFieldSave`); otherwise it is kept and a message says the
  typed text was not saved (record titles use the same rule). Phones and
  emails are matched by position, so an entry a sync removed or moved also
  gets the message rather than a write at the wrong place. Typing the text
  a field already holds writes nothing (no new version, no sync). Choices
  picked from a list (priority, labels, notebook) and dates typed on the
  date pad (birthday, anniversary) are not guarded and still apply to the
  re-read record.
- **Heap guard** (`heapAfterHandshakeOk`): at least 20,000 B free and a
  10,000 B largest block after the TLS handshake, and again before a
  session after a long wait (else Abort 6 and a retry).
- **Big step:** a store step on an entry of 256 KB or more
  (`kBigStepBytes`; applying, or reading one to send) sets a flag and, when
  an organiser screen is shown, asks for a strip-only redraw
  (`pim_strip::requestTick`); the strip shows "Syncing a large item...".
  256 KB, not the 64 KB batch size: a full 64 KB batch step is an ordinary
  pause (about 50-170 ms on the card), so the note marks only the rare
  entries that pause the screen for most of a second.
- **First sync filter:** background sync uses only pairings with
  `lastSession != 0`. Area 14 is local (not in `kSyncAreas`).
  `CMD:PIMAUTOSYNC` stays until 11.3 adds the setting row.

### D16. Branding

Layout inspiration only: CrossPDA's own names (Agenda, Calendar, Contacts,
Tasks, Notes, Sync), its own icons (drawn for the app, SVG), colours and app
icon. No Palm names, artwork, icons or trade dress.

### D17. Native skin: the Windows 11 look

Owner (2026-12-27): the app "doesn't feel very native to Windows"; the
owner chose a Windows 11 skin. Keep Compose and the layout (D1-D11); add a skin that
follows Windows: Segoe UI, the user's accent colour and light or dark
setting, Fluent-style controls, Mica on the whole window, Windows' modern file
dialogs and menus that behave like Windows menus. It is the default on
Windows; Light, Dark, System and user skins stay selectable.

**Why the app feels foreign today** (read from the code, 2026-12-27):
- Fonts: every built-in skin uses `FontFamily.Default` (`ui/skin/Skin.kt`),
  so Windows text is whatever Skia picks, not Segoe UI.
- Colours: a fixed blue accent (`LightColors`, `DarkColors`), not the user's
  accent.
- Shapes: buttons and text boxes are 1 dp square outlines (`Button` in
  `ui/components/Basics.kt`, `TextBox` in `ui/components/Fields.kt`,
  `ActionButton` and `TextInput` in `Controls.kt`); menus are square boxes
  with no shadow (`MenuBar` in `ui/components/Frame.kt`).
- No scrollbars anywhere (no `VerticalScrollbar` in `hub/desktop`).
- Menus open only by clicking: no Alt or F10, no underlined access keys, no
  arrow keys, no moving to the next menu by hovering while one is open.
- File dialogs: `AwtFileChooser` (`BackupPanel.kt`) uses
  `java.awt.FileDialog`. On Windows the JDK shows it with `GetOpenFileName`
  and a hook procedure (`OFN_ENABLEHOOK | OFN_EXPLORER`, JDK 17u
  `awt_FileDialog.cpp` lines 329-356; the current JDK is the same), so
  Windows shows the old-style dialog, not the modern one, and the `*.log`
  filter becomes a file name (noted in `BackupPanel.kt`).
- What already follows Windows: light or dark. `isSystemInDarkTheme()` reads
  `HKCU\...\Themes\Personalize\AppsUseLightTheme` through Skiko's native code
  (`skiko/.../windows/drawlayer.cc`).

**Research (2026-12-27):**

| Option | Facts | Verdict |
| --- | --- | --- |
| compose-fluent-ui (`io.github.compose-fluent:fluent`, was `com.konyaco:fluent`), Apache-2.0, 755 stars | Last release `v0.1.0` (2025-08-10) is built for Compose 1.8.2 / Kotlin 2.2.0 and pulls Haze 1.6.6, kotlinx-datetime 0.7.1 and Fluent icons (jar 1.7 MB). Issue #164 (open): `v0.1.0` crashes on Compose 1.12 (`NoSuchMethodError TextContextMenu$TextManager.getCut()` on any text field right-click); the maintainer says wait for 0.2.0. Compose 1.13 / Kotlin 2.5 support landed on `dev` on 2026-12-22 (PR #168), with Mica and custom window frames on 2026-12-23 (PR #170, "Experimental" API, a Zig-built native DLL). Only `0.2.0-SNAPSHOT` builds exist. README: "experimental, any API would be changed in the future without any notification." | Rejected for now: the only build that runs on Compose 1.13 is a changing snapshot, which a release with pinned, checked downloads cannot use. Its controls also bring their own look and state, which would mean rewriting our components rather than skinning them. Recheck when 0.2.0 is on Maven Central. |
| ComposeWindowStyler (`com.mayakapps.compose:window-styler`), Apache-2.0 | Maven Central has 0.3.2 (2022-06); GitHub tag 0.4.0 (2025-02) is not on Central; built for Compose 1.7.3; last push 2025-02-26. Its README: transparency is "hacked into the window" and "can't be reverted". | Rejected: unmaintained, not published for our versions, and the transparency hack is the risky part. |
| JetBrains Runtime custom title bar (`jbr-api` 1.9.0 is already on the classpath through Compose) | Works only when the app runs on the JetBrains Runtime. We ship Temurin 17.0.21.1 (`package-windows.ps1`). | Rejected: changing the runtime is a larger change than the look. |
| Our own components with Fluent values | No Material in use: every control is ours, built on `BasicText`, `BasicTextField`, `clickable` and the skin. WinUI's theme resources (microsoft-ui-xaml, MIT) give the values: `ControlCornerRadius` 4, `OverlayCornerRadius` 8; Light `SolidBackgroundFillColorBase` #F3F3F3, `TextFillColorPrimary` #E4000000, `TextFillColorSecondary` #9E000000, `ControlStrokeColorDefault` #0F000000; Dark #202020, #FFFFFF, #C5FFFFFF, #12FFFFFF; accent fill = `SystemAccentColorDark1` (light) or `Light2` (dark), accent text = `Dark2` or `Light3`. | **Chosen.** |
| compose-fluent-ui window frame (`dev`, PR #170, 2026-12-23) | Whole-window Mica on Compose 1.13 with a **normal decorated** `Window(...)`, not an undecorated transparent one: the gallery sets `sun.java2d.d3d=false` and `compose.interop.blending=true` before AWT starts (`gallery/jvmApp/.../Main.kt`), uses Mica only when the Skia layer reports `transparency == true` and `renderApi == DIRECT3D` (`WindowsBackdropEffect.kt`), subclasses the AWT frame with `SetWindowLongPtrW(GWLP_WNDPROC)`, removes the caption in `WM_NCCALCSIZE` (keeping the side and bottom sizing borders, adding `SM_CYFRAME + SM_CXPADDEDBORDER` at the window's DPI when maximised), answers `WM_NCHITTEST` with `HTMAXBUTTON` over its maximise button for Snap Layouts, calls `DwmExtendFrameIntoClientArea` with -1 margins and backdrop type 2 (`windows.c` lines 360-415, 495-545). | The recipe we follow, written by us in Kotlin. |
| The same project's earlier JNA version (`master`, `gallery/.../jna/windows/ComposeWindowProcedure.kt`, `SkiaLayerWindowProcedure.kt`, in use 2024-2026) | The window procedure as a JNA callback, on both the frame and Skiko's canvas child window (the child answers `HTTRANSPARENT` over the caption so the frame gets the hit test). Issue #119 (2025-06): the callback threw on every mouse move because it called Compose internals by reflection during hit testing. Issue #134 (open since 2025-09): the window stops drawing after being dragged to a second monitor. PR #170 then moved the code to a JNI DLL so the window part no longer depends on JNA. | Shows JNA subclassing works from the JVM; its two failures shape our rules (no Compose calls inside the window procedure; a multi-monitor owner check). |
| FlatLaf (Apache-2.0) `FlatWndProc.cpp` | Subclasses Swing frames with `SetWindowLongPtr(GWLP_WNDPROC)` in a JNI DLL, handles `WM_NCCALCSIZE`, `WM_NCHITTEST` (incl. `HTMAXBUTTON`), `WM_NCRBUTTONUP` (system menu) and `WM_DPICHANGED` (re-sends `WM_SIZE` when maximised, lines 291-302). | Second, long-used proof that AWT frames can be subclassed this way. |
| Compose's `compose.interop.blending` (`ComposeFeatureFlags.desktop.kt`) | A system property; "Works only with Metal, DirectX and offscreen rendering". | Makes the Skia layer transparent on Direct3D; a feature flag, so it is checked at run time and we fall back if the layer is not transparent. |
| JNA (`net.java.dev.jna:jna`), Apache-2.0 OR LGPL-2.1-or-later | 5.19.1 (Maven Central, 2026-06-12); core jar 1,950,853 B (native parts for every platform inside); `jna-platform` (1,416,385 B) is not needed. JDK 17 has no finished foreign-function API (final in JDK 22). | **Chosen**, core jar only, Apache-2.0 terms. |

**Decisions:**

- **Skin, not a new UI.** A built-in skin, shown as **Native** in Options
  (owner, 2026-12-27), with a new skin field `style`
  (`Classic` for Light, Dark and System as today; `Fluent` for Native).
  Components read the style from the skin, as they read colours now, so
  panels and layouts do not change (D4). User skin files may name `native`
  as their base (D5).
- **Fluent components** in `ui/components` (and `Controls.kt`'s
  `ActionButton`, `ToolButton`, `TextInput`, `TickBox`, which move there):
  buttons 32 dp high with 4 dp corners, a 1 dp stroke and the accent fill for
  the default button; text boxes with 4 dp corners and an accent line under
  the focused box; tick boxes 20 dp with 4 dp corners and an accent fill;
  table and list selection as a soft fill with a 3 dp accent bar at the
  start; tabs and the icon bar with the same bar; hover and pressed fills;
  menus, the right-click menus and tooltips as 8 dp rounded panels with a
  1 dp stroke and a soft shadow. The Classic style keeps today's drawing, so
  Light, Dark and user skins look as now.
- **Scrollbars** for every scrolling pane, in both styles: a thin line that
  widens on hover (Fluent) or a plain bar (Classic), from a `ScrollPane`
  component, through `LocalScrollbarStyle`.
- **Font:** "Segoe UI Variable Text" when the system has it (Windows 11),
  else "Segoe UI" (Windows 10), else `FontFamily.Default` (Linux), checked
  with Skia's `FontMgr.matchFamily`. Text sizes follow WinUI's type ramp
  (Caption 12, Body 14, Body Large 18, Subtitle 20, Title 28); exact mapping
  to the `TextRole`s is settled against screenshots.
- **Accent colour:** read from `HKCU\Software\Microsoft\Windows\
  CurrentVersion\Explorer\Accent\AccentPalette` (eight colours, light to
  dark, as WinUI's `SystemAccentColorLight3`..`Dark3`), falling back to
  `HKCU\Software\Microsoft\Windows\DWM\AccentColor` (one colour, ABGR) with
  shades worked out, then to a fixed blue. Read through JNA's `Advapi32`
  `RegGetValueW` (bound by us, not `jna-platform`), off the UI thread, at
  start and whenever the window is activated, so a changed accent or theme
  shows the next time the user comes back to the app. Light or dark comes
  from `Themes\Personalize\AppsUseLightTheme`, read at the same moments
  (Compose's `isSystemInDarkTheme()` is read once and not observed), with
  `isSystemInDarkTheme()` when the value can't be read.
  The registry layout is not a documented API: any failure means the fixed
  blue, never an error.
- **Window: Mica on the whole window, with our own title bar** (owner,
  2026-12-27, chosen over the title-bar-only Mica first proposed). Windows 11
  build 22621+ only; see "Window frame" below.
- **File dialogs:** a `WindowsFileChooser` behind the existing `FileChooser`
  interface that uses the modern Common Item Dialog (`IFileOpenDialog`,
  `IFileSaveDialog`) through JNA COM calls: owner window, title, default
  name, a real "Backup files (*.log)" type filter. It runs on its own
  apartment-threaded thread while the UI thread waits in an AWT
  `SecondaryLoop`, so the window keeps painting. Any failure (COM error, no
  JNA) falls back to `AwtFileChooser`. Linux keeps `AwtFileChooser`.
- **Menus: drawn in the window, made to behave like Windows menus.**
  Compose's `MenuBar` is a Swing `JMenuBar` (`Menu.desktop.kt`); it would
  look like the Swing look-and-feel (Metal, or the classic Windows one), not
  Windows 11, could not take the skin, and could not be tested headless
  (`FrameTest.everyMenuItemReachesItsAction`). Instead the in-window
  `MenuBar` gains: Alt or F10 to focus the bar, Alt+letter access keys with
  underlines shown while Alt is held, Left / Right / Up / Down / Enter / Esc,
  hovering over another title while a menu is open opens that menu, and the
  Fluent panel look. Right-click menus (tables, text boxes through
  `LocalTextContextMenu` / `LocalContextMenuRepresentation`) get the same
  look.
- **Default:** with no saved skin, Windows starts in Native and other systems
  in System. A skin the user picked before is kept. Native is listed in
  Options only on Windows; on other systems a saved `native` key opens
  System.
- **Where the Windows code lives:** one package `ui/skin/windows`
  (registry, DWM, font check, file dialog, window procedure), entered only when
  `os.name` starts with "Windows"; every JNA call is wrapped so a missing
  library or an old Windows means the plain fallback. The colour maths and
  the choice logic are plain Kotlin and are tested on Linux.
- **Cost:** JNA core 1.95 MB in the installed app, less in the compressed
  MSI and Setup.exe (measured in 14.6 and 14.10); the same jar sits unused in the
  Linux `.deb` (56 MB today) to keep one dependency list. JNA unpacks its
  `jnidispatch.dll` to a temp folder on first use unless it finds it on
  `jna.boot.library.path`; packaging puts it in the app's own folder so
  locked-down temp folders do not break it (checked in 14.6).

**Window frame (whole-window Mica):**

- **When:** Windows 11 build 22621+, Settings > Personalisation > Colours >
  Transparency effects on (`HKCU\...\Themes\Personalize\EnableTransparency`
  = 1, read at start), the Native skin or a user skin with base `native`
  chosen, `native.mica` in `options.json` not false (default true), and the
  last start's frame drew
  (a `mica-starting` marker in the store folder, as `skin-starting` does for
  skins, D5). Otherwise, and on Linux, the window is the normal decorated
  window and Native uses its solid colours. If Skiko does not report a
  transparent Direct3D layer once the window is shown, or any native call
  fails, the window switches back to the normal frame at once.
- **Rendering:** in `main()`, before AWT starts and only when the frame is
  wanted, set `sun.java2d.d3d=false` (AWT's own back buffer on GDI; Skiko
  still draws with Direct3D) and `compose.interop.blending=true` (a
  transparent Skia layer). The window stays a normal **decorated** Compose
  `Window` (Compose 1.13 refuses `transparent = true` on a decorated window,
  so we do not use that flag): Windows keeps the real frame, so resizing,
  Snap, Win+arrow keys, the minimise and maximise animations and the
  window shadow are Windows' own.
- **Backdrop:** `DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE = 38,
  DWMSBT_MAINWINDOW = 2)` (Mica; Mica Alt, 4, is meant for tabbed windows),
  `DWMWA_USE_IMMERSIVE_DARK_MODE` (20) from the skin, round corners (33),
  `DwmExtendFrameIntoClientArea` with margins -1. The Native skin then has
  a Mica variant: the canvas is transparent, panels use WinUI's translucent
  layer fills (`LayerFillColorDefault` #80FFFFFF light, #4C3A3A3A dark) and
  cards; text, tables and editors stay on opaque fills so text is drawn
  sharply. Windows draws Mica's solid colour itself when the window is
  inactive, in battery saver or when transparency is turned off while the
  app runs.
- **Title bar** (a `TitleBar` component, only when the frame is ours):
  one 40 dp row: the app icon, the menu titles (File ... Help, moved up from
  their own row), "CrossPDA Hub" as the title, empty space to drag, then
  minimise, maximise / restore and close, each 46 x 40 dp, drawn by us
  as simple lines (our own drawing, not Windows' icon font); close turns red
  on hover as on Windows. Icon, menus and buttons take the skin.
- **Window procedure:** a JNA `Callback` installed with
  `SetWindowLongPtrW(GWLP_WNDPROC)` on the AWT frame and on Skiko's canvas
  child window, held in a field for the window's whole life (a collected
  callback crashes the process) and removed on `WM_NCDESTROY` and on
  dispose. It runs on AWT's toolkit thread, so it never calls Compose or
  takes an AWT lock: it reads one immutable geometry object (caption
  height, drag areas, button rectangles, in physical pixels) that the title
  bar publishes from its layout, and posts hover and click state back
  through `SwingUtilities.invokeLater`. Every message it does not handle,
  and any exception, goes to the previous procedure (`CallWindowProcW`).
- **Messages handled:** `WM_NCCALCSIZE` removes the caption and keeps the
  other borders; when maximised it adds the frame thickness at the window's
  DPI (`GetDpiForWindow`, `GetSystemMetricsForDpi(SM_CYFRAME)` +
  `SM_CXPADDEDBORDER`) so nothing is cut off, and leaves a 1 px gap when
  the taskbar hides itself. `WM_NCHITTEST`: the top 4-8 px (DPI-scaled) are
  `HTTOP` (with `HTTOPLEFT` / `HTTOPRIGHT` at the corners) unless maximised;
  the drag area and title are `HTCAPTION` (so Windows itself drags,
  double-click maximises and restores, and dragging to the screen edge
  snaps); the icon strip is `HTSYSMENU` (click for the system menu,
  double-click to close); the buttons are Windows' own codes,
  `HTMINBUTTON`, `HTMAXBUTTON` (Snap Layouts on hover) and `HTCLOSE`;
  everything else, including the menus, is `HTCLIENT` (Compose handles
  them); the canvas child answers `HTTRANSPARENT` wherever the frame must
  decide. `WM_NCLBUTTONDOWN` / `DBLCLK` / `UP` and `WM_NCMOUSEMOVE` /
  `WM_NCMOUSELEAVE` on the three buttons are handled by us (hover and
  pressed drawn by the title bar, `WM_SYSCOMMAND` posted on release) and
  not passed on, so Windows does not draw its old buttons.
  `WM_NCRBUTTONUP` on the caption, icon or buttons and Alt+Space open the
  system menu (`GetSystemMenu`, `TrackPopupMenu`, then `WM_SYSCOMMAND`).
  After `WM_DPICHANGED` a maximised window gets a `WM_SIZE` with its new
  client size, as FlatLaf does.
- **DPI and monitors:** geometry is published in physical pixels from the
  window's current scale and again whenever it changes (moving to a monitor
  with another scale). Moving between monitors is an owner check because of
  compose-fluent-ui issue #134.
- **Not done:** full screen, a back button, tabs in the title bar,
  Windows 10 support for the custom frame.

### D18. Item dialogs and the Notes info strip

Owner (2026-12-27, with Windows screenshots of the Native skin): "the pop
ups for items are designed really badly, could you improve the ui in line
with the overall design system"; for Notes, "move the related note data to
the top and extend the size of the note below... radically improve the ui
elements for the pop up info". The owner then chose: a centred dialog card,
the Task / Note / Links tabs kept but restyled, a compact info strip on
Notes, and a plan with a mock-up first
(`CrossPDA Hub dialogs mockup.html`, views a-l). This decision changes the
look and layout of D9 and D10. It does not change what is saved, when it is
saved, or the sync-safety rules of D10.

**What is wrong today** (read from the code, 2026-12-27):
- The edit window is as wide as the whole window. `EditWindow`
  (`ui/components/Panes.kt`) puts a header `Row` with `fillMaxWidth()` in a
  `Column` with no width of its own, so the column takes all the width the
  scrim gives it.
- OK, Cancel and Move to Trash sit in a 120-140 dp column to the right of a
  440 dp page (`EDIT_PAGE_WIDTH`, `WindowParts.kt`). Most of the card is
  empty.
- The page scrolls inside a fixed 400 dp box (`EDIT_PAGE_HEIGHT`), so the
  subtasks at the bottom are cut off even when the window has room.
- Every choice is a button: five priority buttons, six repeat buttons,
  seven weekday buttons, four date buttons. Labels have different widths
  (80 dp, 60 dp, 90 dp) in the three windows.
- Notes: the body is a 240 dp box (`NoteEditor.kt`, `minHeight = 240.dp`)
  and the notebook, tags, links, private, Copy and dates are stacked under
  it, shown only while Details is on (`NotesScreen.kt`).

**The item dialog** (Task, Event, Contact):

- **Card.** One `DialogCard` component in `ui/components/Dialog.kt`,
  centred over the scrim (`ModalScrim`, kept). Width 640 dp. Height fits the
  content, up to the window height less 48 dp above and below (Native) or
  24 dp (Classic). The header, the tabs and the footer stay in place; only
  the body scrolls (`ScrollPane`, so it has a scrollbar in both styles).
- **Header** (24 dp padding, Native; 16 dp, Classic): a small line with the
  item's type ("Task", "Event", "Contact", or "New task" and so on) in
  Caption, secondary colour; under it the title as a frameless text box in
  the Title role (20 sp Native, 18 sp Classic), tag `task-title` as now.
  The contact header shows the name built from the name fields (read-only,
  `contact-shown-name`), because a contact has no single title field.
  The close mark sits top right; it is not a Tab stop (Esc does the same).
- **Tabs** under the header, with a divider line below them: the existing
  `Tabs` component (accent underline in both styles). Task: Task / Note /
  Links. Event: Event / Note / Links. Contact: Contact / Address / Dates /
  Custom / Note / Links. The contact's hidden "Tags..." and "Links..."
  pages become normal places: tags move into the Contact tab and Links
  becomes a tab. A tab shows a count when it has something: "Note" gets a
  dot when the note has text, "Links 2" shows how many links.
- **Message bar** between the tabs and the body, only when needed: the
  "Saving..." line, the sync note ("A sync is running: Save waits for it to
  end."), a refused save (`saveProblem`), and the open questions that
  exist today (Save / Discard / Keep editing before opening a linked item,
  before Link, New, and the event's "Only this date / All dates"). One
  `MessageBar` component: a band with a 3 dp start bar, the accent for
  questions and information, the today colour for problems.
- **Body:** fields in labelled groups (`FieldGroup`), each row a
  `FieldRow` with a 112 dp label column on the left (Detail role, secondary
  colour, top-aligned with the field) and the field on the right
  (640 - 2 x 24 - 112 - 12 = 456 dp in Native). Rows are 8 dp apart; groups
  are 16 dp apart. In Native each group is a card (the sidebar fill, 1 dp
  divider stroke, 8 dp corners, 12 dp padding), as Windows Settings groups
  its settings. In Classic each group is a bold heading over a 1 dp
  divider line, square, with no card fill.
- **Footer:** a band in the header colour with a 1 dp divider line on top,
  24 dp padding (Native) or 12 dp (Classic). Destructive actions on the
  left: Move to Trash (task, contact; the contact's "Delete" is renamed
  "Move to Trash", which is what it does), or for an event Move to Trash,
  or "Delete this date" and "Delete all dates" when opened on a repeating
  date. On the right: the contact's "New" (as now: saves, then opens a new
  contact), then Cancel, then Save. Buttons are at least 96 dp wide; Save
  is the accent button. The primary button is renamed "OK" -> "Save"
  (Windows dialogs name the action); test tags stay `*-ok`.
- **Nested question:** "Save your changes?" with Save / Discard / Keep
  editing stays a second, smaller `DialogCard` (400 dp) over the first.

**Fields** (all in `ui/components`; panels call them and never read
`skin.fluent`, as D17 requires):

- **`DateField`:** a 132 dp text box (`YYYY-MM-DD` as now) with a calendar
  button inside its end. The button opens a popup with the existing
  `SmallMonth` component (`ui/components/SmallMonth.kt`); a picked day fills
  the box and closes the popup; Esc closes it. Under the box, small text
  gives the day in words ("Tuesday 30 December") when the date can be read.
  Quick-pick chips sit after the field on the same line where they fit:
  Today, Tomorrow, Week today, No date (the existing choices and rules,
  design D40 of hub-sync).
- **`TimeField`:** a 72 dp text box for `HH:MM`, no picker.
- **Segmented control:** the existing `Switch` (`ui/components/Tabs.kt`)
  is already one. Priority becomes `Switch(listOf("1".."5"))`. `Switch`
  gains an `enabled` flag. No new component.
- **`DropDown`:** a button showing the value and a chevron; a click, Enter,
  Space or Alt+Down opens a popup list in the existing `menuPanel()` look
  (`ui/components/Menus.kt`), Up / Down / Enter / Esc work in it, and the
  chosen row is marked. Used for Repeat (None, Every day, Every week, Every
  2 weeks, Every month, Every year; "Other" only shown, as today, with the
  rule in words) and Notebook (indented by depth). It replaces the
  inline lists that push the page down (`NotebookField`).
- **`Chip`:** one small component, 28 dp high in Native (4 dp corners) and
  24 dp in Classic (square, 1 dp border). Kinds: a toggle chip (weekdays,
  reminders: filled with the accent when on), an action chip (date quick
  picks), an input chip with a remove mark (tags, links), and an add chip
  ("+ Tag", "+ Link"). Weekday chips are 40 dp wide (Mon ... Sun).
- **Repeat:** the dropdown, then, only for Every week, a row of weekday
  chips ("On"). Every week starts with the due date's weekday on. Turning
  on more days makes the device's On days rule (`RepeatChoice.Weekdays`),
  as the weekday buttons do today (`withTaskRepeat`, `toggledWeekdays`);
  back to one day it is Every week again. A saved On days rule shows as
  Every week with its days on. "On days" is no longer a choice of its own,
  so the owner's "Every week with weekday toggles" is one control
  (requested 2026-12-27).
- **Subtasks:** a checklist in the Task tab's "Subtasks" group. "Subtask
  of" row: the parent as a link, and "Remove from parent" (Undo once
  pressed; as now). Under it, one row per subtask: a tick box, the title as
  a link (opens it, asking first when changes are typed, as now), and the
  last row "Add subtask" (a text box; Enter adds the row). Ticks and new
  subtasks are **part of the draft**, like links (D10; owner, 2026-12-28):
  kept until Save, which saves them after the task; Cancel throws them
  away; they count as changes, so Esc or the close mark asks Save / Discard
  / Keep editing, and opening a linked item asks first. A new subtask is made as `newSubtask` makes one today
  (`AppModel.kt`: last subtask, the parent's notebook, privacy and tags),
  but without opening its window. A tick on a repeating subtask is not
  offered in the list (it ticks a date, which belongs in its own dialog).
- **Organise group** (Task, Event, Contact tabs): Notebook (`DropDown`),
  Category and tags (input chips, then "+ Tag" which turns into a text box
  with suggestions, the `TagsEditor` rules), Private (a tick box with a
  lock icon).
- **Links tab:** one row per link: the type icon, the title as a link and a
  remove mark. Under them "Link existing..." and "New" (a `DropDown`-style
  menu: Note, Task, Event). The search keeps its text box and uses `Switch`
  for Notes / Tasks / Events / Contacts.
- **Note tab:** the text box fills the body's height (at least 240 dp).

**Task tab groups:** Status (Done, or "Done for <date>" and "Skip <date>"
for a repeating task; Priority). When (Due or "Counts from"; Repeat; the
weekday chips for Every week; "Next due" in small text). Subtasks (only when the task has a parent,
has subtasks, or is not new). Organise.
**Event tab groups:** When (All day; Starts date + time; Ends date + time;
"Times in <zone>"; Repeat; the weekday chips for Every week). Reminders (toggle chips). Where
(Location). Organise.
**Contact tab groups:** Name (First and Last name on one line, Company and
Job title on the next). Phone and email (one row each: the label as a
`DropDown` of the device's labels instead of click-to-cycle, the text box,
a "Primary" radio and a remove mark; "Add phone", "Add email" below).
Organise. Address, Dates and Custom keep their fields in `FieldRow`s.

**Validation.** A problem belongs to a field: `taskDraftProblem`,
`draftProblem` and `contactDraftProblem` also name the field (for example
`due`, `date`, `end`, `birthday`). That field gets the problem border (the
today colour, as `TextBox(problem = true)` draws now) and the text in small
type under it; the tab holding it is shown (as `onProblem = { page = 0 }`
does today, but for the right tab) and the field takes the focus. Problems
are checked on Save, as now, not while typing.

**New items.** "New task" (and New event, New contact) opens the same card
with the type line "New task", an empty title with the placeholder
"Title", the focus in the title, and no Move to Trash. Save is always
enabled (owner, 2026-12-28, "allow untitled"): a new item with no title is
saved as "(untitled)", as today and as on the device. The primary button
is named Save (owner, 2026-12-28).

**Keyboard and focus.**
- The title box (a contact's First name) has the focus when the dialog
  opens, with the cursor at the end. Today `ModalScrim` gives the focus to
  an empty box and Tab must be pressed first.
- Tab order: title, the tabs (one stop; Left and Right change tab), the
  body's fields top to bottom, then the footer from left to right. The close
  mark is not a Tab stop.
- The focus stays in the dialog (`ModalScrim` already cancels focus leaving
  the group); the frame's shortcuts stay off while it is open
  (`AppWindow.kt`, `!modal`).
- Esc: closes an open popup (dropdown, date picker, tag box) first; else
  behaves as now: closes at once when nothing changed, asks Save / Discard
  / Keep editing when something did; Esc in that question means Keep
  editing.
- Ctrl+Enter saves from anywhere in the dialog, also in the note text.
  Nothing uses Ctrl+Enter today (checked 2026-12-27). Save shows
  "Ctrl+Enter" as its tooltip.
- Enter keeps its present meaning: a new line in the note, adding in the
  tag, subtask and link boxes, nothing in other one-line boxes. It does not
  save, so a stray Enter never closes the dialog.
- Ctrl+Tab and Ctrl+Shift+Tab move to the next and previous tab.
- When the dialog closes, the focus goes back to the list, as now.

**Unsaved changes** (kept as built): Cancel discards at once without asking;
Esc and the close mark ask when there are changes (any field, links,
subtask ticks or subtasks added: the draft differs from what it opened
with); Save with nothing changed
just closes; opening a linked item or making a linked item asks first when
there are changes. While a save is on its way, Cancel, Esc and close wait.

**Small windows.** Native has a 960 x 600 minimum window (`Main.kt`,
`minimumWindowSize`), so the card always fits at 640 dp wide with at least
504 dp of height. Classic has no minimum: when the window is narrower than
the card plus 24 dp on each side, the card is the window's width less 24 dp
(it never gets narrower than 360 dp; under that the card is cut off on the
right and the body scrolls sideways). The label column then moves above the
fields when the card is under 520 dp wide. When the window is too low for
the header, the tabs, 120 dp of body and the footer, the card fills the
window's height with no margin, and header and footer stay.

**Classic and Native.** Same structure, same sizes, same tags. Native: 8 dp
card corners with a shadow (`dialogSurface()`, as now), group cards, Fluent
buttons, chips with 4 dp corners, tabs with the short rounded accent bar.
Classic: square card with a 1 dp divider border, groups as headings over a
line, square chips and buttons as `ActionLink` draws them, tabs with the
full-width accent line. User skins follow their base's style.

**Notes: the info strip.** The note pane becomes, from the top:
1. **Strip, row 1** (a `FlowRow`, controls 28 dp high, 8 dp apart): the
   notebook `DropDown` (with a folder icon; its list ends with "New
   notebook..." as the inline picker has now), the tag chips (remove mark on
   each) and "+ Tag", the link chips (type icon, title; a click opens the
   item, the mark removes the link, right-click offers Open, Change link...
   and Remove) and "+ Link". At the end of the row: the Private toggle (a
   lock icon button, on or off) and a "More" button (Copy, Move up, Move
   down, Edit task..., Edit event..., Edit contact... as the note has those
   roles). The chips wrap to a second line when the pane is narrow.
2. **Strip, row 2:** "Made 2026-12-10 08:07 · Changed 2026-12-10 08:07" in
   Small, faint colour, and "Saving..." at its end while a save is on its
   way ("(private with its series)" joins it when that applies).
3. The parent-done offer and the edit notice, when shown, as `MessageBar`s.
4. The title (EditorTitle role, frameless, as now), with the View | Edit
   switch at the right end of the title line (moved from the top row, so
   the strip stays short).
5. In Edit, the Bold / Heading / List / Checkbox buttons.
6. The body, which takes **all the height left** and scrolls itself (Edit:
   the text box; View: the rendered Markdown). The pane no longer scrolls as
   a whole.

"+ Tag" opens a small popup flyout (the `menuPanel()` look) with a text
box and the matching tag names; Enter adds. "+ Link" opens a menu: New
note, New task, New event, Existing...; New asks for the title (and an
event's start) in the same flyout; Existing... opens the link search
(today's `LinkSearchView`) in a larger flyout. When the chips do not fit on
one line, they wrap; after two lines the rest go into a "+3 more" chip.
Changes here still save at once, as the details section does today (notes
edit in place, D9).

The strip is **always shown**. The "Details" / "Hide details" button goes
from the note pane, and View > Details pane (Ctrl+D) no longer changes the
Notes screen (it still shows or hides the Tasks and Contacts panes).

**Tasks details pane** (D7), restyled to match: the title in Heading, then
the same groups as the dialog (Status, When, Subtasks, Organise) as label
and value lines with the 112 dp label column replaced by the pane's 80 dp
one, subtasks as a read-only checklist, tags as chips, links as links. At
the bottom an "Edit..." button (accent) next to "Hide details". The dialog
opens by double-click on the row, Enter, Ctrl+E, the toolbar's Edit... or
this button, as now plus the button. The contact pane gets the same look.

**Accessibility and contrast.** Every text colour keeps 4.5:1 against its
fill in the built-in skins: labels use `secondary` (Native light #616161 on
white is 6.2:1, on the group card #F9F9F9 5.9:1); faint text #6B6B6B on
#F3F3F3 (footer, header colour) is 4.8:1; the accent button's text uses
`onAccent`, already chosen by contrast (D17, `withAccent`). The on/off state
of chips, weekdays and the private toggle is not shown by colour alone: an
on chip also shows a tick or is filled, and each sets `selected` /
`stateDescription` semantics. Every control keeps a test tag and a role
(`Role.Tab`, `Role.RadioButton`, `Role.Checkbox`, `Role.DropdownList`). The
focused control shows the Fluent focus outline (2 dp, text colour) in Native
and a 1 dp accent outline in Classic; a `SourceRulesTest` style check makes
sure no new colour literals appear outside `ui/skin` and `ui/components`.

**Alternatives the owner did not choose:**
- *A side panel* that slides in from the right: keeps the list visible, but
  the Tasks screen already has a details pane there; two panels side by side
  leave too little room on a 960 dp window.
- *Each item in its own window*: a real desktop window per item would need
  more window code (the custom frame, D17) and lets several drafts of one
  item be open at once, which D10's baselines do not handle.
- *One long form without tabs*: simpler to scan, but the Task dialog would
  be about 1,100 dp tall with the note and links, and would scroll on every
  screen.
- *A collapsible info bar on Notes*: one more control for little room saved;
  the compact strip is two slim lines, so hiding it gains almost nothing.

### D19. Screens aligned with the mock-ups

Owner (2026-12-28): "update the design to align to the mockup you created
along with the second mockup for the dialogues". The whole app should match
the first mock-up (`CrossPDA Hub mockup.html`, 2026-12-26: Agenda, Calendar,
Contacts, Notes, Sync) and the dialogs mock-up (D18, views a-l). Where the
two disagree, the newer dialogs mock-up and the Native look win. Group 15
already covers the item dialogs, the Notes strip and the details panes; this
decision covers the rest.

**Gaps found** (code read 2026-12-28, with the owner's Native screenshots of
Tasks and Notes):

- **Frame.**
  - The icon bar lists Sync straight after Notes. D1 puts it below a gap,
    at the foot, and the mock-up does too (`Rail` in
    `ui/components/Frame.kt` is one list).
  - Toolbar Sync now is a plain button with "Sync now" only, and when no
    device waits a long hint sits in the toolbar ("No device waiting — on
    the device open Sync > Wait for computer"). The mock-up and the
    existing spec scenario *Sync badge* want an accent button that names
    the waiting device ("Sync now · X4 Pro waiting"), with the hint as
    the greyed button's tooltip.
  - The status bar says "Device waiting" or "Syncing" without the device's
    name; the mock-up shows "● X4 Pro waiting · last sync 09:12", and D11
    "Syncing with X4 Pro".
- **Controls everywhere.**
  - Two button components draw differently: `ActionButton`
    (`ui/components/Controls.kt`, fixed 10 x 4 dp padding) on the Sync
    page, Notes and the PIN and Backup dialogs, and `ActionLink`
    (`Panes.kt`, skin metrics) elsewhere.
  - The category filters (`CategoryChooser`) and Sort by (`SortChooser`)
    open as lists inside the page and push it down; the mock-up shows
    dropdowns.
  - Notices ("notice-ok" rows) and the parent-done offer are loose text
    lines on Tasks, Contacts and Calendar.
  - Several panels still use `dp` literals (for example
    `CalendarPanel.kt` `120.dp`), which D4 forbids. `SourceRulesTest`
    checks only colours and text sizes.
- **Agenda.** The header reads "Agenda", the top day, then < Now > on the
  right. The mock-up has [◀] [Now] [▶] on the left (Now in the accent) and
  the date on the right, with no screen name (the icon bar says it). Today's
  badge uses the today (red) colour; the mock-up has an accent "today" pill,
  keeping red for the now line and errors. Rows have no dividers; the
  mock-up separates rows with thin lines, as tables do.
- **Calendar.**
  - The side panel is 250 dp (`ScreenLayouts.calendar`), so the two small
    months stack and the list is short. The mock-up gives the side about
    40 % of the width, with the months side by side.
  - The side list has two-line rows. The mock-up shows a table: done, P,
    Task, Due (overdue in red) for Tasks, Name and Primary for Contacts.
    Look up is at the bottom.
  - Go to... opens a text row inside the header; the D18 `DateField` popup
    (a small month) fits better.
  - The header has the title on the left and the buttons on the right. The
    mock-up has "Go to... Today ◀ date ▶" on the left and Events | Tasks on
    the right.
- **Contacts.** New contact and Edit contact sit in the filter row; the
  mock-up puts them under the table on the left, as Notes puts New note.
  Look up is right-aligned in the mock-up.
- **Sync page** (`SyncPage.kt`, not yet a panel).
  - A large "Sync" title, square bordered device cards, `ActionButton`s,
    and literal spacing.
  - The mock-up shows headed sections, each with its button on the right:
    Paired devices with Pair a device..., Sync log with "last 100 syncs",
    and Backup with Back up... and Restore....
  - The mock-up's device rows: name, a state with a dot, a last-sync line,
    Sync now (accent when waiting) and Remove. Failed log results are in red.
  - The Remove confirmation is an inline box.
  - "This computer" (address, ports, store folder) is not in the mock-up
    but is needed for pairing by address; it stays as the last section.
- **Dialogs not in group 15.** Options, About, Change category, the PIN
  dialogs (`PinPanel.kt`), the Restore steps (`BackupPanel.kt`) and the
  start-up notice (`Main.kt`) draw their own boxes on `ModalScrim`. They
  move onto `DialogCard` (D18) with `FieldGroup`s, so every pop-up looks the
  same. Options: Start in as a `DropDown`, the skin list kept, Agenda
  categories as toggle chips.

**Already as the mock-ups, or decided otherwise, so not changed:** Tasks
and Contacts tables, the alphabet strip, the Notes three columns and the note
list (D9 keeps the Category column the mock-up left out), Week / Month /
Year tabs, the Events | Tasks switch, the menus (D11, 14.5), the details
panes (group 15, 15.10), the note pane header (D18 replaces the mock-up's
title bar with the info strip), and the title bar (D17).

**Where the mock-ups disagree (the newer one wins):**
- *Toolbar:* the first mock-up has icon-only buttons with Cut, Paste and
  Find; the dialogs mock-up and the built app have labelled buttons (New,
  Delete, Copy, Private, Today). The owner chose the first mock-up's set
  (2026-12-28, "add them"), kept with labels as Windows 11 command bars
  have: New, Delete | Cut, Copy, Paste | Find | Private | Today, then Sync
  now on the right. Here the first mock-up wins over the newer one.
- *Icon bar:* the first mock-up's dark rail with a filled tile is the
  Classic look; Native keeps the light rail with the accent bar (D17).
- *Corners:* the first mock-up rounds Light's buttons; the dialogs
  mock-up's Classic view (f) is square, as D17 decided. Classic stays
  square.
- *Status bar date:* the first mock-up's "Sat 26/12/2026" against the
  built and newer "Monday 28 December 2026": the long date stays.
- *Note pane header:* the first mock-up's title bar with View, Edit and
  Details is replaced by D18's strip.

**Sizes:** the Calendar side panel 380 dp by default (two 180 dp months
side by side; under 380 dp they stack), leaving 502 dp for the hour grid at
Native's 960 dp minimum window. The icon bar's gap is a flexible spacer, so
Sync sits at the foot. "This computer" stays the last section of the Sync
page (owner, 2026-12-28).

**Pane dividers you can drag** (owner, 2026-12-28: "the user should be able
to drag the divider like on most uis for windows"). Nothing like it exists
today: `Slot.Fixed` (`ui/layouts/Layouts.kt`) is a fixed width and
`Drag.kt` only drags rows onto notebooks. One `PaneDivider` component in
`ui/components` serves every fixed pane, so all dividers behave the same:
- a 1 dp line in the divider colour with an 8 dp grab area, the left-right
  resize cursor on hover, the accent colour while hovered or dragged
  (Native) or the secondary colour (Classic);
- dragging changes the width live, between the pane's minimum and maximum,
  and never leaves the screen's filling panel under 320 dp;
- double-click puts the default width back;
- it is a focus stop: Left and Right move it 16 dp, Home resets it;
  semantics say "Resize <pane>" with the width as its value;
- the width is saved when the drag ends, in `options.json` under
  `paneWidths` (pane id to dp, through the single writer, as
  `collapsedNotebooks` is); a saved width is clamped again on start, and
  a too-small window shrinks the fixed panes before the filling one goes
  under 320 dp.
`Slot.Fixed` gains `minDp` and `maxDp`. Defaults and limits: Calendar side
380 (300-600), Tasks notebooks 170 (140-320), Notes notebooks 200
(150-360), note list 340 (220-560), Tasks and Contacts details panes their
present width (240-480). Layouts stay in `Screens.kt` (D4); a skin can't
change widths (D5).

**Cut, Copy and Paste on the toolbar** work as Copy works today
(`FrameActions.copy`, `AppWindow.kt`): on the **selected items**, not on
text. In a text box Ctrl+X, Ctrl+C and Ctrl+V stay the text box's own, as
now.
- *Cut* = Copy, then Move to Trash, with Delete's rules (enabled when
  Delete is; repeating events, repeating tasks and birthday lines on the
  Agenda are refused as Delete refuses them). Tasks already does this from
  its right-click menu.
- *Paste* in Tasks makes one task per line, as its right-click Paste does
  now. In Notes it makes one new note in the selected notebook from the
  clipboard text (the first line is the title, the rest the body), selected
  and opened in Edit. Elsewhere it is greyed with the reason "Paste makes
  tasks or notes".
- The Edit menu's Cut and Paste follow the same rules (today they are
  greyed with "in text: Ctrl+X / Ctrl+V").

**Find** (new; the simplest design that fits): Ctrl+F, the toolbar's Find
or Edit > Find... moves the keyboard to the current screen's search box and
selects its text, so typing replaces it.
- Notes: the note list's Look up ("Look up in all notes" or in the
  notebook). Contacts: its Look up. Calendar: the side list's Look up.
  These boxes exist today and filter their lists as now.
- Tasks: a new Look up box at the end of the filter row that filters the
  table by title and note text (parents stay shown when a subtask matches).
- Agenda: a slim find bar opens above the timeline. Typing jumps to the
  first row at or after the top of the view whose title or detail contains
  the text; Enter goes to the next match, Shift+Enter to the previous;
  "No match" shows when none is in the loaded days; Esc closes the bar and
  keeps the found row selected.
- Sync page: Find is greyed ("Nothing to find here").
- Hidden private items never match, as they never show.

## Risks / Trade-offs

- [The store lock on the device touches every store call] → spike first
  (11.1) with measurements; automatic sync is built only after it.
- [Background TLS memory competes with organiser screens] → heap guard after
  the handshake; the connection closes for books, News and weather; no
  connection when memory is short.
- [Battery drain surprises the user] → Off by default; a warning for each
  option; the battery figure is measured on the X4 Pro, not guessed; the
  mode shown on the Sync screen.
- [Staying awake while plugged in changes sleep behaviour] → only in live
  modes and only on USB power; the power button still sleeps.
- [A user skin makes text unreadable] → the base skin fills gaps; bad values
  fall back per key; Options always offers the built-in skins.
- [Rewriting most screens risks the sync-safety rules of hub-sync 9.2-9.6] →
  panels reuse the existing save calls and baselines; the existing editing,
  conflict and privacy tests keep passing at every task.
- [Desktop pushes a half-typed edit] → the 5 s debounce counts from the last
  saved change; the editors save as they do now, and per-field merge keeps
  both sides' typing safe.
- Flash on `x4pro`: estimated 2-4 KB for Wait for computer and 8-14 KB for
  automatic sync (worker loop, triggers, store lock, settings, warnings,
  strings), so 10-18 KB of the 95,410 B left; measured per task.
- [Native skin: Windows' accent registry values are not a documented API]
  → read defensively, fixed blue on any failure, re-read on activation.
- [Native skin: JNA native calls can crash the process] → few calls,
  each version-checked and wrapped; the file dialog falls back to
  `AwtFileChooser`; the window frame falls back to the normal frame.
- [Whole-window Mica: our own window procedure on AWT's frame] → follows
  two working projects (compose-fluent-ui, FlatLaf); the callback is kept
  alive, never calls Compose and passes on anything unexpected; the
  `mica-starting` marker turns the frame off after a start that crashed
  before drawing; `native.mica: false` in `options.json` turns it off by
  hand; built last (14.8-14.10), so the rest of the skin ships without it.
- [Whole-window Mica: rendering flags] → `sun.java2d.d3d=false` and
  `compose.interop.blending` are set only when the frame is used; the
  layer's transparency is checked after the window is shown.
- [Whole-window Mica: second monitor, DPI changes] → owner checks with two
  monitors at different scales (14.11).
- [Fluent components break the hub's UI tests] → test tags and semantics
  stay; `FrameTest` and `ComponentsTest` run in both styles.

## Migration Plan

- Desktop: screens are replaced one task at a time on the new layers; the
  app stays usable after each. New desktop files (`options.json`,
  `sync-log.json`, `skins/`) start empty; no store change. Rolling back is
  installing the previous MSI.
- Device: Automatic sync defaults to Off, so a firmware update changes
  nothing until the user chooses a mode. A device with the feature talking to
  an old desktop app gets "Update the desktop app or the firmware." for Wait;
  plain Sync still works both ways.

## Open Questions

- Exact colours, fonts and spacing of the built-in skins: settled in task
  1.2 against the mock-up; they do not change the structure.
- The battery figure the "Plugged in + on battery" warning quotes: measured
  in task 12.1.
- Native skin (D17): whether to switch to compose-fluent-ui once its 0.2.0
  is released.
