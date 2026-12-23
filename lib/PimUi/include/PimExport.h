#pragma once

// Notes as files (spec pim-export, design D23): one note, a notebook with
// its sub-notebooks, or all notes, written as .md or .txt into a folder of
// their own, with folders mirroring the notebook tree. Writes go through
// the store's FileSystem (core D10).
#include <PimFileSystem.h>
#include <PimStore.h>

#include <cstddef>
#include <cstdint>
#include <functional>

namespace pim::ui {

enum class ExportFormat : uint8_t { Markdown, Text };

// Where exports go: a new folder per export below it, named by exportFolderName().
constexpr const char* kExportRoot = "/CrossPDA/export";
// The longest file or folder name written, in bytes, before " (2)" and the extension.
constexpr size_t kExportNameMax = 80;

struct ExportCounts {
  uint32_t written = 0;
  uint32_t privateSkipped = 0;  // private notes left out while private records are hidden
  uint32_t failed = 0;          // notes that could not be written
};

// "2026-12-06 1432": the export's folder name for a local date and minute.
void exportFolderName(uint32_t date, uint16_t minute, char* out, size_t size);

// A title as a file or folder name for FAT: / \ : * ? " < > | and control
// characters become "_", trailing spaces and dots are dropped (FAT drops
// them), and it is cut to kExportNameMax bytes between characters. Empty:
// `fallback`.
void exportBaseName(const char* title, size_t length, const char* fallback, PString& out);

// A note's file: .md is "# Title", a blank line, then the body as stored;
// .txt is the title, a blank line, then the body as plain text (markers
// dropped; bullets keep "- ", numbered items their numbers, checkboxes read
// "[ ]" or "[x]"). An empty body gives the title line alone.
void exportNoteText(const PString& title, const PString& body, ExportFormat format, PString& out);

// One export into `folder` (absolute, created when the first file is
// written). Skips private notes while private records are hidden. Use on
// the store's task; `progress` runs after each note.
class Exporter {
 public:
  Exporter(PimStore& store, FileSystem& fs, const char* folder, ExportFormat format, const char* untitled,
           std::function<void()> progress = nullptr);

  // One note, into the folder.
  bool exportNote(const RecordId& id);
  // A notebook as a folder in the folder, with its notes and, as folders
  // below it, its sub-notebooks. `written` gets that notebook's folder.
  bool exportNotebook(const RecordId& id, PString* written = nullptr);
  // Every notebook from the top level, each as a folder.
  bool exportAll();

  const ExportCounts& counts() const { return tally; }
  // The export's folder: the one given, or with " (2)"... if that existed.
  const PString& folder() const { return root; }

 private:
  bool writeNotebook(const RecordId& id, const PString& parent, PString* written, int depth);
  bool writeNote(const RecordId& id, const PString& folder);
  // `base` plus " (2)", " (3)"... until no file or folder of that name is in `folder`.
  PString freeName(const PString& folder, const PString& base, const char* extension) const;

  PimStore& store;
  FileSystem& fs;
  PString root;
  ExportFormat format;
  const char* untitled;
  std::function<void()> progress;
  ExportCounts tally;
};

}  // namespace pim::ui
