#include <PimClipboard.h>
#include <PimSettings.h>
#include <PimStyledDoc.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

namespace pim {
extern bool hostFailNextTryAlloc;  // test/pim_store/HostMemory.cpp
}

using namespace pim;
using namespace pim::ui;

namespace {

std::string plainOf(const char* body, const size_t max = kClipboardMax) {
  PString out;
  appendPlainText(body, std::strlen(body), out, max);
  return std::string(out.data(), out.size());
}

PString p(const char* text) { return PString(text); }

StyledDoc docOf(const char* text) {
  StyledDoc doc;
  doc.open(text, std::strlen(text));
  return doc;
}

std::string bodyOf(const StyledDoc& doc) { return std::string(doc.text().data(), doc.text().size()); }

std::string selectedOf(const StyledDoc& doc, const size_t max = kClipboardMax) {
  PString out;
  doc.selectedText(out, max);
  return std::string(out.data(), out.size());
}

bool paste(StyledDoc& doc, const char* text) { return doc.paste(text, std::strlen(text)); }

}  // namespace

// ---- The 64 KB cap ----

TEST(PimClipboard, CutsBetweenCharacters) {
  // "é" is two bytes: a cut inside it backs off to before it.
  EXPECT_EQ(utf8Cut("ab\xC3\xA9", 4, 3), 2u);
  EXPECT_EQ(utf8Cut("ab\xC3\xA9", 4, 4), 4u);
  // A four-byte character (😀) is kept whole or left out.
  EXPECT_EQ(utf8Cut("a\xF0\x9F\x98\x80", 5, 4), 1u);

  std::string big(kClipboardMax - 1, 'a');
  big += "\xE2\x82\xAC";  // € straddles the limit
  PString out;
  EXPECT_FALSE(appendCut(out, big.data(), big.size(), kClipboardMax));
  EXPECT_EQ(out.size(), kClipboardMax - 1);
  EXPECT_TRUE(appendCut(out, "", 0, kClipboardMax));
}

// ---- Plain text of a body ----

TEST(PimClipboard, PlainTextHidesStyles) {
  EXPECT_EQ(plainOf("A **bold** and *italic* and <u>under</u> word"), "A bold and italic and under word");
  EXPECT_EQ(plainOf("***both*** \\*not\\*"), "both *not*");
  EXPECT_EQ(plainOf("# Title\n## Sub"), "Title\nSub");
}

TEST(PimClipboard, PlainTextKeepsListsAndBoxes) {
  EXPECT_EQ(plainOf("* one\n  - two\n3. three\n- [ ] open\n- [x] done"),
            "- one\n  - two\n3. three\n[ ] open\n[x] done");
}

TEST(PimClipboard, PlainTextLinksAndCode) {
  EXPECT_EQ(plainOf("See ![map](a.png) and [file](:/0123)"), "See map and file");
  EXPECT_EQ(plainOf("```\n**raw**\n```"), "```\n**raw**\n```");
  EXPECT_EQ(plainOf("a\r\nb\n"), "a\nb\n");
  EXPECT_EQ(plainOf(""), "");
}

TEST(PimClipboard, PlainTextStopsAtMax) { EXPECT_EQ(plainOf("**ab\xC3\xA9**", 3), "ab"); }

// ---- Copy text ----

TEST(PimClipboard, ItemCopyText) {
  PString out;
  itemCopyText(p("Shopping"), p("- [ ] **milk**\n- [x] eggs\n\n"), out);
  EXPECT_EQ(std::string(out.c_str()), "Shopping\n\n[ ] milk\n[x] eggs");
  itemCopyText(p("Call Bob"), p(""), out);
  EXPECT_EQ(std::string(out.c_str()), "Call Bob");
}

TEST(PimClipboard, ContactCopyText) {
  PVector<ContactLine> lines(4);
  lines[0].field = ContactField::Phone;
  lines[0].text = "0123 456";
  lines[1].field = ContactField::Address;
  lines[1].text = "1 High St";
  lines[2].field = ContactField::Address;
  lines[2].continued = true;
  lines[2].text = "Leeds";
  lines[3].field = ContactField::Custom;
  lines[3].text = "Blue";
  const char* labels[] = {"Mobile", "Address", "", "Colour"};
  PString out;
  contactCopyText(p("Ann Lee"), p("Acme Ltd"), lines, labels, p("Met at *work*"), out);
  EXPECT_EQ(std::string(out.c_str()),
            "Ann Lee\nAcme Ltd\nMobile: 0123 456\nAddress: 1 High St\nLeeds\nColour: Blue\n\nMet at work");
  contactCopyText(p("Bob"), p(""), PVector<ContactLine>(), labels, p(""), out);
  EXPECT_EQ(std::string(out.c_str()), "Bob");
}

