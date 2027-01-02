class_name SongExport
## A song as WAV files. Everything here can run on a thread of its own, on a copy of the song.

const EXTENSION := "wav"
const RATE := 48000.0 ## whatever the sound card uses

static var _kit := PackedByteArray()

var song: Song ## a copy
var muted: Array[bool]
var volumes: Array[int]
var leads: Array[bool]
var room: int
var sounds: Dictionary ## id -> Sounds.Sound
var progress := 0.0 ## 0 to 1; for another thread to read
var stopped := false ## for another thread to set: nothing is kept


func _init(from: Song, its_muted: Array[bool], its_volumes: Array[int], its_leads: Array[bool], its_sounds := {}, its_room := Song.ROOM) -> void:
	room = its_room
	song = from.with_blocks(from.blocks)
	muted = its_muted.duplicate()
	volumes = its_volumes.duplicate()
	leads = its_leads.duplicate()
	for b in song.blocks: # only those that are heard
		if its_sounds.has(Song.plain(b.z)):
			sounds[Song.plain(b.z)] = its_sounds[Song.plain(b.z)].copy()


## The recordings that all riffs are made of; held once for all engines.
static func kit() -> PackedByteArray:
	if _kit.is_empty():
		_kit = FileAccess.get_file_as_bytes("res://riff_kit.bin")
	return _kit


## Gives an engine every block and lead-in of a song.
static func tell(engine: RiffEngine, what: Song, its_leads: Array[bool]) -> void:
	var into := PackedInt32Array() # like Song.cells: the riff that leads in during each bar
	into.resize(what.cells.size())
	for track in Song.TRACKS:
		if its_leads[track]:
			for b in what.lead_ins(track):
				into[track * Song.BARS + b.y - 1] = b.z
	engine.set_song(what.cells, into, what.loop_bars())


## Squared, so the slider feels even to the ear.
static func gain(percent: int) -> float:
	return pow(percent / 100.0, 2.0)


## Tracks that can be heard, from 0.
func tracks() -> Array[int]:
	var found: Array[int] = []
	for t in Song.TRACKS:
		if not muted[t] and volumes[t] > 0 and song.main_riff(t):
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
	if not engine.setup(RATE, kit(), song.beats):
		return paths.values()[0]
	if not Sounds.give(sounds, engine, RATE):
		return paths.values()[0]
	tell(engine, song, leads)
	engine.set_room(room / 100.0)
	for t in Song.TRACKS:
		engine.set_muted(t, muted[t])
		engine.set_volume(t, gain(volumes[t]))
	return _write(engine, paths)


## Each file is written beside its place, and moved there once all of them are complete.
func _write(engine: RiffEngine, paths: Dictionary) -> String:
	var files: Array[FileAccess] = []
	var failed := ""
	for path: String in paths.values():
		files.append(FileAccess.open(path + ".saving", FileAccess.WRITE))
		if files[-1] == null and not failed:
			failed = path
	if not failed and not engine.record():
		failed = paths.values()[0]
	if not failed:
		progress = 0.0
		while progress < 0.5 and not stopped:
			progress = engine.record_listen() * 0.5
		if stopped:
			failed = paths.values()[0]
		var size := engine.record_size()
		for i in paths.size():
			if failed or not engine.record_has(paths.keys()[i]) or not files[i].store_buffer(engine.record_head()):
				failed = failed if failed else paths.values()[i]
		while not failed:
			if stopped:
				failed = paths.values()[0]
				break
			var parts := engine.record_next(PackedInt32Array(paths.keys()))
			if parts.is_empty():
				break
			for i in parts.size():
				if not files[i].store_buffer(parts[i]):
					failed = paths.values()[i]
			progress = 0.5 + 0.5 * files[0].get_position() / size
		for i in files.size():
			files[i].flush()
			if files[i].get_length() != size and not failed:
				failed = paths.values()[i]
	files.clear() # closes them
	for path: String in paths.values():
		if not failed and DirAccess.rename_absolute(path + ".saving", path) != OK:
			failed = path
		if FileAccess.file_exists(path + ".saving") and failed:
			DirAccess.remove_absolute(path + ".saving")
	return failed
