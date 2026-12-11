#include <PimStyledDoc.h>
#include <PimWords.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

#include "../pim_store/MemoryFileSystem.h"
#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

std::vector<std::string> strings(const PString* words, const size_t n) {
  std::vector<std::string> out;
  for (size_t i = 0; i < n; ++i) out.emplace_back(words[i].data(), words[i].size());
  return out;
}

// A list file as tools/words/make_word_lists.py writes it.
void putList(MemoryFileSystem& fs, const char* path, const std::string& text) {
  fs.putFile(path, std::vector<uint8_t>(text.begin(), text.end()));
}

const char* const kList =
    "A\t0\na\t736\nAachen\t260\ncolor\t491\ncolour\t449\ngrave\t431\ngravel\t370\ngraves\t387\n"
    "gravity\t421\ngravy\t348\ngreat\t600\nKieran\t310\nmay\t598\nMay\t0\nzoo\t300\n";

std::vector<std::string> common(CommonWords& words, const char* prefix) {
  PString out[kSuggestions];
  return strings(out, words.suggest(prefix, std::strlen(prefix), out, kSuggestions));
}

std::vector<std::string> learned(const LearnedWords& words, const char* prefix) {
  PString out[kSuggestions];
  return strings(out, words.suggest(prefix, std::strlen(prefix), out, kSuggestions));
}

void learnText(LearnedWords& words, const char* before, const char* after) {
  words.learn(before, std::strlen(before), after, std::strlen(after));
}

std::string bodyOf(const StyledDoc& doc) { return std::string(doc.text().data(), doc.text().size()); }

}  // namespace

TEST(PimWords, Gravel) {
  MemoryFileSystem fs;
  putList(fs, "/CrossPDA/words/en-GB.txt", kList);
  CommonWords words(fs, "/CrossPDA/words/en-GB.txt");
  EXPECT_EQ(common(words, "grav"), (std::vector<std::string>{"grave", "gravity", "graves"}));
  EXPECT_EQ(common(words, "gravel"), (std::vector<std::string>{"gravel"}));
  EXPECT_EQ(common(words, "Gra"), (std::vector<std::string>{"grave", "gravity", "graves"}));  // folded
  EXPECT_EQ(common(words, "a"), (std::vector<std::string>{"a", "Aachen", "A"}));
  EXPECT_EQ(common(words, "zo"), (std::vector<std::string>{"zoo"}));    // the last line
  EXPECT_EQ(common(words, "zz"), (std::vector<std::string>{}));         // past the end
  EXPECT_EQ(common(words, "aa"), (std::vector<std::string>{"Aachen"}));  // near the start

  // Tapping it replaces the partial word and adds a space.
  StyledDoc doc;
  const char* text = "Order grav";
  doc.open(text, std::strlen(text));
  doc.setCaret(DocPos{0, 10});
  EXPECT_TRUE(doc.acceptSuggestion("gravel", 6));
  EXPECT_EQ(bodyOf(doc), "Order gravel ");
  EXPECT_EQ(doc.caret(), (DocPos{0, 13}));
}

TEST(PimWords, CommonWordsWithoutAFile) {
  MemoryFileSystem fs;
  CommonWords words(fs, "/CrossPDA/words/en-GB.txt");
  EXPECT_FALSE(words.available());
  EXPECT_TRUE(common(words, "gr").empty());
}

TEST(PimWords, USSpelling) {
  MemoryFileSystem fs;
  putList(fs, "/CrossPDA/words/en-US.txt", kList);
  CommonWords words(fs, "/CrossPDA/words/en-US.txt");
  EXPECT_EQ(common(words, "colo"), (std::vector<std::string>{"color", "colour"}));
}

TEST(PimWords, APlayersName) {
  LearnedWords words;
  learnText(words, "", "Kieran scored. Kieran again");
  learnText(words, "", "Kieran played");
  learnText(words, "", "Kite flying");
  EXPECT_EQ(learned(words, "Ki"), (std::vector<std::string>{"Kieran", "Kite"}));

  MemoryFileSystem fs;
  putList(fs, "/CrossPDA/words/en-GB.txt", "kick\t500\nkid\t480\nkind\t520\n");
  CommonWords list(fs, "/CrossPDA/words/en-GB.txt");
  PString fromLearned[kSuggestions];
  PString fromList[kSuggestions];
  PString out[kSuggestions];
  const size_t a = words.suggest("Ki", 2, fromLearned, kSuggestions);
  const size_t b = list.suggest("Ki", 2, fromList, kSuggestions);
  const size_t n = mergeSuggestions("Ki", 2, fromLearned, a, fromList, b, nullptr, 0, out);
  EXPECT_EQ(strings(out, n), (std::vector<std::string>{"Kieran", "Kite", "Kind"}));  // typed capital copied
}

TEST(PimWords, LearningCountsNewWordsOnce) {
  LearnedWords words;
  learnText(words, "", "the cat and the dog");
  learnText(words, "the cat and the dog", "the cat and the dog and a bird");  // only "bird" is new
  learnText(words, "", "The cat");
  PString saved;
  words.save(saved);
  EXPECT_EQ(saved, "and\t1\nbird\t1\ncat\t2\ndog\t1\nthe\t2\n");  // "The" is "the"

  LearnedWords loaded;
  loaded.load(saved.data(), saved.size());
  PString again;
  loaded.save(again);
  EXPECT_EQ(again, saved);
  EXPECT_TRUE(loaded.remove("CAT", 3));
  EXPECT_FALSE(loaded.remove("cow", 3));
  EXPECT_EQ(learned(loaded, "ca"), (std::vector<std::string>{}));
}

