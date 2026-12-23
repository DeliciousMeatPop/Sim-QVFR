// Games installed without Steam: GOG, Epic, and anything Windows lists as an installed program (EA, Ubisoft, a game's
// own installer), plus X-Plane's own list of its folders. The launcher asks here once Steam's libraries don't have a
// game (launcher/main.cpp game_folder), and whether a game's folder is Steam's at all: only then does a launch need Steam
// running and pass Steam's app id.
//
// Read only. A game is recognised by its exe under the install's folder (GameInfo::exeFolder\exeName), so a mod.json
// needs no store ids. Not covered: the Xbox app, whose games Windows starts itself, without the launch's variables.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include <windows.h>

namespace simqvfr::games {
struct GameInfo;
}

namespace simqvfr::launcher {
struct Check;
}

namespace simqvfr::fork {

enum class GameStore { Gog, Epic, XPlane, Windows };

struct StoreInstall {
    GameStore store = GameStore::Windows;
    std::wstring folder, title;
};

// Where the stores keep their records (for tests: keys and folders of their own).
struct StoreRoots {
    HKEY machine = HKEY_LOCAL_MACHINE, user = HKEY_CURRENT_USER;
    std::wstring programData, localAppData;
};
StoreRoots system_store_roots();

// Every install the stores record, GOG's first and Windows' list last. The folders aren't touched.
std::vector<StoreInstall> store_installs(const StoreRoots& roots);

// `game`'s folder among `installs`; empty: none has its exe. An entry of Windows' list is only looked into when its
// title names the game (there can be hundreds), and no folder on a removable, optical or network drive is (an empty
// card reader can block for seconds): Choose folder… still takes those.
std::wstring find_store_folder(const std::vector<StoreInstall>& installs, const games::GameInfo& game);
// The same for this PC. The stores' records are read again at most every few seconds.
std::wstring find_store_folder(const games::GameInfo& game);

// `path` is in a Steam library (...\steamapps\common\...).
bool in_steam_library(const std::wstring& path);
// Whether a launch of the game in `folder` needs Steam running and Steam's app id: in a Steam library, unless
// [launcher] needs_steam_<id> in `ini` says 1 (a Steam game moved out of its library) or 0.
bool needs_steam(const std::wstring& ini, const games::GameInfo& game, const std::wstring& folder);

// One Epic manifest (Manifests\*.item, JSON): false when it isn't one, or its install isn't finished.
bool epic_install(const std::string& item, StoreInstall& out);
// The folders in X-Plane's x-plane_install_12.txt, one a line.
std::vector<std::wstring> xplane_folders(const std::string& text);

// The launch checks for the game's exe `exe` (empty: not found), put right for games from any store: Steam's check only
// for a game that needs Steam, and where a game not found was looked for.
void adjust_checks(std::vector<launcher::Check>& checks, const std::wstring& exe, const std::wstring& ini);

// Steam's app id taken out of a launch's variables and of the environment it inherits (a launcher started as a
// non-Steam shortcut has one of its own), for a game that isn't Steam's.
void drop_steam_ids(std::vector<std::pair<std::wstring, std::wstring>>& variables);
std::vector<std::wstring> without_steam_ids(std::vector<std::wstring> environment);

}  // namespace simqvfr::fork
