extends SceneTree
## Songs as WAV files. Run: godot --headless --path game --script tests/test_export.gd

var _failed := 0


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func _initialize() -> void:
	var temporary := DirAccess.create_temp("riff-graph-export")
	var folder := temporary.get_current_dir()
	var lengths := PackedInt32Array([0])
	var families := PackedInt32Array([-1])
	for info: Dictionary in RiffEngine.new().get_riffs():
		lengths.append(info.bars)
		families.append(info.family)
	var song := Song.new(lengths, families)
	song.place(0, 0, 1)
	song.place(2, 0, 11)
	song.place(4, 0, 54)
	song.place(5, 0, 6)
	song.place(6, 0, 7)
	var muted := Song.all_off()
	muted[5] = true
	var volumes := Song.full_volumes()
	volumes[2] = 50
	volumes[6] = 0
	var work := SongExport.new(song, muted, volumes, Song.all_off())
	check(work.tracks() == [0, 2, 4], "only tracks that can be heard are exported")
	var paths := work.track_paths(folder, "Été #1")
	check(paths == {0: folder.path_join("Été #1 - 1 Drums.wav"), 2: folder.path_join("Été #1 - 3 Chords.wav"), 4: folder.path_join("Été #1 - 5 Strings.wav")}, "each has a file named after the song and its track")

	song.clear() # an edit that comes while it is being written
	var whole := folder.path_join("whole.wav")
	paths[RiffEngine.ALL_TRACKS] = whole
	check(work.write(paths) == "", "all files are written")
	check(DirAccess.get_files_at(folder).size() == 4, "and nothing else")
	var sizes := {}
	for path: String in paths.values():
		sizes[FileAccess.get_file_as_bytes(path).size()] = true
	var bytes := FileAccess.get_file_as_bytes(whole)
	check(sizes.size() == 1 and bytes.size() == 44 + 5 * 16 * 6667 * 6, "all of them as long as the song, four bars, and one to ring out")
	check(bytes.slice(0, 4).get_string_from_ascii() == "RIFF" and bytes.decode_u32(24) == 48000 and bytes.decode_u16(34) == 24, "24-bit WAV at 48 kHz")
	var stream := AudioStreamWAV.load_from_buffer(bytes)
	check(stream != null and absf(stream.get_length() - 5 * 16 * 6667 / 48000.0) < 0.001 and stream.stereo, "that Godot's own reader understands")

	var dry := folder.path_join("dry.wav")
	check(SongExport.new(work.song, muted, volumes, Song.all_off(), {}, 0).write({RiffEngine.ALL_TRACKS: dry}) == "" and FileAccess.get_file_as_bytes(dry) != bytes, "a song with no room around it is another sound")
	DirAccess.remove_absolute(dry)

	var alone := SongExport.new(song, muted, volumes, Song.all_off())
	check(alone.tracks().is_empty(), "an empty song has nothing to export")
	check(work.write({0: folder.path_join("nowhere/x.wav")}) == folder.path_join("nowhere/x.wav"), "a file that cannot be written is named")
	check(FileAccess.get_file_as_bytes(whole) == bytes, "and the others are left alone")
	work.stopped = true
	check(work.write({0: folder.path_join("x.wav")}) != "" and DirAccess.get_files_at(folder).size() == 4, "one that is stopped leaves nothing behind")
	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)
