#include <ArduinoJson.h>
#include <PimMarkdown.h>
#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <sstream>
#include <string>

using namespace pim;
using namespace pim::ui;

namespace {

// Runs as "style:text" joined by "|": B bold, I italic, U underline;
// images and attachments as "img:name" and "file:name".
std::string describe(const std::string& text, const ParsedMarkdown& parsed, const MarkdownBlock& block) {
  std::string out;
  for (uint32_t i = block.firstRun; i < block.firstRun + block.runCount; ++i) {
    const MarkdownRun& run = parsed.runs[i];
    if (!out.empty()) out += "|";
    if (run.kind != RunKind::Text) {
      out += run.kind == RunKind::Image ? "img:" : "file:";
      out += text.substr(run.nameStart, run.nameEnd - run.nameStart);
      continue;
    }
    if (run.style & kStyleBold) out += "B";
    if (run.style & kStyleItalic) out += "I";
    if (run.style & kStyleUnderline) out += "U";
    out += ":" + text.substr(run.start, run.end - run.start);
  }
  return out;
}

struct Parsed {
  std::string text;
  ParsedMarkdown md;
  explicit Parsed(std::string body) : text(std::move(body)) { parseMarkdown(text.data(), text.size(), md); }
  std::string line(size_t i = 0) const { return describe(text, md, md.blocks[i]); }
  const MarkdownBlock& block(size_t i = 0) const { return md.blocks[i]; }
};

}  // namespace

TEST(PimMarkdown, PlainText) {
  const Parsed p("Just words, nothing else.");
  ASSERT_EQ(p.md.blocks.size(), 1u);
  EXPECT_EQ(p.block().kind, BlockKind::Paragraph);
  EXPECT_EQ(p.line(), ":Just words, nothing else.");
}

TEST(PimMarkdown, InlineStyles) {
  EXPECT_EQ(Parsed("a **bold** b").line(), ":a |B:bold|: b");
  EXPECT_EQ(Parsed("an *italic* word").line(), ":an |I:italic|: word");
  EXPECT_EQ(Parsed("an _italic_ word").line(), ":an |I:italic|: word");
  EXPECT_EQ(Parsed("***both***").line(), "BI:both");
  // Spec "Underline": stored as <u>, which Joplin also shows as underline.
  EXPECT_EQ(Parsed("<u>Keep it short</u>").line(), "U:Keep it short");
}

TEST(PimMarkdown, Nesting) {
  EXPECT_EQ(Parsed("**a *b* c**").line(), "B:a |BI:b|B: c");
  EXPECT_EQ(Parsed("*a **b** c*").line(), "I:a |BI:b|I: c");
  EXPECT_EQ(Parsed("<u>**x**</u> y").line(), "BU:x|: y");
  EXPECT_EQ(Parsed("**<u>x</u>**").line(), "BU:x");
}

TEST(PimMarkdown, UnclosedMarkersStayText) {
  EXPECT_EQ(Parsed("**not closed").line(), ":**not closed");
  EXPECT_EQ(Parsed("a * b * c").line(), ":a * b * c");  // spaces inside: not emphasis
  EXPECT_EQ(Parsed("<u>open").line(), ":<u>open");
  EXPECT_EQ(Parsed("**").line(), ":**");
  EXPECT_EQ(Parsed("****x****").line(), ":****x****");
  // Markers don't run over a line break.
  const Parsed p("**one\ntwo**");
  EXPECT_EQ(p.line(0), ":**one");
  EXPECT_EQ(p.line(1), ":two**");
}

TEST(PimMarkdown, UnderscoreInsideWordsIsText) {
  EXPECT_EQ(Parsed("snake_case_name").line(), ":snake_case_name");
  EXPECT_EQ(Parsed("file_name and _this_").line(), ":file_name and |I:this");
}

TEST(PimMarkdown, Headings) {
  const Parsed p("# Title\n### Small **bold**\n#hashtag\n####### seven");
  EXPECT_EQ(p.block(0).kind, BlockKind::Heading);
  EXPECT_EQ(p.block(0).level, 1);
  EXPECT_EQ(p.line(0), ":Title");
  EXPECT_EQ(p.block(1).level, 3);
  EXPECT_EQ(p.line(1), ":Small |B:bold");
  EXPECT_EQ(p.block(2).kind, BlockKind::Paragraph);
  EXPECT_EQ(p.block(3).kind, BlockKind::Paragraph);
}

TEST(PimMarkdown, Lists) {
  const Parsed p("- one\n* two\n+ three\n  - nested\n3. third\n10) tenth\n-no space\n---");
  EXPECT_EQ(p.block(0).kind, BlockKind::Bullet);
  EXPECT_EQ(p.line(0), ":one");
  EXPECT_EQ(p.block(1).kind, BlockKind::Bullet);
  EXPECT_EQ(p.block(2).kind, BlockKind::Bullet);
  EXPECT_EQ(p.block(3).kind, BlockKind::Bullet);
  EXPECT_EQ(p.block(3).level, 1);
  EXPECT_EQ(p.block(4).kind, BlockKind::Numbered);
  EXPECT_EQ(p.block(4).number, 3u);
  EXPECT_EQ(p.line(4), ":third");
  EXPECT_EQ(p.block(5).number, 10u);
  EXPECT_EQ(p.block(6).kind, BlockKind::Paragraph);
  EXPECT_EQ(p.block(7).kind, BlockKind::Paragraph);
  // A bold line is not a bullet.
  EXPECT_EQ(Parsed("**Warm-up**").block().kind, BlockKind::Paragraph);
}

