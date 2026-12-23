// vCard 2.1, 3 and 4 contacts (spec pim-import "vCard contacts").
#include <cstdio>
#include <cstring>

#include "PimContacts.h"
#include "PimImportParse.h"

namespace pim::ui::import_detail {

namespace {

uint8_t phoneLabel(std::string_view params) {
  if (hasParam(params, "TYPE", "fax")) return static_cast<uint8_t>(PhoneLabel::Fax);
  if (hasParam(params, "TYPE", "pager")) return static_cast<uint8_t>(PhoneLabel::Pager);
  if (hasParam(params, "TYPE", "cell") || hasParam(params, "TYPE", "mobile") || hasParam(params, "TYPE", "iphone")) {
    return static_cast<uint8_t>(PhoneLabel::Mobile);
  }
  if (hasParam(params, "TYPE", "main") || hasParam(params, "TYPE", "main-number")) {
    return static_cast<uint8_t>(PhoneLabel::Main);
  }
  if (hasParam(params, "TYPE", "work")) return static_cast<uint8_t>(PhoneLabel::Work);
  if (hasParam(params, "TYPE", "home")) return static_cast<uint8_t>(PhoneLabel::Home);
  return static_cast<uint8_t>(PhoneLabel::Other);
}

uint8_t emailLabel(std::string_view params) {
  if (hasParam(params, "TYPE", "work")) return static_cast<uint8_t>(EmailLabel::Work);
  if (hasParam(params, "TYPE", "home")) return static_cast<uint8_t>(EmailLabel::Home);
  return static_cast<uint8_t>(EmailLabel::Other);
}

// Apple's X-ABLabel ("_$!<Mobile>!$_", or a name the user typed) as a
// label; false for a name with no matching label.
bool appleLabel(std::string_view text, const bool phone, uint8_t& out) {
  if (text.size() > 8 && text.substr(0, 4) == "_$!<" && text.substr(text.size() - 4) == ">!$_") {
    text = text.substr(4, text.size() - 8);
  }
  struct Name {
    const char* name;
    uint8_t phone;
    uint8_t email;
  };
  static constexpr uint8_t kNone = 0xFF;
  static constexpr Name kNames[] = {
      {"Mobile", static_cast<uint8_t>(PhoneLabel::Mobile), kNone},
      {"iPhone", static_cast<uint8_t>(PhoneLabel::Mobile), kNone},
      {"Main", static_cast<uint8_t>(PhoneLabel::Main), kNone},
      {"HomeFAX", static_cast<uint8_t>(PhoneLabel::Fax), kNone},
      {"WorkFAX", static_cast<uint8_t>(PhoneLabel::Fax), kNone},
      {"OtherFAX", static_cast<uint8_t>(PhoneLabel::Fax), kNone},
      {"Pager", static_cast<uint8_t>(PhoneLabel::Pager), kNone},
      {"Work", static_cast<uint8_t>(PhoneLabel::Work), static_cast<uint8_t>(EmailLabel::Work)},
      {"Home", static_cast<uint8_t>(PhoneLabel::Home), static_cast<uint8_t>(EmailLabel::Home)},
      {"Other", static_cast<uint8_t>(PhoneLabel::Other), static_cast<uint8_t>(EmailLabel::Other)},
  };
  for (const Name& n : kNames) {
    if (!sameName(text, n.name)) continue;
    const uint8_t label = phone ? n.phone : n.email;
    if (label == kNone) return false;
    out = label;
    return true;
  }
  return false;
}

// "19800115", "1980-01-15", "--0115", "--01-15", with any time after it.
// A date without a year is stored with year 0000.
bool contactDate(std::string_view text, uint32_t& out) {
  if (text.size() >= 6 && text[0] == '-' && text[1] == '-') {
    std::string_view md = text.substr(2);
    uint32_t m = 0, d = 0;
    auto two = [](std::string_view s, size_t at, uint32_t& v) {
      if (at + 2 > s.size() || s[at] < '0' || s[at] > '9' || s[at + 1] < '0' || s[at + 1] > '9') return false;
      v = static_cast<uint32_t>((s[at] - '0') * 10 + (s[at + 1] - '0'));
      return true;
    };
    if (!two(md, 0, m)) return false;
    const size_t dayAt = md.size() > 2 && md[2] == '-' ? 3 : 2;
    if (!two(md, dayAt, d)) return false;
    out = m * 100 + d;
    return isValidDate(out, true);
  }
  DateValue value;
  if (!parseDateValue(text, value)) return false;
  out = value.date;
  return true;
}

// A body label for a field: "NICKNAME" as "Nickname", "X-GOOGLE-TALK" as
// "Google talk"; short names stay as they are ("URL", "X-AIM" as "AIM").
PString fieldLabel(std::string_view name) {
  static constexpr struct {
    const char* name;
    const char* label;
  } kLabels[] = {{"X-ABDATE", "Date"}, {"X-ABRELATEDNAMES", "Related"}};
  for (const auto& l : kLabels) {
    if (sameName(name, l.name)) return PString(l.label);
  }
  if (name.size() > 2 && (name[0] == 'X' || name[0] == 'x') && name[1] == '-') name.remove_prefix(2);
  PString out(name.data(), name.size());
  if (out.size() <= 3) return out;
  for (size_t i = 1; i < out.size(); ++i) {
    if (out[i] >= 'A' && out[i] <= 'Z') out[i] = static_cast<char>(out[i] - 'A' + 'a');
    if (out[i] == '-' || out[i] == '_') out[i] = ' ';
  }
  return out;
}

// Pictures, sounds and keys: never imported, and often longer than a line.
bool binary(std::string_view name) {
  return sameName(name, "PHOTO") || sameName(name, "LOGO") || sameName(name, "SOUND") || sameName(name, "KEY") ||
         sameName(name, "X-MS-CARDPICTURE");
}

// What a vCard says that is never shown: format details and other
// programs' internal IDs.
bool ignored(std::string_view name) {
  static constexpr const char* kIgnored[] = {
      "VERSION", "PRODID",  "REV",         "KIND",    "SOURCE",     "LABEL",   "CLIENTPIDMAP",
      "NAME",    "PROFILE", "SORT-STRING", "X-ABUID", "X-ABSHOWAS", "X-ABADR", "X-MS-OL-DEFAULT-POSTAL-ADDRESS"};
  for (const char* n : kIgnored) {
    if (sameName(name, n)) return true;
  }
  return binary(name);
}

bool isAnniversary(std::string_view name) {
  return sameName(name, "ANNIVERSARY") || sameName(name, "X-ANNIVERSARY") || sameName(name, "X-MS-ANNIVERSARY") ||
         sameName(name, "X-EVOLUTION-ANNIVERSARY");
}

std::string_view stripScheme(std::string_view value, const char* scheme) {
  const size_t n = std::strlen(scheme);
  if (value.size() > n && sameName(value.substr(0, n), scheme)) return value.substr(n);
  return value;
}

PString joinParts(const PVector<PString>& parts, const char* sep) {
  PString out;
  for (const PString& p : parts) {
    if (p.empty()) continue;
    if (!out.empty()) out += sep;
    out += p;
  }
  return out;
}

class VCardParser final : public Parser {
 public:
  VCardParser(Sink& sink, const ImportOptions& options) : sink(sink), options(options) {}

