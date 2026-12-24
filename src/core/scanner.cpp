#include <set>
#include "dexorgan/core.h"
#include "dexorgan/platform.h"

namespace dex {
std::vector<FileEntry> scan(const fs::path& desktop, std::stop_token stop) {
    static const std::set<std::string> skip_ext{".sys", ".dll", ".drv", ".tmp", ".part", ".crdownload"};
    std::vector<FileEntry> found;
    std::error_code ec;
    fs::directory_iterator it(desktop, ec), end;
    if (ec) throw fs::filesystem_error("Cannot read the desktop folder", desktop, ec);
    for (; it != end && !stop.stop_requested(); it.increment(ec)) {
        if (ec) break;
        const auto& path = it->path();
        std::string name = to_utf8(path.filename()), ext = to_utf8(path.extension());
        for (char& c : name) if (c >= 'A' && c <= 'Z') c += 32;
        for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 32;
        if (name.starts_with('.') || name.starts_with("~$") || name == "desktop.ini" ||
            name == "thumbs.db" || skip_ext.contains(ext))
            continue;
        std::error_code e;
        if (!fs::is_regular_file(it->symlink_status(e)) || e) continue;  // skips folders and links
        if (platform::is_skipped_by_attributes(path)) continue;
        FileEntry entry{path, fs::file_size(path, e), {}};
        if (e) continue;
        entry.modified = fs::last_write_time(path, e);
        if (!e) found.push_back(std::move(entry));
    }
    return found;
}
}  // namespace dex
