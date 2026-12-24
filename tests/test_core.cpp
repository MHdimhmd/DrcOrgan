#include <cstdio>
#include <fstream>
#include <iterator>
#include "dexorgan/core.h"

using namespace dex;
static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define CHECK_THROWS(x) do { bool t = false; try { x; } catch (const std::exception&) { t = true; } CHECK(t); } while (0)

static void write(const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
static std::string read(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static std::string cls(const Database& db, const std::string& name) {
    return classify(db.rules(), {from_utf8(name), 1, fs::file_time_type::clock::now()}).value_or("-");
}

int main(int argc, char** argv) {
    const fs::path config = argc > 1 ? argv[1] : "config";
    const auto tmp = fs::temp_directory_path() / ("dexorgan-test-" + std::to_string(fs::file_time_type::clock::now().time_since_epoch().count()));
    const auto desk = tmp / "Desktop";
    fs::create_directories(desk);
    {
        Database db(tmp / "dex.db", config);
        Organizer org(db, desk);

        CHECK(cls(db, "photo.JPG") == "media/photos");
        CHECK(cls(db, "Setup_tool.exe") == "applications/installers");
        CHECK(cls(db, "game.exe") == "-");
        CHECK(cls(db, "math homework.pdf") == "university/assignments");
        CHECK(cls(db, "keynotes.pdf") == "documents/pdf");
        CHECK(cls(db, "جزوه فیزیک.pdf") == "university/notes");
        CHECK(cls(db, "file.zzz") == "-");
        CHECK(db.category("media")->icon == "image");

        Rule user{0, Tier::User, "archives/zip", true, 0, ".pdf", "", 0, 0, 0, 0};
        user.id = db.save_rule(user);
        CHECK(cls(db, "a.pdf") == "archives/zip");
        user.enabled = false;
        db.save_rule(user);
        CHECK(cls(db, "a.pdf") == "documents/pdf");
        db.delete_rule(user.id);

        // preview is read only
        write(desk / "a.jpg", "new");
        write(desk / "b.zzz", "unknown");
        write(desk / ".hidden.jpg", "h");
        fs::create_directories(desk / "folder");
        const auto photos = org.root() / "Media" / "Photos";
        write(photos / "a.jpg", "old");
        auto plan = org.plan();
        CHECK(plan.size() == 2);
        CHECK(fs::exists(desk / "a.jpg"));

        // conflict, move, undo
        auto result = org.execute(plan);
        CHECK(result.moved == 1 && result.errors.empty());
        CHECK(read(photos / "a.jpg") == "old");
        CHECK(read(photos / "a (1).jpg") == "new");
        CHECK(fs::exists(desk / "b.zzz"));
        write(desk / "a.jpg", "newer");
        CHECK(org.undo_last().moved == 1);
        CHECK(read(desk / "a.jpg") == "newer");
        CHECK(read(desk / "a (1).jpg") == "new");

        // a file edited after the preview stays
        plan = org.plan();
        write(desk / "a.jpg", "edited after preview");
        for (auto& i : plan) if (i.entry.path.filename() != "a.jpg") i.selected = false;
        result = org.execute(plan);
        CHECK(result.moved == 0 && result.errors.size() == 1);

        // cancellation moves nothing
        plan = org.plan();
        std::stop_source stop;
        stop.request_stop();
        CHECK(org.execute(plan, stop.get_token()).moved == 0);

        // recovery after an interrupted move
        const auto tx = db.new_transaction();
        const auto op = db.begin_operation(tx, desk / "a.jpg", tmp / "gone.jpg");
        CHECK(org.recover().empty());
        CHECK(db.operation(op)->status == "failed");

        // verified copy used between drives
        write(tmp / "src.bin", std::string(600000, 'x'));
        copy_verify_delete(tmp / "src.bin", tmp / "dst.bin");
        CHECK(!fs::exists(tmp / "src.bin") && read(tmp / "dst.bin").size() == 600000);
        write(tmp / "src.bin", "keep");
        CHECK_THROWS(copy_verify_delete(tmp / "src.bin", tmp / "dst.bin"));
        CHECK(read(tmp / "src.bin") == "keep");
        CHECK_THROWS(move_file(tmp / "src.bin", tmp / "dst.bin"));
        for (const auto& e : fs::directory_iterator(tmp)) CHECK(e.path().extension() != ".partial");

        write(tmp / "ro.bin", "r");
        fs::permissions(tmp / "ro.bin", fs::perms::owner_read, fs::perm_options::replace);
        copy_verify_delete(tmp / "ro.bin", tmp / "ro2.bin");
        CHECK(!fs::exists(tmp / "ro.bin") && read(tmp / "ro2.bin") == "r");
        CHECK((fs::status(tmp / "ro2.bin").permissions() & fs::perms::owner_write) == fs::perms::none);
        fs::permissions(tmp / "ro2.bin", fs::perms::owner_write, fs::perm_options::add);

        CHECK(!is_allowed_destination("relative/path"));
        for (const char* bad : {"", "..", "a/b", "a\\b", "CON", "x.", "a:b"}) CHECK_THROWS(safe_name(bad));

        const auto lab = db.add_category("Lab", "university");
        db.rename_category(lab, "Lab Reports");
        db.set_icon(lab, "wrench");
        CHECK(org.folder_for(lab) == org.root() / "University" / "Lab Reports");
        CHECK(db.category("university")->icon == "graduation-cap");
        db.set_setting("profile", "liquid");
        db.backup(tmp / "backup.db");
        CHECK(fs::file_size(tmp / "backup.db") > 0);

        // icons
        const auto png = read(config.parent_path() / "assets/logo/dexorgan-64.png");
        const auto ico = pack_ico({png});
        CHECK(ico.size() == png.size() + 22);
        CHECK(import_icon(config.parent_path() / "assets/logo/dexorgan-64.png", tmp / "icons").starts_with("custom:"));
        write(tmp / "bad.png", "nope");
        CHECK_THROWS(import_icon(tmp / "bad.png", tmp / "icons"));
        fs::create_directories(tmp / "iconfolder");
        apply_folder_icon(tmp / "iconfolder", ico);
        CHECK(fs::exists(tmp / "iconfolder/desktop.ini"));
        remove_folder_icon(tmp / "iconfolder");
        CHECK(!fs::exists(tmp / "iconfolder/desktop.ini"));
        write(tmp / "iconfolder/desktop.ini", "user content");
        CHECK_THROWS(apply_folder_icon(tmp / "iconfolder", ico));
    }
    {  // persistence after restart
        Database db(tmp / "dex.db", config);
        CHECK(db.setting("profile") == "liquid");
        CHECK(db.category("university/Lab")->icon == "wrench");
        db.delete_category("university");
        CHECK(!db.category("university/Lab"));
    }
    fs::remove_all(tmp);
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
