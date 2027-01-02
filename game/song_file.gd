class_name SongFile
## Songs on disk: short, readable JSON. Tracks and bars count from 1, as on screen.
## A file is checked completely before any of it is used.

const EXTENSION := "riffgraph"
const VERSION := 4 ## 4: longer than 16 bars, or with riffs in double time, or with more or less of the room. 3: with sounds of the player's own; their recordings follow the text, after a zero byte; or in three
const SPEED_WORDS := {0: "", Song.HALF_TIME: ' "half_time": true,', Song.DOUBLE_TIME: ' "double_time": true,'}
const FIRST_BARS := 16 ## before version 4
const FIRST_TRACKS := 4 ## version 1 had this many
const BIGGEST := 1 << 22 ## bytes of text; the longest song, full of short riffs, is under 1 MB
const BIGGEST_SOUNDS := 1 << 28


static func to_text(blocks: Array[Vector3i], muted: Array[bool], volumes: Array[int], leads: Array[bool], riffs: Array, sounds := {}, beats := 4, room := Song.ROOM) -> String:
	var sorted := blocks.duplicate()
	sorted.sort() # by track, then bar: the same song always gives the same text
	var lines := PackedStringArray()
	var old := not leads.has(true)
	var newest := room != Song.ROOM
	for b in sorted:
		newest = newest or b.y >= FIRST_BARS or Song.speed_of(b.z) == Song.DOUBLE_TIME
		# The number is what counts; the name is there for people reading the file.
		var id := Song.plain(b.z)
		if sounds.has(id):
			lines.append('    {"track": %d, "bar": %d, "sound": %d,%s "name": %s}' % [b.x + 1, b.y + 1, id - Sounds.FIRST + 1, SPEED_WORDS[Song.speed_of(b.z)], JSON.stringify(sounds[id].name)])
			continue
		lines.append('    {"track": %d, "bar": %d, "riff": %d,%s "name": %s}' % [b.x + 1, b.y + 1, id, SPEED_WORDS[Song.speed_of(b.z)], JSON.stringify(riffs[id - 1].name)])
		old = old and b.z == id and b.x < FIRST_TRACKS
	# A song that uses nothing newer stays a version 1 file, which older games open too.
	for t in range(FIRST_TRACKS, Song.TRACKS):
		old = old and not muted[t] and volumes[t] == 100
	old = old and sounds.is_empty() and beats == 4 and not newest
	var recordings := PackedStringArray()
	for id: int in sounds:
		recordings.append(Sounds.to_line(id, sounds[id]))
	var count := FIRST_TRACKS if old else Song.TRACKS
	return '{\n  "app": "Riff Graph",\n  "version": %d,\n  "muted": %s,\n  "volume": %s,%s%s%s%s\n  "blocks": [\n%s\n  ]\n}\n' % [
		1 if old else (4 if newest else (2 if sounds.is_empty() and beats == 4 else 3)), JSON.stringify(muted.slice(0, count)), JSON.stringify(volumes.slice(0, count)),
		"" if old else '\n  "lead_in": %s,' % JSON.stringify(leads),
		"" if beats == 4 else '\n  "beats": %d,' % beats,
		"" if room == Song.ROOM else '\n  "room": %d,' % room,
		"" if sounds.is_empty() else '\n  "sounds": [\n%s\n  ],' % ",\n".join(recordings), ",\n".join(lines)]


## The whole file: the text, and the recordings of the player's sounds {id: Sounds.Sound}.
static func to_bytes(blocks: Array[Vector3i], muted: Array[bool], volumes: Array[int], leads: Array[bool], riffs: Array, sounds: Dictionary, beats := 4, room := Song.ROOM) -> PackedByteArray:
	var kept := {}
	var ids := sounds.keys()
	ids.sort() # the same song always gives the same file
	for id: int in ids:
		kept[id] = Sounds.excerpt(sounds[id])
	var bytes := to_text(blocks, muted, volumes, leads, riffs, kept, beats, room).to_utf8_buffer()
	if not kept.is_empty():
		bytes.append(0)
		for s: Sounds.Sound in kept.values():
			bytes.append_array(s.pcm)
	return bytes


