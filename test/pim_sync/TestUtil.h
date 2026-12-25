#pragma once

// Helpers shared by the PimSync tests.
#include <array>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "FixtureJson.h"

namespace sync_test {

inline std::vector<uint8_t> unhex(const std::string& text) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i + 1 < text.size(); i += 2)
    out.push_back(static_cast<uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
  return out;
}

template <size_t N>
std::array<uint8_t, N> unhexArray(const std::string& text) {
  std::array<uint8_t, N> out{};
  const std::vector<uint8_t> b = unhex(text);
  for (size_t i = 0; i < N && i < b.size(); ++i) out[i] = b[i];
  return out;
}

inline std::string hex(const uint8_t* data, size_t len) {
  std::string out;
  char b[3];
  for (size_t i = 0; i < len; ++i) {
    std::snprintf(b, sizeof(b), "%02x", data[i]);
    out += b;
  }
  return out;
}

inline std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

inline fixture::Json loadSyncJson(const std::string& name) {
  fixture::Json doc;
  fixture::parseJson(readFile(std::string(PIM_FIXTURES_DIR) + "/sync/" + name), doc);
  return doc;
}

// A copy ID as the fixtures write it: its 8 stored bytes.
inline uint64_t copyOf(const std::string& text) {
  const std::vector<uint8_t> b = unhex(text);
  uint64_t c = 0;
  for (int i = 7; i >= 0; --i) c = c << 8 | b[i];
  return c;
}

}  // namespace sync_test