// ---- The editor: Copy and Paste ----

std::string visibleOf(const StyledDoc& doc) {
  std::string out;
  StyledLine line;
  for (uint32_t i = 0; i < doc.lineCount(); ++i) {
    doc.readLine(i, line);
    if (i > 0) out += '\n';
    out.append(line.text.data(), line.size());
  }
  return out;
}

TEST(PimClipboard, SelectedTextIsPlain) {
  StyledDoc doc = docOf("Some **bold** text\n- item ![pic](a.png)\nend");
  doc.setSelection(DocPos{0, 5}, DocPos{2, 3});
  EXPECT_EQ(selectedOf(doc), "bold text\n- item pic\nend");
  doc.setSelection(DocPos{0, 5}, DocPos{0, 9});
  EXPECT_EQ(selectedOf(doc), "bold");
  EXPECT_EQ(selectedOf(doc, 2), "bo");
  doc.setCaret(DocPos{0, 2});
  EXPECT_EQ(selectedOf(doc), "");
}

TEST(PimClipboard, PasteAtCaretIsPlain) {
  StyledDoc doc = docOf("ab");
  doc.setCaret(DocPos{0, 1});
  ASSERT_TRUE(paste(doc, "*x*"));
  EXPECT_EQ(bodyOf(doc), "a\\*x\\*b");  // shows as typed, not italic
  EXPECT_EQ(doc.caret().col, 4u);
  EXPECT_FALSE(doc.hasSelection());
}

TEST(PimClipboard, PasteReplacesSelectionWithoutStyle) {
  StyledDoc doc = docOf("**bold word**");
  doc.setSelection(DocPos{0, 5}, DocPos{0, 9});
  ASSERT_TRUE(paste(doc, "new"));
  EXPECT_EQ(bodyOf(doc), "**bold** new");
  EXPECT_EQ(doc.typingStyle(), 0);
}

TEST(PimClipboard, PasteSplitsLines) {
  StyledDoc doc = docOf("start end");
  doc.setCaret(DocPos{0, 6});
  ASSERT_TRUE(paste(doc, "one\r\ntwo\tthree\nfour "));
  EXPECT_EQ(bodyOf(doc), "start one\ntwo three\nfour end");
  EXPECT_EQ(doc.caret().line, 2u);
  EXPECT_EQ(doc.caret().col, 5u);
  EXPECT_EQ(doc.lineCount(), 3u);
}

TEST(PimClipboard, PasteRefusesEmpty) {
  StyledDoc doc = docOf("ab");
  EXPECT_FALSE(doc.paste("", 0));
  EXPECT_EQ(bodyOf(doc), "ab");
}

TEST(PimClipboard, SelectedTextMarkersMatchDetails) {
  const char* body = "# Head\n- [x] done\n  * sub\n2. two";
  StyledDoc doc = docOf(body);
  doc.setSelection(DocPos{0, 0}, DocPos{3, 3});
  EXPECT_EQ(selectedOf(doc), plainOf(body));
  doc.setSelection(DocPos{1, 2}, DocPos{2, 3});  // from inside the box's text: no marker there
  EXPECT_EQ(selectedOf(doc), "ne\n  - sub");
}

TEST(PimClipboard, PasteFenceInsideCodeIsLeftOut) {
  StyledDoc doc = docOf("```\ncode\n```");
  doc.setCaret(DocPos{1, 4});
  ASSERT_TRUE(paste(doc, "\n```\nmore"));
  EXPECT_EQ(visibleOf(doc), "```\ncode\n\nmore\n```");
  EXPECT_EQ(doc.caret().line, 3u);
  EXPECT_EQ(doc.caret().col, 4u);
}

TEST(PimClipboard, PasteTrimsSpacesAtHeadingStart) {
  StyledDoc doc = docOf("# Title");
  doc.setCaret(DocPos{0, 0});
  ASSERT_TRUE(paste(doc, "  indented "));
  EXPECT_EQ(visibleOf(doc), "indented Title");
  EXPECT_EQ(doc.caret().col, 9u);
}

