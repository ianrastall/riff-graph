extends SceneTree
## The player's own sounds, from a file on disk to a song file. Run: godot --headless --path game --script tests/test_sounds.gd

var _failed := 0


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	check(Sounds.FIRST == RiffSound.FIRST_ID and Sounds.MOST == RiffSound.MOST, "the game and the engine number sounds alike")
	check(Sounds.tempo_in("Pad 90bpm.wav") == 90.0 and Sounds.tempo_in("loop_127.5 BPM_Am") == 127.5 and Sounds.tempo_in("take 12") == 0.0 and Sounds.tempo_in("1990bpm") == 0.0 and Sounds.tempo_in("999bpm") == 0.0, "a tempo in a file's name is understood")
	var temporary := DirAccess.create_temp("riff-graph-sounds")
	var folder := temporary.get_current_dir()
	var engine := RiffEngine.new()
	engine.setup(48000.0, FileAccess.get_file_as_bytes("res://riff_kit.bin"), 4)
	var riffs := engine.get_riffs()
	var bars := PackedInt32Array([0])
	for info: Dictionary in riffs:
		bars.append(info.bars if info.beats == 4 else -info.bars)

	# A recording to work with: four bars of a song of our own, without the bar it rings out in.
	var source := Song.new(bars)
	source.place(0, 0, 1)
	source.place(0, 2, 1)
	source.place(1, 0, 6)
	var wav := folder.path_join("Été 1_loop.wav")
	check(SongExport.new(source, Song.all_off(), Song.full_volumes(), Song.all_off()).write({RiffEngine.ALL_TRACKS: wav}) == "", "a recording is made")
	var bytes := FileAccess.get_file_as_bytes(wav)
	bytes.resize(44 + 4 * 16 * 6667 * 6)
	bytes.encode_u32(4, bytes.size() - 8)
	bytes.encode_u32(40, bytes.size() - 44)
	SongFile.write_bytes(wav, bytes)

	var sounds := Sounds.new(engine, 48000.0)
	var news := []
	sounds.imported.connect(func(id: int, steady: bool, _short: bool) -> void: news.append([id, steady]))
	sounds.refused.connect(func(path: String, why: String) -> void: news.append([path, why]))
	sounds.import(wav)
	await _settle(sounds)
	check(news == [[Sounds.FIRST, true]], "it is read, and its beat is found")
	var s: Sounds.Sound = sounds.all[Sounds.FIRST]
	check(s.name == "Été 1 loop" and s.bars == 4 and s.rate == 48000 and absf(s.tempo() - 108.0) < 0.1 and s.start < 500, "name, tempo, beginning and length are right (%.2f BPM)" % s.tempo())
	check(engine.get_riff_shape(Sounds.FIRST, 80).size() == 80 and sounds.shape.size() == 80, "the engine has it")
	var junk := folder.path_join("junk.mp3")
	SongFile.write(junk, "this is not music")
	news.clear()
	sounds.import(junk)
	sounds.import(folder.path_join("nowhere.wav"))
	await _settle(sounds)
	check(news.size() == 2 and news[0][1] is String and news[1][1] is String and sounds.all.size() == 1, "what cannot be read is refused, with a reason")

	# The same loop of two bars at 97.3 BPM in each kind of file.
	for kind: String in ["flac", "mp3", "m4a"]:
		var found := RiffSound.read_file(ProjectSettings.globalize_path("res://").path_join("../tests/sounds/loop." + kind).simplify_path())
		if found.has("error"):
			check(false, "%s: %s" % [kind, found.error])
			continue
		var heard := RiffSound.listen(found.pcm, found.rate, 0.0, found.padded, 4)
		var tempo: float = heard.bars * 240.0 * found.rate / heard.length
		check(heard.steady and absf(tempo - 97.27) < 0.3 and heard.start < found.rate * 0.08, "%s files are read, and their beat is found (%.2f BPM from %.0f ms)" % [kind, tempo, heard.start * 1000.0 / found.rate])

	# Changes: quick ones, one after the other, end with the last.
	for i in 30:
		s.cut(1000 * i, s.length, 2 if i % 2 else 4)
		sounds.fit(Sounds.FIRST)
	await _settle(sounds)
	check(s.bars == 2 and sounds.shape.size() == 40 and engine.get_riff_shape(Sounds.FIRST + Song.HALF_TIME, 80).size() == 80, "after many changes the last one counts")
	s.cut(-500, 10, 2, 40)
	check(s.start == 0 and s.semitones == 12 and RiffSound.is_cut(s.pcm, s.rate, s.start, s.length, s.bars, s.semitones, 4), "a cut that cannot be becomes the nearest one that can")

	# In songs: blocks follow when a sound gets longer or goes.
	var song := Song.new(bars)
	var id := Sounds.FIRST
	song.place(0, 0, id)
	check(song.blocks.is_empty(), "a sound that is not there cannot be placed")
	song.set_sound_bars(id, 2)
	for bar in [0, 2, 6, 12]:
		song.place(0, bar, id)
	song.place(0, 14, 1)
	song.place(1, 4, id + Song.HALF_TIME)
	song.set_sound_bars(id, 4)
	var left := song.blocks.duplicate()
	left.sort()
	check(left == [Vector3i(0, 0, id), Vector3i(0, 14, 1), Vector3i(1, 4, id)], "when a 2 becomes a 4, blocks stay where there is room for them")
	while song.can_undo():
		song.undo()
		var used := {}
		var clean := true
		for b in song.blocks:
			for bar in range(b.y, b.y + song.length(b.z)):
				clean = clean and not used.has(Vector2i(b.x, bar)) and bar < Song.BARS
				used[Vector2i(b.x, bar)] = true
		if not clean:
			check(false, "every step that is undone is a possible song")
	while song.can_redo():
		song.redo()
	song.set_sound_bars(id, 0)
	check(song.blocks == [Vector3i(0, 14, 1)], "when it goes, its blocks go")
	song.undo()
	check(not song.blocks.any(func(b: Vector3i) -> bool: return Sounds.is_id(b.z)), "and undo does not bring them back without it")

	# On disk.
	s.cut(20000, 100000, 2, -3)
	s.name = 'A "b" \\ ß'
	var other := Sounds.Sound.new()
	other.name = "Short"
	other.pcm.resize(400)
	other.rate = 44100
	other.cut(0, 200000, 2, 0)
	var all := {id + 5: other, id: s}
	var blocks: Array[Vector3i] = [Vector3i(7, 2, id + Song.HALF_TIME), Vector3i(0, 0, 3), Vector3i(1, 2, id + 5)]
	blocks.sort()
	var off := Song.all_off()
	var full := Song.full_volumes()
	var file := SongFile.to_bytes(blocks, off, full, off, riffs, all)
	var path := folder.path_join("With sounds.riffgraph")
	check(SongFile.write_bytes(path, file) and file.size() < (100000 + 2 * 48000) * 4 + 3000, "the song file holds the cut and a second on either side")
	var back := SongFile.read(path, bars)
	check(not back.has("error") and back.blocks == blocks and back.sounds.keys() == [id, id + 5], "blocks and sounds come back%s" % back.get("error", ""))
	if back.has("error"):
		quit(1)
		return
	var t: Sounds.Sound = back.sounds[id]
	check(t.name == s.name and t.length == s.length and t.bars == 2 and t.semitones == -3 and t.pcm.slice(t.start * 4, t.start * 4 + 4000) == s.pcm.slice(s.start * 4, s.start * 4 + 4000), "with the same cut of the same recording")
	check(Sounds.made_from(t, 48000.0).get_shape(500) == Sounds.made_from(s, 48000.0).get_shape(500), "and the same sound")
	check(SongFile.to_bytes(back.blocks, off, full, off, riffs, back.sounds) == file, "saving it again gives the same file")
	check(SongFile.to_bytes(blocks.slice(0, 1), off, full, off, riffs, {}).get_string_from_utf8().contains('"version": 1'), "a song without sounds is still one that older games open")
	var wrong := 0
	var tries := 0
	for damage: Callable in [
		func(b: PackedByteArray) -> PackedByteArray: return b.slice(0, b.size() - 4),
		func(b: PackedByteArray) -> PackedByteArray: return b + PackedByteArray([0, 0, 0, 0]),
		func(b: PackedByteArray) -> PackedByteArray: return b.slice(0, b.find(0)),
		func(b: PackedByteArray) -> PackedByteArray: return _with(b, '"length": 100000', '"length": 1'),
		func(b: PackedByteArray) -> PackedByteArray: return _with(b, '"length": 100000', '"length": -5'),
		func(b: PackedByteArray) -> PackedByteArray: return _with(b, '"semitones": -3', '"semitones": -13'),
		func(b: PackedByteArray) -> PackedByteArray: return _with(b, '"rate": 48000', '"rate": 0'),
		func(b: PackedByteArray) -> PackedByteArray: return _with(b, '{"sound": 6, "name"', '{"sound": 1, "name"'),
		func(b: PackedByteArray) -> PackedByteArray: return _with(b, '"bar": 3, "sound": 6', '"bar": 3, "sound": 7'),
		func(b: PackedByteArray) -> PackedByteArray: return _with(b, '"version": 3', '"version": 2'),
	]:
		tries += 1
		var damaged: PackedByteArray = damage.call(file)
		if damaged == file or not SongFile.parse_bytes(damaged, bars).has("error"):
			print("      number ", tries, " was not noticed")
			wrong += 1
	check(wrong == 0, "damaged files are refused")
	seed(5)
	var head := file.find(0)
	for i in 300: # nothing to check but that it goes on
		var b := file.slice(0, head + 1 + randi() % 3000)
		b[randi() % head] = randi() % 128
		SongFile.parse_bytes(b, bars)
	check(true, "and none of them stops the game")

	sounds.start_from(back.sounds)
	await _settle(sounds)
	check(sounds.ids() == [id, id + 5], "another song brings its own")
	for i in Sounds.MOST - 2:
		sounds.all[sounds.free_id()] = other
	news.clear()
	sounds.import(wav)
	await _settle(sounds)
	check(news.size() == 1 and "Remove one" in str(news[0][1]), "the seventeenth is refused")
	sounds.import(wav)
	sounds.start_from({})
	news.clear()
	await _settle(sounds)
	await create_timer(0.5).timeout
	check(sounds.all.is_empty() and news.is_empty(), "what is still being read when the song changes is dropped")

	# In a sound file.
	song = Song.new(bars)
	song.set_sound_bars(id, 2)
	song.place(3, 0, id)
	var mix := folder.path_join("mix.wav")
	check(SongExport.new(song, off, full, off, {id: s}).write({RiffEngine.ALL_TRACKS: mix}) == "" and RiffSound.peaks(RiffSound.read_file(mix).pcm, 0, 100000, 1)[0] > 0.2, "export has them")
	sounds.finish()
	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)


static func _with(file: PackedByteArray, old: String, new: String) -> PackedByteArray:
	var at := file.find(0)
	return file.slice(0, at).get_string_from_utf8().replace(old, new).to_utf8_buffer() + file.slice(at)


func _settle(sounds: Sounds) -> void:
	await process_frame
	while sounds.is_reading() or sounds.is_fitting():
		await process_frame
