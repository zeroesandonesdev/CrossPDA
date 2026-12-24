#include "FileBrowserActivity.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <functional>

#include "ClippingStore.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"
#include "util/BookCacheUtils.h"
#include "util/BookmarkUtil.h"
#if CROSSPDA_PIM
#include <LibraryBuilder.h>
#include <PimBooks.h>
#include <strings.h>

#include "util/TaskWatchdog.h"
#endif

namespace fui = freeink::ui;

namespace {
constexpr unsigned long GO_HOME_MS = 1000;
constexpr size_t NAME_BUFFER_SIZE = 500;

std::string getBookCachePath(const std::string& path) {
  const char* prefix = nullptr;
  if (FsHelpers::hasReflowableBookExtension(path)) {
    prefix = "epub_";
  } else if (FsHelpers::hasXtcExtension(path)) {
    prefix = "xtc_";
  } else {
    return "";
  }
  return std::string("/.crosspoint/") + prefix + std::to_string(std::hash<std::string>{}(path));
}

bool moveStatePath(const std::string& oldPath, const std::string& newPath, bool& moved) {
  moved = false;
  if (oldPath.empty() || !Storage.exists(oldPath.c_str())) return true;
  if (Storage.exists(newPath.c_str())) {
    LOG_ERR("FileBrowser", "Rename state target already exists: %s", newPath.c_str());
    return false;
  }
  moved = Storage.rename(oldPath.c_str(), newPath.c_str());
  if (!moved) LOG_ERR("FileBrowser", "Failed to move rename state: %s -> %s", oldPath.c_str(), newPath.c_str());
  return moved;
}

void rollBackStatePath(const std::string& oldPath, const std::string& newPath, const bool moved) {
  if (moved && !Storage.rename(newPath.c_str(), oldPath.c_str())) {
    LOG_ERR("FileBrowser", "Failed to roll back rename state: %s -> %s", newPath.c_str(), oldPath.c_str());
  }
}

#if CROSSPDA_PIM
// Move: the same steps as renameSelectedFile (book cache, bookmarks,
// clippings, recent books, the open-book path, sleep image), kept apart so
// CrossPoint's rename stays unchanged; keep the two in step. False (all
// rolled back) if anything fails.
bool relocateBook(const std::string& oldPath, const std::string& newPath) {
  const std::string oldCachePath = getBookCachePath(oldPath);
  const std::string newCachePath = getBookCachePath(newPath);
  const bool hasBookmarks = FsHelpers::hasReflowableBookExtension(oldPath);
  const std::string oldBookmarkPath = hasBookmarks ? BookmarkUtil::getBookmarkPath(oldPath) : "";
  const std::string newBookmarkPath = hasBookmarks ? BookmarkUtil::getBookmarkPath(newPath) : "";
  bool cacheMoved = false;
  bool bookmarksMoved = false;
  if (!moveStatePath(oldCachePath, newCachePath, cacheMoved)) return false;
  if (!moveStatePath(oldBookmarkPath, newBookmarkPath, bookmarksMoved)) {
    rollBackStatePath(oldCachePath, newCachePath, cacheMoved);
    return false;
  }
  if (!ClippingStore::moveBook(oldPath, newPath)) {
    LOG_ERR("FileBrowser", "Failed to move file: %s -> %s", oldPath.c_str(), newPath.c_str());
    rollBackStatePath(oldBookmarkPath, newBookmarkPath, bookmarksMoved);
    rollBackStatePath(oldCachePath, newCachePath, cacheMoved);
    return false;
  }

  sleepImageChanged(oldPath.c_str());  // moved out of /sleep, or not
  sleepImageChanged(newPath.c_str());
  RECENT_BOOKS.updatePath(oldPath, newPath, oldCachePath, newCachePath);
  if (APP_STATE.openEpubPath == oldPath) {
    APP_STATE.openEpubPath = newPath;
    if (!APP_STATE.saveToFile()) LOG_ERR("FileBrowser", "Failed to save moved open-book path");
  }
  return true;
}

// Marks the "Move here" row in a PickFolder list; no real entry starts with \x01.
constexpr char kMoveHereEntry[] = "\x01";

// Folders the chooser leaves out at the root: the organiser's own data.
bool isSystemFolder(const char* name) { return strcasecmp(name, "CrossPDA") == 0; }

// The theme's row styles (as Screen::list() would expand them) with
// disabled rows in grey. The SDK's default disabled ink is a dither, which
// list text can't take (textStyleWithForeground keeps only solid inks), so
// a disabled row would otherwise draw black.
void greyDisabledRows(const fui::ThemeTokens& theme, fui::ListProps& props) {
  fui::StyleSet styles = theme.listRow.unset() ? fui::defaultListRowStyles() : theme.listRow;
  switch (theme.listSelectionStyle) {
    case fui::SelectionStyle::LightPill:
      styles.selected.background = fui::Paint::dither(fui::Color::LightGray);
      styles.selected.foreground = fui::Paint::solid(fui::Color::Black);
      styles.active = styles.selected;
      break;
    case fui::SelectionStyle::Underline:
    case fui::SelectionStyle::Triangle:
      styles.selected = styles.normal;  // the marker shows the selection
      props.selectionMarker = theme.listSelectionStyle == fui::SelectionStyle::Underline
                                  ? fui::SelectionMarker::Underline
                                  : fui::SelectionMarker::Triangle;
      break;
    case fui::SelectionStyle::InvertFill:
    default:
      break;
  }
  styles.disabled.foreground = fui::Paint::solid(fui::Color::LightGray);
  props.rowStyles = styles;
}
#endif
}  // namespace

