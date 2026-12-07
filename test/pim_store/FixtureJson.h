// A small JSON reader for the shared fixtures in test/pim_fixtures/ (test
// code only). Numbers are whole numbers; strings are UTF-8.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fixture {

struct Json {
  enum class Kind { Null, Bool, Number, String, Array, Object } kind = Kind::Null;
  bool boolean = false;
  int64_t number = 0;
  std::string text;
  std::vector<Json> items;
  std::map<std::string, Json> fields;

  bool has(const std::string& key) const { return fields.count(key) != 0; }
  const Json& operator[](const std::string& key) const { return fields.at(key); }
};

// Parses `text`; returns false on a syntax error.
inline bool parseJson(const std::string& text, Json& out);

namespace detail {

struct Reader {
  const std::string& s;
  size_t i = 0;

  void space() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
  }
  bool take(char c) {
    space();
    if (i < s.size() && s[i] == c) {
      ++i;
      return true;
    }
    return false;
  }
  bool word(const char* w) {
    const std::string ws(w);
    if (s.compare(i, ws.size(), ws) != 0) return false;
    i += ws.size();
    return true;
  }
  static void utf8(uint32_t c, std::string& out) {
    if (c < 0x80) {
      out += static_cast<char>(c);
    } else if (c < 0x800) {
      out += static_cast<char>(0xC0 | c >> 6);
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
      out += static_cast<char>(0xE0 | c >> 12);
      out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    }
  }
  bool string(std::string& out) {
    if (!take('"')) return false;
    while (i < s.size() && s[i] != '"') {
      char c = s[i++];
      if (c != '\\') {
        out += c;
        continue;
      }
      if (i >= s.size()) return false;
      c = s[i++];
      switch (c) {
        case 'n':
          out += '\n';
          break;
        case 't':
          out += '\t';
          break;
        case 'r':
          out += '\r';
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'u': {
          if (i + 4 > s.size()) return false;
          utf8(static_cast<uint32_t>(std::stoul(s.substr(i, 4), nullptr, 16)), out);
          i += 4;
          break;
        }
        default:
          out += c;
      }
    }
    return take('"');
  }
  bool value(Json& v) {
    space();
    if (i >= s.size()) return false;
    const char c = s[i];
    if (c == '{') {
      ++i;
      v.kind = Json::Kind::Object;
      if (take('}')) return true;
      do {
        std::string key;
        if (!string(key) || !take(':') || !value(v.fields[key])) return false;
      } while (take(','));
      return take('}');
    }
    if (c == '[') {
      ++i;
      v.kind = Json::Kind::Array;
      if (take(']')) return true;
      do {
        v.items.emplace_back();
        if (!value(v.items.back())) return false;
      } while (take(','));
      return take(']');
    }
    if (c == '"') {
      v.kind = Json::Kind::String;
      return string(v.text);
    }
    if (word("true") || word("false")) {
      v.kind = Json::Kind::Bool;
      v.boolean = s[i - 1] == 'e' && s[i - 2] == 'u';
      return true;
    }
    if (word("null")) return true;
    size_t used = 0;
    v.kind = Json::Kind::Number;
    v.number = std::stoll(s.substr(i, 24), &used);
    i += used;
    return used > 0;
  }
};

}  // namespace detail

inline bool parseJson(const std::string& text, Json& out) {
  detail::Reader r{text};
  out = Json{};
  if (!r.value(out)) return false;
  r.space();
  return r.i == text.size();
}

}  // namespace fixture
