#pragma once

// Feeds files on the card to an Importer (spec pim-import, design D17): one
// vCard or iCalendar file, or every note of a Joplin export folder. Reads
// stream through the caller's buffer, so no file is loaded whole.
#include <PimFileSystem.h>

#include <cstddef>
#include <cstdint>
#include <functional>

#include "PimImport.h"

namespace pim::ui {

// Called after each piece of a file is fed; may draw progress.
using ImportProgress = std::function<void()>;

// Imports one file (`path` absolute). False if it can't be read; what was
// read before a failure is imported.
bool importFile(Importer& importer, FileSystem& fs, const char* path, uint8_t* buf, size_t bufLen,
                const ImportProgress& progress = nullptr);

// Imports every .md file below `folder` (absolute, no trailing slash), each
// named by its path from `folder`. Hidden entries and the export's
// `_resources` folder are skipped. False if a folder or file can't be read;
// the rest is still imported. `files` counts the notes fed.
bool importJoplinFolder(Importer& importer, FileSystem& fs, const char* folder, uint8_t* buf, size_t bufLen,
                        uint32_t& files, const ImportProgress& progress = nullptr);

}  // namespace pim::ui