std::string getFileExtension(const std::string& filename);

void formatFileName(const std::string& filename, char* buffer, const size_t bufferSize) {
  if (filename.empty()) {
    buffer[0] = '\0';
    return;
  }
  const bool isDirectory = filename.back() == '/';
  const size_t dot = isDirectory ? filename.size() - 1 : filename.rfind('.');
  const int length = static_cast<int>(dot == std::string::npos ? filename.size() : dot);
  const char* format = isDirectory && !UITheme::getInstance().getTheme().showsFileIcons() ? "[%.*s]" : "%.*s";
  snprintf(buffer, bufferSize, format, length, filename.c_str());
  // Compose only the display copy; filesystem lookup needs the raw entry bytes.
  utf8ComposeNfcInPlace(buffer);
}

void formatFileExtension(const std::string& filename, char* buffer, const size_t bufferSize) {
  buffer[0] = '\0';
  if (filename.empty() || filename.back() == '/') return;
  if (const char* extension = strrchr(filename.c_str(), '.')) snprintf(buffer, bufferSize, "%s", extension);
}

FileBrowserActivity::FileBrowserActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         std::string initialPath, const Mode mode)
    : UiListActivity("FileBrowser", renderer, mappedInput, /*wantsTouchLongPress=*/true),
      mode(mode),
      basepath(initialPath.empty() ? "/" : std::move(initialPath)) {}

void FileBrowserActivity::loadFiles() {
  files.clear();
  prewarmedStart = -1;  // new folder contents: re-prewarm the visible window

  auto root = Storage.open(basepath.c_str());
  if (!root || !root.isDirectory()) {
    return;
  }

  root.rewindDirectory();

  if (!fileNameBuffer) {
    LOG_ERR("FileBrowser", "fileNameBuffer not allocated");
    root.close();
    return;
  }

  // Size `files` once before the fill loop: doubling growth on a large folder
  // holds the old and new string blocks live across the final realloc. The
  // count-only pass reads no names, so filtered-out entries just over-reserve
  // by a few slots.
  size_t entryCount = 0;
  for (auto file = root.openNextFile(); file; file = root.openNextFile()) ++entryCount;
  root.rewindDirectory();
  files.reserve(entryCount);

  for (auto file = root.openNextFile(); file; file = root.openNextFile()) {
    file.getName(fileNameBuffer.get(), NAME_BUFFER_SIZE);
    const bool isDirectory = file.isDirectory();
    if ((!SETTINGS.showHiddenFiles && fileNameBuffer[0] == '.') ||
        strcmp(fileNameBuffer.get(), "System Volume Information") == 0) {
      continue;
    }
#if CROSSPDA_PIM
    if (picksFolder()) {
      // Folders only (and files to import); never hidden ones or the organiser's data.
      if (isDirectory && fileNameBuffer[0] != '.' && !(basepath == "/" && isSystemFolder(fileNameBuffer.get()))) {
        files.emplace_back(std::string(fileNameBuffer.get()) + "/");
      } else if (!isDirectory && picksFile()) {
        const std::string_view filename{fileNameBuffer.get()};
        if (importable(filename)) files.emplace_back(filename);
      }
      continue;
    }
#endif

    if (isDirectory) {
      files.emplace_back(std::string(fileNameBuffer.get()) + "/");
    } else {
      std::string_view filename{fileNameBuffer.get()};
      if (mode == Mode::PickFirmware) {
        // Firmware picker: only show .bin files.
        if (FsHelpers::checkFileExtension(filename, ".bin")) {
          files.emplace_back(filename);
        }
      } else if (FsHelpers::hasReflowableBookExtension(filename) || FsHelpers::hasXtcExtension(filename) ||
                 FsHelpers::hasImageExtension(filename)) {
        files.emplace_back(filename);
      }
    }
  }
  root.close();
  FsHelpers::sortFileList(files);
#if CROSSPDA_PIM
  if (showsMoveHere()) files.insert(files.begin(), kMoveHereEntry);
#endif
}

// fui::ListProps::rowProvider — formats row `index` from files[index] into the
// activity's scratch buffers on demand. Runs on the render task only for the
// rows the list actually lays out, so nothing per-file is materialized beyond
// `files` itself. The label/value pointers stay valid until the next call,
// which is all the provider contract requires. The "[folder]" format is
// theme-dependent, but it's re-derived here on every
// repaint, so a theme change picked up while this activity was paused
// underneath another screen needs no cache invalidation.
void FileBrowserActivity::provideRow(void* ctx, const uint16_t index, fui::ListItem& item) {
  auto* self = static_cast<FileBrowserActivity*>(ctx);
  if (index >= self->files.size()) return;
  const std::string& entry = self->files[index];
#if CROSSPDA_PIM
  if (self->isMoveHereRow(index)) {
    item.label = self->moveHereLabel();
    item.enabled = self->moveHereEnabled();
    item.bold = item.enabled;
    item.actionValue = static_cast<int16_t>(index);
    return;
  }
#endif
  formatFileName(entry, self->rowNameBuf, sizeof(self->rowNameBuf));
  item.label = self->rowNameBuf;
  // With extensions hidden the row has no value column, so the name gets the full width. A name that is only an
  // extension (".epub", " .epub") keeps it, or the row would have no visible text.
  if (SETTINGS.showFileExtensions || self->rowNameBuf[strspn(self->rowNameBuf, " ")] == '\0') {
    formatFileExtension(entry, self->rowExtBuf, sizeof(self->rowExtBuf));
    if (self->rowExtBuf[0] != '\0') {
      item.value = self->rowExtBuf;
    }
  }
  item.icon = listIconFor(UITheme::getFileIcon(entry));
  item.actionValue = static_cast<int16_t>(index);
}

