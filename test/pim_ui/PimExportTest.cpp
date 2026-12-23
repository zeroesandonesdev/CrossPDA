#include <PimExport.h>
#include <PimImportFiles.h>
#include <PimTimeline.h>
#include <gtest/gtest.h>

#include <string>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

constexpr const char* kFolder = "/CrossPDA/export/2026-12-06 1432";

std::string fileText(MemoryFileSystem& card, const std::string& path) {
  const std::vector<uint8_t>& bytes = card.contents(path);
  return std::string(bytes.begin(), bytes.end());
}

RecordId note(PimStore& store, const char* title, const char* body, const RecordId& notebook,
              const bool isPrivate = false) {
  Item item = withRoles(title, kRoleNote);
  item.body = body;
  item.notebook = notebook;
  item.isPrivate = isPrivate;
  EXPECT_TRUE(store.createItem(item));
  return item.id;
}

RecordId notebook(PimStore& store, const char* name, const RecordId& parent = RecordId{}) {
  RecordId id;
  EXPECT_TRUE(store.createNotebook(PString(name), parent, id));
  return id;
}

}  // namespace

TEST(PimExport, FolderName) {
  char name[24];
  exportFolderName(20261206, 14 * 60 + 32, name, sizeof(name));
  EXPECT_STREQ(name, "2026-12-06 1432");
}

TEST(PimExport, SafeNames) {
  PString out;
  exportBaseName("a/b\\c:d*e?f\"g<h>i|j", 19, "Untitled", out);
  EXPECT_EQ(out, "a_b_c_d_e_f_g_h_i_j");
  exportBaseName("  Plan. ", 8, "Untitled", out);
  EXPECT_EQ(out, "Plan");
  exportBaseName("...", 3, "Untitled", out);
  EXPECT_EQ(out, "Untitled");
  // Cut between characters: 79 bytes of "a" then a 2-byte character.
  const std::string longName = std::string(79, 'a') + "\xC3\xA9" + "tail";
  exportBaseName(longName.data(), longName.size(), "Untitled", out);
  EXPECT_EQ(std::string(out.c_str()), std::string(79, 'a'));
  // Windows device names and hidden files.
  exportBaseName("con", 3, "Untitled", out);
  EXPECT_EQ(out, "_con");
  exportBaseName("LPT1", 4, "Untitled", out);
  EXPECT_EQ(out, "_LPT1");
  exportBaseName("Console", 7, "Untitled", out);
  EXPECT_EQ(out, "Console");
  exportBaseName(".plan", 5, "Untitled", out);
  EXPECT_EQ(out, "_plan");
}

TEST(PimExport, TooDeepIsCountedAsFailed) {
  Device d;
  Device::Session s(d);
  RecordId parent = notebook(s.store, "L0");
  const RecordId top = parent;
  for (int level = 1; level <= 17; ++level) parent = notebook(s.store, ("L" + std::to_string(level)).c_str(), parent);
  note(s.store, "Deep", "x", parent);
  Exporter exporter(s.store, d.card, kFolder, ExportFormat::Markdown, "Untitled");
  EXPECT_FALSE(exporter.exportNotebook(top));
  EXPECT_EQ(exporter.counts().failed, 1u);  // L17, below the 16th level
  EXPECT_EQ(exporter.counts().written, 0u);
}

// Spec "Formatting kept".
TEST(PimExport, MarkdownKeepsTheBody) {
  PString out;
  exportNoteText(PString("Session plan"), PString("**Warm up** and *jog*\n<u>Cones</u>"), ExportFormat::Markdown, out);
  EXPECT_EQ(out, "# Session plan\n\n**Warm up** and *jog*\n<u>Cones</u>");
  exportNoteText(PString("Empty"), PString(), ExportFormat::Markdown, out);
  EXPECT_EQ(out, "# Empty\n");
}

// Spec "Checklist as text".
TEST(PimExport, TextDropsMarkers) {
  PString out;
  exportNoteText(PString("Kit"), PString("**Kit:**\n- [x] Cones\n- [ ] Bibs\n- Balls\n3. Third\n"), ExportFormat::Text,
                 out);
  EXPECT_EQ(out, "Kit\n\nKit:\n[x] Cones\n[ ] Bibs\n- Balls\n3. Third\n");
}

// Spec "Export a notebook", with a sub-notebook and "Same title twice".
TEST(PimExport, NotebookTree) {
  Device d;
  Device::Session s(d);
  const RecordId coaching = notebook(s.store, "Football Coaching");
  const RecordId u12 = notebook(s.store, "U12", coaching);
  note(s.store, "Drills", "Passing", coaching);
  note(s.store, "Session plan", "One", u12);
  note(s.store, "Session plan", "Two", u12);
  note(s.store, "Elsewhere", "", s.store.defaultNotebook());
  Exporter exporter(s.store, d.card, kFolder, ExportFormat::Markdown, "Untitled");
  PString folder;
  EXPECT_TRUE(exporter.exportNotebook(coaching, &folder));
  EXPECT_EQ(std::string(folder.c_str()), std::string(kFolder) + "/Football Coaching");
  EXPECT_EQ(exporter.counts().written, 3u);
  EXPECT_EQ(fileText(d.card, folder.c_str() + std::string("/Drills.md")), "# Drills\n\nPassing");
  const std::string one = fileText(d.card, folder.c_str() + std::string("/U12/Session plan.md"));
  const std::string two = fileText(d.card, folder.c_str() + std::string("/U12/Session plan (2).md"));
  EXPECT_NE(one, two);
  EXPECT_FALSE(d.card.exists((std::string(kFolder) + "/Football Coaching/Elsewhere.md").c_str()));
}

