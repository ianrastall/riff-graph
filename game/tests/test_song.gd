extends SceneTree
## Rules of the arrangement. Run: godot --headless --path game --script tests/test_song.gd

var _failed := 0


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func _initialize() -> void:
	var s := Song.new(PackedInt32Array([0, 1, 2, 4])) # riff id = 1, 2 or 4 bars long
	s.place(0, 1022, 3)
	check(Song.BARS == 1024 and Song.BARS == RiffEngine.BARS and s.blocks == [Vector3i(0, 1020, 3)] and s.block_at(0, 1023) == s.blocks[0] and s.loop_bars() == 1024, "the last riff of the longest song ends where the song does")
	s.start_from([])
	s.place(0, 14, 3)
	check(s.block_at(0, 12) == Vector3i(0, 12, 3) and s.block_at(0, 15) == s.block_at(0, 12), "a riff goes to the line it belongs on")
	check(range(16).map(func(bar: int) -> int: return s.fit(bar, 3)) == [0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12], "a four-bar riff starts only where a phrase does")
	check([5, 6, 7, 15].map(func(bar: int) -> int: return s.fit(bar, 2)) == [4, 6, 6, 14] and s.fit(7, 1) == 7, "a two-bar riff starts on every second bar, and a one-bar riff on any")
	var older := Song.new(s.riff_bars)
	older.start_from([Vector3i(0, 1, 3)] as Array[Vector3i])
	older.place(1, 2, 2)
	older.undo()
	check(older.blocks == [Vector3i(0, 1, 3)], "a song from before that rule keeps its blocks where they were")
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

	# Half time: a two-bar riff that lasts four.
	var slow := 2 + Song.HALF_TIME
	var h := Song.new(s.riff_bars)
	check(h.length(slow) == 4 and h.length(2) == 2 and not h.length(3 + Song.HALF_TIME) and not h.length(Song.HALF_TIME) and not h.length(4) and not h.length(-1), "only a two-bar riff has a half time")
	h.place(0, 6, slow)
	check(h.blocks == [Vector3i(0, 4, slow)] and h.block_at(0, 7) == h.blocks[0], "in half time it is a four: it starts on a phrase and fills it")
	h.place(0, 6, 2)
	check(h.blocks == [Vector3i(0, 6, 2)], "its own speed is a different riff to the grid")

	var fast := 2 + Song.DOUBLE_TIME
	check(h.length(fast) == 1 and h.length(3 + Song.DOUBLE_TIME) == 2 and not h.length(1 + Song.DOUBLE_TIME) and not h.length(slow + Song.DOUBLE_TIME) and not h.length(Song.DOUBLE_TIME), "in double time a riff lasts half as long")
	h.place(0, 7, fast)
	h.place(0, 10, 3 + Song.DOUBLE_TIME)
	check(h.block_at(0, 7) == Vector3i(0, 7, fast) and h.block_at(0, 6) == Song.NONE and h.block_at(0, 11) == Vector3i(0, 10, 3 + Song.DOUBLE_TIME), "and can start on every line that it belongs on")

	# Lead-ins go before the first time a riff appears on a track, and nowhere else.
	h.clear()
	for b: Vector3i in [Vector3i(1, 8, 3), Vector3i(1, 4, 3), Vector3i(1, 2, 2), Vector3i(1, 12, slow), Vector3i(2, 0, 3), Vector3i(2, 8, 3), Vector3i(3, 4, 3)]:
		h.place(b.x, b.y, b.z)
	check(h.lead_ins(1) == [Vector3i(1, 2, 2), Vector3i(1, 4, 3)], "each riff is led into once, whatever the order it was placed in or its speed")
	check(h.lead_ins(2).is_empty(), "a riff that opens the song has nothing before it, and is not led into later")
	check(h.lead_ins(3) == [Vector3i(3, 4, 3)] and h.lead_ins(0).is_empty(), "every track counts for itself")

	_tracks_hold_one_sort()
	_swapping()

	# Random editing must never leave overlapping or overhanging blocks.
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var sound := true
	for i in 3000:
		match rng.randi_range(0, 5):
			0: s.erase_at(rng.randi_range(0, Song.TRACKS - 1), rng.randi_range(0, 40))
			1: s.undo()
			2: s.redo()
			_: s.place(rng.randi_range(0, Song.TRACKS - 1), rng.randi_range(0, 40), [1, 2, 3, slow, fast, 3 + Song.DOUBLE_TIME][rng.randi_range(0, 5)])
		sound = sound and agrees(s)
		var used := {}
		for b in s.blocks:
			for bar in range(b.y, b.y + s.length(b.z)):
				if used.has(Vector2i(b.x, bar)) or bar >= Song.BARS or b.y % s.length(b.z):
					sound = false
				used[Vector2i(b.x, bar)] = true
	check(sound, "3000 random edits never overlap, overhang or land off their lines")
	print("\n%s" % ("FAILED: %d" % _failed if _failed else "all passed"))
	quit(1 if _failed else 0)