// Batch-prewarm the CJK fallback glyphs for a bounded window of display names
// starting at the viewport top — one SD pass per list page (the reader TOC's
// refreshTocWindow pattern) instead of one unbounded pass over the whole
// folder. Getter form: no concatenated copy (a bare-new string append aborts
// under heap pressure). The last index covers the bottom path band: basepath
// (possibly a CJK folder name) draws in the same small font, so it must live
// in the same batch or it would evict the rows' glyphs when the heap gate
// disables union merging. (prewarmFallbackText appends the truncation
// ellipsis.)
void FileBrowserActivity::prewarmRowGlyphs(const int start) {
  const int total = static_cast<int>(files.size());
  int clamped = start;
  if (clamped > total - PREWARM_WINDOW) clamped = total - PREWARM_WINDOW;
  if (clamped < 0) clamped = 0;
  if (clamped == prewarmedStart) return;
  prewarmedStart = clamped;
  const int count = total - clamped < PREWARM_WINDOW ? total - clamped : PREWARM_WINDOW;

  struct PrewarmCtx {
    FileBrowserActivity* self;
    int first;
    int count;
  } prewarmCtx{this, clamped, count};
  renderer.prewarmFallbackText(
      uiScaleSpec().smallFontId,
      [](const void* ctx, uint32_t i) -> const char* {
        auto* c = const_cast<PrewarmCtx*>(static_cast<const PrewarmCtx*>(ctx));
        if (i < static_cast<uint32_t>(c->count)) {
          formatFileName(c->self->files[c->first + i], c->self->rowNameBuf, sizeof(c->self->rowNameBuf));
          return c->self->rowNameBuf;
        }
        return c->self->basepath.c_str();
      },
      &prewarmCtx, static_cast<uint32_t>(count) + 1);
}

void FileBrowserActivity::onEnter() {
  UiListActivity::onEnter();

  fileNameBuffer = makeUniqueNoThrow<char[]>(NAME_BUFFER_SIZE);
  if (!fileNameBuffer) {
    LOG_ERR("FileBrowser", "malloc failed for name buffer");
    return;
  }

  auto root = Storage.open(basepath.c_str());
  if (!root) {
    basepath = "/";
    loadFiles();
  } else if (!root.isDirectory()) {
    const std::string oldPath = basepath;
    basepath = FsHelpers::extractFolderPath(basepath);
    loadFiles();

    const auto pos = oldPath.find_last_of('/');
    const std::string fileName = oldPath.substr(pos + 1);
    // The first screen build pulls the viewport to it (ListNav follow-on-build).
    nav.selected = static_cast<int>(findEntry(fileName));
  } else {
    loadFiles();
  }
}

void FileBrowserActivity::onExit() {
  Activity::onExit();
  files.clear();
  fileNameBuffer.reset();
}

// To avoid traversing directories twice (once for cache clearing, once for deletion),
// we do both in one pass here, instead of using Storage.removeDir
bool FileBrowserActivity::removeDirFile(const std::string& fullPath) {
  auto file = Storage.open(fullPath.c_str());
  if (!file) {
    LOG_ERR("FileBrowser", "Failed to open for metadata clearing: %s", fullPath.c_str());
    return false;
  }

  if (!file.isDirectory()) {
    file.close();
    return removeBookFile(fullPath);
  }
  file.close();

  if (!fileNameBuffer) {
    LOG_ERR("FileBrowser", "fileNameBuffer not allocated");
    return false;
  }

  // Stack of (dirPath, postOrder): postOrder=true means rmdir this path after children are processed.
  std::vector<std::pair<std::string, bool>> stack;
  stack.reserve(16);
  stack.push_back({fullPath, false});

  while (!stack.empty()) {
    auto [currentPath, postOrder] = std::move(stack.back());
    stack.pop_back();

    if (postOrder) {
      if (!Storage.rmdir(currentPath.c_str())) {
        LOG_ERR("FileBrowser", "Failed to rmdir: %s", currentPath.c_str());
        return false;
      }
      continue;
    }

    auto dir = Storage.open(currentPath.c_str());
    if (!dir) {
      LOG_ERR("FileBrowser", "Failed to open dir: %s", currentPath.c_str());
      return false;
    }
    if (!dir.isDirectory()) {
      LOG_ERR("FileBrowser", "Not a directory: %s", currentPath.c_str());
      return false;
    }

    // Push this dir for post-order rmdir (after all children are processed).
    stack.push_back({currentPath, true});

    dir.rewindDirectory();
    for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      entry.getName(fileNameBuffer.get(), NAME_BUFFER_SIZE);
      if (strcmp(fileNameBuffer.get(), ".") == 0 || strcmp(fileNameBuffer.get(), "..") == 0) {
        continue;
      }
      std::string entryPath = currentPath;
      if (entryPath.back() != '/') {
        entryPath += "/";
      }
      entryPath += fileNameBuffer.get();

      const bool isDir = entry.isDirectory();
      entry.close();

      if (isDir) {
        stack.push_back({std::move(entryPath), false});
      } else {
        if (!removeBookFile(entryPath)) {
          LOG_ERR("FileBrowser", "Failed to remove file: %s", entryPath.c_str());
          return false;
        }
      }
    }
  }

  return true;
}

