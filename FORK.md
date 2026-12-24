# This fork

A fork of [Williem3/Sim-QVFR](https://github.com/Williem3/Sim-QVFR), under the same
[noncommercial licence](LICENSE.md). It differs in two ways:

- **Games from any store.** The launcher also finds games from GOG, Epic and installers of their own (EA, Ubisoft,
  SCS's and Laminar's downloads), and starts them without Steam. A game still needs a mod made for it, and its exe must
  have the name the mod expects. Games from the Microsoft Store or Xbox app don't work: Windows starts those itself.
- **Its own updates.** The launcher updates itself from this repository's releases only, never from upstream's, which
  would replace the fork. The game mods still come from upstream, signed by its maintainer.

Settings, under `[launcher]` in `sim-qvfr.ini` (`<id>` is the game's id, such as `ets2`):

| Key | What it does |
| --- | --- |
| `game_dir_<id>` | The game's folder, when the launcher can't find it (**Choose folder…** in Launch checks writes it) |
| `needs_steam_<id>` | `1`: the game needs Steam running; `0`: it doesn't. Not set: it does when it is in `steamapps\common`. Set `1` for a Steam game moved out of its library |

## Where the fork's code is

All of it is in files upstream doesn't have: `src/fork/`, `cmake/fork.cmake`, `tests/fork_test.cpp`,
`.github/workflows/fork-release.yml` and this page.
Upstream's files only call into it. This lists every place:

```bash
git grep -n -E "fork::|fork/|fork\.cmake" -- src/launcher CMakeLists.txt
```

Keep it that way: new code goes in `src/fork/`, with as short a call as possible from upstream's file. Don't edit
`lang/`: its files change in nearly every upstream release. The fork's own texts are in English only.

## Taking upstream's updates

Once per clone:

```bash
git remote add upstream https://github.com/Williem3/Sim-QVFR.git
```

Then for each update:

```bash
git fetch upstream main
```

```bash
git merge upstream/main
```

On a conflict, take upstream's side and put the fork's call back. Then run the command above that lists the calls, and
the tests: `fork_test` fails when upstream changed something the fork relies on.

```bash
powershell -ExecutionPolicy Bypass -File build.ps1 -Test
```

## Releasing

On GitHub: **Actions**, **Fork release**, **Run workflow**. It builds `main` on GitHub's Windows machine, runs the tests
and publishes the release; installed launchers then offer it. If a test fails, nothing is published. The same from a
command line:

```bash
gh workflow run fork-release.yml -R DeliciousMeatPop/Sim-QVFR -f notes="What changed"
```

The version is upstream's with a fourth number, counted up by itself: `2.0.6.1` is the fork's first release on 2.0.6,
`2.0.7.1` its first on 2.0.7. Every push that touches code gets the same build and tests without a release; its zip is
at the bottom of that run's page for 14 days.

These releases aren't code-signed, so Windows may warn about them, and **Run with anti-cheat** doesn't work with them.
The launcher checks each update's address, the SHA-256 GitHub gives for it, and every file inside against its
`SHA256.txt`. A release made by hand must be named `sim-qvfr-<version>.zip` and tagged `v<version>`.
