#if CROSSPDA_PIM

#include "NoteViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimDateFormat.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

#include "PimEditorActivity.h"
#include "PimService.h"
#include "PimTextRender.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using pim::ui::LaidLine;
using pim::ui::LaidPiece;
using pim::ui::TextFont;
using namespace pim_text;

namespace {

constexpr int16_t kSide = 16;  // left and right margin of the text
constexpr int16_t kTop = 8;
constexpr int16_t kHeaderGap = 12;

const char* sourceKindLabel(const uint8_t kind) {
  switch (static_cast<pim::SourceKind>(kind)) {
    case pim::SourceKind::Email:
      return tr(STR_PIM_SOURCE_EMAIL);
    case pim::SourceKind::WebPage:
      return tr(STR_PIM_SOURCE_WEB);
    case pim::SourceKind::SharedText:
      return tr(STR_PIM_SOURCE_TEXT);
    case pim::SourceKind::Book:
      return tr(STR_BOOK);
    case pim::SourceKind::Import:
      return tr(STR_PIM_SOURCE_IMPORT);
    default:
      return tr(STR_PIM_SOURCE_OTHER);
  }
}

// "Email from Bob Smith, 3 Dec" (spec pim-item-screens "Shared notes show
// their source"); empty for a note with no source.
void formatSource(const pim::Item& note, char* out, const size_t size) {
  out[0] = '\0';
  if (!note.sourceKind) return;
  const char* kind = sourceKindLabel(*note.sourceKind);
  char text[80];
  if (note.sourceFrom.empty()) {
    snprintf(text, sizeof(text), "%s", kind);
  } else if (*note.sourceKind == static_cast<uint8_t>(pim::SourceKind::Book)) {
    snprintf(text, sizeof(text), tr(STR_PIM_SOURCE_BOOK_FORMAT), note.sourceFrom.c_str());
  } else {
    snprintf(text, sizeof(text), tr(STR_PIM_SOURCE_FROM_FORMAT), kind, note.sourceFrom.c_str());
  }
  if (!note.sourceDate) {
    snprintf(out, size, "%s", text);
    return;
  }
  uint32_t date = 0;
  uint32_t seconds = 0;
  PimService::localTime(*note.sourceDate, date, seconds);
  char day[pim::ui::kDateTextSize];
  pim::ui::formatDate(day, sizeof(day), date, pim::ui::DateStyle::DayMonth, PIM_SERVICE.settings().appearance.dateOrder,
                      pim::ui::kEnglishDateNames);
  snprintf(out, size, tr(STR_PIM_SOURCE_DATE_FORMAT), text, day);
}

}  // namespace

NoteViewScreen::NoteViewScreen(GfxRenderer& renderer, MappedInputManager& mappedInput, const pim::RecordId& item,
                               const pim::ui::AppSlot app)
    : PimRecordScreen("PimNoteView", renderer, mappedInput, app, item) {}

const char* NoteViewScreen::title() const { return tr(STR_PIM_NOTES); }

// Spec pim-item-screens "Record action bar": in the record's notebook (or the default, if it is gone).
void NoteViewScreen::onNew() {
  if (!PIM_SERVICE.isOpen()) return;
  const pim::RecordId into = pim::ui::newItemNotebook(notebook, PIM_SERVICE.store());
  newNote(into);
}

// Spec "Details menu for settings and links": Move, Link, Private and Copy;
// the title and body are edited where they are shown.
void NoteViewScreen::onDetails() { showDetails(pim::kRoleNote, nullptr, 0); }

void NoteViewScreen::editBody() { edit(EditPart::Body); }

void NoteViewScreen::editAtTap() {
  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) {  // a long press routed as a tap: the end, as before
    editBody();
    return;
  }
  uint32_t offset = UINT32_MAX;
  int emptyLines = 0;
  {
    RenderLock lock;  // the render task extends the layout
    if (page < layout.pageStarts.size()) {
      const uint32_t first = layout.pageStarts[page];
      const uint32_t end = page + 1 < layout.pageStarts.size() ? layout.pageStarts[page + 1] : layout.nextLine;
      const bool lastPage = page + 1 == layout.pageStarts.size() && layout.complete;
      const RendererMeasure measure(renderer);
      const int gap = std::max(1, measure.lineHeight(pim::ui::TextFont::Body));
      if (first >= end) {  // an empty note: its ruled lines from the top of the body
        if (lastPage && y > bodyStartY) {
          emptyLines = (y - bodyStartY) / gap;
          offset = static_cast<uint32_t>(body.size());
        }
      }
      for (uint32_t i = first; i < end; ++i) {
        const LaidLine& line = layout.lines[i];
        const int lineBottom = pageTop + line.y + line.height;
        if (y >= lineBottom && i + 1 < end) continue;
        // Below the last line of the text, past a little slack: empty lines down to the tap.
        if (lastPage && i + 1 == end && y >= lineBottom + gap / 3) {
          emptyLines = (y - lineBottom) / gap + 1;
          offset = static_cast<uint32_t>(body.size());
        } else {
          offset = pim::ui::noteSourceAtX(body.c_str(), parsed, layout, i, x - bodyLeft, measure);
        }
        break;
      }
    }
  }
  edit(EditPart::Body, offset, emptyLines);
}

