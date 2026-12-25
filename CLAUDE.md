# AnyCockpit

A virtual cockpit on top of SteamVR games. Overview, controls and how the code is built: `README.md`.

- **A profile for a game**: `templates/README.md` (guide, templates, reference) or `/new-profile Name`. No need to read the code for that.
- **Build and tests**: `build.bat`. It cannot link while AnyCockpit is running; do not close a copy that is not yours.
- **Two programs**: `AnyCockpit.exe` is the window (`src/app/main.cpp`, `window.cpp`, drawn with `ui.cpp`), `AnyCockpit-cli.exe` the commands without a window (`src/app/cli.cpp`). Shared: `src/app/engine.cpp`.
- **Where things are**: a frame goes `src/app/flight.cpp` (VR, picture, sound) → `src/session/pilot.cpp` (hands to outputs, has tests) → `src/interact`, `src/controls`, `src/outputs`. The menu in VR is `src/editor`: `pages_*.cpp` by tabs, `changes.cpp` what they do to a profile, `library.cpp` the folder of profiles. All about one kind of control is its `Behavior` in `src/controls/<kind>.cpp`; names of channels are in `src/editor/assign.cpp`. No slow calls in a frame: drivers and files are asked in `src/app/watch.cpp`.
- **Without a headset**: `AnyCockpit-cli.exe --check NAME`, `--profile NAME --picture FOLDER`, `--desktop`. `--mirror` closes the player's running copy, the other commands do not disturb it. `AnyCockpit.exe --offline` is only the window, without SteamVR.
- If you change controls, channels or their settings, update `templates/REFERENCE.md` with `AnyCockpit-cli.exe --describe templates\REFERENCE.md`, or a test fails.
- **Language**: code, comments, documents and commits are in English. Texts for the player go through `tr("…")`, with translations in `assets/lang/*.json`; a test finds missing ones. `README.ru.md` is the Russian manual: change it together with `README.md`.
- `templates/` has the general profiles and the guide, for the repository and the release. `examples/<Game>/` has ready profiles for games with a note and, in `game/`, the settings file of that game: only in the repository, the program knows nothing of it. `profiles/` has the player's working profiles and is not in git: do not change or delete them unasked. At the first start an empty `profiles/` is filled from `templates/`. `git add` only by name.
- Nothing made for one game (scripts, code) belongs in the program or in `tools/`.
- `notes/` is not in git: details of the development, plans, own scripts for games. If it is there, look into `notes/DEVELOPMENT.md` first.
- No names or nicknames of the author in code, documents or commits.
- Release: version in `CMakeLists.txt`, `build.bat`, commit, `tools\package.ps1` → `build\package`.
- Every feature is a separate local commit with a short description.