  void beginFile(const char* path) override {
    filePath = path;
    const char* slash = std::strrchr(path, '/');
    fileName = slash ? slash + 1 : path;
    inCard = false;
    unfolder.reset();
    keys.reset();
  }

  void line(std::string_view text, const bool truncated) override {
    unfolder.push(text, truncated, [this](std::string_view whole, bool cut) { contentLine(whole, cut); });
  }

  void endFile() override {
    unfolder.flush([this](std::string_view whole, bool cut) { contentLine(whole, cut); });
    if (inCard) {
      // Cut off without END:VCARD.
      inCard = false;
      sink.skip();
    }
  }

 private:
  struct Grouped {
    PString group;
    bool phone;
    size_t index;
  };

  void start() {
    card = Item{};
    card.roles = kRoleContact;
    tags.clear();
    note.clear();
    extra.clear();
    fn.clear();
    uid.clear();
    groups.clear();
    haveAddress = false;
    broken = false;
    inCard = true;
  }

  void contentLine(std::string_view whole, const bool truncated) {
    ContentLine cl;
    if (!splitContentLine(whole, cl)) {
      if (truncated && inCard) broken = true;
      return;
    }
    if (sameName(cl.name, "BEGIN") && sameName(cl.value, "VCARD")) {
      if (inCard) finish();  // no END:VCARD before it
      start();
      return;
    }
    if (!inCard) return;
    if (sameName(cl.name, "END") && sameName(cl.value, "VCARD")) {
      finish();
      return;
    }
    if (truncated) {
      // A cut picture doesn't matter; cut text would be wrong.
      if (!binary(cl.name)) broken = true;
      return;
    }
    std::string_view value = cl.value;
    if (hasParam(cl.params, "ENCODING", "QUOTED-PRINTABLE")) {
      decodeQuotedPrintable(value, decoded);
      value = decoded;
    }
    property(cl, value);
  }

