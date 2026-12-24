#include <algorithm>
#include <chrono>
#include <sstream>
#include "dexorgan/core.h"

namespace dex {
namespace {
std::string lower(std::string s) {  // ASCII only, other UTF-8 bytes are kept
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32;
    return s;
}
bool letter(char c) { return c >= 'a' && c <= 'z'; }

// Whole word for ASCII keywords ("note" must not hit "keynote"), substring otherwise.
bool keyword_hit(const std::string& stem, const std::string& key) {
    const bool ascii = std::all_of(key.begin(), key.end(), [](unsigned char c) { return c < 128; });
    for (auto at = stem.find(key); at != std::string::npos; at = stem.find(key, at + 1)) {
        const auto end = at + key.size();
        if (!ascii || ((at == 0 || !letter(stem[at - 1])) && (end == stem.size() || !letter(stem[end]))))
            return true;
    }
    return false;
}
}  // namespace

bool matches(const Rule& r, const FileEntry& f, fs::file_time_type now) {
    if (r.extensions.empty() && r.keywords.empty() && !r.min_size && !r.max_size &&
        !r.older_than_days && !r.newer_than_days)
        return false;  // a rule without conditions never matches
    if (!r.extensions.empty()) {
        const auto ext = lower(to_utf8(f.path.extension()));
        std::istringstream in(lower(r.extensions));
        bool found = false;
        for (std::string e; in >> e;) found = found || e == ext;
        if (!found) return false;
    }
    if (!r.keywords.empty()) {
        const auto stem = lower(to_utf8(f.path.stem()));
        std::istringstream in(lower(r.keywords));
        bool found = false;
        for (std::string k; std::getline(in, k, ',');) {
            const auto a = k.find_first_not_of(' ');
            if (a == std::string::npos) continue;
            k = k.substr(a, k.find_last_not_of(' ') - a + 1);
            found = found || keyword_hit(stem, k);
        }
        if (!found) return false;
    }
    if (r.min_size && f.size < r.min_size) return false;
    if (r.max_size && f.size > r.max_size) return false;
    const auto days = std::chrono::duration_cast<std::chrono::hours>(now - f.modified).count() / 24.0;
    if (r.older_than_days && days < r.older_than_days) return false;
    if (r.newer_than_days && days > r.newer_than_days) return false;
    return true;
}

std::optional<std::string> classify(const std::vector<Rule>& rules, const FileEntry& file) {
    const auto now = fs::file_time_type::clock::now();
    const Rule* best = nullptr;
    for (const auto& r : rules) {
        if (!r.enabled || !matches(r, file, now)) continue;
        if (!best || r.tier < best->tier || (r.tier == best->tier && r.priority < best->priority)) best = &r;
    }
    if (!best) return std::nullopt;
    return best->category;
}
}  // namespace dex
