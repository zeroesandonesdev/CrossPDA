#if CROSSPDA_PIM

#include "NoteViewScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PimDateFormat.h>
#include <PimNoteEdit.h>
#include <PimNotebookPicker.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "PimService.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using pim::ui::LaidLine;
using pim::ui::LaidPiece;
using pim::ui::TextFont;

namespace {

constexpr int16_t kSide = 16;  // left and right margin of the text
constexpr int16_t kTop = 8;
constexpr int16_t kHeaderGap = 12;

int fontFor(const TextFont font) {
#ifdef OMIT_FONTS
  (void)font;
  return NOTOSANS_14_FONT_ID;
#else
  switch (font) {
    case TextFont::Heading1:
      return NOTOSANS_18_FONT_ID;
    case TextFont::Heading2:
      return NOTOSANS_16_FONT_ID;
    default:
      return NOTOSANS_14_FONT_ID;  // body and headings 3-6 (bold)
  }
#endif
}

constexpr int kTitleFont =
#ifdef OMIT_FONTS
    NOTOSANS_14_FONT_ID;
#else
    NOTOSANS_18_FONT_ID;
#endif

EpdFontFamily::Style fontStyle(const uint8_t style) {
  return static_cast<EpdFontFamily::Style>(style & (pim::ui::kStyleBold | pim::ui::kStyleItalic));
}

// "[image: receipt.jpg]" (spec pim-text-entry "Attachment placeholders are kept").
void formatPlaceholder(char* out, const size_t size, const pim::ui::RunKind kind, const char* name,
                       const size_t length) {
  char shown[96];
  const size_t n = std::min(length, sizeof(shown) - 1);
  std::copy(name, name + n, shown);
  shown[n] = '\0';
  snprintf(out, size, kind == pim::ui::RunKind::Image ? tr(STR_PIM_IMAGE_FORMAT) : tr(STR_PIM_FILE_FORMAT), shown);
}

// Bytes of `text` that fit `room`, not cutting a UTF-8 character.
size_t wholeChars(const char* text, const size_t length, const size_t room) {
  if (length <= room) return length;
  size_t n = room;
  while (n > 0 && (static_cast<uint8_t>(text[n]) & 0xC0) == 0x80) --n;
  return n;
}

class RendererMeasure final : public pim::ui::TextMeasure {
 public:
  explicit RendererMeasure(const GfxRenderer& renderer) : renderer(renderer) {}
  int textWidth(const TextFont font, const uint8_t style, const char* text, size_t length) const override {
    char buffer[128];
    int width = 0;
    while (length > 0) {  // long words in parts: close enough where they are broken anyway
      size_t n = wholeChars(text, length, sizeof(buffer) - 1);
      if (n == 0) n = std::min(length, sizeof(buffer) - 1);
      std::copy(text, text + n, buffer);
      buffer[n] = '\0';
      // The advance, as drawText moves; getTextWidth gives the ink width only.
      width += renderer.getTextAdvanceX(fontFor(font), buffer, fontStyle(style), 0, BidiUtils::BidiBaseDir::AUTO,
                                        GfxRenderer::TextMeasureMode::Rendered);
      text += n;
      length -= n;
    }
    return width;
  }
  int lineHeight(const TextFont font) const override { return renderer.getLineHeight(fontFor(font)); }
  int spaceWidth(const TextFont font) const override { return renderer.getSpaceWidth(fontFor(font)); }
  int placeholderWidth(const TextFont font, const uint8_t style, const pim::ui::RunKind kind, const char* name,
                       const size_t length) const override {
    char text[128];
    formatPlaceholder(text, sizeof(text), kind, name, length);
    return textWidth(font, style, text, strlen(text));
  }

