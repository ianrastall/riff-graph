class_name Recovery
extends RefCounted
## A safety copy of unsaved work, for when the game ends without asking: a crash, or Windows shutting down.
##
## Each open game has a slot, which is a file and a claim on it. Windows drops the claim however the
## game ends, so a file in a slot nobody claims is work that was lost.

const SLOTS := 16

var _folder := ""
var _file := "" ## of our slot; empty before start(), or if there is no slot to be had
var _kept := PackedByteArray() ## what the file holds; empty if there is none


func _init(folder := "user://recovery") -> void:
	_folder = folder


## Takes a slot, by preference one with lost work. Gives {} if nothing was lost, what was lost as
## {"path", "blocks", "muted", "volumes", "leads", "sounds"}, or {"error"} if it cannot be read.
func start(riff_bars: PackedInt32Array) -> Dictionary:
	DirAccess.make_dir_recursive_absolute(_folder)
	for n in SLOTS:
		var file := _folder.path_join("recovery-%d.%s" % [n, SongFile.EXTENSION])
		if not RiffDesktop.claim(_claim_on(file)):
			continue # another game is open
		# A copy is checked before it replaces the last one. If the game ended between the two, it is still there.
		if not FileAccess.file_exists(file) and FileAccess.file_exists(file + ".saving"):
			DirAccess.rename_absolute(file + ".saving", file)
		if FileAccess.file_exists(file):
			if _file:
				RiffDesktop.release(_claim_on(_file))
			_file = file
			return _read(riff_bars)
		if _file:
			RiffDesktop.release(_claim_on(file))
		else:
			_file = file
	return {}


## Makes the safety copy hold this song. False if it could not be written.
func keep(path: String, song: PackedByteArray) -> bool:
	# An ordinary song file that also says where the song belongs.
	var bytes := ('{\n  "path": %s,\n' % JSON.stringify(path)).to_utf8_buffer()
	bytes.append_array(song.slice(2)) # without its own "{" and line end
	if bytes == _kept:
		return true
	if _file.is_empty() or not SongFile.write_bytes(_file, bytes):
		return false
	_kept = bytes
	return true


## Nothing is unsaved any more.
func drop() -> void:
	if not _kept.is_empty():
		DirAccess.remove_absolute(_file)
		_kept.clear()


## The game ends as it should.
func finish() -> void:
	drop()
	if _file:
		RiffDesktop.release(_claim_on(_file))
		_file = ""


func _read(riff_bars: PackedInt32Array) -> Dictionary:
	var found := SongFile.read(_file, riff_bars)
	if found.has("error"):
		DirAccess.rename_absolute(_file, _file + ".unreadable") # out of the way, but not thrown away
		return found
	_kept = FileAccess.get_file_as_bytes(_file)
	var end := _kept.find(0)
	var path: Variant = JSON.parse_string(_kept.slice(0, end if end >= 0 else _kept.size()).get_string_from_utf8()).get("path")
	found.path = path if path is String and path.get_extension().to_lower() == SongFile.EXTENSION else ""
	return found


func _claim_on(file: String) -> String:
	return "Oberon.RiffGraph.Recovery." + ProjectSettings.globalize_path(file).to_lower().md5_text()
