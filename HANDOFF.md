# Riff Graph 0.2.0 – handoff

1 January 2027. Game, sound engine, song files, installer; 0.1.1 adds recovery of unsaved work. 0.2.0 adds 16 riffs (33 to 48) on recordings not used before. Published at <https://github.com/ianrastall/riff-graph>.

## How it fits together

| Folder | Holds |
| --- | --- |
| `core/` | The sound engine, plain C17. `rg_core.c` mixes and keeps time; `rg_riffs.c` writes and renders the riffs; `rg_kit.c` looks up recorded notes. It never locks or allocates while playing. |
| `extension/` | C++23. `riff_engine.cpp` gives Godot the engine as an audio stream. `desktop.cpp` tells Windows who the window is, and holds claims on names. |
| `game/` | The Godot 4.8 project. `start.gd` opens it; `song.gd` is the arrangement and undo; `song_file.gd` reads and writes songs; `recovery.gd` keeps unsaved work safe; `grid_view.gd`, `tray.gd` and `stage.gd` draw; `main.gd` connects them. |
| `tools/` | `make_kit.py` and `fetch_samples.py` for the recordings, `make_icon.gd`, `make_licences.gd`, `render_demo.c` (every riff and a demo song as WAV), `hidden.ps1` |
| `installer/` | Inno Setup script, its build and its test |

Three rules worth keeping: the engine alone decides musical time; each grid cell stores *which bar of the riff* it plays, so a riff always starts from its own beginning; and a riff never changes its number or length, because saved songs refer to it.

## Differences from the Oberon standard

The shell is Godot with GDScript, not Qt with C++ and MVVM. It is a game that draws everything itself, sixty times a second. `song.gd` and `song_file.gd` know nothing about drawing and are tested without a window, which is what the standard wants from view models. There is no command line and no assembly: mixing takes a fraction of one per cent of a core.

## Good to know

- **The version** is written once, in `game/project.godot`.
- **The recordings** are not in the repository. `riff_kit.bin`, made from them, is. To change it: `python tools/fetch_samples.py`, then `uv run tools/make_kit.py` (needs ffmpeg).
- **Godot 4.8 crashes at the end of a project's first import** if it meets an extension only then; any extension, and the second import is fine. `CMakeLists.txt` lists the extension beforehand, which avoids it. Two Godots must not open the project at once either.
- **After a new Godot version**: run `make_licences.gd` again, and change the commit of godot-cpp in `CMakeLists.txt`.
- **Songs from Explorer** come as `RiffGraph.exe -- "song"`. Without the `--` Godot would take the path for itself.
- **Unsaved work** is copied every second, if it changed, to `%APPDATA%\Riff Graph\recovery`, and removed when it is saved or the game is closed on purpose. Each open game claims a file of its own with a mutex. Windows drops the claim however the game ends, so a file without a claim is lost work, and the next start opens it as unsaved. A damaged one is set aside as `.unreadable`.
- **Identity**: `Oberon.RiffGraph` is the mutex, the window's AppUserModelID and the one of the shortcut. It is in `main.gd` and in `RiffGraph.iss`.

## Tests

- `build.ps1` – Release 13 of 13: the engine in nine groups, among them 20,000 damaged sound kits, and four steps with Godot (import, arrangement, song files, recovery). The last one starts a second game and kills it in the middle of an edit. `build.ps1 Debug` – 9 of 9, the engine only. Also built and passed from a fresh copy in another folder.
- `tests\play.ps1` – the whole game with simulated mouse and keys: 71 checks, passed at 1280 × 720 and with `-Resolution 1700x1000`.
- `installer\test.ps1` – a trial installer with its own name, identity and file type: 20 of 20.

The last two use real windows on a desktop of their own, so nothing appears on the screen. The play test measures sound and timing as they happen: run it with nothing heavy beside it, or those checks can fail.

## Known gaps

- Recovery was tried by killing the game, not with a real shutdown of Windows or a power cut. The last second of work can be lost.
- Undo does not cover volume, and a changed mute does not count as unsaved.
- Not tried with a screen reader or high contrast; the grid needs a mouse.
- Made larger on dense screens when it starts, but this has not been seen on one.
- Not signed, so SmartScreen may warn.
- Godot reports one leaked object on exit while music is playing. It is its own playback handle, and harmless.
