// Used only to build and test the core on non-Windows machines.
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include "dexorgan/platform.h"

namespace dex::platform {
fs::path desktop_dir() { return fs::path(std::getenv("HOME") ? std::getenv("HOME") : ".") / "Desktop"; }
fs::path data_dir() { return desktop_dir().parent_path() / ".dexorgan"; }
std::vector<fs::path> protected_roots() { return {"/usr", "/etc", "/bin"}; }
bool is_skipped_by_attributes(const fs::path&) { return false; }
bool is_locked(const fs::path& p) { return ::access(p.c_str(), R_OK) != 0; }
bool rename_no_replace(const fs::path& from, const fs::path& to) {
    if (::link(from.c_str(), to.c_str()) != 0) {  // unlike rename, link never replaces
        if (errno == EXDEV) return false;
        throw fs::filesystem_error("move", from, to, std::error_code(errno, std::generic_category()));
    }
    fs::remove(from);
    return true;
}
void flush_to_disk(const fs::path& p) {
    const int fd = ::open(p.c_str(), O_RDONLY);
    const bool ok = fd >= 0 && ::fsync(fd) == 0;
    if (fd >= 0) ::close(fd);
    if (!ok) throw std::runtime_error("Flush failed");
}
void set_folder_icon_attributes(const fs::path&, const fs::path&, const fs::path&, bool) {}
bool startup_enabled() { return false; }
void set_startup(bool) {}
}  // namespace dex::platform