TEST(PimClipboard, PasteMarkdownShowsAsTyped) {
  StyledDoc doc = docOf("para");
  doc.setCaret(DocPos{0, 0});
  ASSERT_TRUE(paste(doc, "# x\n- y\n1. z"));
  EXPECT_EQ(visibleOf(doc), "# x\n- y\n1. zpara");
  StyledLine line;
  for (uint32_t i = 0; i < doc.lineCount(); ++i) {
    doc.readLine(i, line);
    EXPECT_EQ(line.block.kind, BlockKind::Paragraph) << i;
  }
  doc.setSelection(DocPos{0, 0}, DocPos{2, 4});
  EXPECT_EQ(selectedOf(doc), "# x\n- y\n1. z");
  EXPECT_EQ(doc.caret().line, 2u);
}

TEST(PimClipboard, PasteInsideListItem) {
  StyledDoc doc = docOf("- one two");
  doc.setCaret(DocPos{0, 3});
  ASSERT_TRUE(paste(doc, "A\nB\nC"));
  EXPECT_EQ(visibleOf(doc), "oneA\nB\nC two");
  StyledLine line;
  doc.readLine(0, line);
  EXPECT_EQ(line.block.kind, BlockKind::Bullet);
  EXPECT_EQ(doc.caret().line, 2u);
  EXPECT_EQ(doc.caret().col, 1u);
}

TEST(PimClipboard, PasteRefusedForSize) {
  std::string big(kStyledBodyMax - 10, 'a');
  StyledDoc doc = docOf(big.c_str());
  doc.setSelection(DocPos{0, 0}, DocPos{0, 5});
  EXPECT_FALSE(paste(doc, "0123456789"));
  EXPECT_EQ(doc.text().size(), big.size());
  EXPECT_TRUE(doc.hasSelection());  // nothing changed
}

// A 64 KB, 2,500-line paste at line 0 of a 64 KB and a 200 KB note. Times go
// to the log; the bound only catches a return to a pass over the body per line.
TEST(PimClipboard, LongPasteIsFast) {
  std::string clip;
  for (int i = 0; clip.size() < kClipboardMax - 40; ++i) {
    clip += "Line " + std::to_string(i) + " *some* text here";
    clip += '\n';
  }
  const size_t clipLines = static_cast<size_t>(std::count(clip.begin(), clip.end(), '\n'));
  for (const size_t noteSize : {64u * 1024u, 200u * 1024u}) {
    std::string note;
    while (note.size() < noteSize) note += "- [ ] a **task** line in the note\n";
    StyledDoc doc = docOf(note.c_str());
    doc.setCaret(DocPos{0, 0});
    const auto start = std::chrono::steady_clock::now();
    ASSERT_TRUE(doc.paste(clip.data(), clip.size()));
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("paste %zu B, %zu lines into %zu B: %.1f ms\n", clip.size(), clipLines, note.size(), ms);
    EXPECT_EQ(doc.caret().line, clipLines);
    EXPECT_LT(ms, 500.0);
  }
}

TEST(PimClipboard, SelectionEndingAtLineStartHasNoMarker) {
  StyledDoc doc = docOf("one\n- two\n- \nfour");
  doc.setSelection(DocPos{0, 0}, DocPos{1, 0});
  EXPECT_EQ(selectedOf(doc), "one\n");
  doc.setSelection(DocPos{1, 0}, DocPos{3, 0});  // an empty item inside the selection keeps its marker
  EXPECT_EQ(selectedOf(doc), "- two\n- \n");
}

// The editor's Cut refuses a selection the clipboard can't hold whole, so
// nothing past 64 KB is deleted unseen.
TEST(PimClipboard, SelectionOverClipboardIsReportedCut) {
  std::string note(kClipboardMax + 100, 'a');
  StyledDoc doc = docOf(note.c_str());
  doc.setSelection(DocPos{0, 0}, DocPos{0, static_cast<uint32_t>(note.size())});
  PString out;
  EXPECT_FALSE(doc.selectedText(out, kClipboardMax));
  EXPECT_EQ(out.size(), kClipboardMax);
  EXPECT_EQ(doc.text().size(), note.size());  // the note keeps its text
  doc.setSelection(DocPos{0, 0}, DocPos{0, 10});
  EXPECT_TRUE(doc.selectedText(out, kClipboardMax));
}

TEST(PimClipboard, PasteRefusedForPsramChangesNothing) {
  StyledDoc doc = docOf("keep this");
  doc.setSelection(DocPos{0, 0}, DocPos{0, 4});
  hostFailNextTryAlloc = true;  // the probe fails
  EXPECT_FALSE(paste(doc, "new\nlines"));
  hostFailNextTryAlloc = false;
  EXPECT_EQ(bodyOf(doc), "keep this");
  EXPECT_TRUE(doc.hasSelection());
}

