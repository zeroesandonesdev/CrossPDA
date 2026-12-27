#if CROSSPDA_PIM

#include "PimTransfer.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <PimImport.h>
#include <PimImportFiles.h>

#include <cstdio>
#include <cstring>

#include "PimDeviceTime.h"
#include "PimService.h"
#include "activities/RenderLock.h"
#include "components/UITheme.h"
#include "util/TaskWatchdog.h"

namespace pim_transfer {

namespace {

// One SD read: 8 sectors, in PSRAM for the run only.
constexpr size_t kReadBuffer = 4096;
// The popup's count is redrawn at most this often: each draw is a refresh.
constexpr unsigned long kProgressEveryMs = 1000;

// Draws "<format> N" in the popup, at most every kProgressEveryMs (or at
// once with `now`). The caller holds the render lock.
class Progress {
 public:
  Progress(const GfxRenderer& renderer, const char* format) : renderer(renderer), format(format) {}
  void show(const uint32_t count, const bool now = false) {
    resetTaskWatchdogIfSubscribed();
    if (!now && millis() - shownAt < kProgressEveryMs) return;
    shownAt = millis();
    char text[48];
    std::snprintf(text, sizeof(text), format, static_cast<unsigned>(count));
    GUI.drawPopup(renderer, text);
    delay(1);  // a long run still lets the idle task run
  }

 private:
  const GfxRenderer& renderer;
  const char* format;
  unsigned long shownAt = 0;
};

uint32_t total(const pim::ui::ImportCounts& counts) {
  return counts.added + counts.updated + counts.unchanged + counts.skipped + counts.failed;
}

// Appends ". " and `text` to `out` if it fits.
void appendSentence(char* out, const size_t size, const char* text) {
  const size_t used = std::strlen(out);
  const size_t gap = used > 0 ? 2 : 0;
  const size_t length = std::strlen(text);
  if (used + gap + length >= size) return;  // whole sentences only, never half a character
  std::snprintf(out + used, size - used, "%s%s", used > 0 ? ". " : "", text);
}

}  // namespace

void runImport(const GfxRenderer& renderer, const std::string& path, char* summary, const size_t size) {
  summary[0] = '\0';
  if (!PIM_SERVICE.isOpen()) return;
  pim::ui::ImportFormat format = pim::ui::ImportFormat::Joplin;
  const bool oneFile = pim::ui::importFormatOf(path.c_str(), format) && format != pim::ui::ImportFormat::Joplin;
  if (!oneFile) format = pim::ui::ImportFormat::Joplin;  // a folder
  pim::PsramBuffer buffer(kReadBuffer);
  if (!buffer.ok()) {
    std::snprintf(summary, size, "%s", tr(STR_PIM_IMPORT_UNREADABLE));
    return;
  }
  const unsigned long start = millis();
  RenderLock lock;
  Progress progress(renderer, tr(STR_PIM_IMPORTING_FORMAT));
  progress.show(0, true);
  // Kept for the whole run: the importer holds both by reference.
  const pim_time::DeviceLocalTime local;
  pim::ui::ImportOptions options;
  options.repeatNotImported = tr(STR_PIM_REPEAT_NOT_IMPORTED_FORMAT);
  options.rules = &pim_time::tableRule;
  PIM_SERVICE.storeGate().endBackgroundSessions();  // a background sync ends, not pauses
  pim::ui::Importer importer(PIM_SERVICE.store(), format, local, options);
  const auto onPiece = [&] { progress.show(total(importer.counts())); };
  bool read = false;
  uint32_t files = 1;
  if (oneFile) {
    read = pim::ui::importFile(importer, PIM_SERVICE.fileSystem(), path.c_str(), buffer.data(), buffer.size(), onPiece);
  } else {
    read = pim::ui::importJoplinFolder(importer, PIM_SERVICE.fileSystem(), path.c_str(), buffer.data(), buffer.size(),
                                       files, onPiece);
  }
  const pim::ui::ImportCounts& counts = importer.counts();
  LOG_INF("PIM", "Import of %s: %u files, %u added, %u updated, %u unchanged, %u skipped, %u failed in %lu ms",
          path.c_str(), static_cast<unsigned>(files), static_cast<unsigned>(counts.added),
          static_cast<unsigned>(counts.updated), static_cast<unsigned>(counts.unchanged),
          static_cast<unsigned>(counts.skipped), static_cast<unsigned>(counts.failed), millis() - start);
  std::snprintf(summary, size, tr(STR_PIM_IMPORT_SUMMARY_FORMAT), static_cast<unsigned>(counts.added),
                static_cast<unsigned>(counts.updated), static_cast<unsigned>(counts.unchanged),
                static_cast<unsigned>(counts.skipped));
  char line[64];
  if (counts.failed > 0) {
    std::snprintf(line, sizeof(line), tr(STR_PIM_IMPORT_FAILED_FORMAT), static_cast<unsigned>(counts.failed));
    appendSentence(summary, size, line);
  }
  if (!read) appendSentence(summary, size, tr(STR_PIM_IMPORT_UNREADABLE));
}

void runExport(const GfxRenderer& renderer, const ExportScope scope, const pim::RecordId& id,
               const pim::ui::ExportFormat format, char* report, const size_t size) {
  report[0] = '\0';
  if (!PIM_SERVICE.isOpen()) return;
  uint32_t date = 0;
  uint32_t seconds = 0;
  if (!PIM_SERVICE.localNow(date, seconds)) {
    // The folder is named by the date and time.
    std::snprintf(report, size, "%s", tr(STR_PIM_UPDATE_CLOCK_NOT_SET));
    return;
  }
  char name[24];
  pim::ui::exportFolderName(date, static_cast<uint16_t>(seconds / 60), name, sizeof(name));
  const pim::PString folder = pim::PString(pim::ui::kExportRoot) + "/" + name;
  const unsigned long start = millis();
  RenderLock lock;
  Progress progress(renderer, tr(STR_PIM_EXPORTING_FORMAT));
  progress.show(0, true);
  uint32_t done = 0;
  pim::ui::Exporter exporter(PIM_SERVICE.store(), PIM_SERVICE.fileSystem(), folder.c_str(), format,
                             tr(STR_PIM_UNTITLED), [&] { progress.show(++done); });
  pim::PString shown = exporter.folder();
  switch (scope) {
    case ExportScope::Note:
      exporter.exportNote(id);
      break;
    case ExportScope::Notebook:
      exporter.exportNotebook(id, &shown);
      break;
    case ExportScope::All:
      exporter.exportAll();
      break;
  }
  const pim::ui::ExportCounts& counts = exporter.counts();
  LOG_INF("PIM", "Export to %s: %u written, %u private skipped, %u failed in %lu ms", exporter.folder().c_str(),
          static_cast<unsigned>(counts.written), static_cast<unsigned>(counts.privateSkipped),
          static_cast<unsigned>(counts.failed), millis() - start);
  std::snprintf(report, size, tr(STR_PIM_EXPORT_DONE_FORMAT), static_cast<unsigned>(counts.written), shown.c_str());
  char line[64];
  if (counts.privateSkipped > 0) {
    std::snprintf(line, sizeof(line), tr(STR_PIM_EXPORT_PRIVATE_FORMAT), static_cast<unsigned>(counts.privateSkipped));
    appendSentence(report, size, line);
  }
  if (counts.failed > 0) {
    std::snprintf(line, sizeof(line), tr(STR_PIM_IMPORT_FAILED_FORMAT), static_cast<unsigned>(counts.failed));
    appendSentence(report, size, line);
  }
}

}  // namespace pim_transfer

#endif  // CROSSPDA_PIM