## Whatever is swapped for whatever, blocks never overlap, also in old songs where they are not on their lines.
func _random_swaps() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 11
	var sound := true
	for round in 400:
		var s := _sorted_song()
		var start: Array[Vector3i] = []
		var bar := 0
		while bar < 30:
			var riff: int = [3, 4, 5][rng.randi_range(0, 2)] + Song.SPEEDS[rng.randi_range(0, 2)]
			if s.length(riff):
				start.append(Vector3i(0, bar, riff))
				bar += s.length(riff)
			bar += maxi(0, rng.randi_range(-3, 2))
		s.start_from(start)
		for i in 4:
			s.swap(0, rng.randi_range(3, 5), rng.randi_range(3, 5))
			var used := {}
			for b in s.blocks:
				for at in range(b.y, b.y + s.length(b.z)):
					sound = sound and not used.has(at)
					used[at] = true
			sound = sound and agrees(s)
	check(sound, "1600 random swaps never make blocks overlap")


## What is kept about the song is what its blocks say.
static func agrees(s: Song) -> bool:
	var fresh := s.with_blocks(s.blocks)
	if fresh.cells != s.cells or fresh.loop_bars() != s.loop_bars():
		return false
	for t in Song.TRACKS:
		if fresh.main_riff(t) != s.main_riff(t) or fresh.riffs_on(t) != s.riffs_on(t) or fresh.sort_on(t) != s.sort_on(t):
			return false
	return true


## Riffs 1 and 2 are two-bar drums, 3 and 4 four-bar basses, 5 a two-bar bass.
func _sorted_song() -> Song:
	var s := Song.new(PackedInt32Array([0, 2, 2, 4, 4, 2]), PackedInt32Array([-1, 0, 0, 1, 1, 1]))
	s.riff_bars.resize(Sounds.FIRST + Sounds.MOST)
	s.riff_bars[Sounds.FIRST] = 2
	return s


func _tracks_hold_one_sort() -> void:
	var s := _sorted_song()
	check(s.sort_on(0) == Song.ANY and s.takes(0, 1) and s.takes(0, 3), "an empty track takes anything")
	s.place(0, 0, 1)
	s.place(0, 4, 3)
	check(s.blocks == [Vector3i(0, 0, 1)] and s.sort_on(0) == 0 and not s.takes(0, 3) and s.takes(0, 2), "a track with drums takes drums only")
	s.place(0, 4, Sounds.FIRST)
	s.place(1, 0, Sounds.FIRST)
	check(s.blocks.size() == 3 and s.sort_on(1) == Song.ANY and s.takes(1, 3), "the player's own sounds go anywhere, and say nothing about the track")
	s.place(1, 4, 3)
	check(s.sort_on(1) == 1 and SongExport.track_name(s, 1) == "Bass" and SongExport.track_name(s, 0) == "Drums", "a track is called after what is on it")
	s.place(2, 0, 2)
	s.place(3, 0, Sounds.FIRST)
	check([2, 3, 4].map(func(t: int) -> String: return SongExport.track_name(s, t)) == ["Drums 2", "My sounds", "Track 5"], "a second one is numbered, and an empty one keeps its number")
	s.start_from([Vector3i(0, 0, 1), Vector3i(0, 4, 3)] as Array[Vector3i])
	check(s.sort_on(0) == Song.MIXED and s.takes(0, 2) and s.takes(0, 4) and SongExport.track_name(s, 0) == "Mixed", "a song from before keeps its mixed tracks, and they still take anything")
	check(Song.bars_for(PackedInt32Array([0, 4, -2, 2, -4]), 3) == PackedInt32Array([0, 0, 2, 0, 4]) and Song.bars_for(PackedInt32Array([0, 4, -2]), 4) == PackedInt32Array([0, 4, 0]), "a song has the riffs of its own time signature only")


