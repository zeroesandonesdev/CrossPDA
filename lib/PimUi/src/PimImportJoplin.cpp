// A Joplin "Markdown + Front Matter" export (spec pim-import "Joplin Markdown
// export"): one .md file per note, in folders named after its notebooks.
#include <algorithm>
#include <cstring>

#include "PimImportParse.h"

namespace pim::ui::import_detail {

namespace {

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

// A YAML scalar: 'single' ('' is a quote), "double" (backslash escapes), or plain.
PString yamlText(std::string_view raw) {
  raw = trim(raw);
  PString out;
  if (raw.size() >= 2 && raw.front() == '\'' && raw.back() == '\'') {
    raw = raw.substr(1, raw.size() - 2);
    for (size_t i = 0; i < raw.size(); ++i) {
      out.push_back(raw[i]);
      if (raw[i] == '\'' && i + 1 < raw.size() && raw[i + 1] == '\'') ++i;
    }
  } else if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
    raw = raw.substr(1, raw.size() - 2);
    for (size_t i = 0; i < raw.size(); ++i) {
      char c = raw[i];
      if (c == '\\' && i + 1 < raw.size()) {
        c = raw[++i];
        if (c == 'n') c = '\n';
        if (c == 't') c = '\t';
      }
      out.push_back(c);
    }
  } else {
    out.assign(raw.data(), raw.size());
  }
  return out;
}

class JoplinParser final : public Parser {
 public:
  JoplinParser(Sink& sink, const LocalTime& local, const ImportOptions& options)
      : sink(sink), local(local), options(options) {}

  void beginFile(const char* path) override {
    relPath = path;
    while (!relPath.empty() && relPath.front() == '/') relPath.erase(relPath.begin());
    state = State::Start;
    title.clear();
    body.clear();
    tags.clear();
    created.clear();
    due.clear();
    completedTime.clear();
    todo = false;
    done = false;
    inTags = false;
    broken = false;
  }

  void line(std::string_view text, const bool truncated) override {
    if (truncated) broken = true;  // the note would be cut
    switch (state) {
      case State::Start:
        if (text == "---") {
          state = State::FrontMatter;
          return;
        }
        state = State::Body;
        bodyLine(text);
        return;
      case State::FrontMatter:
        if (text == "---") {
          state = State::Body;
          return;
        }
        frontMatter(text);
        return;
      case State::Body:
        bodyLine(text);
        return;
    }
  }

  void endFile() override {
    // Resources are attachments, which aren't imported.
    if (relPath.rfind("_resources/", 0) == 0 || relPath.empty()) return;
    if (broken) {
      sink.skip();
      return;
    }
    const size_t slash = relPath.rfind('/');
    const PString file = slash == PString::npos ? relPath : relPath.substr(slash + 1);
    if (title.empty()) {
      const size_t dot = file.rfind('.');
      title = dot == PString::npos ? file : file.substr(0, dot);
    }
    Item note;
    note.title = title;
    note.body = noteBody();
    DateValue when;
    if (!created.empty() && parseDateValue(created, when) && !when.isDate) note.sourceDate = toMs(when);
    if (!todo) {
      note.roles = kRoleNote;
      note.notebook = notebookFor(slash == PString::npos ? PString() : relPath.substr(0, slash));
    } else {
      // A plain task in no notebook and with no category; a due with a time
      // other than midnight makes it a task and event at that time
      // (tasks-without-notebooks D7).
      note.roles = kRoleTask;
      tags.clear();
      if (!due.empty() && parseDateValue(due, when)) {
        if (when.isDate) {
          note.dueDate = when.date;
        } else {
          uint32_t date = 0;
          uint16_t minute = 0;
          local.split(toMs(when), date, minute);
          note.dueDate = date;
          if (minute != 0) {
            note.roles |= kRoleEvent;
            note.startDate = date;
            note.startTime = note.endTime = minute;
          }
        }
      }
      if (done) {
        note.done = true;
        if (!completedTime.empty() && parseDateValue(completedTime, when) && !when.isDate) {
          note.completedAt = toMs(when);
        }
      }
    }
    note.sourceKind = static_cast<uint8_t>(SourceKind::Import);
    note.sourceFrom = "Joplin";
    note.sourceReference = relPath;
    sink.save(note, tags);
  }

 private:
  enum class State : uint8_t { Start, FrontMatter, Body };

