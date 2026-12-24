#include <fstream>
#include <sqlite3.h>
#include <sstream>
#include <stdexcept>
#include "dexorgan/database.h"

namespace dex {
namespace {
// RAII prepared statement
class Query {
public:
    Query(sqlite3* db, const char* sql) : db_(db) {
        if (sqlite3_prepare_v2(db, sql, -1, &s_, nullptr) != SQLITE_OK) fail();
    }
    ~Query() { sqlite3_finalize(s_); }
    Query(const Query&) = delete;
    Query& operator=(const Query&) = delete;
    Query& bind(const std::string& v) {
        if (sqlite3_bind_text(s_, ++n_, v.data(), static_cast<int>(v.size()), SQLITE_TRANSIENT) != SQLITE_OK) fail();
        return *this;
    }
    Query& bind(std::int64_t v) {
        if (sqlite3_bind_int64(s_, ++n_, v) != SQLITE_OK) fail();
        return *this;
    }
    bool step() {
        const int rc = sqlite3_step(s_);
        if (rc == SQLITE_ROW) return true;
        if (rc != SQLITE_DONE) fail();
        return false;
    }
    std::string text(int i) const {
        const auto* p = sqlite3_column_text(s_, i);
        return p ? std::string(reinterpret_cast<const char*>(p), sqlite3_column_bytes(s_, i)) : std::string();
    }
    std::int64_t num(int i) const { return sqlite3_column_int64(s_, i); }
private:
    [[noreturn]] void fail() const { throw std::runtime_error(std::string("Database: ") + sqlite3_errmsg(db_)); }
    sqlite3* db_;
    sqlite3_stmt* s_ = nullptr;
    int n_ = 0;
};

void exec(sqlite3* db, const char* sql) {
    char* message = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &message) != SQLITE_OK) {
        const std::string text = message ? message : "unknown error";
        sqlite3_free(message);
        throw std::runtime_error("Database: " + text);
    }
}

std::string read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error("Missing configuration file: " + to_utf8(p));
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

constexpr const char* kSchema = R"sql(
CREATE TABLE categories(id TEXT PRIMARY KEY, parent TEXT REFERENCES categories(id) ON DELETE CASCADE,
  name TEXT NOT NULL, position INTEGER NOT NULL, destination TEXT NOT NULL DEFAULT '', default_icon TEXT NOT NULL);
CREATE TABLE icon_assignments(category_id TEXT PRIMARY KEY REFERENCES categories(id) ON DELETE CASCADE,
  icon TEXT NOT NULL, source TEXT NOT NULL);
CREATE TABLE rules(id INTEGER PRIMARY KEY, tier INTEGER NOT NULL,
  category TEXT NOT NULL REFERENCES categories(id) ON DELETE CASCADE, enabled INTEGER NOT NULL,
  priority INTEGER NOT NULL, extensions TEXT NOT NULL, keywords TEXT NOT NULL,
  min_size INTEGER NOT NULL, max_size INTEGER NOT NULL, older INTEGER NOT NULL, newer INTEGER NOT NULL);
CREATE TABLE settings(key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE transactions(id INTEGER PRIMARY KEY, created TEXT NOT NULL);
CREATE TABLE file_operations(id INTEGER PRIMARY KEY, tx INTEGER NOT NULL REFERENCES transactions(id),
  source TEXT NOT NULL, destination TEXT NOT NULL, created TEXT NOT NULL, status TEXT NOT NULL,
  detail TEXT NOT NULL DEFAULT '');
CREATE INDEX ix_ops_status ON file_operations(status, tx);
)sql";

std::vector<Operation> read_ops(Query& q) {
    std::vector<Operation> out;
    while (q.step())
        out.push_back({q.num(0), q.num(1), from_utf8(q.text(2)), from_utf8(q.text(3)), q.text(4), q.text(5), q.text(6)});
    return out;
}
#define OPS "SELECT id,tx,source,destination,created,status,detail FROM file_operations "
#define CATS "SELECT c.id,IFNULL(c.parent,''),c.name,IFNULL(i.icon,c.default_icon),c.destination,c.position " \
             "FROM categories c LEFT JOIN icon_assignments i ON i.category_id=c.id "
}  // namespace

void Database::Closer::operator()(sqlite3* db) const { sqlite3_close(db); }

std::string safe_name(const std::string& raw) {
    const auto a = raw.find_first_not_of(' '), b = raw.find_last_not_of(' ');
    const auto name = a == std::string::npos ? std::string() : raw.substr(a, b - a + 1);
    bool bad = name.empty() || name.back() == '.';
    for (unsigned char c : name) bad = bad || c < 32 || std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos;
    std::string stem = name.substr(0, name.find('.'));
    for (char& c : stem) if (c >= 'a' && c <= 'z') c -= 32;
    bad = bad || stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
          (stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3] >= '1' && stem[3] <= '9');
    if (bad) throw std::invalid_argument("Invalid folder name");
    return name;
}

