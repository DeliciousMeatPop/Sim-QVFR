#include "game_stores.h"

#include <shlobj.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <sstream>

#include "../games/game.h"
#include "../json.h"
#include "../launcher/launch_plan.h"
#include "../launcher/preflight.h"

namespace simqvfr::fork {

using launcher::Check;
using launcher::CheckFix;
using launcher::CheckTone;
using launcher::game_folder_from;
using launcher::read_file;

namespace {

namespace fs = std::filesystem;

constexpr wchar_t kGogKey[] = L"SOFTWARE\\GOG.com\\Games";
constexpr wchar_t kEpicKey[] = L"SOFTWARE\\Epic Games\\EpicGamesLauncher";
constexpr wchar_t kUninstallKey[] = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

std::wstring text_value(HKEY key, const wchar_t* name) {
    wchar_t text[2048] = {};
    DWORD bytes = sizeof(text);
    return RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, text, &bytes) == ERROR_SUCCESS ? text : L"";
}

// A folder as an installer wrote it: without quotes around it, spaces or separators at its end.
std::wstring clean_folder(std::wstring s) {
    const auto drop = [](wchar_t c) { return c == L'"' || std::iswspace(c); };
    while (!s.empty() && drop(s.front())) s.erase(s.begin());
    while (!s.empty() && drop(s.back())) s.pop_back();
    if (s.empty()) return {};
    fs::path p = fs::path(s).make_preferred();
    if (!p.has_filename() && p.has_relative_path()) p = p.parent_path();
    return p.wstring();
}

// `each(subkey)` for every subkey of `root`\`path` in the registry's 32- or 64-bit view.
template <class F>
void each_subkey(HKEY root, const wchar_t* path, REGSAM view, F each) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path, 0, KEY_READ | view, &key) != ERROR_SUCCESS) return;
    wchar_t name[256];
    for (DWORD i = 0;; ++i) {
        DWORD length = static_cast<DWORD>(std::size(name));
        const LSTATUS s = RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr);
        if (s == ERROR_NO_MORE_ITEMS) break;
        HKEY sub = nullptr;
        if (s != ERROR_SUCCESS || RegOpenKeyExW(key, name, 0, KEY_READ | view, &sub) != ERROR_SUCCESS) continue;
        each(sub);
        RegCloseKey(sub);
    }
    RegCloseKey(key);
}

void add(std::vector<StoreInstall>& out, GameStore store, const std::wstring& folder, const std::wstring& title) {
    if (std::wstring f = clean_folder(folder); !f.empty()) out.push_back({store, std::move(f), title});
}

void add_epic(std::vector<StoreInstall>& out, const StoreRoots& roots) {
    std::wstring data;
    HKEY key = nullptr;
    if (RegOpenKeyExW(roots.machine, kEpicKey, 0, KEY_READ | KEY_WOW64_32KEY, &key) == ERROR_SUCCESS) {
        data = clean_folder(text_value(key, L"AppDataPath"));
        RegCloseKey(key);
    }
    if (data.empty() && !roots.programData.empty())
        data = (fs::path(roots.programData) / L"Epic" / L"EpicGamesLauncher" / L"Data").wstring();
    if (data.empty()) return;
    std::error_code ec;
    for (fs::directory_iterator it(fs::path(data) / L"Manifests", ec), end; !ec && it != end; it.increment(ec)) {
        std::string text;
        StoreInstall install;
        if (_wcsicmp(it->path().extension().c_str(), L".item") == 0 && read_file(it->path().wstring(), text) &&
            epic_install(text, install))
            out.push_back(std::move(install));
    }
}

void add_windows(std::vector<StoreInstall>& out, HKEY root, REGSAM view) {
    each_subkey(root, kUninstallKey, view, [&](HKEY key) {
        const std::wstring title = text_value(key, L"DisplayName");
        if (title.empty()) return;
        std::wstring folder = text_value(key, L"InstallLocation");
        if (clean_folder(folder).empty()) {  // some installers name only the exe their icon is in ("C:\...\game.exe,0")
            folder = text_value(key, L"DisplayIcon");
            if (const size_t comma = folder.rfind(L','); comma != std::wstring::npos && comma > folder.rfind(L'.'))
                folder.resize(comma);
            folder = fs::path(clean_folder(folder)).parent_path().wstring();
        }
        add(out, GameStore::Windows, folder, title);
    });
}

// Letters and digits only, lower case: "Euro Truck Simulator 2™" holds "Euro Truck Simulator 2".
std::wstring plain(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s)
        if (std::iswalnum(c)) out += static_cast<wchar_t>(std::towlower(c));
    return out;
}

bool drive_ready(const std::wstring& folder) {
    const std::wstring root = fs::path(folder).root_path().wstring();
    if (root.empty()) return false;
    const UINT type = GetDriveTypeW(root.c_str());
    return type == DRIVE_FIXED || type == DRIVE_RAMDISK;
}

std::wstring known_folder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)) && path) out = path;
    CoTaskMemFree(path);
    return out;
}

}  // namespace

StoreRoots system_store_roots() {
    StoreRoots roots;
    roots.programData = known_folder(FOLDERID_ProgramData);
    roots.localAppData = known_folder(FOLDERID_LocalAppData);
    return roots;
}