func _swapping() -> void:
	var s := _sorted_song()
	for bar in [0, 2, 8]:
		s.place(0, bar, 1)
	s.place(0, 12, 1 + Song.HALF_TIME)
	s.place(0, 4, 2)
	s.place(1, 0, 1)
	var before := s.blocks.duplicate()
	check(s.main_riff(0) == 1 and s.count_of(0, 1) == 4 and s.main_riff(5) == 0, "a track knows which riff it has most of")
	check(s.swap(0, 1, 2) == 4, "every block of a riff is swapped at once")
	check(s.main_riff(1) == 1 and s.count_of(0, 1) == 0 and s.block_at(0, 12) == Vector3i(0, 12, 2 + Song.HALF_TIME) and s.block_at(0, 8) == Vector3i(0, 8, 2), "only on that track, each in its place and at its speed")
	s.undo()
	var back := s.blocks.duplicate()
	back.sort()
	before.sort()
	check(back == before, "one undo brings them all back")
	check(s.swap(0, 1, 3) == 0 and s.blocks.size() == before.size(), "drums that share their track with others are not swapped for a bass")

	s.start_from([Vector3i(0, 0, 3), Vector3i(0, 8, 3), Vector3i(0, 4, 4)] as Array[Vector3i])
	check(s.swap(0, 3, 5) == 2 and s.block_at(0, 2) == Vector3i(0, 2, 5) and s.blocks.size() == 5, "a two-bar riff comes twice for a four-bar one")
	check(s.swap(0, 5, 3) == 4 and s.blocks.size() == 3 and s.block_at(0, 3) == Vector3i(0, 0, 3), "and two of them become one again")
	s.start_from([Vector3i(0, 2, 5), Vector3i(0, 4, 5), Vector3i(0, 8, 5), Vector3i(0, 10, Sounds.FIRST)] as Array[Vector3i])
	check(s.swap(0, 5, 3) == 2 and s.block_at(0, 0) == Vector3i(0, 0, 3) and s.block_at(0, 4) == Vector3i(0, 4, 3) and s.block_at(0, 8) == Vector3i(0, 8, 5), "a four-bar riff needs its phrase to itself; otherwise the old one stays")
	s.start_from([Vector3i(0, 1, 5 + Song.DOUBLE_TIME), Vector3i(0, 2, 5 + Song.DOUBLE_TIME), Vector3i(0, 4, 5)] as Array[Vector3i])
	check(s.swap(0, 5, 3) == 3 and s.blocks.size() == 3 and s.block_at(0, 0) == Vector3i(0, 0, 3 + Song.DOUBLE_TIME) and s.block_at(0, 3) == Vector3i(0, 2, 3 + Song.DOUBLE_TIME) and s.block_at(0, 7) == Vector3i(0, 4, 3), "double time stays double time")
	check(s.swap(0, 3, 5) == 3 and s.blocks.size() == 6 and s.block_at(0, 3) == Vector3i(0, 3, 5 + Song.DOUBLE_TIME), "both ways")
	_random_swaps()
	s.start_from([Vector3i(0, 0, 1)] as Array[Vector3i])
	check(s.swap(0, 1, 3) == 1 and s.sort_on(0) == 1, "a track with one riff can become another sort of track")
	s.start_from([Vector3i(0, 0, 1), Vector3i(1, 0, 3), Vector3i(2, 4, 4), Vector3i(3, 0, 2)] as Array[Vector3i])
	check(s.heard_with(0, 0, 4) == PackedInt32Array([3, 2]) and s.heard_with(-1, 0, 16, 0) == PackedInt32Array([3, 4]), "it is known what is heard together")
