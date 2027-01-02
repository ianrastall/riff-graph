# Riff Graph 0.3.0 – handoff

1 January 2027. Game, sound engine, song files, installer; 0.1.1 adds recovery of unsaved work. 0.2.0 adds 16 riffs (33 to 48) on recordings not used before. Published at <https://github.com/ianrastall/riff-graph>.

**On the way to 0.3.0** (branch `eight-tracks`): done and not yet released: eight tracks; riffs that snap to multiples of their own length; eight families with a tray that shows one at a time; 22 more riffs (49 to 70); lead-ins; half time; the balance window; assembly for the inner loops; export as WAV; the user's own sounds; 52 more riffs (71 to 122), 21 of them drums in 4/4 and 31 in 3/4; songs in 3/4; tracks that hold one family; swapping a riff everywhere on its track; colours for what goes together; one calculated room for everything. To release: the author listens first, then the picture in `docs/`. The version is already 0.3.0, and since 1 January 2027 an unpublished 0.3.0 is installed on the author's computer, so that it can be listened to; the published one must be installed over it. That copy was last updated on 2 January 2027 and has everything listed here.

## How it fits together

| Folder | Holds |
| --- | --- |
| `core/` | The sound engine, plain C17. `rg_core.c` mixes and keeps time; `rg_riffs.c` writes and renders the riffs; `rg_kit.c` looks up recorded notes; `rg_dsp.c` has the inner loops in C and chooses between them and `asm/x64/dsp.asm`; `rg_sound.c` finds the beat in a user's recording and fits it to the song; `rg_match.c` measures how well two riffs go together (`rg_spectra.c` has the spectra for both); `rg_room.c` is the room everything is played in; `rg_export.c` turns a song into WAV files; `rg_threads.c` builds the riffs on up to sixteen threads. It never locks or allocates while playing. |
| `extension/` | C++23. `riff_engine.cpp` gives Godot the engine as an audio stream. `riff_sound.cpp` reads sound files with Windows Media Foundation and hands them to `rg_sound.c`. `desktop.cpp` tells Windows who the window is, and holds claims on names. |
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
| Starting the engine for 4/4, 91 riffs with their half-time versions, sixteen threads | 0.62 s | 0.40 s |
| Playing five riffs at once, in the room, share of one core | 1.13% | 0.81% |
| The reverberation's part of that | 0.59% | 0.42% |

For 3/4 starting takes 0.14 s. Before the room it was about 0.50 s and 0.13 s on eight threads, measured the same way.

## Good to know

- **Time signatures**: an engine is made for 3 or 4 beats in a bar and has only the riffs of that kind. Changing it makes everything anew, so the player has to be stopped and started (`main.gd`, `_set_beats`). Riffs in four cannot be played in three, which is why a song with riffs in it is not converted.
- **The room** (`rg_room.c`) is a wooden hall of 13 × 9 × 5 m, worked out from its size and from tables of how much its surfaces swallow in each octave; nothing in it is recorded. It falls by 60 dB in 1.0 s at middle frequencies. Two parts:
  - *First reflections*: mirror images up to three walls deep, within 55 ms, for two microphones. They depend on the place, so each riff gets those of its family when it is rendered.
  - *Reverberation*: the same for everybody, so all tracks go into it together while playing (`rg_tail`, in blocks of 10.7 ms at 48 kHz; it never allocates). It starts one block after the sound, and delays nothing. An export runs it once for each track, so that the track files still add up to the song.
  - Distances are in `k_places`, from 1.8 m for basses to 5 m for strings. `EARLY` and `LATE` say how much of the room is mixed in with the recordings, which were made close by. These two are not calculated: they were set so that there is about as much as in the old reverbs. The author listened on 2 January 2027 and kept them. Compared with the sound itself, drums have -20 dB of room (-22 before), basses -17 (almost none before), percussion -14 (-21), chords and leads -12 (-14), world instruments -11 (-16), strings and winds -9 (-14).
  - The levels in `rg_render_riff` were set again so that every riff is as loud in the room as it was before, within 0.2 dB on average. Echoes that are part of a riff's rhythm stayed.
  - The user's own sounds sit where the drums are. They get only the reverberation, not the reflections, because recordings usually have some room in them already.
  - `rg_set_room` sets the amount, 0 to 2. The game has no control for it yet, and always uses 1.
