#pragma once
#include <memory>
#include <optional>
#include "dexorgan/types.h"

struct sqlite3;

namespace dex {
class Database {
public:
    // Creates the schema and, on first run, seeds it from the two JSON files.
    Database(const fs::path& file, const fs::path& config_dir);

    std::vector<Category> categories() const;
    std::optional<Category> category(const std::string& id) const;
    std::string add_category(const std::string& name, const std::string& parent = {});
    void rename_category(const std::string& id, const std::string& name);
    void delete_category(const std::string& id);          // definitions only, never files
    void move_category(const std::string& id, int step);  // among siblings
    void set_destination(const std::string& id, const std::string& folder);
    void set_icon(const std::string& id, const std::string& icon);
    void reset_icon(const std::string& id);

    std::vector<Rule> rules() const;
    std::int64_t save_rule(const Rule&);  // id 0 inserts
    void delete_rule(std::int64_t id);

    std::string setting(const std::string& key, const std::string& fallback = {}) const;
    void set_setting(const std::string& key, const std::string& value);

    std::int64_t new_transaction();
    std::int64_t begin_operation(std::int64_t tx, const fs::path& from, const fs::path& to);
    void finish_operation(std::int64_t id, const std::string& status, const std::string& detail = {});
    std::vector<Operation> operations(int limit = 200) const;
    std::vector<Operation> operations_with_status(const std::string& status) const;
    std::vector<Operation> last_transaction() const;
    std::optional<Operation> operation(std::int64_t id) const;

    void backup(const fs::path& target) const;

private:
    struct Closer { void operator()(sqlite3*) const; };
    std::unique_ptr<sqlite3, Closer> db_;
};

std::string safe_name(const std::string& name);  // throws std::invalid_argument
}  // namespace dex
