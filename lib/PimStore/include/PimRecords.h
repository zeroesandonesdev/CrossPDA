#pragma once

#include <cstdint>

#include "PimEntry.h"
#include "PimItem.h"

namespace pim {

// docs/pim-record-format.md, "0x11 Notebook".
struct Notebook {
  RecordId id{};
  PString name;
  RecordId parent{};  // all zeros = top level
  int64_t position = 0;
  PVector<RawField> unknown;
};

// docs/pim-record-format.md, "0x12 Tag".
struct Tag {
  RecordId id{};
  PString name;
  PVector<RawField> unknown;
};

enum class LinkType : uint8_t {
  Attached = 1,
  SubtaskOf = 2,
  OccurrenceOf = 3,
  HasTag = 4,
  InProject = 5,     // from a member to its project (pim-projects D3)
  AttachmentOf = 6,  // from a file item to its note (D6)
};

// docs/pim-record-format.md, "0x13 Link".
struct Link {
  RecordId id{};
  RecordId from{};
  RecordId to{};
  uint8_t type = 0;  // LinkType; unknown types are kept but not shown
  int64_t position = 0;
  uint32_t originalDate = 0;  // 0 = absent
  PVector<RawField> unknown;
};

bool encodeNotebook(const Notebook& notebook, Entry& out);
bool encodeTag(const Tag& tag, Entry& out);
bool encodeLink(const Link& link, Entry& out);
// Each reads a checked entry and returns the number of known fields with a
// wrong-sized value (dropped).
uint32_t decodeNotebook(const uint8_t* entry, const EntryHeader& header, Notebook& out);
uint32_t decodeTag(const uint8_t* entry, const EntryHeader& header, Tag& out);
uint32_t decodeLink(const uint8_t* entry, const EntryHeader& header, Link& out);

// Compares names ignoring ASCII case; other characters must match exactly.
bool sameNameIgnoringCase(const PString& a, const PString& b);

bool isZeroId(const RecordId& id);

}  // namespace pim
