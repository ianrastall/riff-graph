extends SceneTree
## Rules of the arrangement. Run: godot --headless --path game --script tests/test_song.gd

var _failed := 0


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func _initialize() -> void:
	var s := Song.new(PackedInt32Array([0, 1, 2, 4])) # riff id = 1, 2 or 4 bars long
	s.place(0, 14, 3)
	check(s.block_at(0, 12) == Vector3i(0, 12, 3) and s.block_at(0, 15) == s.block_at(0, 12), "a riff dropped near the end is pulled back onto the grid")
	check(s.loop_bars() == 16, "the loop reaches the last block")
	s.place(0, 13, 1)
	check(s.blocks == [Vector3i(0, 13, 1)], "a new block replaces whatever it overlaps")
	s.undo()
	check(s.blocks == [Vector3i(0, 12, 3)], "undo restores the replaced block")
	s.redo()
	check(s.blocks == [Vector3i(0, 13, 1)] and not s.can_redo(), "redo puts it back")
	s.clear()
	check(s.blocks.is_empty() and s.loop_bars() == 4, "an empty song still loops four bars")
	s.undo()
	check(s.blocks.size() == 1, "clear can be undone")

	s.begin_edit()
	for bar in 5:
		s.place(2, bar, 1)
	s.end_edit()
	check(s.blocks.size() == 6, "a drag paints several blocks")
	s.undo()
	check(s.blocks.size() == 1, "one undo takes back the whole drag")
	s.place(1, 0, 2)
	check(not s.can_redo(), "a new edit clears redo")

	var count := [0]
	s.changed.connect(func() -> void: count[0] += 1)
	s.place(1, 0, 2)
	s.erase_at(3, 3)
	s.place(9, 0, 1)
	s.place(0, 0, 99)
	check(count[0] == 0 and s.blocks.size() == 2, "edits that change nothing leave no trace")
	s.place(1, 8, 1)
	check(count[0] == 1 and s.loop_bars() == 16, "one edit announces itself once")

	# Random editing must never leave overlapping or overhanging blocks.
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var sound := true
	for i in 3000:
		match rng.randi_range(0, 5):
			0: s.erase_at(rng.randi_range(0, 3), rng.randi_range(0, 15))
			1: s.undo()
			2: s.redo()
			_: s.place(rng.randi_range(0, 3), rng.randi_range(0, 15), rng.randi_range(1, 3))
		var used := {}
		for b in s.blocks:
			for bar in range(b.y, b.y + s.riff_bars[b.z]):
				if used.has(Vector2i(b.x, bar)) or bar >= Song.BARS:
					sound = false
				used[Vector2i(b.x, bar)] = true
	check(sound, "3000 random edits never overlap or overhang")
	quit(_failed)
