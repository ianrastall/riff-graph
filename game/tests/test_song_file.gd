extends SceneTree
## Saving and opening. Run: godot --headless --path game --script tests/test_song_file.gd

const BARS: PackedInt32Array = [0, 1, 2, 4] # riff id = 1, 2 or 4 bars long
const RIFFS := [{"name": "One"}, {"name": "Say \"two\""}, {"name": "Four"}]
var _failed := 0


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func _initialize() -> void:
	var temporary := DirAccess.create_temp("riff-graph") # deletes itself afterwards
	var folder := temporary.get_current_dir()
	var blocks: Array[Vector3i] = [Vector3i(3, 12, 3), Vector3i(0, 0, 2), Vector3i(0, 2, 1)]
	var muted: Array[bool] = [false, true, false, false, false, false, false, false]
	var volumes: Array[int] = [100, 0, 125, 45, 100, 100, 100, 100]
	var text := SongFile.to_text(blocks, muted, volumes, Song.all_off(), RIFFS)
	var path := folder.path_join("Été 日本 #1.riffgraph")
	check(SongFile.write(path, text), "a song saves, whatever letters are in its name")
	var back := SongFile.read(path, BARS)
	check(not back.has("error") and back.muted == muted and back.volumes == volumes, "it opens again with its mutes and volumes")
	blocks.sort()
	check(back.get("blocks") == blocks, "and every block is where it was")
	check(SongFile.to_text(back.blocks, back.muted, back.volumes, back.leads, RIFFS) == text, "saving it again gives the same file")
	check(SongFile.write(path, SongFile.to_text([], muted, volumes, Song.all_off(), RIFFS)) and SongFile.read(path, BARS).blocks.is_empty(), "saving over it replaces it, even with an empty song")
	check(DirAccess.get_files_at(folder).size() == 1, "no leftovers in the folder")
	check(not SongFile.write(folder.path_join("nowhere/x.riffgraph"), text), "saving to a missing folder reports failure")
	check(SongFile.read(folder.path_join("gone.riffgraph"), BARS).has("error"), "a missing file is refused")

	# A save that cannot finish must leave the old song alone.
	SongFile.write(path, text)
	DirAccess.make_dir_absolute(path + ".saving")
	check(not SongFile.write(path, "new") and FileAccess.get_file_as_string(path) == text, "a failed save keeps the last good one")
	DirAccess.remove_absolute(path + ".saving")

	# Exactly what the first version with saving wrote.
	var old := '{\n  "app": "Riff Graph",\n  "version": 1,\n  "muted": [false,true,false,false],\n  "blocks": [\n    {"track": 1, "bar": 3, "riff": 2, "name": "Dusty Kit"}\n  ]\n}\n'
	var opened := SongFile.parse(old, BARS)
	check(opened.get("blocks") == [Vector3i(0, 2, 2)] and opened.get("volumes") == Song.full_volumes() and opened.get("muted") == muted, "songs saved before volumes existed open at full volume")

	# The later four tracks came with version 2. Songs that do not use them still open in older games.
	check('"version": 1' in text and '"volume": [100,0,125,45]' in text, "a song on the first four tracks is written as before")
	var quiet := Song.full_volumes()
	quiet[7] = 30
	var hushed := Song.all_off()
	hushed[5] = true
	var on_last: Array[Vector3i] = [Vector3i(0, 0, 1), Vector3i(7, 4, 2)]
	var slow: Array[Vector3i] = [Vector3i(0, 4, 2 + Song.HALF_TIME), Vector3i(1, 0, 2)]
	var off := Song.all_off()
	for song: Array in [[on_last, off, Song.full_volumes(), off], [blocks, hushed, Song.full_volumes(), off], [blocks, off, quiet, off], [blocks, off, Song.full_volumes(), hushed], [slow, off, Song.full_volumes(), off]]:
		var eight := SongFile.to_text(song[0], song[1], song[2], song[3], RIFFS)
		var got := SongFile.parse(eight, BARS)
		check('"version": 2' in eight and got.get("blocks") == song[0] and got.get("muted") == song[1] and got.get("volumes") == song[2] and got.get("leads") == song[3], "a song that uses later tracks, lead-ins or half time keeps everything")
	var newer := SongFile.to_text(slow, off, quiet, hushed, RIFFS)

	var bad := {
		"too loud": text.replace("125", "126"), "three volumes": text.replace("100,0,125,45", "100,0,125"),
		"a volume in words": text.replace("125", '"loud"'), "no volume list": text.replace("[100,0,125,45]", "50"),
		"nothing": "", "not JSON": "hello", "a list": "[]", "cut short": text.left(text.length() / 2),
		"another app": text.replace("Riff Graph", "Other"), "no mutes": text.replace("muted", "x"),
		"track 0": text.replace('"track": 1', '"track": 0'), "track 9": text.replace('"track": 1', '"track": 9'),
		"half a bar": text.replace('"bar": 3', '"bar": 3.5'), "words for numbers": text.replace('"bar": 3', '"bar": "3"'),
		"an overlap": text.replace('"bar": 3', '"bar": 2'), "past the end": text.replace('"bar": 13', '"bar": 14'),
		"track 5 of 4": text.replace('"track": 1', '"track": 5'), "the wrong number of tracks": text.replace('"version": 1', '"version": 2'),
		"half time in words": newer.replace('"half_time": true', '"half_time": "yes"'), "half time of a four": newer.replace('"riff": 2, "half_time"', '"riff": 3, "half_time"'),
		"half time past the end": newer.replace('"bar": 5', '"bar": 15'), "half time over another": newer.replace('"bar": 1,', '"bar": 4,').replace('"track": 2', '"track": 1'),
		"no lead-ins": newer.replace("lead_in", "x"), "seven lead-ins": newer.replace('"lead_in": [false,', '"lead_in": ['), "a lead-in in numbers": newer.replace('"lead_in": [false', '"lead_in": [0'),
		"riff 0": text.replace('"riff": 1,', '"riff": 0,'), "a huge number": text.replace('"bar": 3', '"bar": 1e300'),
		"blocks that are not blocks": '{"app":"Riff Graph","version":1,"muted":[false,false,false,false],"blocks":[7]}',
	}
	for what: String in bad:
		check(SongFile.parse(bad[what], BARS).has("error"), "refused: " + what)
	check("newer" in SongFile.parse(text.replace('"version": 1', '"version": 5'), BARS).get("error", ""), "a newer file says so")
	check("riff" in SongFile.parse(text.replace('"riff": 3', '"riff": 4'), BARS).get("error", ""), "an unknown riff says so")

	# Three beats in a bar: riff 4 is such a one.
	var both := PackedInt32Array([0, 1, 2, 4, -2])
	var waltz: Array[Vector3i] = [Vector3i(0, 2, 4)]
	var with_four := RIFFS + [{"name": "Waltz", "bars": 2, "family": 0, "beats": 3}]
	var three := SongFile.to_text(waltz, off, Song.full_volumes(), off, with_four, {}, 3)
	var heard := SongFile.parse(three, both)
	check(heard.get("blocks") == waltz and heard.get("beats") == 3 and '"version": 3' in three and back.beats == 4, "a song in three comes back in three")
	check(SongFile.parse(three.replace('"beats": 3', '"beats": 4'), both).has("error") and SongFile.parse(three.replace('"beats": 3', '"beats": 5'), both).has("error"), "its riffs are refused in four, and other time signatures altogether")

	# Longer than sixteen bars, up to a song that is full.
	var far: Array[Vector3i] = [Vector3i(0, 14, 2), Vector3i(3, 16, 1)]
	var long_text := SongFile.to_text(far, off, Song.full_volumes(), off, RIFFS)
	check('"version": 4' in long_text and SongFile.parse(long_text, BARS).get("blocks") == far, "a song longer than sixteen bars comes back whole")
	var fast: Array[Vector3i] = [Vector3i(0, 3, 2 + Song.DOUBLE_TIME), Vector3i(0, 4, 3 + Song.DOUBLE_TIME)]
	var fast_text := SongFile.to_text(fast, off, Song.full_volumes(), off, RIFFS)
	check('"version": 4' in fast_text and SongFile.parse(fast_text, BARS).get("blocks") == fast, "so does one in double time")
	check(SongFile.parse(fast_text.replace('"double_time": true', '"double_time": true, "half_time": true'), BARS).has("error") and SongFile.parse(fast_text.replace('"double_time": true', '"double_time": 1'), BARS).has("error") and SongFile.parse(fast_text.replace('"version": 4', '"version": 3'), BARS).has("error"), "a riff has one speed")
	check(SongFile.parse(long_text.replace('"version": 4', '"version": 2'), BARS).has("error") and SongFile.parse(long_text.replace('"bar": 17', '"bar": 1025'), BARS).has("error"), "but not from an older game, nor past the longest there is")
	var full: Array[Vector3i] = []
	for i in Song.TRACKS * Song.BARS:
		full.append(Vector3i(i / Song.BARS, i % Song.BARS, 1))
	var t0 := Time.get_ticks_msec()
	var full_text := SongFile.to_text(full, off, Song.full_volumes(), off, [{"name": "A name as long as any", "bars": 1, "family": 0}])
	var t1 := Time.get_ticks_msec()
	check(full_text.length() < SongFile.BIGGEST and SongFile.parse(full_text, BARS).get("blocks") == full, "the fullest song there can be fits: %d KB, %d ms to write and %d ms to read" % [full_text.length() / 1024, t1 - t0, Time.get_ticks_msec() - t1])

	var dry := SongFile.to_text(blocks, off, Song.full_volumes(), off, RIFFS, {}, 4, 35)
	check('"version": 4' in dry and '"room": 35' in dry and SongFile.parse(dry, BARS).get("room") == 35 and back.room == Song.ROOM and not "room" in text, "how much of the room there is, is kept")
	check(SongFile.parse(dry.replace('"room": 35', '"room": 201'), BARS).has("error") and SongFile.parse(dry.replace('"room": 35', '"room": "big"'), BARS).has("error"), "but only what can be")

	# Random damage is either refused or still a legal song; it never crashes.
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	var legal := true
	for i in 3000:
		var bytes: PackedByteArray = [text, newer, fast_text][i % 3].to_ascii_buffer()
		for k in rng.randi_range(1, 4):
			bytes[rng.randi_range(0, bytes.size() - 1)] = rng.randi_range(32, 126)
		var got := SongFile.parse(bytes.get_string_from_ascii(), BARS)
		if not got.has("error"):
			for b: Vector3i in got.blocks:
				legal = legal and b.x in range(8) and Song.bars_of(b.z, BARS) > 0 and b.y >= 0 and b.y + Song.bars_of(b.z, BARS) <= Song.BARS
	check(legal, "3000 randomly damaged files never give an illegal song")
	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)
