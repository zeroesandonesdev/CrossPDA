#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

class FileBrowserActivity final : public UiListActivity {
 public:
  // Books = standard reader browser; PickFirmware = filter to .bin only and return path via ActivityResult.
  // PickFolder (organiser builds): folders only, with a "Move here" row that returns the folder.
  // PickImport (organiser builds): folders and .vcf/.ics files; a file returns its path, and an
  // "Import this folder" row returns the folder (a Joplin export).
  // PickOpml (news builds): folders and .opml/.xml files; a file returns its path.
  enum class Mode {
    Books,
    PickFirmware,
#if CROSSPDA_PIM
    PickFolder,
    PickImport,
#endif
#if CROSSPDA_NEWS
    PickOpml,
#endif
  };

 private:
  // File actions
  bool removeDirFile(const std::string& fullPath);
  void showEntryActions();
  void startRename();
  void renameSelectedFile(const std::string& oldPath, const std::string& oldEntry, const std::string& newStem,
                          const std::string& extension);
  void deleteSelected();
#if CROSSPDA_PIM
  // Move and Copy (spec pim-navigation "Moving files", "Copying a file"): a
  // PickFolder browser chooses the folder, then the book and its state move
  // as in a rename, or the file alone is copied there.
  void startMove() { chooseFolderFor(false); }
  void startCopy() { chooseFolderFor(true); }
  void chooseFolderFor(bool copy);
  void moveSelectedFile(const std::string& oldPath, const std::string& oldEntry, const std::string& folder);
  void copySelectedFile(const std::string& oldPath, const std::string& oldEntry, const std::string& folder);
  void showFilePopup(StrId title, const std::string& entry);
  bool isMoveHereRow(int index) const;
  // A copy may go into the file's own folder (it gets a numbered name); the card's root is no export.
  bool moveHereEnabled() const {
    return mode == Mode::PickImport ? basepath != "/" : copying || basepath != moveSource;
  }
  bool picksFolder() const { return mode == Mode::PickFolder || picksFile(); }
  // The first row chooses the folder shown (Move, Copy, Export to here).
  bool showsMoveHere() const {
#if CROSSPDA_NEWS
    if (mode == Mode::PickOpml) return false;  // an OPML file, never a folder
#endif
    return picksFolder();
  }
  // A file to import: a tap on one returns its path.
  bool picksFile() const {
#if CROSSPDA_NEWS
    if (mode == Mode::PickOpml) return true;
#endif
    return mode == Mode::PickImport;
  }
  bool importable(std::string_view filename) const;
  const char* moveHereLabel() const;
  std::string moveSource;  // PickFolder: the file's own folder, which can't be chosen for Move
  bool copying = false;    // PickFolder: choosing for Copy
#endif

  Mode mode = Mode::Books;

  // Files state
  std::string basepath = "/";
  std::vector<std::string> files;
  std::unique_ptr<char[]> fileNameBuffer;
  OptionPopup optionPopup;

  // Pull-based rows: the SDK list resolves each drawn row on demand through
  // provideRow() (fui::ListProps::rowProvider), so the only per-file
  // residency is `files` itself — no full-length rowNames/rowExtensions/
  // rowItems arrays (a 1000-file folder used to pin ~100KB of vectors plus a
  // heap copy of every display name, which aborted under -fno-exceptions
  // when the contiguous blocks no longer fit). The label/value strings for
  // the row being laid out live in these scratch buffers; the provider
  // contract only needs them valid until the next provideRow() call.
  static constexpr size_t ROW_NAME_BUF_SIZE = 512;  // NAME_BUFFER_SIZE + "[]" + terminator slack
  char rowNameBuf[ROW_NAME_BUF_SIZE]{};
  char rowExtBuf[16]{};
  static void provideRow(void* ctx, uint16_t index, freeink::ui::ListItem& item);

  // CJK fallback glyphs are prewarmed for a bounded window of rows around the
  // viewport (one SD pass per list page, like the reader TOC) instead of the
  // whole folder. -1 = nothing prewarmed; reset by loadFiles().
  static constexpr int PREWARM_WINDOW = 24;
  int prewarmedStart = -1;
  void prewarmRowGlyphs(int start);

  int listCount() const override { return static_cast<int>(files.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
#if FREEINK_CAP_TOUCH
  bool canSwipeDelete(int index) const override { return mode == Mode::Books && index >= 0 && index < listCount(); }
  void swipeDelete(int index) override;
#endif
  // Long-press BACK goes to root; short Back goes up a directory (home/cancel at
  // root), and Confirm activates on release while a hold opens file actions.
  bool handleCustomInput() override;
  bool handleButtons() override;
#if CROSSPDA_PIM
  void navigateButtons() override;
#endif
  // Header shows the current folder name (battery indicator via GUI.drawHeader);
  // footer labels depend on path depth and picker mode.
  void drawChrome() override;
  void drawFooter() override;
  void activateSelected();

  // Data loading
  void loadFiles();
  size_t findEntry(const std::string& name) const;

 public:
  explicit FileBrowserActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string initialPath = "/",
                               Mode mode = Mode::Books);
  void onEnter() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
#if CROSSPDA_PIM
  // PickFolder: the folder the file is in now, and whether it is for Copy.
  void setMoveSource(std::string folder, const bool copy = false) {
    moveSource = std::move(folder);
    copying = copy;
  }
#endif
};