## {"blocks", "muted", "volumes", "leads", "sounds", "beats", "room"}, or {"error"} with words for the player.
static func parse(text: String, riff_bars: PackedInt32Array, recordings := PackedByteArray()) -> Dictionary:
	var damaged := {"error": "it is damaged, or is not a Riff Graph song."}
	var json := JSON.new()
	if json.parse(text) != OK or not json.data is Dictionary:
		return damaged
	var data: Dictionary = json.data
	if not data.get("app") is String or data.app != "Riff Graph" or not whole(data.get("version"), 1, 1 << 30):
		return damaged
	if int(data.version) > VERSION:
		return {"error": "it was made by a newer version of Riff Graph."}
	var count := FIRST_TRACKS if int(data.version) == 1 else Song.TRACKS
	var last := FIRST_BARS if int(data.version) < 4 else Song.BARS
	var sounds := {}
	var beats := 4
	var room := Song.ROOM
	if int(data.version) >= 4:
		if not whole(data.get("room", float(Song.ROOM)), 0, Song.MOST_ROOM):
			return damaged
		room = int(data.get("room", float(Song.ROOM)))
	if int(data.version) >= 3:
		if not whole(data.get("beats", 4.0), 3, 4):
			return damaged
		beats = int(data.get("beats", 4.0))
		sounds = Sounds.from_lines(data.get("sounds", []), recordings, beats)
		if sounds.has("error"):
			return damaged
	elif not recordings.is_empty():
		return damaged
	# The built-in riffs, and this song's own sounds in place of any others.
	riff_bars = Song.bars_for(riff_bars.slice(0, Sounds.FIRST), beats)
	riff_bars.resize(Sounds.FIRST + Sounds.MOST)
	for id: int in sounds:
		riff_bars[id] = sounds[id].bars
	if not data.get("blocks") is Array or not data.get("muted") is Array or data.muted.size() != count:
		return damaged

	var muted := Song.all_off()
	for t in count:
		if not data.muted[t] is bool:
			return damaged
		muted[t] = data.muted[t]
	var volumes := Song.full_volumes() # songs from before volumes existed have none
	if data.has("volume"):
		if not data.volume is Array or data.volume.size() != count:
			return damaged
		for t in count:
			if not whole(data.volume[t], 0, Song.LOUDEST):
				return damaged
			volumes[t] = int(data.volume[t])
	var leads := Song.all_off()
	if count == Song.TRACKS:
		if not data.get("lead_in") is Array or data.lead_in.size() != count:
			return damaged
		for t in count:
			if not data.lead_in[t] is bool:
				return damaged
			leads[t] = data.lead_in[t]
	var blocks: Array[Vector3i] = []
	var used := {}
	for b: Variant in data.blocks:
		if not b is Dictionary or not whole(b.get("track"), 1, count) or not whole(b.get("bar"), 1, last) or not whole(b.get("sound" if b.has("sound") else "riff"), 1, 1 << 30):
			return damaged
		if not b.has("sound") and (int(b.riff) >= Sounds.FIRST or not riff_bars[int(b.riff)]):
			return {"error": "it uses a riff this version does not have."}
		if b.has("sound") and not sounds.has(Sounds.FIRST + int(b.sound) - 1):
			return damaged
		var which: int = Sounds.FIRST + int(b.sound) - 1 if b.has("sound") else int(b.riff)
		var half: Variant = b.get("half_time", false)
		var double: Variant = b.get("double_time", false)
		if not half is bool or not double is bool or (double and int(data.version) < 4):
			return damaged
		var block := Vector3i(int(b.track) - 1, int(b.bar) - 1, which + (Song.HALF_TIME if half else 0) + (Song.DOUBLE_TIME if double else 0))
		var bars := Song.bars_of(block.z, riff_bars)
		if not bars:
			return damaged
		for bar in range(block.y, block.y + bars):
			if bar >= last or used.has(Vector2i(block.x, bar)):
				return damaged
			used[Vector2i(block.x, bar)] = true
		blocks.append(block)
	return {"blocks": blocks, "muted": muted, "volumes": volumes, "leads": leads, "sounds": sounds, "beats": beats, "room": room}


static func read(path: String, riff_bars: PackedInt32Array) -> Dictionary:
	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		return {"error": "the file could not be read."}
	if file.get_length() > BIGGEST + BIGGEST_SOUNDS:
		return {"error": "it is damaged, or is not a Riff Graph song."}
	return parse_bytes(file.get_buffer(file.get_length()), riff_bars)


static func parse_bytes(bytes: PackedByteArray, riff_bars: PackedInt32Array) -> Dictionary:
	var end := bytes.slice(0, BIGGEST + 1).find(0)
	if end < 0 and bytes.size() > BIGGEST:
		return {"error": "it is damaged, or is not a Riff Graph song."}
	if end < 0:
		return parse(bytes.get_string_from_utf8(), riff_bars)
	return parse(bytes.slice(0, end).get_string_from_utf8(), riff_bars, bytes.slice(end + 1))


## Writes beside the old file and then swaps, so a failure never costs the last good save.
static func write(path: String, text: String) -> bool:
	return write_bytes(path, text.to_utf8_buffer())


static func write_bytes(path: String, bytes: PackedByteArray) -> bool:
	var draft := path + ".saving"
	var file := FileAccess.open(draft, FileAccess.WRITE)
	if file == null:
		return false
	var ok := file.store_buffer(bytes)
	file.close()
	ok = ok and FileAccess.get_file_as_bytes(draft) == bytes
	ok = ok and DirAccess.rename_absolute(draft, path) == OK
	if not ok and FileAccess.file_exists(draft):
		DirAccess.remove_absolute(draft)
	return ok


static func whole(v: Variant, lowest: int, highest: int) -> bool:
	return v is float and v == floorf(v) and v >= lowest and v <= highest