  void property(const ContentLine& cl, std::string_view value) {
    const std::string_view name = cl.name;
    const std::string_view params = cl.params;
    PString text;
    if (sameName(name, "UID")) {
      unescapeText(value, uid);
    } else if (sameName(name, "N")) {
      card.lastName = valuePart(value, 0);
      card.firstName = valuePart(value, 1);
      const PString middle = valuePart(value, 2);
      if (!middle.empty()) {
        if (!card.firstName.empty()) card.firstName.push_back(' ');
        card.firstName += middle;
      }
      const PString prefix = valuePart(value, 3);
      const PString suffix = valuePart(value, 4);
      if (!prefix.empty()) appendBodyLine(extra, "Prefix", prefix);
      if (!suffix.empty()) appendBodyLine(extra, "Suffix", suffix);
    } else if (sameName(name, "FN")) {
      unescapeText(value, fn);
    } else if (sameName(name, "ORG")) {
      PVector<PString> parts = valueParts(value, ';');
      if (parts.empty()) return;
      if (card.company.empty()) {
        card.company = parts[0];
        parts.erase(parts.begin());
        const PString rest = joinParts(parts, ", ");
        if (!rest.empty()) appendBodyLine(extra, "Department", rest);
      } else {
        appendBodyLine(extra, "Company", joinParts(parts, ", "));
      }
    } else if (sameName(name, "TITLE")) {
      unescapeText(value, text);
      if (card.jobTitle.empty()) {
        card.jobTitle = std::move(text);
      } else if (!text.empty()) {
        appendBodyLine(extra, "Title", text);
      }
    } else if (sameName(name, "TEL")) {
      unescapeText(stripScheme(value, "tel:"), text);
      if (text.empty()) return;
      card.phones.push_back(LabelledText{phoneLabel(params), std::move(text)});
      if (!cl.group.empty()) groups.push_back(Grouped{PString(cl.group), true, card.phones.size() - 1});
    } else if (sameName(name, "EMAIL")) {
      unescapeText(stripScheme(value, "mailto:"), text);
      if (text.empty()) return;
      card.emails.push_back(LabelledText{emailLabel(params), std::move(text)});
      if (!cl.group.empty()) groups.push_back(Grouped{PString(cl.group), false, card.emails.size() - 1});
    } else if (sameName(name, "X-ABLABEL")) {
      unescapeText(value, text);
      for (const Grouped& g : groups) {
        if (g.group != cl.group) continue;
        uint8_t label = 0;
        if (appleLabel(text, g.phone, label)) (g.phone ? card.phones : card.emails)[g.index].label = label;
      }
    } else if (sameName(name, "ADR")) {
      address(value);
    } else if (sameName(name, "BDAY") || isAnniversary(name)) {
      uint32_t date = 0;
      unescapeText(value, text);
      std::optional<uint32_t>& field = sameName(name, "BDAY") ? card.birthday : card.anniversary;
      if (!field && contactDate(text, date)) {
        field = date;
      } else if (!text.empty()) {
        appendBodyLine(extra, sameName(name, "BDAY") ? "Birthday" : "Anniversary", text);
      }
    } else if (sameName(name, "NOTE")) {
      unescapeText(value, text);
      if (!note.empty() && !text.empty()) note += "\n\n";
      note += text;
    } else if (sameName(name, "CATEGORIES")) {
      for (PString& tag : valueParts(value, ',')) {
        if (!tag.empty()) tags.push_back(std::move(tag));
      }
    } else if (!ignored(name)) {
      // A field CrossPDA has no place for goes in the body (spec).
      unescapeText(value, text);
      for (char& c : text) {
        if (c == ';') c = ' ';
      }
      if (!text.empty()) appendBodyLine(extra, fieldLabel(name), text);
    }
  }