Database::Database(const fs::path& file, const fs::path& config) {
    sqlite3* raw = nullptr;
    const int rc = sqlite3_open_v2(to_utf8(file).c_str(), &raw,
                                   SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
    db_.reset(raw);
    if (rc != SQLITE_OK) throw std::runtime_error("Cannot open the database");
    sqlite3_busy_timeout(raw, 5000);
    exec(raw, "PRAGMA foreign_keys=ON; PRAGMA synchronous=FULL;");
    Query version(raw, "PRAGMA user_version");
    version.step();
    if (version.num(0) > 1) throw std::runtime_error("Database was created by a newer version");
    if (version.num(0) == 1) return;
    const auto categories = read_file(config / "default_categories.json");
    const auto rules = read_file(config / "default_rules.json");
    exec(raw, "BEGIN IMMEDIATE");
    try {
        exec(raw, kSchema);
        // Parsed by SQLite's built-in JSON support, so no JSON library is needed.
        Query(raw, "INSERT INTO categories(id,parent,name,position,default_icon) SELECT "
                   "value->>'id', NULLIF(value->>'parent',''), value->>'name', key, value->>'icon' "
                   "FROM json_each(?)").bind(categories).step();
        Query(raw, "INSERT INTO rules(tier,category,enabled,priority,extensions,keywords,min_size,max_size,older,newer) "
                   "SELECT value->>'tier', value->>'category', 1, key, IFNULL(value->>'extensions',''), "
                   "IFNULL(value->>'keywords',''), 0,0,0,0 FROM json_each(?)").bind(rules).step();
        exec(raw, "INSERT INTO icon_assignments VALUES('media','image','built-in'); PRAGMA user_version=1; COMMIT");
    } catch (...) {
        sqlite3_exec(raw, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::vector<Category> Database::categories() const {
    Query q(db_.get(), CATS "ORDER BY c.position, c.id");
    std::vector<Category> out;
    while (q.step()) out.push_back({q.text(0), q.text(1), q.text(2), q.text(3), q.text(4), static_cast<int>(q.num(5))});
    return out;
}
std::optional<Category> Database::category(const std::string& id) const {
    Query q(db_.get(), CATS "WHERE c.id=?");
    q.bind(id);
    if (!q.step()) return std::nullopt;
    return Category{q.text(0), q.text(1), q.text(2), q.text(3), q.text(4), static_cast<int>(q.num(5))};
}
std::string Database::add_category(const std::string& raw, const std::string& parent) {
    const auto name = safe_name(raw);
    std::string base = (parent.empty() ? "" : parent + "/") + name, id = base;
    for (int n = 2; category(id); ++n) id = base + "-" + std::to_string(n);
    Query(db_.get(), "INSERT INTO categories(id,parent,name,position,default_icon) VALUES(?,NULLIF(?,''),?,"
                     "(SELECT IFNULL(MAX(position),0)+1 FROM categories),'folder')")
        .bind(id).bind(parent).bind(name).step();
    return id;
}
void Database::rename_category(const std::string& id, const std::string& name) {
    Query(db_.get(), "UPDATE categories SET name=? WHERE id=?").bind(safe_name(name)).bind(id).step();
}
void Database::delete_category(const std::string& id) {
    Query(db_.get(), "DELETE FROM categories WHERE id=?").bind(id).step();
}
void Database::move_category(const std::string& id, int step) {
    const auto me = category(id);
    if (!me) return;
    std::vector<Category> siblings;
    for (auto& c : categories()) if (c.parent == me->parent) siblings.push_back(c);
    for (int i = 0; i < static_cast<int>(siblings.size()); ++i) {
        const int j = i + step;
        if (siblings[i].id != id || j < 0 || j >= static_cast<int>(siblings.size())) continue;
        Query(db_.get(), "UPDATE categories SET position=CASE id WHEN ?1 THEN ?4 ELSE ?3 END WHERE id IN (?1,?2)")
            .bind(id).bind(siblings[j].id).bind(std::int64_t{siblings[i].position})
            .bind(std::int64_t{siblings[j].position}).step();
        return;
    }
}
void Database::set_destination(const std::string& id, const std::string& folder) {
    Query(db_.get(), "UPDATE categories SET destination=? WHERE id=?").bind(folder).bind(id).step();
}
void Database::set_icon(const std::string& id, const std::string& icon) {
    Query(db_.get(), "INSERT OR REPLACE INTO icon_assignments VALUES(?,?,?)")
        .bind(id).bind(icon).bind(std::string(icon.starts_with("custom:") ? "custom" : "built-in")).step();
}
void Database::reset_icon(const std::string& id) {
    Query(db_.get(), "DELETE FROM icon_assignments WHERE category_id=?").bind(id).step();
}

std::vector<Rule> Database::rules() const {
    Query q(db_.get(), "SELECT id,tier,category,enabled,priority,extensions,keywords,min_size,max_size,older,newer "
                       "FROM rules ORDER BY tier,priority,id");
    std::vector<Rule> out;
    while (q.step())
        out.push_back({q.num(0), static_cast<Tier>(q.num(1)), q.text(2), q.num(3) != 0, static_cast<int>(q.num(4)),
                       q.text(5), q.text(6), static_cast<std::uintmax_t>(q.num(7)),
                       static_cast<std::uintmax_t>(q.num(8)), static_cast<int>(q.num(9)), static_cast<int>(q.num(10))});
    return out;
}
std::int64_t Database::save_rule(const Rule& r) {
    const auto i = [](auto v) { return static_cast<std::int64_t>(v); };
    Query q(db_.get(), r.id
        ? "UPDATE rules SET tier=?,category=?,enabled=?,priority=?,extensions=?,keywords=?,min_size=?,max_size=?,older=?,newer=? WHERE id=?"
        : "INSERT INTO rules(tier,category,enabled,priority,extensions,keywords,min_size,max_size,older,newer) VALUES(?,?,?,?,?,?,?,?,?,?)");
    q.bind(i(r.tier)).bind(r.category).bind(i(r.enabled)).bind(i(r.priority)).bind(r.extensions).bind(r.keywords)
     .bind(i(r.min_size)).bind(i(r.max_size)).bind(i(r.older_than_days)).bind(i(r.newer_than_days));
    if (r.id) q.bind(r.id);
    q.step();
    return r.id ? r.id : sqlite3_last_insert_rowid(db_.get());
}
void Database::delete_rule(std::int64_t id) { Query(db_.get(), "DELETE FROM rules WHERE id=?").bind(id).step(); }

std::string Database::setting(const std::string& key, const std::string& fallback) const {
    Query q(db_.get(), "SELECT value FROM settings WHERE key=?");
    q.bind(key);
    return q.step() ? q.text(0) : fallback;
}
void Database::set_setting(const std::string& key, const std::string& value) {
    Query(db_.get(), "INSERT OR REPLACE INTO settings VALUES(?,?)").bind(key).bind(value).step();
}

std::int64_t Database::new_transaction() {
    Query(db_.get(), "INSERT INTO transactions(created) VALUES(datetime('now','localtime'))").step();
    return sqlite3_last_insert_rowid(db_.get());
}
std::int64_t Database::begin_operation(std::int64_t tx, const fs::path& from, const fs::path& to) {
    Query(db_.get(), "INSERT INTO file_operations(tx,source,destination,created,status) "
                     "VALUES(?,?,?,datetime('now','localtime'),'pending')")
        .bind(tx).bind(to_utf8(from)).bind(to_utf8(to)).step();
    return sqlite3_last_insert_rowid(db_.get());
}
void Database::finish_operation(std::int64_t id, const std::string& status, const std::string& detail) {
    Query(db_.get(), "UPDATE file_operations SET status=?, detail=? WHERE id=?").bind(status).bind(detail).bind(id).step();
}
std::vector<Operation> Database::operations(int limit) const {
    Query q(db_.get(), OPS "ORDER BY id DESC LIMIT ?");
    q.bind(std::int64_t{limit});
    return read_ops(q);
}
std::vector<Operation> Database::operations_with_status(const std::string& status) const {
    Query q(db_.get(), OPS "WHERE status=? ORDER BY id");
    q.bind(status);
    return read_ops(q);
}
std::vector<Operation> Database::last_transaction() const {
    Query q(db_.get(), OPS "WHERE status='done' AND tx=(SELECT MAX(tx) FROM file_operations WHERE status='done') ORDER BY id DESC");
    return read_ops(q);
}
std::optional<Operation> Database::operation(std::int64_t id) const {
    Query q(db_.get(), OPS "WHERE id=?");
    q.bind(id);
    auto rows = read_ops(q);
    if (rows.empty()) return std::nullopt;
    return rows.front();
}
void Database::backup(const fs::path& target) const { Query(db_.get(), "VACUUM INTO ?").bind(to_utf8(target)).step(); }
}  // namespace dex
