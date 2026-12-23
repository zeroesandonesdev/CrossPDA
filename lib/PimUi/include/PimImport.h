#pragma once

// Imports from files on the SD card (spec pim-import, design D17): vCard
// contacts, iCalendar events and to-dos, and a Joplin "Markdown + Front
// Matter" export folder. Files are fed line by line or in chunks, so the
// screen streams them without loading a whole file. Imported items record
// their origin in the source reference (a UID, or the file's path in the
// export), and importing the same item again updates it.
#include <PimStore.h>

#include <cstddef>
#include <cstdint>
#include <memory>

#include "PimIanaZones.h"
#include "PimTimeline.h"

namespace pim::ui {

enum class ImportFormat : uint8_t { VCard, ICalendar, Joplin };

// The format of a file by its extension: .vcf, .ics, or .md (a note of a
// Joplin export). False for anything else.
bool importFormatOf(const char* path, ImportFormat& out);

// The longest line kept (after joining folded lines) and the largest
// Joplin note body. Longer text is cut, and an item that needed it is
// skipped; pictures and attachments, which are never imported, may be cut.
constexpr size_t kImportMaxLine = 64 * 1024;
constexpr size_t kImportMaxBody = 256 * 1024;

// What an import did, for the summary (spec "Summary").
struct ImportCounts {
  uint32_t added = 0;
  uint32_t updated = 0;    // matched an earlier import, changed in the file
  uint32_t unchanged = 0;  // matched an earlier import, the same in the file
  uint32_t skipped = 0;    // nothing to import, cut off, or too long
  uint32_t failed = 0;     // the store refused to save it
  uint32_t notebooks = 0;  // Joplin: notebooks created
};

struct ImportOptions {
  // Where new contacts, events and to-dos go, and the parent of a Joplin
  // export's top folders; zero = the default notebook (Joplin: top level).
  RecordId notebook{};
  // Written in the body of an item whose repeat rule CrossPDA can't follow,
  // with "%s" replaced by the rule (the screen passes the translation).
  const char* repeatNotImported = "%s";
  // Event time zone rules (PimEventTime.h), to take a UTC end of repeats or
  // excluded date in the event's own zone; null: in the device's zone.
  ZoneRuleLookup rules = nullptr;
};

namespace import_detail {
class Parser;
}

// One import run, over any number of files of one format. Use it on the
// store's task, with nothing else changing the store until it is done
// (the progress screen stays in front, D17).
class Importer {
 public:
  // Reads every item that could have come from `format` once, to map source
  // references to items (D17). `local` is the device's zone: UTC times that
  // become dates (a to-do's due date, Joplin times) are taken in it; it is
  // kept by reference, as is the text options.repeatNotImported points to.
  Importer(PimStore& store, ImportFormat format, const LocalTime& local, const ImportOptions& options = {});
  ~Importer();
  Importer(const Importer&) = delete;
  Importer& operator=(const Importer&) = delete;

  // One file: beginFile(), then feed() or line() for its text, then
  // endFile(). `path` is the file's full path on the card (vCard and
  // iCalendar: it names items without a UID) or, for Joplin, its path from
  // the export's top folder ("Football Coaching/U12/Session plan.md").
  void beginFile(const char* path);
  // Any piece of the file; lines end in LF or CR LF.
  void feed(const char* data, size_t length);
  // One line without its line end.
  void line(const char* text, size_t length);
  void endFile();

  const ImportCounts& counts() const { return tally; }

 private:
  void deliver(const char* text, size_t length, bool truncated);

  ImportCounts tally;
  PString partial;  // feed(): the start of a line not yet ended, at most kImportMaxLine
  bool partialTruncated = false;
  bool firstLine = true;
  std::unique_ptr<import_detail::Parser> parser;
};

}  // namespace pim::ui
