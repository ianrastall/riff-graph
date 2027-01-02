# Riff Graph – handoff

2 January 2027. Game, sound engine, song files, installer; 0.1.1 adds recovery of unsaved work. 0.2.0 adds 16 riffs (33 to 48) on recordings not used before. Published at <https://github.com/ianrastall/riff-graph>.

**0.3.0** adds eight tracks, each for one of eight families; 74 riffs (49 to 122), 31 of them in 3/4; songs in 3/4; riffs that snap to multiples of their own length; lead-ins; half time; the balance window; swapping a riff everywhere on its track; colours for what goes together; the user's own sounds; export as WAV; one calculated room for everything; and assembly for the inner loops.

**Since 0.3.0**, on `main` and not released: songs of up to 1,024 bars instead of 16; double time; the Room slider; riffs rendered only when they are needed; and 262 more riffs (123 to 384), so that every family has 36 in 4/4 and 12 in 3/4. No recordings were added, so the download hardly grows.

## How it fits together

| Folder | Holds |
| --- | --- |
| `core/` | The sound engine, plain C17. `rg_core.c` mixes and keeps time; `rg_riffs.c` writes the first 122 riffs and renders all of them; `rg_book.c` has the others, written down as text (`rg_book.h` says how to read it); `rg_kit.c` looks up recorded notes; `rg_dsp.c` has the inner loops in C and chooses between them and `asm/x64/dsp.asm`; `rg_sound.c` finds the beat in a user's recording and fits it to the song; `rg_match.c` measures how well two riffs go together (`rg_spectra.c` has the spectra for both); `rg_room.c` is the room everything is played in; `rg_export.c` turns a song into WAV files; `rg_threads.c` spreads work over up to sixteen threads. `rg_render` never locks or allocates. |
| `extension/` | C++23. `riff_engine.cpp` gives Godot the engine as an audio stream. `riff_loader.cpp` renders riffs on threads that yield to the one that plays. `riff_sound.cpp` reads sound files with Windows Media Foundation and hands them to `rg_sound.c`. `desktop.cpp` tells Windows who the window is, and holds claims on names. |
| `game/` | The Godot 4.8 project. `start.gd` opens it; `song.gd` is the arrangement and undo; `song_file.gd` reads and writes songs; `recovery.gd` keeps unsaved work safe; `grid_view.gd`, `tray.gd`, `balance.gd` and `stage.gd` draw; `sounds.gd` has the user's own sounds and `sound_window.gd` adjusts one; `song_export.gd` writes sound files; `main.gd` connects them. |
| `tools/` | `make_kit.py` and `fetch_samples.py` for the recordings, `make_icon.gd`, `make_licences.gd`, `render_demo.c` (every riff and a demo song as WAV), `hidden.ps1` |
| `installer/` | Inno Setup script, its build and its test |

Three rules worth keeping: the engine alone decides musical time; each grid cell stores *which bar of the riff* it plays, so a riff always starts from its own beginning; and a riff never changes its number or length, because saved songs refer to it.

## Differences from the Oberon standard

The shell is Godot with GDScript, not Qt with C++ and MVVM. It is a game that draws everything itself, sixty times a second. `song.gd` and `song_file.gd` know nothing about drawing and are tested without a window, which is what the standard wants from view models. There is no command line.

## Assembly

Five loops in MASM (AVX2, chosen after checking processor and Windows), with C versions that give the same results to the bit. `test_core <group> portable` runs any test with the C. Intel Core i7-10700, MSVC Release, best of six, all 70 riffs of that time without their half-time versions on one thread:

| | Before | New C | Assembly |
| --- | --- | --- | --- |
| Notes (Hermite resampling) | 0.46 s | 0.46 s | 0.28 s |

Since the riffs no longer have a reverb each, its loop is gone. In its place `rg_gather` multiplies and adds spectra, for the room. Each of these is the best of several runs:

| | C | Assembly |
| --- | --- | --- |
| Rendering everything in 4/4, then 91 riffs with their half-time versions, sixteen threads | 0.62 s | 0.40 s |
| Playing five riffs at once, in the room, share of one core | 1.13% | 0.81% |
| The reverberation's part of that | 0.59% | 0.42% |

That was at every start until 0.3.0. Now the engine starts in about 0.04 s and renders what is asked for, 16 ms for a riff on one thread (30 at most). All 288 riffs in 4/4 with their other speeds would take 1.6 s and 1,055 MB.

## Good to know

