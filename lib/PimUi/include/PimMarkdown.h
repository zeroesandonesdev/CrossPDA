#pragma once

// Note bodies are Markdown (design D10, spec pim-text-entry). This parser
// turns a body into blocks (one per line) and styled runs for the viewer,
// the editor and the .txt export. Each text run is an exact range of the
// source, with markers outside it, so the editor can map visible text back
// to the Markdown. Formatting: **bold** or __bold__, *italic* or _italic_,
// ***both***, <u>underline</u>, # headings, - * + bullets, 1. or 1)
// numbered items, - [ ] checkboxes, image links (![name](target)) and Joplin
// attachment links ([name](:/id)). A marker is formatting only if it is
// closed on the same line; otherwise it is plain text. A backslash before a
// marker shows the marker as text. Fenced code (```) is plain text.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

// Run style bits.
constexpr uint8_t kStyleBold = 1;
constexpr uint8_t kStyleItalic = 2;
constexpr uint8_t kStyleUnderline = 4;

enum class RunKind : uint8_t {
  Text,        // visible text is the source range itself
  Image,       // ![name](target)
  Attachment,  // [name](:/id), a Joplin resource link
};

struct MarkdownRun {
  uint32_t start = 0;  // source range: the text, or the whole link
  uint32_t end = 0;
  uint32_t nameStart = 0;  // Image and Attachment: the link name, or the target if the name is empty
  uint32_t nameEnd = 0;
  RunKind kind = RunKind::Text;
  uint8_t style = 0;
};

enum class BlockKind : uint8_t { Paragraph, Heading, Bullet, Numbered, Checkbox, Code };

struct MarkdownBlock {
  BlockKind kind = BlockKind::Paragraph;
  uint8_t level = 0;       // heading 1-6; list indent in 2-space steps (tab = 4 spaces)
  bool checked = false;    // Checkbox
  uint32_t number = 0;     // Numbered: the number written
  uint32_t lineStart = 0;  // the whole line, without its line break
  uint32_t lineEnd = 0;
  uint32_t contentStart = 0;  // after the block's marker ("# ", "- [ ] ")
  uint32_t checkOffset = 0;   // Checkbox: the ' ' or 'x' between the brackets
  uint32_t firstRun = 0;      // runs [firstRun, firstRun + runCount)
  uint32_t runCount = 0;
};

struct ParsedMarkdown {
  PVector<MarkdownBlock> blocks;
  PVector<MarkdownRun> runs;
};

// What one line passes to the next.
struct MarkdownLineState {
  bool inFence = false;  // inside fenced code
};

// Parses one line, [lineStart, lineEnd) of `text`, appending its runs.
// Parse lines in order from the top, or from a line whose state is known:
// a fence changes every line below it.
MarkdownBlock parseMarkdownLine(const char* text, uint32_t lineStart, uint32_t lineEnd, MarkdownLineState& state,
                                PVector<MarkdownRun>& runs);
// Whether a backslash before `c` hides itself and shows `c` as text.
bool isMarkdownEscapable(char c);
// The state after line [lineStart, lineEnd), without parsing its text, as
// parseMarkdownLine() would leave it.
void advanceLineState(const char* text, uint32_t lineStart, uint32_t lineEnd, MarkdownLineState& state);
// Parses a whole body: one block per line, blank lines included. Uses about
// 32 B of PSRAM per line and 20 B per run: for long bodies, parse only the
// lines needed with parseMarkdownLine().
void parseMarkdown(const char* text, size_t length, ParsedMarkdown& out);

}  // namespace pim::ui