void FileBrowserActivity::activateIndex(const int index) {
  (void)index;  // base already synced nav.selected to the tapped row
  // Activation navigates or opens; a lingering flash would gray an unrelated
  // row on the next list.
  app.clearTapFlash();
  activateSelected();
}

void FileBrowserActivity::onRowLongPress(const int index) {
  (void)index;  // base already synced nav.selected to the pressed row
  app.clearTapFlash();
  if (mode == Mode::Books) {
    showEntryActions();
  } else {
    activateSelected();
  }
}

#if FREEINK_CAP_TOUCH
void FileBrowserActivity::swipeDelete(const int index) {
  nav.selected = index;
  deleteSelected();
}
#endif

void FileBrowserActivity::activateSelected() {
  if (files.empty()) return;
  // A touch activation can carry a row index captured before a delete/reload
  // shrank the list; the next render re-registers the rows.
  if (nav.selected < 0 || nav.selected >= listCount()) return;

  const std::string& entry = files[nav.selected];
  bool isDirectory = (entry.back() == '/');

#if CROSSPDA_PIM
  if (picksFile() && !isDirectory && !isMoveHereRow(nav.selected)) {
    ActivityResult res{FilePathResult{(basepath.back() == '/' ? basepath : basepath + "/") + entry}};
    res.isCancelled = false;
    setResult(std::move(res));
    finish();
    return;
  }
  if (picksFolder() && !isDirectory) {
    if (!isMoveHereRow(nav.selected) || !moveHereEnabled()) return;
    ActivityResult res{FilePathResult{basepath}};
    res.isCancelled = false;
    setResult(std::move(res));
    finish();
    return;
  }
#endif

  // Firmware picker: select file -> return path; navigate into directories normally.
  if (mode == Mode::PickFirmware && !isDirectory) {
    std::string cleanBasePath = basepath;
    if (cleanBasePath.back() != '/') cleanBasePath += "/";
    ActivityResult res{FilePathResult{cleanBasePath + entry}};
    res.isCancelled = false;
    setResult(std::move(res));
    finish();
    return;
  }

  // buildScreen() runs on the render task and reads basepath plus `files`
  // through the row provider; mutate only under the render lock.
  RenderLock lock(*this);
  // A file open can fail and leave this screen up, so only a directory change edits basepath.
  std::string dir = basepath;
  if (dir.back() != '/') dir += "/";

  if (isDirectory) {
    basepath = dir + entry.substr(0, entry.length() - 1);
    loadFiles();
    nav.selected = 0;
    nav.top = 0;
    lock.unlock();
    requestUpdate();
  } else {
    const std::string fullPath = dir + entry;
    lock.unlock();  // onSelectBook launches an activity; don't hold the lock across it
    onSelectBook(fullPath);
  }
}

void FileBrowserActivity::showEntryActions() {
  if (mode != Mode::Books || files.empty() || optionPopup.isActive() || nav.selected < 0 ||
      nav.selected >= listCount()) {
    return;
  }

  const std::string& entry = files[nav.selected];
  const bool isDirectory = entry.back() == '/';
  const int nameLength = static_cast<int>(isDirectory ? entry.size() - 1 : entry.size());
  snprintf(fileNameBuffer.get(), NAME_BUFFER_SIZE, "%.*s", nameLength, entry.c_str());
  utf8ComposeNfcInPlace(fileNameBuffer.get());

#if CROSSPDA_PIM
  const char* fileActionOptions[] = {tr(STR_OPEN), tr(STR_DELETE), tr(STR_RENAME), tr(STR_PIM_MOVE), tr(STR_PIM_COPY)};
  const int fileActionCount = 5;
#else
  const char* fileActionOptions[] = {tr(STR_OPEN), tr(STR_DELETE), tr(STR_RENAME)};
  const int fileActionCount = 3;
#endif
  RenderLock lock(*this);
  optionPopup.show("", fileNameBuffer.get(), fileActionOptions, isDirectory ? 2 : fileActionCount,
                   /*currentIndex=*/0, [this](const int index) {
                     if (index == 0) {
                       activateSelected();
                     } else if (index == 1) {
                       deleteSelected();
                     } else if (index == 2) {
                       startRename();
                     }
#if CROSSPDA_PIM
                     else if (index == 3) {
                       startMove();
                     } else if (index == 4) {
                       startCopy();
                     }
#endif
                   });
  lock.unlock();
  requestUpdate();
}