// One-line fields (17.2).
TEST(PimClipboard, SingleLinePasteGoesInAtTheCaret) {
  std::string text = "Buy milk";
  size_t cursor = 4;  // after "Buy "
  const char clip[] = "oat ";
  EXPECT_TRUE(pasteSingleLine(text, cursor, clip, strlen(clip), 40));
  EXPECT_EQ(text, "Buy oat milk");
  EXPECT_EQ(cursor, 8u);
}

TEST(PimClipboard, SingleLinePasteTurnsBreaksAndTabsIntoSpaces) {
  std::string text;
  size_t cursor = 0;
  const char clip[] = "a\nb\r\nc\td\re\x01" "f";
  EXPECT_TRUE(pasteSingleLine(text, cursor, clip, strlen(clip), 40));
  EXPECT_EQ(text, "a b c d ef");
  EXPECT_EQ(cursor, text.size());
}

TEST(PimClipboard, SingleLinePasteIsCutBetweenCharacters) {
  std::string text = "ab";
  size_t cursor = 2;
  const char clip[] = "x\xC3\xA9y";  // "xéy": é is two bytes
  EXPECT_TRUE(pasteSingleLine(text, cursor, clip, strlen(clip), 4));
  EXPECT_EQ(text, "abx");  // é would pass the limit, so it and the rest are left out
  EXPECT_EQ(cursor, 3u);
}

TEST(PimClipboard, SingleLinePasteIntoAFullFieldDoesNothing) {
  std::string text = "full";
  size_t cursor = 1;
  const char clip[] = "more";
  EXPECT_FALSE(pasteSingleLine(text, cursor, clip, strlen(clip), 4));
  EXPECT_EQ(text, "full");
  EXPECT_EQ(cursor, 1u);
  const char breaks[] = "\x01\x02";
  EXPECT_FALSE(pasteSingleLine(text, cursor, breaks, strlen(breaks), 40));  // nothing printable
}

TEST(PimClipboard, SingleLinePasteOfALongClipboardKeepsTheRoom) {
  std::string text;
  size_t cursor = 0;
  const std::string clip(kClipboardMax, 'z');
  EXPECT_TRUE(pasteSingleLine(text, cursor, clip.data(), clip.size(), 100));
  EXPECT_EQ(text.size(), 100u);
}

TEST(PimClipboard, SingleLinePasteDropsTrailingBreak) {
  std::string text = "ab";
  size_t cursor = 2;
  const char* clip = " cd\r\n";
  EXPECT_TRUE(pim::ui::pasteSingleLine(text, cursor, clip, strlen(clip), 40));
  EXPECT_EQ(text, "ab cd");
  EXPECT_EQ(cursor, 5u);
}

// Look Up in a one-line field takes the word at the caret.
TEST(PimClipboard, WordAtTheCaret) {
  const std::string text = "don't fix it, Sam";
  size_t start = 0;
  size_t end = 0;
  ASSERT_TRUE(wordAt(text.data(), text.size(), 2, start, end));
  EXPECT_EQ(text.substr(start, end - start), "don't");
  ASSERT_TRUE(wordAt(text.data(), text.size(), 9, start, end));  // just after "fix"
  EXPECT_EQ(text.substr(start, end - start), "fix");
  ASSERT_TRUE(wordAt(text.data(), text.size(), text.size(), start, end));
  EXPECT_EQ(text.substr(start, end - start), "Sam");
  EXPECT_FALSE(wordAt(" , ", 3, 1, start, end));
  const std::string accented = "café au lait";
  ASSERT_TRUE(wordAt(accented.data(), accented.size(), 1, start, end));
  EXPECT_EQ(accented.substr(start, end - start), "café");
}

// Spec "Selection actions": Look Up's query is the selection, trimmed.
TEST(PimClipboard, LookUpQuery) {
  std::string query;
  const std::string quoted = "\"Ephemeral,\" ";
  ASSERT_TRUE(lookupQuery(quoted.data(), quoted.size(), query));
  EXPECT_EQ(query, "Ephemeral");
  const std::string phrase = "(ad\nhoc)";
  ASSERT_TRUE(lookupQuery(phrase.data(), phrase.size(), query));
  EXPECT_EQ(query, "ad hoc");
  EXPECT_FALSE(lookupQuery("... !", 5, query));
  const std::string longText(100, 'a');
  ASSERT_TRUE(lookupQuery(longText.data(), longText.size(), query));
  EXPECT_EQ(query.size(), kLookupMax);
}