TEST(PimExport, AllNotesAndOneNote) {
  Device d;
  Device::Session s(d);
  const RecordId home = notebook(s.store, "Home");
  note(s.store, "Gas", "Meter", home);
  const RecordId inbox = note(s.store, "Idea", "- [ ] Try", s.store.defaultNotebook());
  Exporter all(s.store, d.card, kFolder, ExportFormat::Text, "Untitled");
  EXPECT_TRUE(all.exportAll());
  EXPECT_EQ(all.counts().written, 2u);
  EXPECT_EQ(fileText(d.card, std::string(kFolder) + "/Home/Gas.txt"), "Gas\n\nMeter\n");
  EXPECT_EQ(fileText(d.card, std::string(kFolder) + "/Inbox/Idea.txt"), "Idea\n\n[ ] Try\n");

  Exporter one(s.store, d.card, "/CrossPDA/export/2026-12-06 1433", ExportFormat::Markdown, "Untitled");
  EXPECT_TRUE(one.exportNote(inbox));
  EXPECT_EQ(fileText(d.card, "/CrossPDA/export/2026-12-06 1433/Idea.md"), "# Idea\n\n- [ ] Try");
}

TEST(PimExport, SameMinuteGetsANewFolder) {
  Device d;
  Device::Session s(d);
  const RecordId idea = note(s.store, "Idea", "Try", s.store.defaultNotebook());
  Exporter first(s.store, d.card, kFolder, ExportFormat::Markdown, "Untitled");
  EXPECT_TRUE(first.exportNote(idea));
  Exporter second(s.store, d.card, kFolder, ExportFormat::Markdown, "Untitled");
  EXPECT_EQ(second.folder(), PString(kFolder) + " (2)");
  EXPECT_TRUE(second.exportNote(idea));
  EXPECT_EQ(fileText(d.card, std::string(kFolder) + " (2)/Idea.md"), "# Idea\n\nTry");
}

// Spec "Private hidden".
TEST(PimExport, PrivateNotesOnlyWhenShown) {
  Device d;
  Device::Session s(d);
  const RecordId book = notebook(s.store, "Book");
  for (int i = 0; i < 10; ++i) {
    const std::string title = "Note " + std::to_string(i);
    note(s.store, title.c_str(), "text", book, i < 2);
  }
  s.store.setPrivateShown(false);
  Exporter hidden(s.store, d.card, kFolder, ExportFormat::Markdown, "Untitled");
  hidden.exportNotebook(book);
  EXPECT_EQ(hidden.counts().written, 8u);
  EXPECT_EQ(hidden.counts().privateSkipped, 2u);

  s.store.setPrivateShown(true);
  Exporter shown(s.store, d.card, "/CrossPDA/export/2026-12-06 1500", ExportFormat::Markdown, "Untitled");
  shown.exportNotebook(book);
  EXPECT_EQ(shown.counts().written, 10u);
  EXPECT_EQ(shown.counts().privateSkipped, 0u);
}

TEST(PimExport, FailedWriteIsCounted) {
  Device d;
  Device::Session s(d);
  const RecordId id = note(s.store, "Plan", "text", s.store.defaultNotebook());
  Exporter exporter(s.store, d.card, kFolder, ExportFormat::Markdown, "Untitled");
  d.card.failNextAppendAfter(0);
  EXPECT_FALSE(exporter.exportNote(id));
  EXPECT_EQ(exporter.counts().failed, 1u);
  EXPECT_EQ(exporter.counts().written, 0u);
}

// The screen's file reading (pim-import): a vCard file and a Joplin folder
// on the card, fed through a small buffer.
TEST(PimImportFiles, FileAndJoplinFolder) {
  Device d;
  Device::Session s(d);
  ASSERT_TRUE(d.card.makeDirs("/Import/export/Home"));
  ASSERT_TRUE(d.card.makeDirs("/Import/export/_resources"));
  const std::string vcf = "BEGIN:VCARD\r\nVERSION:3.0\r\nUID:a\r\nFN:Ann Lee\r\nEND:VCARD\r\n";
  d.card.putFile("/Import/people.vcf", std::vector<uint8_t>(vcf.begin(), vcf.end()));
  const std::string md = "---\ntitle: Gas\n---\n\nMeter reading\n";
  d.card.putFile("/Import/export/Home/Gas.md", std::vector<uint8_t>(md.begin(), md.end()));
  d.card.putFile("/Import/export/_resources/x.md", std::vector<uint8_t>(md.begin(), md.end()));
  d.card.putFile("/Import/export/.hidden.md", std::vector<uint8_t>(md.begin(), md.end()));

  FixedOffsetTime local;
  uint8_t buf[7];
  int calls = 0;
  {
    Importer importer(s.store, ImportFormat::VCard, local);
    EXPECT_TRUE(importFile(importer, d.card, "/Import/people.vcf", buf, sizeof(buf), [&] { ++calls; }));
    EXPECT_EQ(importer.counts().added, 1u);
  }
  EXPECT_GT(calls, 1);
  {
    Importer importer(s.store, ImportFormat::Joplin, local);
    uint32_t files = 0;
    EXPECT_TRUE(importJoplinFolder(importer, d.card, "/Import/export", buf, sizeof(buf), files));
    EXPECT_EQ(files, 1u);
    EXPECT_EQ(importer.counts().added, 1u);
  }
  bool foundGas = false;
  s.store.forEachItem([&](const ItemSummary& item) { foundGas = foundGas || item.title == "Gas"; });
  EXPECT_TRUE(foundGas);
  {
    Importer importer(s.store, ImportFormat::VCard, local);
    EXPECT_FALSE(importFile(importer, d.card, "/Import/missing.vcf", buf, sizeof(buf)));
  }
}