bool epic_install(const std::string& item, StoreInstall& out) {
    json::Value root;
    if (!json::parse(item, root) || root.type != json::Value::Type::Object) return false;
    if (const json::Value* v = root.find("bIsIncompleteInstall"); v && v->type == json::Value::Type::Bool && v->boolean)
        return false;
    out = {GameStore::Epic, clean_folder(widen(root.string_at("InstallLocation"))),
           widen(root.string_at("DisplayName"))};
    return !out.folder.empty();
}

std::vector<std::wstring> xplane_folders(const std::string& text) {
    std::vector<std::wstring> out;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
        if (std::wstring folder = clean_folder(widen(line)); !folder.empty()) out.push_back(std::move(folder));
    return out;
}

std::vector<StoreInstall> store_installs(const StoreRoots& roots) {
    std::vector<StoreInstall> out;
    each_subkey(roots.machine, kGogKey, KEY_WOW64_32KEY,
                [&](HKEY key) { add(out, GameStore::Gog, text_value(key, L"path"), text_value(key, L"gameName")); });
    add_epic(out, roots);
    std::string text;
    if (!roots.localAppData.empty() &&
        read_file((fs::path(roots.localAppData) / L"x-plane_install_12.txt").wstring(), text))
        for (const std::wstring& folder : xplane_folders(text)) add(out, GameStore::XPlane, folder, L"X-Plane 12");
    add_windows(out, roots.machine, KEY_WOW64_64KEY);
    add_windows(out, roots.machine, KEY_WOW64_32KEY);
    add_windows(out, roots.user, 0);
    return out;
}

std::wstring find_store_folder(const std::vector<StoreInstall>& installs, const games::GameInfo& game) {
    const std::wstring name = plain(game.name);
    for (const StoreInstall& i : installs) {
        if (i.store == GameStore::Windows && (name.empty() || plain(i.title).find(name) == std::wstring::npos))
            continue;
        if (!drive_ready(i.folder)) continue;
        if (std::wstring folder = game_folder_from(i.folder, game); !folder.empty()) return folder;
    }
    return {};
}

std::wstring find_store_folder(const games::GameInfo& game) {
    // The window looks every game up at once, each time it comes to the front: one read of the records serves them all.
    constexpr ULONGLONG kKeepMs = 5000;
    static std::mutex lock;
    static std::vector<StoreInstall> installs;
    static ULONGLONG readAt = 0;
    std::lock_guard<std::mutex> hold(lock);
    if (const ULONGLONG now = GetTickCount64(); readAt == 0 || now - readAt > kKeepMs) {
        installs = store_installs(system_store_roots());
        readAt = now;
    }
    return find_store_folder(installs, game);
}

bool in_steam_library(const std::wstring& path) {
    bool steamapps = false;
    for (const fs::path& part : fs::path(path).lexically_normal()) {
        if (steamapps && _wcsicmp(part.c_str(), L"common") == 0) return true;
        steamapps = _wcsicmp(part.c_str(), L"steamapps") == 0;
    }
    return false;
}

bool needs_steam(const std::wstring& ini, const games::GameInfo& game, const std::wstring& folder) {
    wchar_t value[8] = {};
    GetPrivateProfileStringW(L"launcher", (L"needs_steam_" + games::wide_id(game)).c_str(), L"", value,
                             static_cast<DWORD>(std::size(value)), ini.c_str());
    if (*value) return std::wcscmp(value, L"0") != 0;
    return in_steam_library(folder);
}

void adjust_checks(std::vector<Check>& checks, const std::wstring& exe, const std::wstring& ini) {
    // English only: lang/ stays upstream's file for file, so its updates merge.
    const games::GameInfo& game = games::launcher_game();
    if (exe.empty())
        std::erase_if(checks, [](const Check& c) { return c.id == "steam"; });  // it may be another store's
    for (Check& c : checks) {
        if (c.id == "game" && exe.empty()) {
            c.detail =
                L"It isn’t in Steam’s libraries, GOG, Epic or Windows’ list of installed programs. Choose the "
                L"folder it is installed in, from any store.";
        } else if (c.id == "steam" && !needs_steam(ini, game, exe)) {
            c.tone = CheckTone::Ok;
            c.title = L"Steam isn’t needed";
            c.detail = std::wstring(game.shortName) + L" isn’t installed through Steam, so it starts without it.";
            c.fix = CheckFix::None;
            c.fixLabel.clear();
        }
    }
}

namespace {
constexpr const wchar_t* kSteamIds[] = {L"SteamAppId", L"SteamGameId"};
}

void drop_steam_ids(std::vector<std::pair<std::wstring, std::wstring>>& variables) {
    std::erase_if(variables, [](const auto& v) {
        return std::any_of(std::begin(kSteamIds), std::end(kSteamIds),
                           [&](const wchar_t* id) { return _wcsicmp(v.first.c_str(), id) == 0; });
    });
}

std::vector<std::wstring> without_steam_ids(std::vector<std::wstring> environment) {
    std::erase_if(environment, [](const std::wstring& e) {
        return std::any_of(std::begin(kSteamIds), std::end(kSteamIds), [&](const wchar_t* id) {
            const size_t n = std::wcslen(id);
            return e.size() > n && e[n] == L'=' && _wcsnicmp(e.c_str(), id, n) == 0;
        });
    });
    return environment;
}

}  // namespace simqvfr::fork
