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
	var muted: Array[bool] = [false, true, false, false]
	var volumes: Array[int] = [100, 0, 125, 45]
	var text := SongFile.to_text(blocks, muted, volumes, RIFFS)
	var path := folder.path_join("Été 日本 #1.riffgraph")
	check(SongFile.write(path, text), "a song saves, whatever letters are in its name")
	var back := SongFile.read(path, BARS)
	check(not back.has("error") and back.muted == muted and back.volumes == volumes, "it opens again with its mutes and volumes")
	blocks.sort()
	check(back.get("blocks") == blocks, "and every block is where it was")
	check(SongFile.to_text(back.blocks, back.muted, back.volumes, RIFFS) == text, "saving it again gives the same file")
	check(SongFile.write(path, SongFile.to_text([], muted, volumes, RIFFS)) and SongFile.read(path, BARS).blocks.is_empty(), "saving over it replaces it, even with an empty song")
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
	check(opened.get("blocks") == [Vector3i(0, 2, 2)] and opened.get("volumes") == [100, 100, 100, 100], "songs saved before volumes existed open at full volume")

	var bad := {
		"too loud": text.replace("125", "126"), "three volumes": text.replace("100,0,125,45", "100,0,125"),
		"a volume in words": text.replace("125", '"loud"'), "no volume list": text.replace("[100,0,125,45]", "50"),
		"nothing": "", "not JSON": "hello", "a list": "[]", "cut short": text.left(text.length() / 2),
		"another app": text.replace("Riff Graph", "Other"), "no mutes": text.replace("muted", "x"),
		"track 0": text.replace('"track": 1', '"track": 0'), "track 9": text.replace('"track": 1', '"track": 9'),
		"half a bar": text.replace('"bar": 3', '"bar": 3.5'), "words for numbers": text.replace('"bar": 3', '"bar": "3"'),
		"an overlap": text.replace('"bar": 3', '"bar": 2'), "past the end": text.replace('"bar": 13', '"bar": 14'),
		"riff 0": text.replace('"riff": 1,', '"riff": 0,'), "a huge number": text.replace('"bar": 3', '"bar": 1e300'),
		"blocks that are not blocks": '{"app":"Riff Graph","version":1,"muted":[false,false,false,false],"blocks":[7]}',
	}
	for what: String in bad:
		check(SongFile.parse(bad[what], BARS).has("error"), "refused: " + what)
	check("newer" in SongFile.parse(text.replace('"version": 1', '"version": 2'), BARS).get("error", ""), "a newer file says so")
	check("riff" in SongFile.parse(text.replace('"riff": 3', '"riff": 4'), BARS).get("error", ""), "an unknown riff says so")

	# Random damage is either refused or still a legal song; it never crashes.
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	var legal := true
	for i in 3000:
		var bytes := text.to_ascii_buffer()
		for k in rng.randi_range(1, 4):
			bytes[rng.randi_range(0, bytes.size() - 1)] = rng.randi_range(32, 126)
		var got := SongFile.parse(bytes.get_string_from_ascii(), BARS)
		if not got.has("error"):
			for b: Vector3i in got.blocks:
				legal = legal and b.x in range(4) and b.z in range(1, 4) and b.y >= 0 and b.y + BARS[b.z] <= 16
	check(legal, "3000 randomly damaged files never give an illegal song")
	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)
