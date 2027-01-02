class_name SongExport
## A song as WAV files. Everything here can run on a thread of its own, on a copy of the song.

const EXTENSION := "wav"
const RATE := 48000.0 ## whatever the sound card uses

var song: Song ## a copy
var muted: Array[bool]
var volumes: Array[int]
var leads: Array[bool]
var sounds: Dictionary ## id -> Sounds.Sound


func _init(from: Song, its_muted: Array[bool], its_volumes: Array[int], its_leads: Array[bool], its_sounds := {}) -> void:
	song = from.with_blocks(from.blocks)
	muted = its_muted.duplicate()
	volumes = its_volumes.duplicate()
	leads = its_leads.duplicate()
	for b in song.blocks: # only those that are heard
		if its_sounds.has(Song.plain(b.z)):
			sounds[Song.plain(b.z)] = its_sounds[Song.plain(b.z)].copy()


## Gives an engine every block and lead-in of a song.
static func tell(engine: RiffEngine, what: Song, its_leads: Array[bool]) -> void:
	for track in Song.TRACKS:
		for bar in Song.BARS:
			var b := what.block_at(track, bar)
			engine.set_cell(track, bar, b.z, 0 if b == Song.NONE else bar - b.y)
	tell_leads(engine, what, its_leads)
	engine.set_loop_bars(what.loop_bars())


static func tell_leads(engine: RiffEngine, what: Song, its_leads: Array[bool]) -> void:
	for track in Song.TRACKS:
		var into := {} # bar before -> riff
		if its_leads[track]:
			for b in what.lead_ins(track):
				into[b.y - 1] = b.z
		for bar in Song.BARS:
			engine.set_lead(track, bar, into.get(bar, 0))


## Squared, so the slider feels even to the ear.
static func gain(percent: int) -> float:
	return pow(percent / 100.0, 2.0)


## Tracks that can be heard, from 0.
func tracks() -> Array[int]:
	var found: Array[int] = []
	for t in Song.TRACKS:
		if not muted[t] and volumes[t] > 0 and song.blocks.any(func(b: Vector3i) -> bool: return b.x == t):
			found.append(t)
	return found


## "Bass"; or "Bass 2" for the second track of them, "Track 3" for an empty one.
static func track_name(what: Song, track: int) -> String:
	var sort := what.sort_on(track)
	if sort == Song.MIXED:
		return "Mixed"
	if sort == Song.ANY:
		return "My sounds" if what.main_riff(track) and not what.families.is_empty() else "Track %d" % (track + 1)
	var before := range(track).filter(func(t: int) -> bool: return what.sort_on(t) == sort).size()
	return Style.FAMILY_NAMES[sort] + (" %d" % (before + 1) if before else "")


## Where each track goes: {track: path}.
func track_paths(folder: String, name: String) -> Dictionary:
	var paths := {}
	for t in tracks():
		paths[t] = folder.path_join("%s - %d %s.%s" % [name, t + 1, track_name(song, t), EXTENSION])
	return paths


## Writes {track: path}; track RiffEngine.ALL_TRACKS is the whole song. Gives "" or the path that failed.
func write(paths: Dictionary) -> String:
	var engine := RiffEngine.new()
	if not engine.setup(RATE, FileAccess.get_file_as_bytes("res://riff_kit.bin"), song.beats):
		return paths.values()[0]
	if not Sounds.give(sounds, engine, RATE):
		return paths.values()[0]
	tell(engine, song, leads)
	for t in Song.TRACKS:
		engine.set_muted(t, muted[t])
		engine.set_volume(t, gain(volumes[t]))
	var sounds := engine.record(PackedInt32Array(paths.keys()))
	for i in paths.size():
		var path: String = paths.values()[i]
		if i >= sounds.size() or sounds[i].is_empty() or not SongFile.write_bytes(path, sounds[i]):
			return path
	return ""