- **Matches**: two things are measured over four bars, a sixteenth at a time. Clashing: notes of one riff that sound with notes a semitone away, or out of tune, in the other. Crowding: both are loud in the same bands at the same time. The limits are in `rg_match_of`. They were set so that built-in riffs in the right key pass and the same riffs moved by a semitone mostly do not. Of 3,458 pairs from different families in 4/4, 2,988 are good, 376 workable, 88 allowable and 6 do not work, all six of them a drum kit with percussion. Nobody has compared the colours with what an ear says. The marks on the shelf leave out tracks of the same family, as if the riff replaced them; the frame on the grid counts everything.
- **One family to a track** is a rule of `song.gd` (`takes`). Songs from before it keep their mixed tracks, which still take anything.
- **Swapping** two bars for four: the new riff takes the whole phrase if nothing else is in it; otherwise the old one stays there. Four for two: it comes twice.
- **Riff references**: an id, plus `RG_HALF_TIME` (1024) for a two-bar riff at half speed. `Song.HALF_TIME` must be the same; a test compares them.
- **Lead-ins**: `song.gd` decides which blocks get one (the first of each riff on a track, unless it is at the very start); the engine plays it in the second half of the bar before, and turns down whatever the track is playing meanwhile.
- **Export** makes an engine of its own, always at 48 kHz, on a worker thread with a copy of the song; the one that plays is not touched. Sixteen bars on eight tracks, as nine files, take 1.1 s and up to about 500 MB meanwhile. There is no limiter in that path: one gain for the whole song, taken from the loudest sample of the mix or of any track, goes to every file. A step is a whole number of frames, so the exact tempo is 107.995 BPM: 2 ms off after the longest song.
- **The user's own sounds** are riffs 512 to 527. A cut is taken apart into what is held and what is struck (median filters over its spectrum). The held part is stretched with a phase vocoder, and the struck part is copied from hit to hit, so that drums stay sharp: hits land within 2 ms, and a chord keeps its purity to -42 dB. Fitting four bars takes 0.11 s on eight threads, 0.17 s with the C loops; finding the beat takes 8 ms for a loop and 40 ms for a song. Everything is brought to -21 LUFS, about as loud as the built-in riffs. The engine takes a new version of a sound while it plays and fades between the two; old ones are freed later, outside the audio thread.
- **How well it hears the beat**: of 210 loops made from the built-in riffs at various tempos, 183 were cut exactly right; of 75 longer recordings the tempo was right in all, the beat in 68, and the first beat of the bar in 60. These are our own riffs: real recordings by others will do worse at times, which is what the window is for.
- **Media Foundation** is loaded only when a file is read, because Windows "N" editions lack it. MP3 and M4A files have some silence added by the encoder; it is trimmed by ear, so a loop from one is exact to about 0.3%, where WAV and FLAC are exact to the sample.
- **Riffs are kept as 16-bit** with a scale of their own, which halves the memory: about 245 MB for everything in 4/4 and 59 MB in 3/4.
- **Song files** come in three versions. A song without tracks 5 to 8, lead-ins or half time is written as version 1, which 0.2.0 and earlier also open. Otherwise it is version 2, and they say it was made by a newer version. With sounds of the user's own, or in 3/4 (`"beats": 3`), it is version 3: the text, a zero byte, and then the recordings as 16-bit stereo, one after the other, if there are any. About 1 to 3 MB for each sound.
- **The version** is written once, in `game/project.godot`.
- **The recordings** are not in the repository. `riff_kit.bin`, made from them, is. To change it: `python tools/fetch_samples.py`, then `uv run tools/make_kit.py` (needs ffmpeg).
- **Godot 4.8 crashes at the end of a project's first import** if it meets an extension only then; any extension, and the second import is fine. `CMakeLists.txt` lists the extension beforehand, which avoids it. Two Godots must not open the project at once either.
- **After a new Godot version**: run `make_licences.gd` again, and change the commit of godot-cpp in `CMakeLists.txt`.
- **Songs from Explorer** come as `RiffGraph.exe -- "song"`. Without the `--` Godot would take the path for itself.
- **Unsaved work** is copied every second, if it changed, to `%APPDATA%\Riff Graph\recovery`, and removed when it is saved or the game is closed on purpose. Each open game claims a file of its own with a mutex. Windows drops the claim however the game ends, so a file without a claim is lost work, and the next start opens it as unsaved. A damaged one is set aside as `.unreadable`.
- **Identity**: `Oberon.RiffGraph` is the mutex, the window's AppUserModelID and the one of the shortcut. It is in `main.gd` and in `RiffGraph.iss`.

## Tests

- `build.ps1` – Release 36 of 36: the engine in 26 groups, among them 20,000 damaged sound kits and the assembly against the C; three of them once more with the C loops; and seven steps with Godot (import, arrangement, song files, balance, export, own sounds, recovery). The last one starts a second game and kills it in the middle of an edit. `build.ps1 Debug` – 29 of 29, the engine only. 0.2.0 was also built and passed from a fresh copy in another folder; this has not been repeated since.
- `tests\play.ps1` – the whole game with simulated mouse and keys: 161 checks, passed at 1280 × 720, 1280 × 800 (the size the window opens at) and 1700 × 1000 (`-Resolution`). Its five parts run at the same time, each in a game of its own, in under a minute; `-Parts swaps` runs one.
- `installer\test.ps1` – a trial installer with its own name, identity and file type: 20 of 20 for 0.3.0.

The last two use real windows on a desktop of their own, so nothing appears on the screen. The play test measures sound and timing as they happen: run it with nothing heavy beside it, or those checks can fail.

## Known gaps

- Nobody has listened to riffs 49 to 122, lead-ins or half time yet: they were checked by measurement only.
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
