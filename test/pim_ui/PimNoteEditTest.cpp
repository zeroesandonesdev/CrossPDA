#include <PimNoteEdit.h>
#include <gtest/gtest.h>

#include <string>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

void typed(const std::string& text, PString& title, PString& body) {
  noteFromEditor(text.c_str(), text.size(), title, body);
}

}  // namespace

// Spec pim-navigation "Quick note": the typed text is kept in the note.
TEST(PimNoteEdit, ShortTextIsTheTitle) {
  PString title, body;
  typed("  Call the plumber ", title, body);
  EXPECT_EQ(title, "Call the plumber");
  EXPECT_TRUE(body.empty());
  typed("", title, body);
  EXPECT_TRUE(title.empty());
  typed("\n  \n", title, body);
  EXPECT_TRUE(title.empty());
}

// The first line with text is the title, as it shows; the rest is the body.
TEST(PimNoteEdit, FirstLineIsTheTitle) {
  PString title, body;
  typed("\n# **Fencing** plan\n- [ ] Buy posts\nDig holes", title, body);
  EXPECT_EQ(title, "Fencing plan");
  EXPECT_EQ(body, "- [ ] Buy posts\nDig holes");
}

TEST(PimNoteEdit, LongTextIsKeptAsTheBody) {
  const std::string text =
      "Ask Bob about the gates and whether the posts should be set in concrete or gravel this time";  // 91 bytes
  PString title, body;
  typed(text + "\nmore", title, body);
  EXPECT_EQ(body, (text + "\nmore").c_str());
  EXPECT_EQ(title, "Ask Bob about the gates and whether the posts should be set");
  EXPECT_LE(title.size(), kTypedTitleMax);

  const std::string word(80, 'x');
  typed(word, title, body);
  EXPECT_EQ(title.size(), kTypedTitleMax);

  std::string accents;
  for (int i = 0; i < 40; ++i) accents += "\xC3\xA9";  // 80 bytes, no spaces
  typed(accents, title, body);
  EXPECT_EQ(title.size(), kTypedTitleMax);  // 30 whole characters
}

TEST(PimNoteEdit, AnEmptyTitleKeepsTheOldOne) {
  PString title("Fencing plan");
  EXPECT_FALSE(titleFromTyping("   ", 3, title));
  EXPECT_EQ(title, "Fencing plan");
  EXPECT_TRUE(titleFromTyping(" Fence ", 7, title));
  EXPECT_EQ(title, "Fence");
}

TEST(PimNoteEdit, TitleFromAListOrCode) {
  PString title;
  PString body;
  const std::string list = "- **Buy** posts\nmore";
  noteFromEditor(list.data(), list.size(), title, body);
  EXPECT_EQ(title, "Buy posts");
  EXPECT_EQ(body, "more");
  const std::string code = "```\nls -l\n```\nafter";
  noteFromEditor(code.data(), code.size(), title, body);
  EXPECT_EQ(title, "ls -l");
  EXPECT_EQ(body, code.c_str());  // whole, so the block stays closed
}

// Spec pim-text-entry "New note" (design D42): title and body from one screen.
TEST(PimNoteEdit, ScreenSplitsTitleAndBody) {
  PString title, body;
  const std::string text = "  Shopping \n- milk\n- bread";
  EXPECT_TRUE(noteFromScreen(text.c_str(), text.size(), title, body));
  EXPECT_EQ(std::string(title.c_str()), "Shopping");
  EXPECT_EQ(std::string(body.c_str()), "- milk\n- bread");
}

TEST(PimNoteEdit, ScreenBodyWithoutTitleIsUntitled) {
  PString title, body;
  const std::string text = "\nJust a body";
  EXPECT_TRUE(noteFromScreen(text.c_str(), text.size(), title, body));
  EXPECT_TRUE(title.empty());
  EXPECT_EQ(std::string(body.c_str()), "Just a body");
}

TEST(PimNoteEdit, ScreenTitleOnly) {
  PString title, body;
  const std::string text = "Idea\n";
  EXPECT_TRUE(noteFromScreen(text.c_str(), text.size(), title, body));
  EXPECT_EQ(std::string(title.c_str()), "Idea");
  EXPECT_TRUE(body.empty());
}

TEST(PimNoteEdit, ScreenNothingTypedMakesNoNote) {
  PString title, body;
  const std::string text = "   \n \n\t";
  EXPECT_FALSE(noteFromScreen(text.c_str(), text.size(), title, body));
  const std::string none;
  EXPECT_FALSE(noteFromScreen(none.c_str(), none.size(), title, body));
}

// Task 11.2 review: a background sync changes the note while its editor is
// open; saving keeps both texts.
TEST(PimNoteEdit, ASaveAfterTheNoteChangedElsewhereKeepsBoth) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note;
  note.roles = kRoleNote;
  note.title = "Shopping";
  note.body = "milk";
  ASSERT_TRUE(s.store.createItem(note));
  const NoteOpened opened{note.title, note.body, false, note.notebook};
  Item fromDesktop;
  ASSERT_TRUE(s.store.getItem(note.id, fromDesktop));
  fromDesktop.body = "milk\nbread";  // the sync wrote this while the editor was open
  ASSERT_TRUE(s.store.saveItem(fromDesktop));
  const std::string typed = "Shopping\nmilk\neggs";
  Item saved;
  EXPECT_EQ(saveNoteEdit(s.store, note.id, opened, typed.c_str(), typed.size(), saved), NoteSave::KeptBoth);
  Item stored;
  ASSERT_TRUE(s.store.getItem(note.id, stored));
  EXPECT_EQ(stored.body, "milk\nbread");  // the desktop's text is kept
  EXPECT_NE(saved.id, note.id);
  ASSERT_TRUE(s.store.getItem(saved.id, stored));
  EXPECT_EQ(stored.body, "milk\neggs");  // and so is the typed one
  EXPECT_EQ(stored.notebook, note.notebook);
}