  // RFC 6350: PO box; extended; street; city; region; postcode; country.
  void address(std::string_view value) {
    PVector<PString> parts = valueParts(value, ';');
    parts.resize(7);
    for (PString& p : parts) {
      for (char& c : p) {
        if (c == '\n') c = ',';
      }
    }
    if (haveAddress) {
      appendBodyLine(extra, "Address", joinParts(parts, ", "));
      return;
    }
    haveAddress = true;
    PVector<PString> streetParts;
    streetParts.push_back(parts[2]);
    streetParts.push_back(parts[1]);
    streetParts.push_back(parts[0]);
    card.street = joinParts(streetParts, ", ");
    card.city = parts[3];
    card.region = parts[4];
    card.postcode = parts[5];
    card.country = parts[6];
  }

  void finish() {
    inCard = false;
    if (broken) {
      sink.skip();
      return;
    }
    if (card.firstName.empty() && card.lastName.empty() && !fn.empty()) {
      // No N: the last word of the formatted name is the last name.
      const size_t space = fn.rfind(' ');
      if (space == PString::npos) {
        card.firstName = fn;
      } else {
        card.firstName = fn.substr(0, space);
        card.lastName = fn.substr(space + 1);
      }
    }
    if (!contactTitle(card, card.title)) {
      if (!card.emails.empty()) {
        card.title = card.emails[0].text;
      } else if (!card.phones.empty()) {
        card.title = card.phones[0].text;
      } else {
        sink.skip();
        return;
      }
    }
    card.body = note;
    if (!extra.empty()) {
      if (!card.body.empty()) card.body += "\n\n";
      card.body += extra;
    }
    card.notebook = options.notebook;
    card.sourceKind = static_cast<uint8_t>(SourceKind::Import);
    card.sourceFrom = fileName.c_str();
    card.sourceReference = uid.empty() ? keys.key(filePath, card.title) : uid;
    sink.save(card, tags);
  }

  Sink& sink;
  ImportOptions options;  // a copy: the caller's may be a temporary
  Unfolder unfolder;
  NameKeys keys;
  PString filePath;
  PString fileName;
  bool inCard = false;
  bool haveAddress = false;
  bool broken = false;  // a needed line was cut off
  Item card;
  PVector<PString> tags;
  PVector<Grouped> groups;
  PString note;
  PString extra;
  PString fn;
  PString uid;
  PString decoded;
};

}  // namespace

std::unique_ptr<Parser> makeVCardParser(Sink& sink, const ImportOptions& options) {
  return std::make_unique<VCardParser>(sink, options);
}

}  // namespace pim::ui::import_detail
