#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>
#include <stdexcept>
#include <string>
#include "dexorgan/platform.h"

namespace dex::platform {
namespace {
fs::path known(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(id, 0, nullptr, &raw);
    fs::path result = SUCCEEDED(hr) ? fs::path(raw) : fs::path();
    CoTaskMemFree(raw);
    if (result.empty()) throw std::runtime_error("Cannot resolve a Windows known folder");
    return result;
}
constexpr const wchar_t* kRun = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}  // namespace

fs::path desktop_dir() { return known(FOLDERID_Desktop); }
fs::path data_dir() { return known(FOLDERID_LocalAppData) / "DexOrgan"; }
std::vector<fs::path> protected_roots() {
    return {known(FOLDERID_Windows), known(FOLDERID_ProgramFiles), known(FOLDERID_ProgramFilesX86),
            known(FOLDERID_ProgramData)};
}
bool is_skipped_by_attributes(const fs::path& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a == INVALID_FILE_ATTRIBUTES ||
           (a & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT |
                 FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS));
}
bool is_locked(const fs::path& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return true;
    CloseHandle(h);
    return false;
}
bool rename_no_replace(const fs::path& from, const fs::path& to) {
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
    const DWORD error = GetLastError();
    if (error == ERROR_NOT_SAME_DEVICE) return false;
    throw fs::filesystem_error("move", from, to, std::error_code(error, std::system_category()));
}
void flush_to_disk(const fs::path& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    const bool ok = h != INVALID_HANDLE_VALUE && FlushFileBuffers(h);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (!ok) throw std::runtime_error("Flush failed");
}
void set_folder_icon_attributes(const fs::path& folder, const fs::path& ini, const fs::path& icon, bool apply) {
    SetFileAttributesW(ini.c_str(), apply ? FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM : FILE_ATTRIBUTE_NORMAL);
    SetFileAttributesW(icon.c_str(), apply ? FILE_ATTRIBUTE_HIDDEN : FILE_ATTRIBUTE_NORMAL);
    SetFileAttributesW(folder.c_str(), apply ? FILE_ATTRIBUTE_READONLY : FILE_ATTRIBUTE_NORMAL);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}
bool startup_enabled() {
    return RegGetValueW(HKEY_CURRENT_USER, kRun, L"DexOrgan", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}
void set_startup(bool enabled) {
    if (!enabled) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, L"DexOrgan");
        return;
    }
    std::wstring exe(32768, L'\0');
    exe.resize(GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size())));
    const std::wstring command = L"\"" + exe + L"\"";
    RegSetKeyValueW(HKEY_CURRENT_USER, kRun, L"DexOrgan", REG_SZ, command.c_str(),
                    static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
}
}  // namespace dex::platform
