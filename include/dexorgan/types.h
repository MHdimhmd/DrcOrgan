#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace dex {
namespace fs = std::filesystem;

inline std::string to_utf8(const fs::path& p) {
    const auto s = p.u8string();
    return {reinterpret_cast<const char*>(s.data()), s.size()};
}
inline fs::path from_utf8(std::string_view s) {
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

struct Category { std::string id, parent, name, icon, destination; int position = 0; };

enum class Tier { User = 0, Name = 1, Extension = 2, Metadata = 3 };

struct Rule {
    std::int64_t id = 0;
    Tier tier = Tier::User;
    std::string category;
    bool enabled = true;
    int priority = 0;                 // lower runs first inside a tier
    std::string extensions;           // space separated: ".pdf .docx"
    std::string keywords;             // comma separated
    std::uintmax_t min_size = 0, max_size = 0;
    int older_than_days = 0, newer_than_days = 0;
};

struct FileEntry { fs::path path; std::uintmax_t size = 0; fs::file_time_type modified{}; };

enum class PlanStatus { Unknown, Ready, Renamed, InvalidDestination, Moved, Skipped, Failed };

struct PlanItem {
    FileEntry entry;
    std::string category;
    fs::path destination;
    bool selected = false;
    PlanStatus status = PlanStatus::Unknown;
    std::string detail;
};

struct Operation {
    std::int64_t id = 0, transaction = 0;
    fs::path source, destination;
    std::string timestamp, status, detail;
};
}  // namespace dex