 private:
  const GfxRenderer& renderer;
};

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
  const time_t seconds = static_cast<time_t>(*note.sourceDate / 1000);
  tm local{};
  localtime_r(&seconds, &local);
  const uint32_t date =
      static_cast<uint32_t>((local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday);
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
void NoteViewScreen::onNew() { newNote(pim::ui::newItemNotebook(notebook, PIM_SERVICE.store())); }

void NoteViewScreen::onDetails() {
  const char* options[3] = {tr(STR_PIM_TITLE), tr(STR_PIM_ADD_LINE), tr(STR_PIM_NOTE_TEXT)};
  const int count = pim::ui::bodyEditableInKeyboard(body) ? 3 : 2;
  showOptions(tr(STR_DETAILS), options, count, 0, [this](const int choice) { edit(static_cast<EditPart>(choice)); });
}

void NoteViewScreen::editBody() { edit(pim::ui::bodyEditableInKeyboard(body) ? EditPart::Body : EditPart::AddLine); }

void NoteViewScreen::edit(const EditPart part) {
  const char* label = part == EditPart::Title     ? tr(STR_PIM_TITLE)
                      : part == EditPart::AddLine ? tr(STR_PIM_ADD_LINE)
                                                  : tr(STR_PIM_NOTE_TEXT);
  std::string start;
  if (part == EditPart::Title) start.assign(noteTitle.c_str(), noteTitle.size());
  if (part == EditPart::Body) start.assign(body.c_str(), body.size());
  const size_t limit = part == EditPart::Title  ? std::max(pim::ui::kTitleEditMax, start.size())
                       : part == EditPart::Body ? pim::ui::kBodyEditMax
                                                : pim::ui::kTypedTextMax;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, label, std::move(start), limit,
                                                           InputType::Text, part != EditPart::Title);
  if (!keyboard) {
    LOG_ERR("PIM", "OOM: note keyboard");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(keyboard), [this, part](const ActivityResult& result) {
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
    case EditPart::AddLine:
      pim::ui::appendLine(note.body, text.c_str(), text.size());
      break;
    case EditPart::Body:
      if (!pim::ui::bodyEditableInKeyboard(note.body)) {  // changed elsewhere meanwhile: show it, keep it
        LOG_INF("PIM", "Note changed while editing; not saved");
        load();
        return;
      }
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
  static_cast<NoteViewScreen*>(user)->editBody();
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
  if (!PIM_SERVICE.history().empty()) PIM_SERVICE.history().setAnchor(anchor);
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
  const int16_t header = static_cast<int16_t>(titleHeight + sourceHeight + kHeaderGap);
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

  // Tap areas: the title, then the body under it. Checklist lines are
  // registered after the body's and win where they overlap.
  if (page == 0) {
    screen.frame().hit(fui::Rect{content.x, top, content.width, titleHeight}, kTitleAction, 0, fui::InputTouch);
  }
  screen.frame().hit(fui::Rect{content.x, bodyTop, content.width, static_cast<int16_t>(bodyBottom - bodyTop)},
                     kBodyAction, 0, fui::InputTouch);

  if (page == 0) {
    const char* shown = noteTitle.empty() ? tr(STR_PIM_UNTITLED) : noteTitle.c_str();
    renderer.drawText(kTitleFont, left, top,
                      renderer.truncatedText(kTitleFont, shown, width, EpdFontFamily::BOLD).c_str(), true,
                      EpdFontFamily::BOLD);
    if (source[0]) {
      renderer.drawText(SMALL_FONT_ID, left, top + titleHeight,
                        renderer.truncatedText(SMALL_FONT_ID, source, width).c_str());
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
    drawRule(left, width, ruleY);
    drawLine(line, left, top);
    if (line.firstOfBlock) drawMarker(line, left, top);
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
  for (ruleY += ruleGap; ruleY < bodyBottom; ruleY += ruleGap) drawRule(left, width, ruleY);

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

void NoteViewScreen::drawLine(const LaidLine& line, const int16_t left, const int16_t top) const {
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
    if (piece.style & pim::ui::kStyleUnderline) renderer.drawLine(x, underlineY, x + piece.width, underlineY);
  }
}

void NoteViewScreen::drawRule(const int16_t left, const int16_t width, const int y) const {
  for (int x = left; x < left + width; x += 4) renderer.drawPixel(x, y);  // dotted, so it reads as faint
}

void NoteViewScreen::drawMarker(const LaidLine& line, const int16_t left, const int16_t top) const {
  const pim::ui::MarkdownBlock& block = parsed.blocks[line.block];
  const int fontId = fontFor(TextFont::Body);
  const int markerX = left + line.textX - pim::ui::kMarkerWidth;
  const int y = top + line.y;
  switch (block.kind) {
    case pim::ui::BlockKind::Bullet:
      renderer.drawText(fontId, markerX + 8, y, "\xE2\x80\xA2");  // •
      break;
    case pim::ui::BlockKind::Numbered: {
      char number[16];
      snprintf(number, sizeof(number), "%u.", static_cast<unsigned>(block.number));
      const int w = renderer.getTextWidth(fontId, number);
      renderer.drawText(fontId, left + line.textX - 8 - w, y, number);
      break;
    }
    case pim::ui::BlockKind::Checkbox: {
      const int size = std::min(22, line.height - 8);
      const int boxX = markerX + 4;
      const int boxY = y + (line.height - size) / 2;
      renderer.drawRect(boxX, boxY, size, size, 2, true);
      if (block.checked) {
        renderer.drawLine(boxX + 4, boxY + size / 2, boxX + size / 2 - 1, boxY + size - 5, 3, true);
        renderer.drawLine(boxX + size / 2 - 1, boxY + size - 5, boxX + size - 4, boxY + 4, 3, true);
      }
      break;
    }
    default:
      break;
  }
}

#endif  // CROSSPDA_PIM
