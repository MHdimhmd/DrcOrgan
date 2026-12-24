#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>
#include "dexorgan/core.h"
#include "dexorgan/platform.h"

namespace dex {
namespace {
constexpr std::string_view kPng = "\x89PNG\r\n\x1a\n";
std::string slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void spit(const fs::path& p, const std::string& data) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(data.data(), data.size());
    if (!out.flush()) throw std::runtime_error("Cannot write " + to_utf8(p));
}
void put(std::string& s, std::uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) s += static_cast<char>(v >> (8 * i));
}
std::uint32_t big_endian(const std::string& s, std::size_t at) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v = v << 8 | static_cast<unsigned char>(s[at + i]);
    return v;
}
// desktop.ini written by us, in UTF-16 LE with BOM
std::string our_ini() {
    std::string out = "\xff\xfe";
    for (char c : std::string_view("; DexOrgan\r\n[.ShellClassInfo]\r\nIconResource=.dexorgan.ico,0\r\n")) put(out, c, 2);
    return out;
}
}  // namespace

std::string import_icon(const fs::path& source, const fs::path& dir) {
    if (fs::file_size(source) > 2 * 1024 * 1024) throw std::runtime_error("Icon is larger than 2 MB");
    const auto data = slurp(source);
    auto ext = to_utf8(source.extension());
    for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 32;
    const bool ok = (ext == ".png" && data.starts_with(kPng)) ||
                    (ext == ".ico" && data.starts_with(std::string_view("\0\0\1\0", 4)));
    if (!ok) throw std::runtime_error("Only valid PNG or ICO files are accepted");
    const auto name = std::to_string(std::hash<std::string>{}(data)) + ext;
    fs::create_directories(dir);
    spit(dir / name, data);
    return "custom:" + name;
}

std::string pack_ico(const std::vector<std::string>& pngs) {
    std::string header, body;
    put(header, 0, 2); put(header, 1, 2); put(header, pngs.size(), 2);
    std::uint32_t offset = 6 + 16 * pngs.size();
    for (const auto& png : pngs) {
        if (png.size() < 24 || !png.starts_with(kPng)) throw std::runtime_error("Invalid PNG");
        const auto w = big_endian(png, 16), h = big_endian(png, 20);
        if (!w || !h || w > 256 || h > 256) throw std::runtime_error("Icon size must be at most 256 px");
        put(header, w % 256, 1); put(header, h % 256, 1); put(header, 0, 2);
        put(header, 1, 2); put(header, 32, 2);
        put(header, png.size(), 4); put(header, offset, 4);
        offset += png.size();
        body += png;
    }
    return header + body;
}

void apply_folder_icon(const fs::path& folder, const std::string& ico) {
    const auto ini = folder / "desktop.ini", icon = folder / ".dexorgan.ico";
    if (fs::exists(ini) && slurp(ini) != our_ini())
        throw std::runtime_error("The folder has its own desktop.ini, so it was left unchanged");
    platform::set_folder_icon_attributes(folder, ini, icon, false);
    spit(icon, ico);
    spit(ini, our_ini());
    platform::set_folder_icon_attributes(folder, ini, icon, true);
}

void remove_folder_icon(const fs::path& folder) {
    const auto ini = folder / "desktop.ini", icon = folder / ".dexorgan.ico";
    if (!fs::exists(ini) || slurp(ini) != our_ini()) return;
    platform::set_folder_icon_attributes(folder, ini, icon, false);
    fs::remove(ini);
    fs::remove(icon);
}
}  // namespace dex