  int64_t toMs(const DateValue& when) const {
    return when.utc ? utcMs(when.date, when.minute) : local.join(when.date, when.minute);
  }

  void bodyLine(std::string_view text) {
    if (body.size() + text.size() + 1 > kImportMaxBody) {
      broken = true;
      return;
    }
    body.append(text.data(), text.size());
    body.push_back('\n');
  }

  void frontMatter(std::string_view text) {
    const std::string_view t = trim(text);
    if (inTags && t.size() >= 2 && t[0] == '-' && t[1] == ' ') {
      PString tag = yamlText(t.substr(2));
      if (!tag.empty()) tags.push_back(std::move(tag));
      return;
    }
    inTags = false;
    const size_t colon = text.find(':');
    if (colon == std::string_view::npos) return;
    const std::string_view key = trim(text.substr(0, colon));
    const std::string_view value = trim(text.substr(colon + 1));
    if (key == "title") {
      title = yamlText(value);
    } else if (key == "created") {
      created = yamlText(value);
    } else if (key == "due") {
      due = yamlText(value);
    } else if (key == "completed?") {
      // Only to-dos have it.
      todo = true;
      done = sameName(value, "yes") || sameName(value, "true");
    } else if (key == "completed") {
      completedTime = yamlText(value);
    } else if (key == "tags") {
      inTags = value.empty();
      if (value.size() >= 2 && value.front() == '[' && value.back() == ']') {
        for (const PString& tag : valueParts(value.substr(1, value.size() - 2), ',')) {
          PString clean = yamlText(tag);
          if (!clean.empty()) tags.push_back(std::move(clean));
        }
      }
    }
  }

  // The body without blank lines around it, and without a first "# Title"
  // heading that repeats the title (the plain Markdown export has one).
  PString noteBody() const {
    size_t start = 0;
    auto skipBlankLines = [&]() {
      for (;;) {
        size_t end = body.find('\n', start);
        if (end == PString::npos) end = body.size();
        if (!trim(std::string_view(body).substr(start, end - start)).empty() || end == body.size()) return;
        start = end + 1;
      }
    };
    skipBlankLines();
    const PString heading = PString("# ") + title;
    if (body.compare(start, heading.size(), heading) == 0 &&
        (start + heading.size() == body.size() || body[start + heading.size()] == '\n')) {
      start = std::min(body.size(), start + heading.size() + 1);
      skipBlankLines();
    }
    size_t end = body.size();
    while (end > start && (body[end - 1] == '\n' || body[end - 1] == ' ' || body[end - 1] == '\t')) --end;
    return start < end ? body.substr(start, end - start) : PString();
  }

  // The notebook for a folder path, made if missing ("A/B": B inside A).
  RecordId notebookFor(const PString& folder) {
    if (folder.empty()) return options.notebook;
    const auto found = folders.find(folder);
    if (found != folders.end()) return found->second;
    const size_t slash = folder.rfind('/');
    const RecordId parent = notebookFor(slash == PString::npos ? PString() : folder.substr(0, slash));
    const PString name = slash == PString::npos ? folder : folder.substr(slash + 1);
    RecordId id{};
    for (const RecordId& child : sink.store.childNotebooks(parent)) {
      const Notebook* nb = sink.store.notebook(child);
      if (nb != nullptr && nb->name == name) {
        id = child;
        break;
      }
    }
    if (isZeroId(id)) {
      if (sink.store.createNotebook(name, parent, id)) {
        ++sink.counts.notebooks;
      } else {
        id = parent;  // the note still comes in, one level up
      }
    }
    folders[folder] = id;
    return id;
  }

  using FolderMap = std::unordered_map<PString, RecordId, PStringHash, std::equal_to<PString>,
                                       PsramAllocator<std::pair<const PString, RecordId>>>;

  Sink& sink;
  const LocalTime& local;
  ImportOptions options;  // a copy: the caller's may be a temporary
  FolderMap folders;      // PSRAM: one entry per folder of the export
  PString relPath;
  State state = State::Start;
  PString title;
  PString body;
  PVector<PString> tags;
  PString created;
  PString due;
  PString completedTime;
  bool todo = false;
  bool done = false;
  bool inTags = false;
  bool broken = false;  // cut off: too long a line or body
};

}  // namespace

std::unique_ptr<Parser> makeJoplinParser(Sink& sink, const LocalTime& local, const ImportOptions& options) {
  return std::make_unique<JoplinParser>(sink, local, options);
}

}  // namespace pim::ui::import_detail