// Spec "Checklist": "- [ ] Buy posts" shows an empty box and "Buy posts".
TEST(PimMarkdown, Checkboxes) {
  const Parsed p("- [ ] Buy posts\n- [x] Done\n  * [X] Nested\n- [ ]\n- [y] Not a box");
  EXPECT_EQ(p.block(0).kind, BlockKind::Checkbox);
  EXPECT_FALSE(p.block(0).checked);
  EXPECT_EQ(p.line(0), ":Buy posts");
  EXPECT_EQ(p.text[p.block(0).checkOffset], ' ');
  EXPECT_TRUE(p.block(1).checked);
  EXPECT_EQ(p.text[p.block(1).checkOffset], 'x');
  EXPECT_TRUE(p.block(2).checked);
  EXPECT_EQ(p.block(2).level, 1);
  EXPECT_EQ(p.block(3).kind, BlockKind::Checkbox);
  EXPECT_EQ(p.block(3).runCount, 0u);
  EXPECT_EQ(p.block(4).kind, BlockKind::Bullet);
  EXPECT_EQ(p.line(4), ":[y] Not a box");
}

// Spec "Editing around an image": a link to an attachment shows a placeholder.
TEST(PimMarkdown, Attachments) {
  const Parsed p("See ![receipt.jpg](:/0123456789abcdef0123456789abcdef) and [plan.pdf](:/abc).");
  EXPECT_EQ(p.line(), ":See |img:receipt.jpg|: and |file:plan.pdf|:.");
  const MarkdownRun& image = p.md.runs[1];
  EXPECT_EQ(p.text.substr(image.start, image.end - image.start), "![receipt.jpg](:/0123456789abcdef0123456789abcdef)");
  // An image with no name uses its target; an ordinary web link stays text.
  EXPECT_EQ(Parsed("![](pic.png)").line(), "img:pic.png");
  EXPECT_EQ(Parsed("[site](https://example.com)").line(), ":[site](https://example.com)");
  EXPECT_EQ(Parsed("[broken](:/x").line(), ":[broken](:/x");
}

TEST(PimMarkdown, SourceRanges) {
  const Parsed p("- [ ] **Rondo** drill\r\nnext");
  const MarkdownBlock& b = p.block(0);
  EXPECT_EQ(b.lineStart, 0u);
  EXPECT_EQ(p.text.substr(b.lineStart, b.lineEnd - b.lineStart), "- [ ] **Rondo** drill");  // no \r
  EXPECT_EQ(b.contentStart, 6u);
  const MarkdownRun& bold = p.md.runs[b.firstRun];
  EXPECT_EQ(p.text.substr(bold.start, bold.end - bold.start), "Rondo");
  EXPECT_EQ(p.line(1), ":next");
}

TEST(PimMarkdown, BlankLinesAndEmptyBody) {
  const Parsed p("a\n\nb\n");
  ASSERT_EQ(p.md.blocks.size(), 4u);
  EXPECT_EQ(p.block(1).runCount, 0u);
  EXPECT_EQ(p.block(3).runCount, 0u);
  EXPECT_EQ(Parsed("").md.blocks.size(), 1u);
}

TEST(PimMarkdown, Utf8) {
  EXPECT_EQ(Parsed("caf\xc3\xa9 **\xc3\xa9t\xc3\xa9**").line(), ":caf\xc3\xa9 |B:\xc3\xa9t\xc3\xa9");
}

TEST(PimMarkdown, EdgeCases) {
  EXPECT_EQ(Parsed("_a_b").line(), ":_a_b");       // closer inside a word
  EXPECT_EQ(Parsed("* *x* y").line(), "I:x|: y");  // italic in a bullet
  EXPECT_EQ(Parsed("* *x* y").block().kind, BlockKind::Bullet);
  EXPECT_EQ(Parsed("2 * 3 = 6").line(), ":2 * 3 = 6");
  EXPECT_EQ(Parsed("#").block().kind, BlockKind::Heading);  // an empty heading
  EXPECT_EQ(Parsed("#").block().runCount, 0u);
}

