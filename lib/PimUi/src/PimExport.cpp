#include "PimExport.h"

#include <cctype>
#include <cstdio>
#include <cstring>

#include "PimClipboard.h"
#include "PimSettings.h"

namespace pim::ui {

namespace {

// Deeper notebooks than this are left out: each level is a frame on the
// caller's stack.
constexpr int kMaxDepth = 16;
// A .txt body is at most this long; .md bodies are written as stored.
constexpr size_t kTextMax = 1024 * 1024;

bool reservedInName(const unsigned char c) { return c < 0x20 || c == 0x7F || std::strchr("/\\:*?\"<>|", c) != nullptr; }

// Names Windows can't open or delete on the card: CON, PRN, AUX, NUL,
// COM1-9 and LPT1-9, in any case.
bool windowsDeviceName(const PString& name) {
  char upper[5] = {};
  if (name.size() < 3 || name.size() > 4) return false;
  for (size_t i = 0; i < name.size(); ++i)
    upper[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[i])));
  if (name.size() == 3) {
    return std::strcmp(upper, "CON") == 0 || std::strcmp(upper, "PRN") == 0 || std::strcmp(upper, "AUX") == 0 ||
           std::strcmp(upper, "NUL") == 0;
  }
  return (std::strncmp(upper, "COM", 3) == 0 || std::strncmp(upper, "LPT", 3) == 0) && upper[3] >= '1' &&
         upper[3] <= '9';
}

}  // namespace

void exportFolderName(const uint32_t date, const uint16_t minute, char* out, const size_t size) {
  std::snprintf(out, size, "%04u-%02u-%02u %02u%02u", static_cast<unsigned>(date / 10000),
                static_cast<unsigned>(date / 100 % 100), static_cast<unsigned>(date % 100),
                static_cast<unsigned>(minute / 60 % 24), static_cast<unsigned>(minute % 60));
}

void exportBaseName(const char* title, const size_t length, const char* fallback, PString& out) {
  out.clear();
  // Leading spaces would make names that sort and read oddly.
  size_t start = 0;
  while (start < length && title[start] == ' ') ++start;
  for (size_t i = start; i < length; ++i) {
    const auto c = static_cast<unsigned char>(title[i]);
    out.push_back(reservedInName(c) ? '_' : static_cast<char>(c));
  }
  out.resize(utf8Cut(out.data(), out.size(), kExportNameMax));
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
  if (out.empty()) out = fallback;
  // A leading dot would hide the file; a device name can't be opened on Windows.
  if (out[0] == '.') out[0] = '_';
  if (windowsDeviceName(out)) out.insert(out.begin(), '_');
}

void exportNoteText(const PString& title, const PString& body, const ExportFormat format, PString& out) {
  out.clear();
  if (format == ExportFormat::Markdown) {
    out += "# ";
    out += title;
    out += "\n";
    if (!body.empty()) {
      out += "\n";
      out += body;  // byte for byte (D23)
    }
    return;
  }
  out += title;
  out += "\n";
  PString plain;
  appendPlainText(body.data(), body.size(), plain, kTextMax);
  while (!plain.empty() && plain.back() == '\n') plain.pop_back();
  if (plain.empty()) return;
  out += "\n";
  out += plain;
  out += "\n";
}

Exporter::Exporter(PimStore& store, FileSystem& fs, const char* folder, const ExportFormat format, const char* untitled,
                   std::function<void()> progress)
    : store(store), fs(fs), root(folder), format(format), untitled(untitled), progress(std::move(progress)) {
  // A second export in the same minute gets its own folder, " (2)".
  const size_t slash = root.rfind('/');
  if (slash != PString::npos && fs.exists(root.c_str())) {
    const PString parent = root.substr(0, slash);
    root = parent + "/" + freeName(parent, root.substr(slash + 1), "");
  }
}

PString Exporter::freeName(const PString& folder, const PString& base, const char* extension) const {
  PString name = base + extension;
  for (unsigned n = 2; fs.exists((folder + "/" + name).c_str()); ++n) {
    char suffix[16];
    std::snprintf(suffix, sizeof(suffix), " (%u)", n);
    name = base + suffix + extension;
  }
  return name;
}

bool Exporter::writeNote(const RecordId& id, const PString& folder) {
  const ItemSummary* summary = store.summary(id);
  if (summary && store.hiddenPrivate(*summary)) {
    ++tally.privateSkipped;
    return true;
  }
  Item note;
  if (!store.getItem(id, note) || note.trashedAt) {
    ++tally.failed;
    return false;
  }
  if (note.title.empty()) note.title = untitled;
  PString base;
  exportBaseName(note.title.data(), note.title.size(), untitled, base);
  PString text;
  exportNoteText(note.title, note.body, format, text);
  if (!fs.makeDirs(folder.c_str())) {
    ++tally.failed;
    return false;
  }
  const PString path = folder + "/" + freeName(folder, base, format == ExportFormat::Markdown ? ".md" : ".txt");
  const bool ok = fs.append(path.c_str(), reinterpret_cast<const uint8_t*>(text.data()), text.size());
  ++(ok ? tally.written : tally.failed);
  if (progress) progress();
  return ok;
}

bool Exporter::writeNotebook(const RecordId& id, const PString& parent, PString* written, const int depth) {
  const Notebook* book = store.notebook(id);
  if (!book) return false;
  PString base;
  exportBaseName(book->name.data(), book->name.size(), untitled, base);
  const PString folder = parent + "/" + freeName(parent, base, "");
  if (written) *written = folder;
  // The folder is made even for an empty notebook, so the tree is whole.
  bool ok = fs.makeDirs(folder.c_str());
  for (const RecordId& note : store.notesInNotebook(id, PimStore::Hidden::Include)) {
    ok = writeNote(note, folder) && ok;
  }
  if (depth >= kMaxDepth) {
    // Deeper notebooks aren't written; each counts as a failure in the report.
    const size_t deeper = store.childNotebooks(id).size();
    tally.failed += static_cast<uint32_t>(deeper);
    return ok && deeper == 0;
  }
  for (const RecordId& child : store.childNotebooks(id)) {
    ok = writeNotebook(child, folder, nullptr, depth + 1) && ok;
  }
  return ok;
}

bool Exporter::exportNote(const RecordId& id) { return writeNote(id, root); }

bool Exporter::exportNotebook(const RecordId& id, PString* written) { return writeNotebook(id, root, written, 0); }

bool Exporter::exportAll() {
  bool ok = true;
  for (const RecordId& top : store.childNotebooks(RecordId{})) ok = writeNotebook(top, root, nullptr, 0) && ok;
  return ok;
}

}  // namespace pim::ui