- **Riffs on demand**: `rg_load` renders riffs, on any thread but the one that plays; `rg_keep` forgets those not used for the longest time, never one that is in the song, a lead-in or being listened to. The game keeps at most 128 MB besides what the song needs. While a riff is not there yet, its track goes on with the one before. Opening a song and exporting wait for everything; hovering does not. Shapes and matches come from the same threads (`take_news`, asked every frame). The kit has to outlive the engine.
- **The book**: a riff is a name, a family, a length, and up to six lines of an instrument with what it plays. A line that does not fill its bars, or a note no recording is near enough for, keeps the engine from starting, so a mistake shows in every test. Levels are in `rg_render_riff`, measured to match the riffs that were there: within 2 dB of their family, but up to 2.6 dB quieter for a few percussion riffs, whose peaks leave no more room.
- **Long songs**: a full one (1,024 bars on eight tracks) is a file of 591 KB, written in 84 ms and read in 149 ms. Exported as nine files of 656 MB each it takes 104 s, without needing memory for it: the song is rendered twice, once to measure and once to write. 300 steps of undo are kept.
- **Double time** (`RG_DOUBLE_TIME`, 2048) renders the same hits half as far apart; notes are not transposed. A four-bar riff fills two bars, a two-bar riff one.

- **Time signatures**: an engine is made for 3 or 4 beats in a bar and has only the riffs of that kind. Changing it makes everything anew, so the player has to be stopped and started (`main.gd`, `_set_beats`). Riffs in four cannot be played in three, which is why a song with riffs in it is not converted.
- **The room** (`rg_room.c`) is a wooden hall of 13 × 9 × 5 m, worked out from its size and from tables of how much its surfaces swallow in each octave; nothing in it is recorded. It falls by 60 dB in 1.0 s at middle frequencies. Two parts:
  - *First reflections*: mirror images up to three walls deep, within 55 ms, for two microphones. They depend on the place, so each riff gets those of its family when it is rendered.
  - *Reverberation*: the same for everybody, so all tracks go into it together while playing (`rg_tail`, in blocks of 10.7 ms at 48 kHz; it never allocates). It starts one block after the sound, and delays nothing. An export runs it once for each track, so that the track files still add up to the song.
  - Distances are in `k_places`, from 1.8 m for basses to 5 m for strings. `EARLY` and `LATE` say how much of the room is mixed in with the recordings, which were made close by. These two are not calculated: they were set so that there is about as much as in the old reverbs. The author listened on 2 January 2027 and kept them. Compared with the sound itself, drums have -20 dB of room (-22 before), basses -17 (almost none before), percussion -14 (-21), chords and leads -12 (-14), world instruments -11 (-16), strings and winds -9 (-14).
  - The levels in `rg_render_riff` were set again so that every riff is as loud in the room as it was before, within 0.2 dB on average. Echoes that are part of a riff's rhythm stayed.
  - The user's own sounds sit where the drums are. They get only the reverberation, not the reflections, because recordings usually have some room in them already.
  - `rg_set_room` sets the amount, 0 to 2. The Room slider shows it as 0 to 200%; 100% is the amount the author approved.