void FileBrowserActivity::deleteSelected() {
  if (files.empty() || nav.selected < 0 || nav.selected >= listCount()) return;

  std::string cleanBasePath = basepath;
  if (cleanBasePath.back() != '/') cleanBasePath += "/";
  const std::string entry = files[nav.selected];
  const std::string fullPath = cleanBasePath + entry;

  auto handler = [this, fullPath](const ActivityResult& res) {
    if (res.isCancelled) {
      LOG_DBG("FileBrowser", "Delete cancelled by user");
      return;
    }

    LOG_DBG("FileBrowser", "Attempting to delete: %s", fullPath.c_str());
    if (!removeDirFile(fullPath)) {
      LOG_ERR("FileBrowser", "Failed to delete: %s", fullPath.c_str());
      return;
    }

    LOG_DBG("FileBrowser", "Deleted successfully");
    {
      RenderLock lock(*this);
      loadFiles();
      if (files.empty()) {
        nav.selected = 0;
      } else if (nav.selected >= listCount()) {
        nav.selected = listCount() - 1;
      }
      nav.follow(listCount());
    }
    requestUpdate(true);
  };

  auto confirmation = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE_ITEM_CONFIRM),
                                                              utf8ComposeNfc(entry));
  if (!confirmation) {
    LOG_ERR("FileBrowser", "OOM: delete confirmation");
    return;
  }
  startActivityForResult(std::move(confirmation), std::move(handler));
}

void FileBrowserActivity::startRename() {
  if (files.empty() || nav.selected < 0 || nav.selected >= listCount()) return;

  const std::string oldEntry = files[nav.selected];
  if (oldEntry.back() == '/') return;

  std::string cleanBasePath = basepath;
  if (cleanBasePath.back() != '/') cleanBasePath += "/";
  const std::string oldPath = cleanBasePath + oldEntry;
  const std::string extension = getFileExtension(oldEntry);
  const std::string initialStem = utf8ComposeNfc(oldEntry.substr(0, oldEntry.size() - extension.size()));
  const size_t maxStemLength = NAME_BUFFER_SIZE - extension.size() - 1;
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_RENAME), initialStem,
                                                           maxStemLength, InputType::Text);
  if (!keyboard) {
    LOG_ERR("FileBrowser", "OOM: rename keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this, oldPath, oldEntry, extension](const ActivityResult& result) {
    if (result.isCancelled) return;
    renameSelectedFile(oldPath, oldEntry, std::get<KeyboardResult>(result.data).text, extension);
  });
}

void FileBrowserActivity::renameSelectedFile(const std::string& oldPath, const std::string& oldEntry,
                                             const std::string& newStem, const std::string& extension) {
  const std::string newEntry = newStem + extension;
  if (newStem.empty() || newEntry.size() >= NAME_BUFFER_SIZE || !FsHelpers::isSafePathComponent(newEntry)) {
    LOG_ERR("FileBrowser", "Invalid rename target: %s", newEntry.c_str());
    return;
  }
  if (newEntry == utf8ComposeNfc(oldEntry)) return;

  const std::string parentPath = FsHelpers::extractFolderPath(oldPath);
  const std::string newPath = (parentPath == "/" ? parentPath : parentPath + "/") + newEntry;
  if (Storage.exists(newPath.c_str())) {
    LOG_ERR("FileBrowser", "Rename target already exists: %s", newPath.c_str());
    return;
  }

  const std::string oldCachePath = getBookCachePath(oldPath);
  const std::string newCachePath = getBookCachePath(newPath);
  const bool hasBookmarks = FsHelpers::hasReflowableBookExtension(oldPath);
  const std::string oldBookmarkPath = hasBookmarks ? BookmarkUtil::getBookmarkPath(oldPath) : "";
  const std::string newBookmarkPath = hasBookmarks ? BookmarkUtil::getBookmarkPath(newPath) : "";
  bool cacheMoved = false;
  bool bookmarksMoved = false;
  if (!moveStatePath(oldCachePath, newCachePath, cacheMoved)) return;
  if (!moveStatePath(oldBookmarkPath, newBookmarkPath, bookmarksMoved)) {
    rollBackStatePath(oldCachePath, newCachePath, cacheMoved);
    return;
  }
  if (!ClippingStore::moveBook(oldPath, newPath)) {
    LOG_ERR("FileBrowser", "Failed to rename file: %s -> %s", oldPath.c_str(), newPath.c_str());
    rollBackStatePath(oldBookmarkPath, newBookmarkPath, bookmarksMoved);
    rollBackStatePath(oldCachePath, newCachePath, cacheMoved);
    return;
  }

  sleepImageChanged(newPath.c_str());
  RECENT_BOOKS.updatePath(oldPath, newPath, oldCachePath, newCachePath);
  if (APP_STATE.openEpubPath == oldPath) {
    APP_STATE.openEpubPath = newPath;
    if (!APP_STATE.saveToFile()) LOG_ERR("FileBrowser", "Failed to save renamed open-book path");
  }

  {
    RenderLock lock(*this);
    loadFiles();
    nav.selected = static_cast<int>(findEntry(newEntry));
    nav.follow(listCount());
  }
  requestUpdate(true);
}

#if CROSSPDA_PIM
const char* FileBrowserActivity::moveHereLabel() const {
  if (mode == Mode::PickImport) return tr(STR_PIM_IMPORT_FOLDER);
  return copying ? tr(STR_PIM_COPY_HERE) : tr(STR_PIM_MOVE_HERE);
}