TEST(PimWords, WhatCountsAsAWord) {
  std::vector<std::string> seen;
  const char* text = "Don't [see](https://example.com/page) <https://x.org> <u>under</u> a b2 **bold** it's 42";
  forEachWord(text, std::strlen(text), [&seen](const char* w, const size_t n) { seen.emplace_back(w, n); });
  EXPECT_EQ(seen, (std::vector<std::string>{"Don't", "see", "under", "bold", "it's"}));
  EXPECT_EQ(wordStartBefore("say don't", 9), 4u);
  EXPECT_EQ(wordStartBefore("say ", 4), 4u);
}

TEST(PimWords, PrivateText) {
  LearnedWords words;
  Item note;
  note.title = "Secret";
  note.body = "Xanadu plans";
  note.isPrivate = true;
  EXPECT_FALSE(learnFromItem(words, nullptr, note));
  EXPECT_TRUE(learned(words, "Xa").empty());

  Item open;
  open.title = "Fence";
  open.body = "Gravel";
  open.emails.push_back(LabelledText{});
  open.emails.back().text = "bob@example.com";
  EXPECT_TRUE(learnFromItem(words, nullptr, open));
  EXPECT_EQ(learned(words, "gr"), (std::vector<std::string>{"Gravel"}));
  EXPECT_TRUE(learned(words, "ex").empty());  // email addresses are not learned
  Item edited = open;
  edited.body = "Gravel and sand";
  EXPECT_TRUE(learnFromItem(words, &open, edited));
  EXPECT_EQ(learned(words, "sa"), (std::vector<std::string>{"sand"}));
  PString saved;
  words.save(saved);
  EXPECT_NE(saved.find("Gravel\t1"), PString::npos);  // not counted again
}

TEST(PimWords, FullListKeepsUsedWords) {
  LearnedWords words;
  std::string text;
  for (size_t i = 1; i <= kLearnedMax; ++i) {
    text += "w";
    for (size_t v = i; v; v /= 26) text += static_cast<char>('a' + v % 26);
    text += " ";
  }
  learnText(words, "", text.c_str());
  ASSERT_EQ(words.words().size(), kLearnedMax);
  learnText(words, "", "newword");  // replaces a word used once
  EXPECT_EQ(words.words().size(), kLearnedMax);
  EXPECT_EQ(learned(words, "newword"), (std::vector<std::string>{"newword"}));

  // All used twice: a new word waits, and nothing needs saving.
  LearnedWords used;
  learnText(used, "", text.c_str());
  learnText(used, "", text.c_str());
  const char* extra = "anotherword";
  EXPECT_FALSE(used.learn("", 0, extra, strlen(extra)));
  EXPECT_TRUE(learned(used, "anotherw").empty());
}

TEST(PimWords, UnderlineTagsAreNotLinks) {
  LearnedWords words;
  learnText(words, "", "<u>gravel</u> and <urn:skipped> words");
  EXPECT_EQ(learned(words, "gr"), (std::vector<std::string>{"gravel"}));
  EXPECT_TRUE(learned(words, "sk").empty());
}

TEST(PimWords, MergeAndCapitals) {
  const PString a[] = {PString("gravel"), PString("Grace")};
  const PString b[] = {PString("GRAVEL"), PString("grape"), PString("gran")};
  const PString c[] = {PString("grab")};
  PString out[kSuggestions];
  size_t n = mergeSuggestions("gra", 3, a, 2, b, 3, c, 1, out);
  EXPECT_EQ(strings(out, n), (std::vector<std::string>{"gravel", "Grace", "grape"}));
  n = mergeSuggestions("GRA", 3, a, 2, nullptr, 0, nullptr, 0, out);
  EXPECT_EQ(strings(out, n), (std::vector<std::string>{"GRAVEL", "GRACE"}));
  n = mergeSuggestions("gravel", 6, a, 2, nullptr, 0, nullptr, 0, out);  // the typed word itself is left out
  EXPECT_EQ(strings(out, n), (std::vector<std::string>{"Grace"}));
}

TEST(PimWords, NewSentence) {
  EXPECT_TRUE(startsSentence("", 0));
  EXPECT_TRUE(startsSentence("  ", 2));
  EXPECT_TRUE(startsSentence("done. ", 6));
  EXPECT_TRUE(startsSentence("Why? ", 5));
  EXPECT_FALSE(startsSentence("done.", 5));  // no space yet
  EXPECT_FALSE(startsSentence("done ", 5));
  EXPECT_FALSE(startsSentence("do", 2));
}

TEST(PimWords, DoubleSpace) {
  EXPECT_TRUE(wantsFullStop("done ", 5));
  EXPECT_FALSE(wantsFullStop("done", 4));
  EXPECT_FALSE(wantsFullStop("done. ", 6));
  EXPECT_FALSE(wantsFullStop(" ", 1));
}

TEST(PimWords, UnknownWord) {
  // Typing never changes text by itself: a word in no list stays as typed.
  StyledDoc doc;
  doc.open("", 0);
  for (const char* c = "Zqxv "; *c; ++c) ASSERT_TRUE(doc.type(c, 1));
  EXPECT_EQ(bodyOf(doc), "Zqxv ");
}

TEST(PimWords, LearnedWordsAreAStoreRecord) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    LearnedWords words;
    learnText(words, "", "Kieran gravel");
    ASSERT_TRUE(saveLearnedWords(s.store, words));
  }
  store_test::Device::Session s(device);
  LearnedWords words;
  ASSERT_TRUE(loadLearnedWords(s.store, words));
  EXPECT_EQ(learned(words, "ki"), (std::vector<std::string>{"Kieran"}));
}
