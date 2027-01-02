# Riff Graph

A calm little music toy for Windows: snap riffs onto graph paper and everything stays in time and in key.

![A song in Riff Graph](docs/riff-graph.png)

Inspired by the block grid of *MTV Music Generator* (PS1, 1999). There are 384 riffs in eight families (drums, bass, chords, lead, percussion, strings, winds and world), each with 36 in 4/4 and 12 in 3/4, all written for this project and played on public-domain recordings of real instruments: nothing is synthesised. See [the sources](assets/samples/SOURCES.md).

## Install

Download `RiffGraphSetup.exe` from the [latest release](https://github.com/ianrastall/riff-graph/releases/latest) and run it. It is for 64-bit Windows 10 (1809 or later) or 11, installs for the current user without administrator rights, and adds **Riff Graph** to the Start menu. A later installer updates the copy that is there. It is not signed, so Windows may warn about it. Remove it under Installed apps; your songs stay.

## Play

| Do this | To |
| --- | --- |
| Hover a riff | hear it in time with the song |
| Click a family's name above the riffs | see its riffs |
| My sounds, then Add a sound; or drop sound files on the window | make riffs of your own recordings |
| Click a riff, then click or drag on the grid | paint it |
| Drag a riff onto the grid | place one |
| Click ½ on a two-bar riff, or H | play it in half time: the same hits twice as far apart, so it fills four bars |
| Click ×2 on a riff, or D | play it in double time: twice as fast, in half the bars |
| Scroll, or drag the strip below the grid; ← and →, Page Up and Page Down, Home and End | move through a long song |
| Drag the Room slider | more or less reverberation, kept with the song |
| Right-click or right-drag | erase |
| Click the two arrows beside a track's name | swap one of its riffs for another, everywhere on that track |
| Click 4/4 or 3/4 above the tracks | change the time signature (an empty song just changes; otherwise a new one is started) |
| Space | play / stop |
| Click a bar number | jump there |
| 1 to 8, or click a track's name | mute / unmute |
| Drag the slider under a track's name, or scroll over it | set its volume (the mark is 100%) |
| Click the box beside a track's name | turn on lead-ins: the last two beats of each riff run into its first appearance on that track |
| Balance, or B | share 100% between the tracks in use; their sliders follow |
| Ctrl+Z / Ctrl+Y | undo / redo |
| Save, or Ctrl+S (Ctrl+Shift+S for a new name) | save the song as a `.riffgraph` file |
| Open, or Ctrl+O; double-click a song, or drop it on the window | open a saved song |
| New, or Ctrl+N | start an empty song |
| Export, or Ctrl+E | make WAV files: the whole song, or one for each track |
| Esc, then click a block | put the riff down, then copy that block's riff |

A song can have up to 1,024 bars, which is 38 minutes in 4/4. The grid shows sixteen at a time and follows the music.

A riff starts on multiples of its own length: two bars on every second bar, four only on the heavy lines, and one bar (two in double time) anywhere, so everything stays in step. The song loops at the end of its last four-bar phrase.

If the game or Windows ends before you could save, your song is back the next time you open Riff Graph.

## What goes together

A track holds one kind of riff, and is named after it: drums go with drums, a bass with basses. Your own sounds can go on any track. For a second drum kit or another tune, use another track.

A coloured mark on each riff tells how well it goes with the rest of the song, and so does the frame on the grid where you are about to place it: **green** is a good match, **blue** workable, **yellow** allowable, and **red** does not work. The line at the top says what is in the way: notes that rub against each other, or a riff that covers another. This is measured, not a matter of taste, and red riffs can still be used. Most built-in riffs of different families go together; two basses or two drum kits at once mostly do not.

To swap a riff, click the two arrows beside the track's name. The riff it has most of is chosen; click a block to choose another. Hover the riffs below to hear the song with each in its place, and click one to swap all of them at once. Esc ends it, and Ctrl+Z brings the old ones back.

## Your own sounds

WAV, MP3, FLAC and M4A files become riffs of two or four bars, up to 16 in a song. Riff Graph listens for the beat, cuts the recording there, and fits it to the song's 108 BPM and time signature without changing its pitch. A tempo in the file's name, as in `Pad 90bpm.wav`, settles that question.

It does not always hear a beat where you do. The window that opens (later: **Adjust** on the riff) lets you put it right while the song plays: drag the recording under the cut, or the ends of the cut; choose two or four bars; change the tempo a little, halve it or double it; or keep the recording's own speed. The built-in riffs all follow the chords A minor, F, C, G, a bar each, so a melody in another key may clash: **Key** moves yours by up to an octave.

The song file holds the parts it uses, with a second on either side, so a song can be moved or given away without the recordings. Use only recordings that are yours to use.

## Export

Files are 24-bit stereo WAV at 48 kHz, free of any limiting: the whole song is only turned up or down once, so that its loudest moment is 1 dB below full scale. The song plays once, as loud on each track as its slider says and without muted tracks, and then has one bar to ring out. Track files all have the same length and the same gain, so lined up in another program they are exactly the song. Its tempo is 108 BPM.

The reverberation is in the files too, each track with its own.

## The room

Everything is played in one room, your own sounds too: a wooden hall of 13 by 9 by 5 metres that rings for about a second. It is calculated, not recorded. Each family has its place in it: basses and drums are close, strings and winds farther back. **Room** sets how much of its reverberation you hear, from none to twice the usual.

## Not in yet

Changing tempo or key, other time signatures, effects, a riff editor, and export as video.

## Build and test

This needs Visual Studio 2022 or later with C++, CMake 3.28, Ninja, PowerShell 7, and [Godot 4.8](https://godotengine.org/download/archive/4.8-stable/) with its export templates. Set `GODOT` to Godot's console program.

    .\build.ps1                     # sound engine and extension, then the tests without a window
    .\tests\play.ps1                # plays the whole game with simulated mouse and keys, out of sight
    .\installer\build.ps1           # the same build, exported to dist\, and RiffGraphSetup.exe (Inno Setup 6)
    .\installer\test.ps1            # installs, updates and removes a trial copy, out of sight

The matching [godot-cpp](https://github.com/godotengine/godot-cpp) is downloaded by itself, unless `GODOT_CPP_DIR` names a copy. See [HANDOFF.md](HANDOFF.md) for how it fits together.

## Licence

Public domain ([Unlicense](LICENSE)). Godot has its own terms: [NOTICE.md](NOTICE.md).