void NoteViewScreen::edit(const EditPart part, const uint32_t offset, const int emptyLines) {
  // The body editor is headed by the note's title, so it is clear which note is open.
  const char* label = part == EditPart::Title ? tr(STR_PIM_TITLE)
                      : noteTitle.empty()     ? tr(STR_PIM_UNTITLED)
                                              : noteTitle.c_str();
  std::string start;
  if (part == EditPart::Title) {
    start.assign(noteTitle.c_str(), noteTitle.size());
  } else {
    start.assign(body.c_str(), body.size());
  }
  // The title is one line of plain text; the body is edited formatted.
  const auto editorMode = part == EditPart::Title ? PimEditorActivity::Mode::Title : PimEditorActivity::Mode::Body;
  const size_t limit = part == EditPart::Title ? std::max(pim::ui::kTitleEditMax, start.size()) : 0;
  auto created =
      makeUniqueNoThrow<PimEditorActivity>(renderer, mappedInput, label, std::move(start), editorMode, limit);
  if (!created) {
    LOG_ERR("PIM", "OOM: note editor");
    return;
  }
  if (part == EditPart::Body && offset != UINT32_MAX) created->startAt(offset, emptyLines);
  created->editsItem(item, recordPrivate());
  std::unique_ptr<Activity> editor = std::move(created);
  app.clearTapFlash();
  startActivityForResult(std::move(editor), [this, part](const ActivityResult& result) {
    if (!result.isCancelled) saveEdit(part, std::get<KeyboardResult>(result.data).text);
  });
}

void NoteViewScreen::saveEdit(const EditPart part, const std::string& text) {
  pim::Item note;
  pim::PimStore& store = PIM_SERVICE.store();
  if (!store.getItem(item, note) || note.trashedAt) {
    load();
    return;
  }
  switch (part) {
    case EditPart::Title:
      if (!pim::ui::titleFromTyping(text.c_str(), text.size(), note.title)) return;  // emptied: keep the title
      break;
    case EditPart::Body:
      note.body.assign(text.c_str(), text.size());
      break;
  }
  if (!store.saveItem(note)) {
    LOG_ERR("PIM", "Note not saved: %u", static_cast<unsigned>(store.lastError()));
    return;
  }
  show(note, true);
}

void NoteViewScreen::onEnterScreen() {
  app.on(kBoxAction, &NoteViewScreen::onBoxEvent, this);
  app.on(kTitleAction, &NoteViewScreen::onTitleEvent, this);
  app.on(kBodyAction, &NoteViewScreen::onBodyEvent, this);
  registerLinked();
  const pim::ui::ScreenHistory& history = PIM_SERVICE.history();
  if (!history.empty() && history.top().item == item) {
    restoreOffset = static_cast<uint32_t>(std::max<int64_t>(0, history.top().anchor.time));
  }
  load();
}

void NoteViewScreen::load() {
  pim::Item note;
  const bool ok = PIM_SERVICE.isOpen() && PIM_SERVICE.store().getItem(item, note) && !note.trashedAt &&
                  (note.roles & pim::kRoleNote);
  show(note, ok);
}

void NoteViewScreen::show(pim::Item& note, const bool ok) {
  notebook = note.notebook;
  loadLinked();
  pim::ui::ParsedMarkdown fresh;
  char header[sizeof(source)] = "";
  if (ok) {
    parseMarkdown(note.body.c_str(), note.body.size(), fresh);
    formatSource(note, header, sizeof(header));
  }
  {
    RenderLock lock;
    found = ok;
    noteTitle.swap(note.title);
    body.swap(note.body);
    parsed.blocks.swap(fresh.blocks);
    parsed.runs.swap(fresh.runs);
    std::copy(header, header + sizeof(header), source);
    layoutDirty = true;
  }  // the old body and runs, now in `note` and `fresh`, are freed after the lock
  requestUpdate();
}