- **Matches**: two things are measured over four bars, a sixteenth at a time. Clashing: notes of one riff that sound with notes a semitone away, or out of tune, in the other. Crowding: both are loud in the same bands at the same time. The limits are in `rg_match_of`. They were set so that built-in riffs in the right key pass and the same riffs moved by a semitone mostly do not. Of 36,288 pairs from different families in 4/4, 31,775 are good, 3,691 workable, 776 allowable and 46 do not work. Nobody has compared the colours with what an ear says. The marks on the shelf leave out tracks of the same family, as if the riff replaced them; the frame on the grid counts everything.
- **One family to a track** is a rule of `song.gd` (`takes`). Songs from before it keep their mixed tracks, which still take anything.
- **Swapping** two bars for four: the new riff takes the whole phrase if nothing else is in it; otherwise the old one stays there. Four for two: it comes twice.
- **Riff references**: an id, plus `RG_HALF_TIME` (1024) for a two-bar riff at half speed, or `RG_DOUBLE_TIME` (2048) for any at twice the speed. `Song.HALF_TIME` and `Song.DOUBLE_TIME` must be the same; a test compares them. Built-in riffs have ids below 512, so there is room for 127 more before the numbering has to change.
- **Lead-ins**: `song.gd` decides which blocks get one (the first of each riff on a track, unless it is at the very start); the engine plays it in the second half of the bar before, and turns down whatever the track is playing meanwhile.
- **Export** makes an engine of its own, always at 48 kHz, on a worker thread with a copy of the song; the one that plays is not touched. Sixteen bars on eight tracks, as nine files, take 1.6 s. There is no limiter in that path: one gain for the whole song, taken from the loudest sample of the mix or of any track, goes to every file. A step is a whole number of frames, so the exact tempo is 107.995 BPM: 0.1 s off after the longest song.
- **The user's own sounds** are riffs 512 to 527. A cut is taken apart into what is held and what is struck (median filters over its spectrum). The held part is stretched with a phase vocoder, and the struck part is copied from hit to hit, so that drums stay sharp: hits land within 2 ms, and a chord keeps its purity to -42 dB. Fitting four bars takes 0.11 s on eight threads, 0.17 s with the C loops; finding the beat takes 8 ms for a loop and 40 ms for a song. Everything is brought to -21 LUFS, about as loud as the built-in riffs. The engine takes a new version of a sound while it plays and fades between the two; old ones are freed later, outside the audio thread.
- **How well it hears the beat**: of 210 loops made from the built-in riffs at various tempos, 183 were cut exactly right; of 75 longer recordings the tempo was right in all, the beat in 68, and the first beat of the bar in 60. These are our own riffs: real recordings by others will do worse at times, which is what the window is for.
- **Media Foundation** is loaded only when a file is read, because Windows "N" editions lack it. MP3 and M4A files have some silence added by the encoder; it is trimmed by ear, so a loop from one is exact to about 0.3%, where WAV and FLAC are exact to the sample.
- **Riffs are kept as 16-bit** with a scale of their own, which halves the memory: about 1.2 MB for each.
- **Song files** come in four versions. A song without tracks 5 to 8, lead-ins or half time is written as version 1, which 0.2.0 and earlier also open. Otherwise it is version 2, and they say it was made by a newer version. With sounds of the user's own, or in 3/4 (`"beats": 3`), it is version 3: the text, a zero byte, and then the recordings as 16-bit stereo, one after the other, if there are any. About 1 to 3 MB for each sound. Version 4 is for songs of more than 16 bars, double time, or another amount of room. Riffs from 123 on do not raise the version; 0.3.0 says of such a song that it uses a riff it does not have.
- **The version** is written once, in `game/project.godot`.
- **The recordings** are not in the repository. `riff_kit.bin`, made from them, is. To change it: `python tools/fetch_samples.py`, then `uv run tools/make_kit.py` (needs ffmpeg).
- **Godot 4.8 crashes at the end of a project's first import** if it meets an extension only then; any extension, and the second import is fine. `CMakeLists.txt` lists the extension beforehand, which avoids it. Two Godots must not open the project at once either.
- **After a new Godot version**: run `make_licences.gd` again, and change the commit of godot-cpp in `CMakeLists.txt`.
- **Songs from Explorer** come as `RiffGraph.exe -- "song"`. Without the `--` Godot would take the path for itself.
- **Unsaved work** is copied every second, if it changed, to `%APPDATA%\Riff Graph\recovery`, and removed when it is saved or the game is closed on purpose. Each open game claims a file of its own with a mutex. Windows drops the claim however the game ends, so a file without a claim is lost work, and the next start opens it as unsaved. A damaged one is set aside as `.unreadable`.
- **Identity**: `Oberon.RiffGraph` is the mutex, the window's AppUserModelID and the one of the shortcut. It is in `main.gd` and in `RiffGraph.iss`.

## Tests

- `build.ps1` – Release 36 of 36: the engine in 26 groups, among them 20,000 damaged sound kits and the assembly against the C; three of them once more with the C loops; and seven steps with Godot (import, arrangement, song files, balance, export, own sounds, recovery). The last one starts a second game and kills it in the middle of an edit. `build.ps1 Debug` – 29 of 29, the engine only. 0.2.0 was also built and passed from a fresh copy in another folder; this has not been repeated since.
- `tests\play.ps1` – the whole game with simulated mouse and keys: 191 checks, passed at 1280 × 720, 1280 × 800 (the size the window opens at) and 1700 × 1000 (`-Resolution`). Its six parts run at the same time, each in a game of its own, in under a minute; `-Parts swaps` runs one.
- `installer\test.ps1` – a trial installer with its own name, identity and file type: 20 of 20 for 0.3.0.

The last two use real windows on a desktop of their own, so nothing appears on the screen. The play test measures sound and timing as they happen: run it with nothing heavy beside it, or those checks can fail.

## Known gaps

- Riffs 123 to 384, double time and the Room slider were only measured; nobody has listened to them yet. Riffs 49 to 122, lead-ins and half time: the author has listened to the whole, but not reported on each of them.
- The changes since 0.3.0 have not been through an installer yet.
- `riff_kit.bin` is 64 MB. GitHub warns above 50 and refuses above 100.
- While playing, the engine ends in a soft limiter, and full songs reach it (distortion about -26 dB). Exported files do without, so they can sound a little quieter than the game.
- Recovery was tried by killing the game, not with a real shutdown of Windows or a power cut. The last second of work can be lost.
- Windows' own file windows are replaced in the play test, so the ones for export have not been seen working.
- The sampler was tried with recordings made from this program's own riffs, in WAV, MP3, FLAC and M4A, not yet with a wide range of other people's music. Nobody has listened to the results yet.
- Undo does not cover volume, or what is done in the window for a sound, and a changed mute does not count as unsaved.
- Not tried with a screen reader or high contrast; the grid needs a mouse.
- Made larger on dense screens when it starts, but this has not been seen on one.
- Not signed, so SmartScreen may warn.
- Godot reports one leaked object on exit while music is playing. It is its own playback handle, and harmless.
