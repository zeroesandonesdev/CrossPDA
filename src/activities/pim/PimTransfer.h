#pragma once

#if CROSSPDA_PIM

#include <PimExport.h>
#include <PimIds.h>

#include <cstddef>
#include <string>

class GfxRenderer;

// Import and export runs (specs pim-import, pim-export; designs D17, D23).
// Each runs at once on the loop task, which owns the store, behind a
// progress popup that stays in front: input waits and the render task
// can't draw until it is done, so nothing else changes the store meanwhile.
namespace pim_transfer {

// Imports `path`: a .vcf or .ics file, or a folder holding a Joplin
// "Markdown + Front Matter" export. Writes the summary for the user.
void runImport(const GfxRenderer& renderer, const std::string& path, char* summary, size_t size);

enum class ExportScope : uint8_t { Note, Notebook, All };

// Exports into a new folder under /CrossPDA/export named by the local time;
// `id` is the note or notebook. Writes the report for the user.
void runExport(const GfxRenderer& renderer, ExportScope scope, const pim::RecordId& id, pim::ui::ExportFormat format,
               char* report, size_t size);

// The format choices, in ExportFormat order; file extensions, not translated.
constexpr const char* kFormatLabels[] = {".md", ".txt"};
constexpr int kFormatCount = 2;

}  // namespace pim_transfer

#endif  // CROSSPDA_PIM
