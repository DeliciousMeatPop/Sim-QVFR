// Offline check of finding games installed without Steam (launcher/game_stores.h): GOG's, Epic's, X-Plane's and Windows'
// records, on registry keys and folders of the test's own, and when a launch needs Steam.
#include "launcher_test_kit.h"

#include "launcher/game_stores.h"

namespace {

constexpr wchar_t kTestKey[] = L"Software\\simqvfr-game-stores-test";

void set_values(HKEY root, const std::wstring& path, REGSAM view,
                const std::vector<std::pair<std::wstring, std::wstring>>& values) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_WRITE | view, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    for (const auto& [name, value] : values)
        RegSetValueExW(key, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

// An empty exe of `game` under `at`; returns `at`.
std::wstring install(const fs::path& at, const games::GameInfo& game) {
    fs::create_directories(at / game.exeFolder);
    write_file((at / game.exeFolder / game.exeName).wstring(), "MZ");
    return at.wstring();
}

std::string escaped(const std::wstring& path) {
    std::string out;
    for (char c : narrow(path)) out += c == '\\' ? std::string("\\\\") : std::string(1, c);
    return out;
}

}  // namespace

int SIM_QVFR_TEST_MAIN() {
    folder = temp_path(L"simqvfr-game-stores-test");
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder);
    RegDeleteTreeW(HKEY_CURRENT_USER, kTestKey);

    // The records' formats.
    StoreInstall item;
    check(
        epic_install(
            R"({"DisplayName":"Space Sim","InstallLocation":"D:\\Epic Games\\SpaceSim\\","bIsIncompleteInstall":false})",
            item) &&
            item.store == GameStore::Epic && item.folder == L"D:\\Epic Games\\SpaceSim" && item.title == L"Space Sim",
        "Epic: a manifest's folder and name");
    check(!epic_install(R"({"InstallLocation":"D:\\X","bIsIncompleteInstall":true})", item) &&
              !epic_install(R"({"DisplayName":"X"})", item) && !epic_install("not json", item) &&
              !epic_install("", item),
          "Epic: an unfinished install, no folder, or no JSON is refused");
    check(xplane_folders("D:/X-Plane 12/\r\n\r\nE:\\Sims\\X-Plane 12\n") ==
              std::vector<std::wstring>{L"D:\\X-Plane 12", L"E:\\Sims\\X-Plane 12"},
          "X-Plane: its install list, a folder a line");

    // Whether a folder is Steam's.
    check(in_steam_library(L"K:\\SteamLibrary\\steamapps\\common\\X-Plane 12") &&
              in_steam_library(L"c:/program files (x86)/steam/SteamApps/Common/rFactor 2/Bin64/rFactor2.exe"),
          "Steam library: steamapps\\common, any case and separator");
    check(!in_steam_library(L"D:\\GOG Games\\Space Sim") && !in_steam_library(L"D:\\steamapps\\X-Plane 12") &&
              !in_steam_library(L"D:\\common\\steamapps\\X") && !in_steam_library(L""),
          "Steam library: not another store's folder");
    const std::wstring ini = (folder / L"sim-qvfr.ini").wstring();
    write_file(ini, "[launcher]\r\nneeds_steam_ats=1\r\nneeds_steam_ets2=0\r\n");
    check(needs_steam(ini, ats::kGame, L"D:\\Games\\ATS") &&
              !needs_steam(ini, ets2::kGame, L"D:\\steamapps\\common\\Euro Truck Simulator 2") &&
              needs_steam(ini, xplane::kGame, L"D:\\steamapps\\common\\X-Plane 12") &&
              !needs_steam(ini, xplane::kGame, L"D:\\X-Plane 12"),
          "needs_steam: the folder decides, [launcher] needs_steam_<id> overrides");

    // The launch's variables: Steam's app id for Steam's copy only.
    games::set_launcher_game(ats::kGame);
    const auto has = [](const auto& vars, const wchar_t* name) {
        return std::any_of(vars.begin(), vars.end(), [&](const auto& v) { return v.first == name; });
    };
    const auto steam = launch_variables({}, L"r", L"i", L"l", L"t"),
               other = launch_variables({}, L"r", L"i", L"l", L"t", {}, false, false);
    check(has(steam, L"SteamAppId") && has(steam, L"SteamGameId") && !has(other, L"SteamAppId") &&
              !has(other, L"SteamGameId") && has(other, L"XR_ENABLE_API_LAYERS"),
          "variables: another store's game gets no Steam app id, and the layer all the same");