TEST(PimNoteEdit, ASaveOverAnUnchangedNoteReplacesIt) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note;
  note.roles = kRoleNote;
  note.title = "Plan";
  note.body = "a";
  ASSERT_TRUE(s.store.createItem(note));
  const std::string typed = "Plan\nb";
  Item saved;
  EXPECT_EQ(saveNoteEdit(s.store, note.id, {note.title, note.body}, typed.c_str(), typed.size(), saved),
            NoteSave::Saved);
  EXPECT_EQ(saved.id, note.id);
  Item stored;
  ASSERT_TRUE(s.store.getItem(note.id, stored));
  EXPECT_EQ(stored.body, "b");
  ASSERT_TRUE(s.store.trashItem(note.id));
  EXPECT_EQ(saveNoteEdit(s.store, note.id, {stored.title, stored.body}, typed.c_str(), typed.size(), saved),
            NoteSave::Gone);
  EXPECT_NE(saved.id, note.id);
}

TEST(PimNoteEdit, AnEmptiedUnchangedNoteIsSavedEmpty) {
  store_test::Device device;
  store_test::Device::Session s(device);
  Item note;
  note.roles = kRoleNote;
  note.title = "Plan";
  note.body = "a";
  ASSERT_TRUE(s.store.createItem(note));
  Item saved;
  EXPECT_EQ(saveNoteEdit(s.store, note.id, {note.title, note.body}, "", 0, saved), NoteSave::Saved);
  Item stored;
  ASSERT_TRUE(s.store.getItem(note.id, stored));
  EXPECT_TRUE(stored.title.empty());
  EXPECT_TRUE(stored.body.empty());
  // Emptied while the note changed elsewhere: nothing to keep beside it.
  stored.body = "from the desktop";
  ASSERT_TRUE(s.store.saveItem(stored));
  EXPECT_EQ(saveNoteEdit(s.store, note.id, {PString(), PString()}, "", 0, saved), NoteSave::Empty);
}

TEST(PimNoteEdit, ATrashedPrivateNoteKeepsItsMarkAndNotebookOnlyInTheCopy) {
  store_test::Device device;
  store_test::Device::Session s(device);
  RecordId garden;
  ASSERT_TRUE(s.store.createNotebook("Garden", RecordId{}, garden));
  Item note;
  note.roles = kRoleNote | kRoleTask;
  note.title = "Seeds";
  note.body = "a";
  note.isPrivate = true;
  note.notebook = garden;
  note.dueDate = 20261230;
  // A note and task as older firmware left it (tasks-without-notebooks D2).
  store_test::writeAsReceived(s.store, device.random, device.clock.now, note);
  ASSERT_TRUE(s.store.trashItem(note.id));
  const std::string typed = "Seeds\nb";
  Item saved;
  // The screen's flags are wrong on purpose: the stored note's count.
  EXPECT_EQ(saveNoteEdit(s.store, note.id, {note.title, note.body}, typed.c_str(), typed.size(), saved),
            NoteSave::Gone);
  Item copy;
  ASSERT_TRUE(s.store.getItem(saved.id, copy));
  EXPECT_TRUE(copy.isPrivate);
  EXPECT_EQ(copy.notebook, garden);
  EXPECT_EQ(copy.roles, kRoleNote);  // no task role or due date
  EXPECT_FALSE(copy.dueDate);
  EXPECT_FALSE(copy.trashedAt);
}

TEST(PimNoteEdit, APurgedPrivateNoteUsesTheScreensMarkAndNotebook) {
  store_test::Device device;
  store_test::Device::Session s(device);
  RecordId garden;
  ASSERT_TRUE(s.store.createNotebook("Garden", RecordId{}, garden));
  Item note;
  note.roles = kRoleNote;
  note.title = "Seeds";
  note.body = "a";
  note.isPrivate = true;
  note.notebook = garden;
  ASSERT_TRUE(s.store.createItem(note));
  ASSERT_TRUE(s.store.trashItem(note.id));
  ASSERT_TRUE(s.store.deleteItem(note.id));
  Item gone;
  ASSERT_FALSE(s.store.getItem(note.id, gone));
  const std::string typed = "Seeds\nb";
  Item saved;
  EXPECT_EQ(saveNoteEdit(s.store, note.id, {note.title, note.body, true, garden}, typed.c_str(), typed.size(), saved),
            NoteSave::Gone);
  Item copy;
  ASSERT_TRUE(s.store.getItem(saved.id, copy));
  EXPECT_TRUE(copy.isPrivate);
  EXPECT_EQ(copy.notebook, garden);
}

TEST(PimNoteEdit, ATypedFieldIsWrittenOnlyOverWhatTheEditorOpenedWith) {
  EXPECT_EQ(typedFieldSave("Acme", "Acme", "Acme Ltd"), FieldSave::Write);
  EXPECT_EQ(typedFieldSave("", "", "Leeds"), FieldSave::Write);                // an empty field filled
  EXPECT_EQ(typedFieldSave("Acme", "Acme", ""), FieldSave::Write);             // cleared on purpose
  EXPECT_EQ(typedFieldSave("Acme Ltd", "Acme", "Acme Ltd"), FieldSave::Same);  // both made the same change
  EXPECT_EQ(typedFieldSave("Acme", "Acme", "Acme"), FieldSave::Same);
  EXPECT_EQ(typedFieldSave("Acme Group", "Acme", "Acme Ltd"), FieldSave::ChangedElsewhere);
  EXPECT_EQ(typedFieldSave("", "Acme", "Acme Ltd"), FieldSave::ChangedElsewhere);  // cleared by a sync
}
