#pragma once
#include <functional>
#include <optional>
#include <set>
#include <stop_token>
#include "dexorgan/database.h"

namespace dex {
// rule_engine
bool matches(const Rule&, const FileEntry&, fs::file_time_type now);
std::optional<std::string> classify(const std::vector<Rule>&, const FileEntry&);
// scanner: top level files only
std::vector<FileEntry> scan(const fs::path& desktop, std::stop_token = {});
// file_transfer
fs::path unique_path(const fs::path&, const std::set<fs::path>& taken = {});
void copy_verify_delete(const fs::path& from, const fs::path& to);
void move_file(const fs::path& from, const fs::path& to);
// validator
bool is_within(const fs::path& path, const fs::path& root);
bool is_allowed_destination(const fs::path& folder);

using Progress = std::function<void(std::size_t done, std::size_t total)>;
struct Result { std::size_t moved = 0; std::vector<std::string> errors; };

class Organizer {
public:
    Organizer(Database& db, fs::path desktop) : db_(db), desktop_(std::move(desktop)) {}
    const fs::path& desktop() const { return desktop_; }
    fs::path root() const;
    fs::path folder_for(const std::string& category) const;
    std::vector<PlanItem> plan(std::stop_token = {}) const;  // read only
    void set_category(PlanItem&, const std::string& id, std::set<fs::path>& taken) const;
    void set_destination(PlanItem&, const fs::path& folder, std::set<fs::path>& taken) const;
    Result execute(std::vector<PlanItem>&, std::stop_token = {}, const Progress& = {});
    fs::path undo(std::int64_t operation);
    Result undo_last();
    std::vector<std::string> recover();
private:
    Database& db_;
    fs::path desktop_;
};

// icon_manager
std::string import_icon(const fs::path& source, const fs::path& custom_dir);
std::string pack_ico(const std::vector<std::string>& pngs);
void apply_folder_icon(const fs::path& folder, const std::string& ico);
void remove_folder_icon(const fs::path& folder);
}  // namespace dex
