#pragma once

// The zones of src/util/Timezones.cpp, read from the source: the table file
// itself needs the firmware's settings. PIM_TIMEZONES_SOURCE is set in
// CMakeLists.txt.
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace timezone_table {

struct Entry {
  std::string name;
  std::string tz;
  int quarterHours;
};

// In table order; empty if the file can't be read.
inline std::vector<Entry> entries() {
  std::ifstream file(PIM_TIMEZONES_SOURCE);
  std::stringstream text;
  text << file.rdbuf();
  const std::string source = text.str();
  const std::regex entry(R"re(\{"([^"]+)",\s*"([^"]+)",\s*(-?\d+)\})re");
  std::vector<Entry> found;
  for (auto it = std::sregex_iterator(source.begin(), source.end(), entry); it != std::sregex_iterator(); ++it) {
    found.push_back({(*it)[1], (*it)[2], std::stoi((*it)[3])});
  }
  return found;
}

}  // namespace timezone_table