    // Launch checks.
    PreflightInput in;
    in.gameExe = L"D:\\Games\\ATS\\bin\\win_x64\\amtrucks.exe";
    in.build = BuildState::Supported;
    in.steamRunning = false;
    const auto steam_check = [&] {
        for (const Check& c : preflight_checks(in))
            if (c.id == "steam") return c.tone == CheckTone::Ok ? 1 : -1;
        return 0;
    };
    check(steam_check() == -1, "launch checks: a Steam game without Steam running is held back");
    in.needsSteam = false;
    check(steam_check() == 1, "launch checks: another store's game passes without Steam");
    in.gameExe.clear();
    in.needsSteam = true;
    check(steam_check() == 0, "launch checks: a game not found says nothing of Steam");

    // Each store's records, read from keys and folders of the test's own.
    HKEY base = nullptr;
    RegCreateKeyExW(HKEY_CURRENT_USER, kTestKey, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &base, nullptr);
    StoreRoots roots;
    RegCreateKeyExW(base, L"Machine", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &roots.machine, nullptr);
    RegCreateKeyExW(base, L"User", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &roots.user, nullptr);
    roots.programData = (folder / L"ProgramData").wstring();
    roots.localAppData = (folder / L"Local").wstring();
    check(store_installs(roots).empty() && find_store_folder({}, ats::kGame).empty(),
          "no store on the PC: nothing found");

    const std::wstring gog = install(folder / L"GOG Games" / L"LMU", lmu::kGame),
                       epic = install(folder / L"Epic Games" / L"ACE", ace::kGame),
                       laminar = install(folder / L"X-Plane 12", xplane::kGame),
                       scs = install(folder / L"SCS" / L"ATS", ats::kGame),
                       icon = install(folder / L"SCS" / L"ETS2", ets2::kGame);
    set_values(roots.machine, L"SOFTWARE\\GOG.com\\Games\\123", KEY_WOW64_32KEY,
               {{L"path", gog}, {L"gameName", L"LMU"}});
    const fs::path manifests = fs::path(roots.programData) / L"Epic" / L"EpicGamesLauncher" / L"Data" / L"Manifests";
    fs::create_directories(manifests);
    write_file((manifests / L"A.item").wstring(),
               "{\"DisplayName\":\"ACE\",\"InstallLocation\":\"" + escaped(epic) + "\"}");
    write_file((manifests / L"B.item").wstring(), "broken");
    fs::create_directories(roots.localAppData);
    write_file((fs::path(roots.localAppData) / L"x-plane_install_12.txt").wstring(), narrow(laminar) + "\\\n");
    const std::wstring uninstall = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\";
    set_values(roots.machine, uninstall + L"ATS", KEY_WOW64_64KEY,
               {{L"DisplayName", L"American Truck Simulator™ 1.62"}, {L"InstallLocation", L"\"" + scs + L"\\\""}});
    set_values(roots.user, uninstall + L"ETS2", 0,
               {{L"DisplayName", L"Euro Truck Simulator 2"},
                {L"DisplayIcon", L"\"" + icon + L"\\bin\\win_x64\\eurotrucks2.exe\",0"}});
    set_values(roots.machine, uninstall + L"Other", KEY_WOW64_64KEY,
               {{L"DisplayName", L"Some other program"}, {L"InstallLocation", install(folder / L"Other", acc::kGame)}});

    const std::vector<StoreInstall> found = store_installs(roots);
    check(find_store_folder(found, lmu::kGame) == gog, "GOG: found by the game's exe");
    check(find_store_folder(found, ace::kGame) == epic, "Epic: found by the game's exe, a broken manifest skipped");
    check(find_store_folder(found, xplane::kGame) == laminar, "X-Plane: Laminar's own installer's copy found");
    check(find_store_folder(found, ats::kGame) == scs,
          "Windows' list: found by its title, the folder's quotes taken off");
    check(find_store_folder(found, ets2::kGame) == icon, "Windows' list: no folder given, found from the icon's exe");
    check(find_store_folder(found, acc::kGame).empty(),
          "Windows' list: a program not named for the game isn't looked into");
    fs::remove(fs::path(gog) / lmu::kGame.exeFolder / lmu::kGame.exeName);
    check(find_store_folder(found, lmu::kGame).empty(), "an uninstalled game's leftover record finds nothing");

    RegCloseKey(roots.machine);
    RegCloseKey(roots.user);
    RegCloseKey(base);
    RegDeleteTreeW(HKEY_CURRENT_USER, kTestKey);
    fs::remove_all(folder, ec);
    return test_result();
}
