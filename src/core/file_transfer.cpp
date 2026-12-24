#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <vector>
#include "dexorgan/core.h"
#include "dexorgan/platform.h"

namespace dex {
namespace {
bool exists_any(const fs::path& p) {  // also true for broken links
    std::error_code ec;
    return fs::exists(fs::symlink_status(p, ec));
}

bool same_content(const fs::path& a, const fs::path& b) {
    if (fs::file_size(a) != fs::file_size(b)) return false;
    std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
    if (!x || !y) return false;
    std::vector<char> p(1 << 18), q(1 << 18);
    while (x && y) {
        x.read(p.data(), p.size());
        y.read(q.data(), q.size());
        if (x.gcount() != y.gcount() || !std::equal(p.begin(), p.begin() + x.gcount(), q.begin()))
            return false;
    }
    return x.eof() && y.eof();
}
}  // namespace

fs::path unique_path(const fs::path& wanted, const std::set<fs::path>& taken) {
    fs::path candidate = wanted;
    for (int n = 1; exists_any(candidate) || taken.contains(candidate); ++n) {
        candidate = wanted.parent_path() / wanted.stem();
        candidate += " (" + std::to_string(n) + ")";
        candidate += wanted.extension();
    }
    return candidate;
}

void copy_verify_delete(const fs::path& from, const fs::path& to) {
    static std::atomic<unsigned> counter{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temp = to.parent_path() /
        (".dexorgan-" + std::to_string(stamp) + "-" + std::to_string(counter++) + ".partial");
    const auto size = fs::file_size(from);
    const auto time = fs::last_write_time(from);
    const auto perms = fs::status(from).permissions();
    try {
        fs::copy_file(from, temp);  // fails if temp exists
        fs::permissions(temp, fs::perms::owner_write, fs::perm_options::add);  // needed to flush
        fs::last_write_time(temp, time);
        platform::flush_to_disk(temp);
        if (!same_content(from, temp)) throw std::runtime_error("Copy verification failed");
        if (fs::file_size(from) != size || fs::last_write_time(from) != time)
            throw std::runtime_error("Source changed while copying");
        if (!platform::rename_no_replace(temp, to)) throw std::runtime_error("Cannot finalize the copy");
    } catch (...) {
        std::error_code ec;
        fs::remove(temp, ec);
        throw;
    }
    std::error_code ec;
    if (!fs::remove(from, ec) || ec) {
        fs::remove(to);  // the original is intact, drop the duplicate
        throw std::runtime_error("Cannot remove the source file");
    }
    fs::permissions(to, perms, ec);  // restore the read-only flag
}

void move_file(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(from, ec))) throw std::runtime_error("Source file not found");
    if (exists_any(to)) throw std::runtime_error("Destination already exists");
    fs::create_directories(to.parent_path());
    if (!platform::rename_no_replace(from, to)) copy_verify_delete(from, to);
}

bool is_within(const fs::path& path, const fs::path& root) {
    const auto p = fs::weakly_canonical(path), r = fs::weakly_canonical(root);
    auto a = p.begin();
    for (const auto& part : r) {
        if (part.empty()) continue;
        if (a == p.end()) return false;
#ifdef _WIN32
        if (_wcsicmp(a->c_str(), part.c_str()) != 0) return false;
#else
        if (*a != part) return false;
#endif
        ++a;
    }
    return true;
}

bool is_allowed_destination(const fs::path& folder) {
    if (!folder.is_absolute()) return false;
    for (const auto& root : platform::protected_roots())
        if (is_within(folder, root)) return false;
    return true;
}
}  // namespace dex