bool FileBrowserActivity::importable(const std::string_view filename) const {
#if CROSSPDA_NEWS
  if (mode == Mode::PickOpml) {
    return FsHelpers::checkFileExtension(filename, ".opml") || FsHelpers::checkFileExtension(filename, ".xml");
  }
#endif
  return FsHelpers::checkFileExtension(filename, ".vcf") || FsHelpers::checkFileExtension(filename, ".vcard") ||
         FsHelpers::checkFileExtension(filename, ".ics");
}

bool FileBrowserActivity::isMoveHereRow(const int index) const {
  return picksFolder() && index >= 0 && index < listCount() && files[index] == kMoveHereEntry;
}

void FileBrowserActivity::chooseFolderFor(const bool copy) {
  if (files.empty() || nav.selected < 0 || nav.selected >= listCount()) return;
  const std::string oldEntry = files[nav.selected];
  if (oldEntry.back() == '/') return;  // files only

  std::string cleanBasePath = basepath;
  if (cleanBasePath.back() != '/') cleanBasePath += "/";
  const std::string oldPath = cleanBasePath + oldEntry;
  auto chooser = makeUniqueNoThrow<FileBrowserActivity>(renderer, mappedInput, "/", Mode::PickFolder);
  if (!chooser) {
    LOG_ERR("FileBrowser", "OOM: folder chooser");
    return;
  }
  chooser->setMoveSource(basepath, copy);
  if (organiserLookShown()) chooser->useOrganiserLookWithAppStrip();
  startActivityForResult(std::move(chooser), [this, oldPath, oldEntry, copy](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto* folder = std::get_if<FilePathResult>(&result.data);
    if (!folder) return;
    if (copy) {
      copySelectedFile(oldPath, oldEntry, folder->path);
    } else {
      moveSelectedFile(oldPath, oldEntry, folder->path);
    }
  });
}

void FileBrowserActivity::showFilePopup(const StrId title, const std::string& entry) {
  snprintf(fileNameBuffer.get(), NAME_BUFFER_SIZE, "%s", utf8ComposeNfc(entry).c_str());
  const char* options[] = {tr(STR_OK_BUTTON)};
  {
    RenderLock lock(*this);
    optionPopup.show(I18N.get(title), fileNameBuffer.get(), options, 1, 0, [](int) {});
  }
  requestUpdate();
}

// Stays in the folder the file was moved from, with the list reloaded.
void FileBrowserActivity::moveSelectedFile(const std::string& oldPath, const std::string& oldEntry,
                                           const std::string& folder) {
  const std::string newPath = (folder == "/" ? folder : folder + "/") + oldEntry;
  if (newPath == oldPath) return;
  if (Storage.exists(newPath.c_str())) {
    // Never overwrite: say so and keep the file where it is.
    showFilePopup(StrId::STR_PIM_MOVE_NAME_TAKEN, oldEntry);
    return;
  }
  if (!relocateBook(oldPath, newPath)) {
    LOG_ERR("FileBrowser", "Move failed: %s -> %s", oldPath.c_str(), newPath.c_str());
    return;
  }
  // Either end: moving a book out of the library (into /fonts, say) must drop it too.
  if (library::isLibraryBookFile(oldPath) || library::isLibraryBookFile(newPath)) library::markLibraryIndexDirty();

  {
    RenderLock lock(*this);
    loadFiles();
    if (files.empty()) {
      nav.selected = 0;
    } else if (nav.selected >= listCount()) {
      nav.selected = listCount() - 1;
    }
    nav.follow(listCount());
  }
  requestUpdate(true);
}

// Copies the file alone (no cache, bookmarks or highlights: the copy is a
// new book) and stays in the folder it was copied from.
void FileBrowserActivity::copySelectedFile(const std::string& oldPath, const std::string& oldEntry,
                                           const std::string& folder) {
  const std::string dir = folder == "/" ? folder : folder + "/";
  std::string newPath = dir + oldEntry;
  // Never overwrite: "name (2).ext", "(3)"... as in a copy into the same folder.
  for (unsigned n = 2; Storage.exists(newPath.c_str()); ++n) {
    if (n > 99 || !pim::ui::numberedFileName(oldEntry.c_str(), n, fileNameBuffer.get(), NAME_BUFFER_SIZE)) {
      showFilePopup(StrId::STR_PIM_COPY_FAILED, oldEntry);
      return;
    }
    newPath = dir + fileNameBuffer.get();
  }

  // A short-lived 4 KB block, freed on return. Allocations up to 4 KB come
  // from internal RAM (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL); a bigger
  // buffer wouldn't make the SD card faster.
  constexpr size_t kCopyBufferSize = 4096;
  auto buffer = makeUniqueNoThrow<uint8_t[]>(kCopyBufferSize);
  HalFile in;
  HalFile out;
  if (!buffer) {
    LOG_ERR("FileBrowser", "OOM: copy buffer");
    showFilePopup(StrId::STR_PIM_COPY_FAILED, oldEntry);
    return;
  }
  {
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_PIM_COPYING));
  }
  bool ok =
      Storage.openFileForRead("FileBrowser", oldPath, in) && Storage.openFileForWrite("FileBrowser", newPath, out);
  while (ok) {
    const int got = in.read(buffer.get(), kCopyBufferSize);
    if (got < 0) ok = false;
    if (got <= 0) break;
    ok = out.write(buffer.get(), static_cast<size_t>(got)) == static_cast<size_t>(got);
    resetTaskWatchdogIfSubscribed();  // a large book takes seconds
  }
  if (in.isOpen()) in.close();  // close() asserts on a file never opened
  const bool opened = out.isOpen();
  if (opened && !out.close()) ok = false;
  if (!ok) {
    LOG_ERR("FileBrowser", "Copy failed: %s -> %s", oldPath.c_str(), newPath.c_str());
    // No half copy left behind.
    if (opened && !Storage.remove(newPath.c_str()))
      LOG_ERR("FileBrowser", "Partial copy not removed: %s", newPath.c_str());
    showFilePopup(StrId::STR_PIM_COPY_FAILED, oldEntry);
    return;
  }
  if (library::isLibraryBookFile(newPath)) library::markLibraryIndexDirty();
  sleepImageChanged(newPath.c_str());

  {
    RenderLock lock(*this);
    const std::string selected = nav.selected >= 0 && nav.selected < listCount() ? files[nav.selected] : "";
    loadFiles();
    // A copy into this folder shows its new row; keep the copied file selected.
    nav.selected = static_cast<int>(findEntry(selected));
    nav.follow(listCount());
  }
  requestUpdate(true);
}
#endif

