# Riff Graph

A calm little music toy for Windows: snap riffs onto graph paper and everything stays in time and in key.

![A song in Riff Graph](docs/riff-graph.png)

Inspired by the block grid of *MTV Music Generator* (PS1, 1999). There are 48 riffs, all written for this project and played on public-domain recordings of real instruments: nothing is synthesised. See [the sources](assets/samples/SOURCES.md).

## Install

Download `RiffGraphSetup.exe` from the [latest release](https://github.com/ianrastall/riff-graph/releases/latest) and run it. It is for 64-bit Windows 10 (1809 or later) or 11, installs for the current user without administrator rights, and adds **Riff Graph** to the Start menu. A later installer updates the copy that is there. It is not signed, so Windows may warn about it. Remove it under Installed apps; your songs stay.

## Play

| Do this | To |
| --- | --- |
| Hover a riff | hear it in time with the song |
| Scroll over the riffs, or drag the bar beside them | see the rest |
| Click a riff, then click or drag on the grid | paint it |
| Drag a riff onto the grid | place one |
| Right-click or right-drag | erase |
| Space | play / stop |
| Click a bar number | jump there |
| 1 to 4, or click a track's name | mute / unmute |
| Drag the slider under a track's name, or scroll over it | set its volume (the mark is 100%) |
| Ctrl+Z / Ctrl+Y | undo / redo |
| Save, or Ctrl+S (Ctrl+Shift+S for a new name) | save the song as a `.riffgraph` file |
| Open, or Ctrl+O; double-click a song, or drop it on the window | open a saved song |
| New, or Ctrl+N | start an empty song |
| Esc, then click a block | put the riff down, then copy that block's riff |

The song loops at the end of its last four-bar phrase.

If the game or Windows ends before you could save, your song is back the next time you open Riff Graph.

## Not in yet

Changing tempo or key, effects, a riff editor, more tracks, your own samples, and export as sound or video.

## Build and test

This needs Visual Studio 2022 or later with C++, CMake 3.28, Ninja, PowerShell 7, and [Godot 4.8](https://godotengine.org/download/archive/4.8-stable/) with its export templates. Set `GODOT` to Godot's console program.

    .\build.ps1                     # sound engine and extension, then the tests without a window
    .\tests\play.ps1                # plays the whole game with simulated mouse and keys, out of sight
    .\installer\build.ps1           # the same build, exported to dist\, and RiffGraphSetup.exe (Inno Setup 6)
    .\installer\test.ps1            # installs, updates and removes a trial copy, out of sight

The matching [godot-cpp](https://github.com/godotengine/godot-cpp) is downloaded by itself, unless `GODOT_CPP_DIR` names a copy. See [HANDOFF.md](HANDOFF.md) for how it fits together.

## Licence

Public domain ([Unlicense](LICENSE)). Godot has its own terms: [NOTICE.md](NOTICE.md).