TEST(PimMarkdown, MoreConstructs) {
  EXPECT_EQ(Parsed("__bold__ and ___both___").line(), "B:bold|: and |BI:both");
  EXPECT_EQ(Parsed("_open and ***open").line(), ":_open and ***open");
  EXPECT_EQ(Parsed("<u></u>").line(), ":<u></u>");
  EXPECT_EQ(Parsed("**![a.png](:/1)** <u>[b.pdf](:/2)</u>").line(), "img:a.png|: |file:b.pdf");
  EXPECT_EQ(Parsed("**![a.png](:/1)**").md.runs[0].style, kStyleBold);
  EXPECT_EQ(Parsed("Hi! [a](").line(), ":Hi! [a](");
  const Parsed p("## Two\n#### Four\n###### Six\n  4. four");
  EXPECT_EQ(p.block(0).level, 2);
  EXPECT_EQ(p.block(1).level, 4);
  EXPECT_EQ(p.block(2).level, 6);
  EXPECT_EQ(p.block(3).kind, BlockKind::Numbered);
  EXPECT_EQ(p.block(3).level, 1);
  EXPECT_EQ(Parsed("a\r").line(), ":a");
}

TEST(PimMarkdown, Escapes) {
  // The backslash is hidden; the marker after it is text.
  EXPECT_EQ(Parsed("\\*not italic\\*").line(), ":*not italic|:*");
  EXPECT_EQ(Parsed("a \\_b_").line(), ":a |:_b_");
  EXPECT_EQ(Parsed("C:\\path").line(), ":C:\\path");  // not a marker: the backslash stays
  // An escaped marker can't close one before it; an escaped backslash can.
  EXPECT_EQ(Parsed("a *b\\*").line(), ":a *b|:*");
  EXPECT_EQ(Parsed("*b\\\\*").line(), "I:b|I:\\");
  EXPECT_EQ(Parsed("<u>a\\</u>").line(), ":<u>a|:</u>");
  EXPECT_EQ(Parsed("\\~~~").line(), ":~~~");
}

TEST(PimMarkdown, FencedCodeIsPlain) {
  const Parsed p("```\n- [ ] *x*\n```\n*y*");
  EXPECT_EQ(p.block(0).kind, BlockKind::Code);
  EXPECT_EQ(p.block(1).kind, BlockKind::Code);
  EXPECT_EQ(p.line(1), ":- [ ] *x*");
  EXPECT_EQ(p.block(2).kind, BlockKind::Code);
  EXPECT_EQ(p.line(3), "I:y");
}

TEST(PimMarkdown, DepthIsCapped) {
  std::string line;
  for (int i = 0; i < 12; ++i) line += "<u>";
  line += "x";
  for (int i = 0; i < 12; ++i) line += "</u>";
  const Parsed p(line);
  EXPECT_GE(p.md.runs.size(), 1u);  // parsed without deep recursion
}

// Spec "Long bodies remain editable": many unclosed markers on one long line
// must not take quadratic time.
TEST(PimMarkdown, LongLineOfUnclosedMarkersIsFast) {
  for (const char* unit : {"*a ", "_a ", "<u>a", "[a](b"}) {
    std::string line;
    while (line.size() < 100000) line += unit;
    const auto started = std::chrono::steady_clock::now();
    const Parsed p(line);
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    EXPECT_LT(ms, 200) << unit;
    EXPECT_EQ(p.md.blocks.size(), 1u);
  }
}

// Shared with the hub's Notes View (hub-desktop-redesign D9): the desktop's
// port of this parser reads the same cases.
TEST(PimMarkdown, SharedFixtures) {
  std::ifstream in(std::string(PIM_FIXTURES_DIR) + "/markdown/cases.json", std::ios::binary);
  ASSERT_TRUE(in.good());
  std::stringstream buffer;
  buffer << in.rdbuf();
  JsonDocument doc;
  ASSERT_FALSE(deserializeJson(doc, buffer.str()));
  const char* kinds[] = {"Paragraph", "Heading", "Bullet", "Numbered", "Checkbox", "Code"};
  size_t count = 0;
  for (JsonObject c : doc["cases"].as<JsonArray>()) {
    const Parsed p(c["text"].as<std::string>());
    JsonArray blocks = c["blocks"].as<JsonArray>();
    ASSERT_EQ(p.md.blocks.size(), blocks.size()) << p.text;
    for (size_t i = 0; i < blocks.size(); ++i) {
      JsonObject want = blocks[i];
      const MarkdownBlock& got = p.block(i);
      EXPECT_STREQ(kinds[static_cast<int>(got.kind)], want["kind"].as<const char*>()) << p.text << " line " << i;
      EXPECT_EQ(p.line(i), want["runs"].as<std::string>()) << p.text << " line " << i;
      if (!want["level"].isNull()) {
        EXPECT_EQ(got.level, want["level"].as<int>()) << p.text << " line " << i;
      }
      if (!want["checked"].isNull()) {
        EXPECT_EQ(got.checked, want["checked"].as<bool>()) << p.text << " line " << i;
      }
      if (!want["number"].isNull()) {
        EXPECT_EQ(got.number, want["number"].as<uint32_t>()) << p.text << " line " << i;
      }
      if (!want["checkOffset"].isNull()) {
        EXPECT_EQ(got.checkOffset, want["checkOffset"].as<uint32_t>()) << p.text << " line " << i;
      }
    }
    ++count;
  }
  EXPECT_GT(count, 40u);
}
