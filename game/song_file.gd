class_name SongFile
## Songs on disk: short, readable JSON. Tracks and bars count from 1, as on screen.
## A file is checked completely before any of it is used.

const EXTENSION := "riffgraph"
const VERSION := 1
const BIGGEST := 1 << 20 ## bytes; a full song is under 10 KB


static func to_text(blocks: Array[Vector3i], muted: Array[bool], volumes: Array[int], riffs: Array) -> String:
	var sorted := blocks.duplicate()
	sorted.sort() # by track, then bar: the same song always gives the same text
	var lines := PackedStringArray()
	for b in sorted:
		# The number is what counts; the name is there for people reading the file.
		lines.append('    {"track": %d, "bar": %d, "riff": %d, "name": %s}' % [b.x + 1, b.y + 1, b.z, JSON.stringify(riffs[b.z - 1].name)])
	return '{\n  "app": "Riff Graph",\n  "version": %d,\n  "muted": %s,\n  "volume": %s,\n  "blocks": [\n%s\n  ]\n}\n' % [
		VERSION, JSON.stringify(muted), JSON.stringify(volumes), ",\n".join(lines)]


## {"blocks", "muted", "volumes"}, or {"error"} with words for the player.
static func parse(text: String, riff_bars: PackedInt32Array) -> Dictionary:
	var damaged := {"error": "it is damaged, or is not a Riff Graph song."}
	var json := JSON.new()
	if json.parse(text) != OK or not json.data is Dictionary:
		return damaged
	var data: Dictionary = json.data
	if not data.get("app") is String or data.app != "Riff Graph" or not _whole(data.get("version"), 1, 1 << 30):
		return damaged
	if int(data.version) > VERSION:
		return {"error": "it was made by a newer version of Riff Graph."}
	if not data.get("blocks") is Array or not data.get("muted") is Array or data.muted.size() != Song.TRACKS:
		return damaged

	var muted: Array[bool] = []
	for m: Variant in data.muted:
		if not m is bool:
			return damaged
		muted.append(m)
	var volumes: Array[int] = [100, 100, 100, 100] # songs from before volumes existed have none
	if data.has("volume"):
		if not data.volume is Array or data.volume.size() != Song.TRACKS:
			return damaged
		for t in Song.TRACKS:
			if not _whole(data.volume[t], 0, Song.LOUDEST):
				return damaged
			volumes[t] = int(data.volume[t])
	var blocks: Array[Vector3i] = []
	var used := {}
	for b: Variant in data.blocks:
		if not b is Dictionary or not _whole(b.get("track"), 1, Song.TRACKS) or not _whole(b.get("bar"), 1, Song.BARS) or not _whole(b.get("riff"), 1, 1 << 30):
			return damaged
		if int(b.riff) >= riff_bars.size():
			return {"error": "it uses a riff this version does not have."}
		var block := Vector3i(int(b.track) - 1, int(b.bar) - 1, int(b.riff))
		for bar in range(block.y, block.y + riff_bars[block.z]):
			if bar >= Song.BARS or used.has(Vector2i(block.x, bar)):
				return damaged
			used[Vector2i(block.x, bar)] = true
		blocks.append(block)
	return {"blocks": blocks, "muted": muted, "volumes": volumes}


static func read(path: String, riff_bars: PackedInt32Array) -> Dictionary:
	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		return {"error": "the file could not be read."}
	if file.get_length() > BIGGEST:
		return {"error": "it is damaged, or is not a Riff Graph song."}
	return parse(file.get_buffer(file.get_length()).get_string_from_utf8(), riff_bars)


## Writes beside the old file and then swaps, so a failure never costs the last good save.
static func write(path: String, text: String) -> bool:
	var draft := path + ".saving"
	var file := FileAccess.open(draft, FileAccess.WRITE)
	if file == null:
		return false
	var ok := file.store_string(text)
	file.close()
	ok = ok and FileAccess.get_file_as_string(draft) == text
	ok = ok and DirAccess.rename_absolute(draft, path) == OK
	if not ok and FileAccess.file_exists(draft):
		DirAccess.remove_absolute(draft)
	return ok


static func _whole(v: Variant, lowest: int, highest: int) -> bool:
	return v is float and v == floorf(v) and v >= lowest and v <= highest
