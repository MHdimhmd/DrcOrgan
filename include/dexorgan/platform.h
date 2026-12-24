#pragma once
#include "dexorgan/types.h"

// Everything that differs between operating systems.
namespace dex::platform {
fs::path desktop_dir();                 // Known Folders, follows OneDrive redirection
fs::path data_dir();
std::vector<fs::path> protected_roots();
bool is_skipped_by_attributes(const fs::path&);  // hidden, system, reparse, cloud placeholder
bool is_locked(const fs::path&);
// Never overwrites. Returns false when source and target are on different volumes.
bool rename_no_replace(const fs::path& from, const fs::path& to);
void flush_to_disk(const fs::path&);
void set_folder_icon_attributes(const fs::path& folder, const fs::path& ini, const fs::path& icon, bool apply);
bool startup_enabled();
void set_startup(bool);
}  // namespace dex::platform