bool FileBrowserActivity::handleCustomInput() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;

  // Long press BACK (1s+) goes to root folder (Books mode only).
  // In firmware-pick mode we keep navigation simple: short Back = up dir / cancel.
  if (mode == Mode::Books && mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() >= GO_HOME_MS && basepath != "/") {
    {
      // buildScreen() runs on the render task and reads basepath plus `files`
      // through the row provider; mutate only under the render lock.
      RenderLock lock(*this);
      basepath = "/";
      loadFiles();
      nav.selected = 0;
      nav.top = 0;
    }
    requestUpdate();
    return true;
  }

  return false;
}

bool FileBrowserActivity::handleButtons() {
  if (mode == Mode::Books && mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, GO_HOME_MS)) {
    app.clearTapFlash();
    showEntryActions();
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateSelected();
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    // Short press: go up one directory, or go home if at root
    if (mappedInput.getHeldTime() < GO_HOME_MS) {
      if (basepath != "/") {
        const std::string oldPath = basepath;

        {
          // buildScreen() runs on the render task and reads basepath plus `files`
          // through the row provider; mutate only under the render lock.
          RenderLock lock(*this);
          basepath.replace(basepath.find_last_of('/'), std::string::npos, "");
          if (basepath.empty()) basepath = "/";
          loadFiles();

          const auto pos = oldPath.find_last_of('/');
          const std::string dirName = oldPath.substr(pos + 1) + "/";
          nav.selected = static_cast<int>(findEntry(dirName));
          nav.top = 0;
          nav.follow(listCount());
        }

        requestUpdate();
      } else if (mode == Mode::PickFirmware
#if CROSSPDA_PIM
                 || picksFolder()
#endif
      ) {
        // Firmware picker at root: cancel back to caller instead of going home.
        ActivityResult res;
        res.isCancelled = true;
        setResult(std::move(res));
        finish();
      } else {
        onGoHome();
      }
    }
    return true;
  }

  return false;
}

#if CROSSPDA_PIM
void FileBrowserActivity::navigateButtons() {
  const int before = nav.selected;
  UiListActivity::navigateButtons();
  // A greyed "Move here" takes no focus: Up from the first folder wraps to
  // the last, and a wrap past the end lands on the first folder.
  if (isMoveHereRow(nav.selected) && !moveHereEnabled() && listCount() > 1) {
    nav.selected = before == 1 ? listCount() - 1 : 1;
  }
}
#endif

void FileBrowserActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

std::string getFileExtension(const std::string& filename) {
  if (filename.back() == '/') {
    return "";
  }
  const auto pos = filename.rfind('.');
  return filename.substr(pos);
}

void FileBrowserActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Content below the GUI.drawHeader band, above the button hints (or the
  // organiser look's Back row and app strip, spec pim-navigation).
  int bottom = metrics.buttonHintsHeight;
#if CROSSPDA_PIM
  if (organiserLookShown()) bottom = renderer.getScreenHeight() - organiserFooterTop();
#endif
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0, static_cast<int16_t>(bottom), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  // Full path band at the bottom: separator on top, left-truncated so the
  // deepest directory stays visible.
  {
    const int pathLineHeight = renderer.getLineHeight(SMALL_FONT_ID);
    const fui::Rect band = screen.takeBottom(static_cast<int16_t>(pathLineHeight + metrics.verticalSpacing));
    screen.target().fill(fui::Rect{band.x, band.y, band.width, 3}, fui::Paint::solid(fui::Color::Black));
    const int pathY =
        band.y + metrics.verticalSpacing / 2 + (band.height - metrics.verticalSpacing / 2 - pathLineHeight) / 2;
    const int pathMaxWidth = band.width - metrics.contentSidePadding * 2;
    const char* pathStr = basepath.c_str();
    const char* pathDisplay = pathStr;
    char leftTruncBuf[256];
    if (renderer.getTextWidth(SMALL_FONT_ID, pathStr) > pathMaxWidth) {
      const char ellipsis[] = "\xe2\x80\xa6";  // UTF-8 ellipsis (…)
      const int ellipsisWidth = renderer.getTextWidth(SMALL_FONT_ID, ellipsis);
      const int available = pathMaxWidth - ellipsisWidth;
      // Walk forward from the start until the suffix fits, skipping UTF-8 continuation bytes
      const char* p = pathStr;
      while (*p) {
        if (renderer.getTextWidth(SMALL_FONT_ID, p) <= available) break;
        ++p;
        while (*p && (static_cast<unsigned char>(*p) & 0xC0) == 0x80) ++p;
      }
      snprintf(leftTruncBuf, sizeof(leftTruncBuf), "%s%s", ellipsis, p);
      pathDisplay = leftTruncBuf;
    }
    renderer.drawText(SMALL_FONT_ID, band.x + metrics.contentSidePadding, pathY, pathDisplay);
  }

  if (files.empty()) {
    screen.centeredText(mode == Mode::PickFirmware ? tr(STR_NO_BIN_FILES) : tr(STR_NO_FILES_FOUND),
                        screen.theme().bodyText);
    return;
  }

  fui::ListProps props;
  props.rowProvider = &FileBrowserActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = static_cast<uint16_t>(files.size());
  props.action = ACTION_ROW;
  // Tap opens/navigates; long-press shows entry actions (physical buttons stay in loop()).
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  props.valueInset = 8;  // air between the extension and the row edge
  // Names use up to two small-font lines; shared list layout sizes each row.
  fui::TextStyle label = screen.theme().smallText;
  label.maxLines = 2;
  props.labelText = label;

  // The trailing value here is just the short extension: skip the balanced
  // 60%-band wrap cap and let both name lines run the full width before it.
  props.balanceWrappedLabelWithValue = false;
#if CROSSPDA_PIM
  if (picksFolder()) {
    greyDisabledRows(screen.theme(), props);
    // A greyed "Move here" takes no focus: start on the first folder.
    if (nav.selected == 0 && !moveHereEnabled() && listCount() > 1) nav.selected = 1;
  }
#endif
  syncListViewport(screen, props);
  // Prewarm the window at the final viewport (syncListViewport just applied
  // follow/clamping to nav.top) before the list resolves rows through the
  // provider.
  prewarmRowGlyphs(nav.top);
#if FREEINK_CAP_TOUCH
  if (mode == Mode::Books) configureSwipeDelete(screen, props);
#endif
  screen.list(props);
}

void FileBrowserActivity::drawChrome() {
  const auto pageWidth = renderer.getScreenWidth();
  const auto& metrics = UITheme::getInstance().getMetrics();

#if CROSSPDA_PIM
  // The organiser look has no "<": its Back row leaves (drawFooter()).
  const bool backButton = !organiserLookShown();
  if (picksFolder() && basepath == "/") {
    const char* title = mode == Mode::PickImport ? tr(STR_PIM_IMPORT)
                        : copying                ? tr(STR_PIM_COPY_TO)
                                                 : tr(STR_PIM_MOVE_TO);
#if CROSSPDA_NEWS
    if (mode == Mode::PickOpml) title = tr(STR_NEWS_IMPORT_OPML);
#endif
    GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, title, nullptr, backButton);
    return;
  }
#else
  constexpr bool backButton = true;
#endif
  std::string folderName =
      (mode == Mode::PickFirmware)
          ? std::string(tr(STR_SELECT_FIRMWARE_FILE))
          : ((basepath == "/") ? std::string(tr(STR_SD_CARD)) : basepath.substr(basepath.rfind('/') + 1));
  // Header via GUI.drawHeader (already FreeInkUI-themed) for the battery
  // indicator; the rest of the screen renders through the app.
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, folderName.c_str(), nullptr,
                 backButton);
}

void FileBrowserActivity::drawFooter() {
#if CROSSPDA_PIM
  if (drawOrganiserFooter()) return;
#endif
  bool picking = mode == Mode::PickFirmware;
#if CROSSPDA_PIM
  picking = picking || picksFolder();
#endif
  const char* backLabel = (basepath == "/") ? (picking ? tr(STR_BACK) : tr(STR_HOME)) : tr(STR_BACK);
  // In PickFirmware mode, Confirm on a .bin returns the path to the caller (not "open"); show
  // STR_SELECT instead. Directories in the same picker still descend, so keep STR_OPEN there.
  bool pickingFile = mode == Mode::PickFirmware;
#if CROSSPDA_PIM
  pickingFile = pickingFile || picksFile();
#endif
  const bool selectingFirmwareFile = pickingFile && !files.empty() && nav.selected >= 0 && nav.selected < listCount() &&
                                     files[nav.selected].back() != '/';
  const char* confirmLabel = files.empty() ? "" : (selectingFirmwareFile ? tr(STR_SELECT) : tr(STR_OPEN));
#if CROSSPDA_PIM
  if (isMoveHereRow(nav.selected)) {
    confirmLabel = moveHereEnabled() ? moveHereLabel() : "";
  }
#endif
  const auto labels = mappedInput.mapLabels(backLabel, confirmLabel, files.empty() ? "" : tr(STR_DIR_UP),
                                            files.empty() ? "" : tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

size_t FileBrowserActivity::findEntry(const std::string& name) const {
  const auto entry = std::find(files.begin(), files.end(), name);
  return entry != files.end() ? static_cast<size_t>(entry - files.begin()) : 0;
}