void NoteViewScreen::toggleBox(const uint32_t block) {
  if (block >= parsed.blocks.size() || parsed.blocks[block].kind != pim::ui::BlockKind::Checkbox) return;
  pim::Item note;
  pim::PimStore& store = PIM_SERVICE.store();
  if (!store.getItem(item, note) || note.trashedAt || note.body != body) {  // changed elsewhere: show what is stored
    load();
    return;
  }
  if (!pim::ui::toggleCheckbox(note.body, parsed.blocks[block].checkOffset)) return;
  if (!store.saveItem(note)) {
    LOG_ERR("PIM", "Note not saved: %u", static_cast<unsigned>(store.lastError()));
    return;
  }
  show(note, true);
}

void NoteViewScreen::onBoxEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<NoteViewScreen*>(user);
  if (event.value >= 0) self->toggleBox(static_cast<uint32_t>(event.value));
}

void NoteViewScreen::onTitleEvent(const fui::ActionEvent&, void* user) {
  static_cast<NoteViewScreen*>(user)->edit(EditPart::Title);
}

void NoteViewScreen::onBodyEvent(const fui::ActionEvent&, void* user) {
  static_cast<NoteViewScreen*>(user)->editAtTap();
}

bool NoteViewScreen::onButtonAction(const pim::ui::ButtonAction action) {
  if (action != pim::ui::ButtonAction::Previous && action != pim::ui::ButtonAction::Next) return false;
  uint32_t to = page;
  {
    RenderLock lock;  // the render task extends the layout
    const bool last = layout.complete && page + 1 >= layout.pageStarts.size();
    if (action == pim::ui::ButtonAction::Next && !last) ++to;
    if (action == pim::ui::ButtonAction::Previous && page > 0) --to;
  }
  if (to != page) turnPage(to);
  return true;
}

