#include "PimImportFiles.h"

#include <cstring>

namespace pim::ui {

namespace {

// Deeper folders than this are left out: each level is a frame on the
// caller's stack, and Joplin trees are a few levels deep.
constexpr int kMaxDepth = 16;

class FeedSink final : public ReadSink {
 public:
  FeedSink(Importer& importer, const ImportProgress& progress) : importer(importer), progress(progress) {}
  bool onData(const uint8_t* data, const size_t len) override {
    importer.feed(reinterpret_cast<const char*>(data), len);
    if (progress) progress();
    return true;
  }

 private:
  Importer& importer;
  const ImportProgress& progress;
};

// A folder's entries, split into notes and folders to walk.
class EntrySink final : public DirSink {
 public:
  void onEntry(const char* name, const bool isDirectory) override {
    if (name[0] == '.' || name[0] == '\0') return;
    if (isDirectory) {
      if (std::strcmp(name, "_resources") != 0) folders.emplace_back(name);
      return;
    }
    ImportFormat format;
    if (importFormatOf(name, format) && format == ImportFormat::Joplin) notes.emplace_back(name);
  }
  PVector<PString> notes;
  PVector<PString> folders;
};

bool feedFile(Importer& importer, FileSystem& fs, const char* path, const char* name, uint8_t* buf, const size_t bufLen,
              const ImportProgress& progress) {
  FeedSink sink(importer, progress);
  importer.beginFile(name);
  const bool read = fs.readRange(path, 0, UINT64_MAX, buf, bufLen, sink);
  importer.endFile();
  return read;
}

bool walk(Importer& importer, FileSystem& fs, const PString& folder, const PString& relative, uint8_t* buf,
          const size_t bufLen, uint32_t& files, const ImportProgress& progress, const int depth) {
  EntrySink entries;
  if (!fs.listDir(folder.c_str(), entries)) return false;
  bool ok = true;
  for (const PString& note : entries.notes) {
    const PString path = folder + "/" + note;
    const PString name = relative.empty() ? note : relative + "/" + note;
    ok = feedFile(importer, fs, path.c_str(), name.c_str(), buf, bufLen, progress) && ok;
    ++files;
  }
  // Deeper folders aren't read; the run then reports unread files.
  if (depth >= kMaxDepth) return ok && entries.folders.empty();
  for (const PString& sub : entries.folders) {
    const PString name = relative.empty() ? sub : relative + "/" + sub;
    ok = walk(importer, fs, folder + "/" + sub, name, buf, bufLen, files, progress, depth + 1) && ok;
  }
  return ok;
}

}  // namespace

bool importFile(Importer& importer, FileSystem& fs, const char* path, uint8_t* buf, const size_t bufLen,
                const ImportProgress& progress) {
  return feedFile(importer, fs, path, path, buf, bufLen, progress);
}

bool importJoplinFolder(Importer& importer, FileSystem& fs, const char* folder, uint8_t* buf, const size_t bufLen,
                        uint32_t& files, const ImportProgress& progress) {
  files = 0;
  return walk(importer, fs, PString(folder), PString(), buf, bufLen, files, progress, 0);
}

}  // namespace pim::ui