void NoteViewScreen::turnPage(const uint32_t to) {
  uint32_t offset = 0;
  {
    RenderLock lock;
    page = to;
    if (to < layout.pageStarts.size()) offset = layout.lines.empty() ? 0 : layout.lines[layout.pageStarts[to]].source;
  }
  // The anchor's time holds the page's first source byte (a note has no timeline).
  pim::ui::ScrollAnchor anchor;
  anchor.time = offset;
  // Opened over Share, the history's top is another screen's.
  if (!isOpenedOver() && !PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(anchor);
  clearWordSelection();
  app.clearTapFlash();
  requestUpdate();
}

void NoteViewScreen::buildContent(UiScreen& screen, const fui::Rect content) {
  if (!found) {
    fui::TextStyle style = screen.theme().bodyText;
    style.align = fui::TextAlign::Center;
    screen.target().text(content, tr(STR_PIM_NOTE_GONE), style);
    return;
  }
  const int16_t left = static_cast<int16_t>(content.x + kSide);
  const int16_t width = static_cast<int16_t>(content.width - 2 * kSide);
  const int16_t footer = static_cast<int16_t>(renderer.getLineHeight(SMALL_FONT_ID));
  const int16_t pageHeight = static_cast<int16_t>(content.height - kTop - footer);
  const int16_t titleHeight = static_cast<int16_t>(renderer.getLineHeight(kTitleFont));
  const int16_t sourceHeight = source[0] ? static_cast<int16_t>(renderer.getLineHeight(SMALL_FONT_ID)) : 0;
  // Linked items sit under the title on the first page.
  const int16_t linkedRows = linkedHeight();
  const int16_t header = static_cast<int16_t>(titleHeight + sourceHeight + linkedRows + kHeaderGap);
  pim::ui::NoteLayoutParams params;
  params.width = width;
  params.pageHeight = pageHeight;
  params.firstPageTop = header;
  params.maxBoxesPerPage = kMaxBoxes;
  const RendererMeasure measure(renderer);
  if (layoutDirty) {
    pim::ui::resetNoteLayout(layout);
    layoutDirty = false;
  }
  pim::ui::layoutNoteUntil(body.c_str(), parsed, params, measure, 0, layout);
  if (restoreOffset > 0) {  // Back: lay out up to the saved text
    while (!layout.complete && !layout.lines.empty() &&
           layout.lines[layout.pageStarts.back()].source <= restoreOffset) {
      pim::ui::layoutNoteUntil(body.c_str(), parsed, params, measure, static_cast<uint32_t>(layout.pageStarts.size()),
                               layout);
    }
    page = pim::ui::notePageOf(layout, restoreOffset);
    restoreOffset = 0;
  }
  pim::ui::layoutNoteUntil(body.c_str(), parsed, params, measure, page, layout);
  const uint32_t pageCount = static_cast<uint32_t>(layout.pageStarts.size());
  page = std::min(page, pageCount - 1);
  const int16_t top = static_cast<int16_t>(content.y + kTop);
  const auto bodyTop = static_cast<int16_t>(page == 0 ? top + header : top);
  const auto bodyBottom = static_cast<int16_t>(content.y + content.height - footer);
  bodyLeft = left;
  pageTop = top;
  bodyStartY = bodyTop;

  // Tap areas: the title, then the body under it. Checklist lines are
  // registered after the body's and win where they overlap.
  if (page == 0) {
    screen.frame().hit(fui::Rect{content.x, top, content.width, titleHeight}, kTitleAction, 0, fui::InputTouch);
  }
  screen.frame().hit(fui::Rect{content.x, bodyTop, content.width, static_cast<int16_t>(bodyBottom - bodyTop)},
                     kBodyAction, 0, fui::InputTouch);

  if (page == 0) {
    const char* shown = noteTitle.empty() ? tr(STR_PIM_UNTITLED) : noteTitle.c_str();
    drawViewTitle(kTitleFont, left, top, width, shown);
    if (source[0]) {
      renderer.drawText(SMALL_FONT_ID, left, top + titleHeight,
                        renderer.truncatedText(SMALL_FONT_ID, source, width).c_str());
    }
    if (linkedRows > 0) {
      drawLinked(screen, fui::Rect{content.x, static_cast<int16_t>(top + titleHeight + sourceHeight), content.width,
                                   linkedRows});
    }
  }

  const uint32_t first = layout.pageStarts[page];
  const uint32_t end = page + 1 < pageCount ? layout.pageStarts[page + 1] : layout.nextLine;
  uint8_t boxes = 0;
  // Ruled like lined paper: under each line, then on down the page at the body's spacing.
  int ruleY = bodyTop - 2;
  for (uint32_t i = first; i < end; ++i) {
    const LaidLine& line = layout.lines[i];
    ruleY = top + line.y + line.height - 2;
    pim_text::drawRule(renderer, left, width, ruleY);
    drawLine(line, left, top);
    if (line.firstOfBlock) {
      pim_text::drawMarker(renderer, parsed.blocks[line.block], left + line.textX, top + line.y, line.height);
    }
    const pim::ui::MarkdownBlock& block = parsed.blocks[line.block];
    // The whole first line of a checklist item ticks it: easier to hit than the box.
    if (line.firstOfBlock && block.kind == pim::ui::BlockKind::Checkbox && line.block <= INT16_MAX &&
        boxes < kMaxBoxes) {
      screen.frame().hit(fui::Rect{content.x, static_cast<int16_t>(top + line.y), content.width, line.height},
                         kBoxAction, static_cast<int16_t>(line.block), fui::InputTouch);
      ++boxes;
    }
  }

  const int ruleGap = measure.lineHeight(TextFont::Body);
  for (ruleY += ruleGap; ruleY < bodyBottom; ruleY += ruleGap) pim_text::drawRule(renderer, left, width, ruleY);

  if (pageCount > 1 || !layout.complete) {
    char text[24];  // the page count is known once the last page is laid out
    if (layout.complete) {
      snprintf(text, sizeof(text), "%u/%u", static_cast<unsigned>(page + 1), static_cast<unsigned>(pageCount));
    } else {
      snprintf(text, sizeof(text), "%u", static_cast<unsigned>(page + 1));
    }
    const int w = renderer.getTextWidth(SMALL_FONT_ID, text);
    renderer.drawText(SMALL_FONT_ID, content.x + content.width - kSide - w, content.y + content.height - footer, text);
  }
}

void NoteViewScreen::drawLine(const LaidLine& line, const int16_t left, const int16_t top) {
  const pim::ui::MarkdownBlock& block = parsed.blocks[line.block];
  const int fontId = fontFor(pim::ui::blockFont(block));
  const int y = top + line.y;
  const int underlineY = y + renderer.getFontAscenderSize(fontId) + 2;
  char text[160];
  for (uint32_t p = line.firstPiece; p < line.firstPiece + line.pieceCount; ++p) {
    const LaidPiece& piece = layout.pieces[p];
    const char* from = body.c_str() + piece.start;
    if (piece.kind == pim::ui::RunKind::Text) {
      const size_t length = wholeChars(from, piece.end - piece.start, sizeof(text) - 1);
      std::copy(from, from + length, text);
      text[length] = '\0';
    } else {
      formatPlaceholder(text, sizeof(text), piece.kind, from, piece.end - piece.start);
    }
    const int x = left + piece.x;
    renderer.drawText(fontId, x, y, text, true, fontStyle(piece.style));
    if (piece.kind == pim::ui::RunKind::Text) {
      addWordSpan(static_cast<int16_t>(x), static_cast<int16_t>(y), line.height, text, strlen(text), fontId,
                  fontStyle(piece.style), SpanGroup::NoteBody);
    }
    if (piece.style & pim::ui::kStyleUnderline) renderer.drawLine(x, underlineY, x + piece.width, underlineY);
  }
}

#endif  // CROSSPDA_PIM
