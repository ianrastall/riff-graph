extends SceneTree
## Plays the real game with real input events and checks what is heard and stored.
## tests/play.ps1 runs its parts side by side; --resolution WxH tries other sizes.
## Run: godot --path game --audio-driver Dummy --script tests/playtest.gd -- <screenshot folder> [basics|views|files|sounds|swaps|long]

var _failed := 0
var _shots := ""
var main: Control
var _at := Vector2.ZERO ## the simulated mouse; the real one may be anywhere


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func frames(n := 3) -> void:
	for i in n:
		await process_frame


func seconds(s: float) -> void:
	await create_timer(s).timeout


func move(to: Vector2, held := 0) -> void:
	_at = to
	var e := InputEventMouseMotion.new()
	e.position = root.get_final_transform() * to # the window may be scaled or maximised
	e.global_position = e.position
	e.button_mask = held
	Input.parse_input_event(e)
	await frames()


## Waits until no notice covers the hints.
func quiet() -> void:
	while Time.get_ticks_msec() < main._notice_until:
		await process_frame
	await frames(2)


func button(at: Vector2, index: int, down: bool) -> void:
	var e := InputEventMouseButton.new()
	e.position = root.get_final_transform() * at
	e.global_position = e.position
	e.button_index = index
	e.pressed = down
	e.button_mask = (1 << (index - 1)) if down else 0
	Input.parse_input_event(e)
	await frames()


func click(at: Vector2, index := MOUSE_BUTTON_LEFT) -> void:
	await move(at)
	await button(at, index, true)
	await button(at, index, false)


func wheel(notches: int) -> void: ## down if positive, with the mouse where it is
	for i in absi(notches):
		for down: bool in [true, false]:
			await button(_at, MOUSE_BUTTON_WHEEL_DOWN if notches > 0 else MOUSE_BUTTON_WHEEL_UP, down)
	await seconds(0.6)


func key(code: Key, ctrl := false, shift := false) -> void:
	for down: bool in [true, false]:
		var e := InputEventKey.new()
		e.keycode = code
		e.ctrl_pressed = ctrl
		e.shift_pressed = shift
		e.pressed = down
		Input.parse_input_event(e)
		await frames(2)


func shot(name: String) -> void:
	if _shots:
		await RenderingServer.frame_post_draw
		root.get_texture().get_image().save_png(_shots.path_join(name + ".png"))


func loudest(duration: float) -> float:
	# Every sample counts: the bus meter, read once a frame, can miss a whole drum hit.
	var capture := AudioEffectCapture.new()
	capture.buffer_length = 1.0
	AudioServer.add_bus_effect(0, capture)
	var top := 0.0
	var until := Time.get_ticks_msec() + int(duration * 1000.0)
	while Time.get_ticks_msec() < until:
		await process_frame
		for sample in capture.get_buffer(capture.get_frames_available()):
			top = maxf(top, absf(sample.x))
	AudioServer.remove_bus_effect(0, AudioServer.get_bus_effect_count(0) - 1)
	return maxf(-200.0, linear_to_db(top))


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	_shots = args[0] if args.size() else ""
	_run.call_deferred()


func _safe_copies() -> int:
	return DirAccess.get_files_at(main.recovery._folder).size()


## Saving and opening through the buttons and keys; only Windows' own file window is faked.
func _song_files(cell: Callable) -> void:
	var song: Song = main.song
	var question: Question = main.question
	var temporary := DirAccess.create_temp("riff-graph") # deletes itself afterwards
	var folder := temporary.get_current_dir()
	var asked := []
	var pick := [""] # what the player picks in the file window; "" cancels
	main.choose_file = func(what: String, then: Callable) -> void:
		asked.append(what)
		if pick[0]:
			then.call(pick[0])
	var press := func(b: Button) -> void: await click(b.global_position + b.size * 0.5)
	var close := func() -> void:
		root.propagate_notification(Node.NOTIFICATION_WM_CLOSE_REQUEST)
		await frames()

	var first := song.blocks.duplicate()
	first.sort()
	await close.call()
	check(question.visible and question.buttons.size() == 3, "closing with unsaved work asks first")
	await shot("question")
	await key(KEY_SPACE)
	await click(cell.call(0, 0), MOUSE_BUTTON_RIGHT)
	check(main.playing and song.block_at(0, 0) != Song.NONE, "nothing behind the question reacts")
	await key(KEY_ESCAPE)
	check(not question.visible, "Esc cancels, and the game stays open")

	await close.call()
	await press.call(question.buttons[0])
	check(asked == ["save"] and main.is_unsaved(), "choosing Save and then backing out keeps the game open and the song unsaved")

	main.toggle_mute(1)
	main.toggle_lead(3)
	main.set_volume(2, 40)
	main.set_room(60)
	pick[0] = folder.path_join("First") # no extension, as a player might type it
	await press.call(main.save_button)
	check(FileAccess.file_exists(folder.path_join("First.riffgraph")) and not main.is_unsaved(), "Save writes the song")
	check(root.title == "First - Riff Graph" and main.hint.text == "Saved First", "and says so")
	await shot("saved")
	asked.clear()
	await click(cell.call(0, 0), MOUSE_BUTTON_RIGHT)
	check(main.is_unsaved() and root.title == "*First - Riff Graph", "an edit marks it unsaved")
	await seconds(1.3)
	check(_safe_copies() == 1, "and a safety copy is kept")
	await key(KEY_Z, true)
	check(not main.is_unsaved(), "undoing the edit clears the mark")
	await click(cell.call(0, 0), MOUSE_BUTTON_RIGHT)
	await key(KEY_S, true)
	check(asked.is_empty() and not main.is_unsaved(), "Ctrl+S saves again without asking where")
	await seconds(1.3)
	check(_safe_copies() == 0, "and the safety copy is gone")
	await key(KEY_Z, true)
	await key(KEY_S, true)

	main.toggle_lead(0)
	check(main.is_unsaved(), "a lead-in marks it unsaved")
	main.toggle_lead(0)
	main.set_volume(3, 120)
	check(main.is_unsaved(), "a volume change marks it unsaved")
	main.set_volume(3, 100)
	check(not main.is_unsaved(), "and putting it back clears the mark")

	await press.call(main.new_button)
	check(song.blocks.is_empty() and main.grid.volumes == Song.full_volumes() and not main.grid.muted[1] and not main.grid.leads[3] and main.room.percent == 100 and main.song_name() == "Untitled" and not song.can_undo(), "New starts an empty song")
	check(not question.visible and not main.is_unsaved(), "an empty song is never worth asking about")
	main.set_brush(3)
	await click(cell.call(0, 4))
	pick[0] = folder.path_join("First") # the typed name already exists once the extension is added
	await key(KEY_S, true)
	check(question.visible and question.buttons[0].text == "Replace", "saving over another song asks")
	await key(KEY_ESCAPE)
	check(main.is_unsaved(), "and can be refused")
	pick[0] = folder.path_join("Second.riffgraph")
	await key(KEY_S, true, true)
	check(main.song_name() == "Second", "Ctrl+Shift+S saves under a new name")

	await click(cell.call(0, 8))
	pick[0] = folder.path_join("First.riffgraph")
	await key(KEY_O, true)
	check(question.visible and song.blocks.size() == 2, "opening another song offers to save this one")
	await press.call(question.buttons[1])
	var now := song.blocks.duplicate()
	now.sort()
	check(now == first and main.grid.muted[1] and main.grid.leads[3] and main.grid.volumes == [100, 100, 40, 100, 100, 100, 100, 100] and main.room.percent == 60 and main.song_name() == "First", "Open brings back every block, mute, lead-in and volume, and the room")
	check(SongFile.read(folder.path_join("Second.riffgraph"), song.riff_bars).blocks.size() == 1, "Don't save leaves the other file as it was")
	await seconds(0.5)
	check(await loudest(1.5) > -30.0, "and it plays")

	var junk := FileAccess.open(folder.path_join("Junk.riffgraph"), FileAccess.WRITE)
	junk.store_string("not a song")
	junk.close()
	pick[0] = folder.path_join("Junk.riffgraph")
	await press.call(main.open_button)
	check(question.visible and question.buttons.size() == 1, "a damaged file is refused")
	await shot("refused")
	await key(KEY_ENTER)
	check(song.blocks.size() == first.size() and main.song_name() == "First", "and the open song is untouched")

	# Dropping files on the window, and what Explorer passes along when a song is double-clicked.
	root.files_dropped.emit(PackedStringArray(["C:/picture.png", folder.path_join("Second.riffgraph")]))
	await frames()
	check(main.song_name() == "Second" and song.blocks.size() == 1, "a song dropped on the window opens")
	await click(cell.call(1, 0))
	root.files_dropped.emit(PackedStringArray([folder.path_join("First.riffgraph")]))
	await frames()
	check(question.visible and main.song_name() == "Second", "and offers to save first")
	root.files_dropped.emit(PackedStringArray([folder.path_join("First.riffgraph")]))
	await press.call(question.buttons[1])
	check(main.song_name() == "First", "then opens it")
	root.files_dropped.emit(PackedStringArray(["C:/picture.png"]))
	await frames()
	check(not question.visible and main.song_name() == "First", "other files are ignored")
	check(main.song_from(PackedStringArray(["--check", "D:/a b/Song.RiffGraph"])) == "D:/a b/Song.RiffGraph" and main.song_from(PackedStringArray(["x"])) == "", "a song is found among the arguments")

	# Sound files, through the buttons; what is in them is checked elsewhere.
	var exported := func() -> void:
		await frames()
		while main._exporting >= 0:
			await process_frame
	var file := folder.path_join("Mix.wav")
	pick[0] = folder.path_join("Mix")
	asked.clear()
	await press.call(main.export_button)
	check(question.visible and question.buttons.size() == 3, "Export asks what to make")
	await shot("export")
	await key(KEY_ESCAPE)
	check(asked.is_empty() and not question.visible, "and can be cancelled")
	await key(KEY_E, true)
	await key(KEY_ENTER)
	check(main.export_button.disabled and main.playing, "the whole song is written while the music plays")
	check(await loudest(0.3) > -40.0, "audibly")
	await exported.call()
	check(asked == ["export"] and FileAccess.file_exists(file) and main.hint.text == "Exported Mix.wav" and not main.export_button.disabled, "and the game says when it is done")
	var old := FileAccess.get_modified_time(file)
	await press.call(main.export_button)
	await press.call(question.buttons[0])
	check(question.visible and question.buttons[0].text == "Replace" and FileAccess.get_modified_time(file) == old, "a file that is there is not replaced without asking")
	await key(KEY_ENTER)
	await exported.call()
	pick[0] = folder
	await press.call(main.export_button)
	await press.call(question.buttons[1])
	await exported.call()
	var made := Array(DirAccess.get_files_at(folder)).filter(func(f: String) -> bool: return f.begins_with("First - ") and f.ends_with(".wav"))
	check(made.size() > 1 and made.size() == SongExport.new(song, main.grid.muted, main.grid.volumes, main.grid.leads).tracks().size() and made.has("First - 1 Drums.wav") and not made.has("First - 2 Bass.wav") and main.hint.text == "Exported %d tracks" % made.size(), "each track gets a file, except the muted one")
	await press.call(main.export_button)
	await press.call(question.buttons[1])
	check(question.visible and question.buttons[0].text == "Replace", "those are not replaced without asking either")
	await key(KEY_ESCAPE)
	pick[0] = folder.path_join("nowhere/x.wav")
	await press.call(main.export_button)
	await press.call(question.buttons[0])
	await exported.call()
	check(question.visible and question.buttons.size() == 1, "a file that cannot be written is reported")
	await key(KEY_ENTER)
	check(not main.is_unsaved(), "exporting changes nothing in the song")

	# Put the riff down in the middle of a stroke.
	main.set_brush(18)
	await move(cell.call(3, 12))
	await button(cell.call(3, 12), MOUSE_BUTTON_LEFT, true)
	await key(KEY_ESCAPE)
	var before := song.blocks.size()
	await move(cell.call(3, 15), MOUSE_BUTTON_MASK_LEFT)
	await button(cell.call(3, 15), MOUSE_BUTTON_LEFT, false)
	check(song.blocks.size() == before, "Esc in the middle of a stroke stops painting")
	await key(KEY_Z, true)
	check(not main.is_unsaved(), "and the stroke is one undo step")

	await click(cell.call(0, 0), MOUSE_BUTTON_RIGHT)
	pick[0] = folder.path_join("nowhere/x.riffgraph")
	await key(KEY_S, true, true)
	check(question.visible and main.is_unsaved() and main.song_name() == "First", "a save that fails says so and stays unsaved")
	await key(KEY_ENTER)


## Files of the player's own become riffs.
func _own_sounds(cell: Callable) -> void:
	var none: Array[Vector3i] = []
	main._start("", none, Song.all_off(), Song.full_volumes(), Song.all_off(), {})
	var tray: Tray = main.tray
	var window: SoundWindow = main.sound_window
	var song: Song = main.song
	var loop := ProjectSettings.globalize_path("res://").path_join("../tests/sounds/loop.mp3").simplify_path()
	var settle := func() -> void:
		await frames()
		while main.sounds.is_reading() or main.sounds.is_fitting():
			await process_frame
		await frames()
	var press := func(button_name: String) -> void:
		var b: Button = window.buttons[button_name]
		await click(b.global_position + b.size * 0.5)
	var at := func(x: float, y: float) -> Vector2:
		return window.global_position + Vector2(x, y)
	var id := Sounds.FIRST
	if not main.playing:
		await key(KEY_SPACE)

	main.choose_file = func(what: String, then: Callable) -> void:
		if what == "sound":
			then.call(loop)
	await click(tray.global_position + tray.family_rect(Style.MY_SOUNDS).get_center())
	await move(tray.global_position + tray.add_rect().get_center())
	await quiet()
	check(main.hint.text.begins_with("Click to add"), "the tile for adding a sound explains itself")
	await click(tray.global_position + tray.add_rect().get_center())
	await settle.call()
	check(window.visible and window.sound.bars == 2 and absf(window.sound.tempo() - 97.3) < 0.3 and tray.riffs[id - 1].name == "loop", "it becomes a riff of two bars, and its window opens (%.1f BPM)" % window.sound.tempo())
	check(song.blocks.is_empty() and await loudest(2.5) > -30.0, "and is heard at once")
	await shot("sound")
	await press.call("listen")
	await seconds(0.6)
	check(await loudest(0.4) < -55.0, "Quiet silences it")
	await press.call("listen")

	# The cut, by mouse and by button.
	var before: int = window.sound.start
	await move(at.call(330.0, 130.0))
	await button(at.call(330.0, 130.0), MOUSE_BUTTON_LEFT, true)
	await move(at.call(250.0, 130.0), MOUSE_BUTTON_MASK_LEFT)
	await button(at.call(250.0, 130.0), MOUSE_BUTTON_LEFT, false)
	check(window.sound.start > before and absf(window.sound.tempo() - 97.3) < 0.3, "dragging the sound moves the cut, not the tempo")
	var end: float = window.x_of(window.sound.start + window.sound.length)
	await move(at.call(end, 130.0))
	await button(at.call(end, 130.0), MOUSE_BUTTON_LEFT, true)
	await move(at.call(end - 60.0, 130.0), MOUSE_BUTTON_MASK_LEFT)
	await button(at.call(end - 60.0, 130.0), MOUSE_BUTTON_LEFT, false)
	check(window.sound.tempo() > 105.0, "dragging its end changes the tempo")
	var tempo: float = window.sound.tempo()
	await press.call("half")
	check(absf(window.sound.tempo() * 2.0 - tempo) < 0.01, "the tempo can be halved")
	await press.call("double")
	await press.call("faster")
	check(absf(window.sound.tempo() - tempo) < 0.16 and window.sound.tempo() > tempo, "doubled, and changed a little")
	await press.call("own")
	check(absf(window.sound.tempo() - 108.0) < 0.05, "and set to play as recorded")
	await press.call("lower")
	await press.call("beat_on")
	check(window.sound.semitones == -1, "the key can be changed")
	await settle.call()

	# In the song.
	main.set_brush(id)
	await move(at.call(200.0, 300.0))
	await key(KEY_ESCAPE)
	check(not window.visible and main.brush == id, "Esc closes the window, and keeps the riff in hand")
	await click(cell.call(0, 3))
	await click(cell.call(5, 8))
	check(song.blocks == [Vector3i(0, 2, id), Vector3i(5, 8, id)], "it is placed like any other")
	check(main.is_unsaved(), "that leaves something to save")
	await seconds(1.3)
	check(_safe_copies() == 1, "which is kept safe, recording and all")
	await shot("own_sounds")
	await move(tray.global_position + tray.tile_rect(id).get_center())
	var adjust := tray.global_position + tray.adjust_rect(id).get_center()
	await click(adjust)
	check(window.visible, "Adjust opens the window again")
	await click(window.name_edit.global_position + Vector2(100.0, 15.0))
	window.name_edit.text = ""
	var typed := InputEventKey.new()
	for letter in "My loop":
		typed = InputEventKey.new()
		typed.unicode = letter.unicode_at(0)
		typed.pressed = true
		Input.parse_input_event(typed)
		await frames(1)
	await press.call("4")
	check(tray.riffs[id - 1].name == "My loop", "it can be given a name")
	await settle.call()
	check(song.blocks == [Vector3i(5, 8, id)] and song.length(id) == 4, "as a 4, it stays where a 4 can be")
	await press.call("2")
	await settle.call()
	root.files_dropped.emit(PackedStringArray([loop, "C:/picture.png", loop.get_basename() + ".flac"]))
	await settle.call()
	check(main.sounds.all.size() == 3, "several files can be dropped on the window")
	await shot("three_sounds")
	window.close()
	root.files_dropped.emit(PackedStringArray([ProjectSettings.globalize_path("res://main.gd"), "C:/nowhere.mp3"]))
	await settle.call()
	check(main.question.visible and main.question.buttons.size() == 1 and main.sounds.all.size() == 3, "one that cannot be read is reported")
	await key(KEY_ENTER)

	# Kept with the song.
	var temporary := DirAccess.create_temp("riff-graph-own")
	var path := temporary.get_current_dir().path_join("Own.riffgraph")
	main.choose_file = func(_what: String, then: Callable) -> void: then.call(path)
	await key(KEY_S, true)
	check(not main.is_unsaved() and FileAccess.file_exists(path), "the song is saved with its sounds")
	main._start("", none, Song.all_off(), Song.full_volumes(), Song.all_off(), {})
	await frames()
	check(main.sounds.all.is_empty() and tray.riffs[id - 1].family == -1, "a new song has none")
	main.open_path(path)
	check(song.blocks == [Vector3i(5, 8, id)] and main.sounds.all[id].name == "My loop" and not main.is_unsaved(), "and they are back with the song")
	await settle.call()
	main.engine.seek_bar(8)
	await seconds(0.5)
	check(await loudest(2.0) > -30.0, "and are heard in it")

	main.adjust_sound(id)
	await press.call("remove")
	check(main.question.visible and song.blocks.size() == 1, "removing one that is used asks first")
	await key(KEY_ENTER)
	check(song.blocks.is_empty() and not window.visible and main.sounds.all.size() == 2, "then it goes, and its blocks with it")


## One riff for another everywhere, tracks of one sort, and the colours that say what goes together.
func _swaps_and_matches(cell: Callable, tile: Callable) -> void:
	var song: Song = main.song
	var grid: GridView = main.grid
	var tray: Tray = main.tray
	var blocks: Array[Vector3i] = []
	for bar in range(0, 16, 2):
		blocks.append(Vector3i(0, bar, 2 if bar == 6 else 1))
	for bar in range(0, 16, 4):
		blocks.append(Vector3i(1, bar, 6))
	main._start("", blocks, Song.all_off(), Song.full_volumes(), Song.all_off(), {})
	main.set_brush(0)
	await quiet()
	check(grid._names.slice(0, 3) == ["Drums", "Bass", "Track 3"], "tracks are called after what is on them")

	# What may go where.
	main.set_brush(11)
	await move(cell.call(0, 8))
	check(main.hint.text.begins_with("This track has drums"), "a track of drums says that it takes no chords")
	await shot("refused_here")
	await click(cell.call(0, 8))
	check(song.blocks == blocks, "and takes none")
	await click(cell.call(2, 0))
	check(song.block_at(2, 0) == Vector3i(2, 0, 11), "an empty track does")
	await key(KEY_Z, true)

	# The whole track, by its button.
	var swap_button := grid.global_position + grid.swap_rect(0).get_center()
	await move(swap_button)
	await quiet()
	check(main.hint.text.begins_with("Swap one riff"), "the swap button explains itself")
	await click(swap_button)
	check(main.swapping == Vector2i(0, 1) and tray.family == 0 and main.brush == 0 and not grid.muted[0], "it picks the riff the track has most of, and shows its family")
	await move(await tile.call(3))
	await frames(4)
	check(song.blocks == blocks and main._work()[0] == main._saved[0], "hovering another lets you hear the swap without making it")
	check(main.hint.text.contains("lick to swap"), "and says what a click does")
	await shot("swap")
	await click(await tile.call(3))
	var swapped := blocks.duplicate()
	for i in swapped.size():
		if swapped[i].z == 1:
			swapped[i].z = 3
	var now := song.blocks.duplicate()
	now.sort()
	swapped.sort()
	check(now == swapped and main.swapping == Vector2i(0, 3), "a click swaps every block of it, and leaves the others")
	check(main.hint.text.begins_with("Swapped"), "and says so")
	await click(cell.call(0, 6))
	check(main.swapping == Vector2i(0, 2), "clicking a block chooses it as the one to swap")
	await click(await tile.call(21))
	check(song.block_at(0, 6) == Vector3i(0, 6, 21) and song.count_of(0, 3) == 7, "so a single odd one can be swapped too")
	await key(KEY_ESCAPE)
	check(main.swapping.y == 0 and main.brush == 0, "Esc ends it")
	await key(KEY_Z, true)
	await key(KEY_Z, true)
	now = song.blocks.duplicate()
	now.sort()
	blocks.sort()
	check(now == blocks, "and each swap is one undo step")

	# How well things go together.
	await tile.call(6)
	check(tray.matches[6].y == 1 or tray.matches[6].y == 2, "riffs are measured against the rest of the song")
	main.engine.get_match(6, PackedInt32Array())
	await seconds(0.5)
	check(Vector3i(3, 0, 0) != main.engine.get_match(6, PackedInt32Array([6])) and main.engine.get_match(6, PackedInt32Array([6])).x == 0, "two of the same bass line do not go together")
	check(main.engine.get_match(6, PackedInt32Array()) == Vector3i(3, 0, 0), "and alone everything does")
	main.set_brush(6)
	await move(cell.call(4, 0))
	await quiet()
	check(main.hint.text.begins_with("Not with this song"), "the grid says so where it would be placed")
	await shot("matches")
	await tile.call(1)
	await shot("matches_drums")
	main.set_brush(0)


## The other time signature has riffs of its own.
func _three_in_a_bar(cell: Callable, tile: Callable) -> void:
	var song: Song = main.song
	var grid: GridView = main.grid
	var tray: Tray = main.tray
	var question: Question = main.question
	var none: Array[Vector3i] = []
	var signature := grid.global_position + GridView.BEATS.get_center()
	await click(signature)
	check(question.visible and song.beats == 4, "with riffs on the grid, another time signature asks first")
	await key(KEY_ESCAPE)
	check(song.beats == 4 and not song.blocks.is_empty(), "and can be refused")
	main._start("", none, Song.all_off(), Song.full_volumes(), Song.all_off(), {})
	var bar_in_four: float = main.engine.get_seconds_per_bar()
	await click(signature)
	check(not question.visible and song.beats == 3 and absf(main.engine.get_seconds_per_bar() - bar_in_four * 0.75) < 0.001, "an empty song just changes")
	var riffs: Array[int] = []
	for id in range(1, tray.riffs.size() + 1):
		if tray.riffs[id - 1].family >= 0:
			riffs.append(id)
	check(riffs.size() == 96 and riffs.all(func(id: int) -> bool: return tray.riffs[id - 1].beats == 3), "and the shelf has only riffs in three")
	var of_family := func(family: int) -> int:
		return riffs.filter(func(id: int) -> bool: return tray.riffs[id - 1].family == family)[0]
	if not main.playing:
		await key(KEY_SPACE)
	for track in 4:
		await click(await tile.call(of_family.call(track)))
		for bar in range(0, 8, song.length(main.brush)):
			await click(cell.call(track, bar))
	check(song.sort_on(3) == 3 and song.loop_bars() == 8, "they are placed like any others")
	main.engine.seek_bar(0)
	await seconds(0.5)
	check(await loudest(1.5) > -30.0, "and heard")
	var a: float = main.engine.get_position_bars()
	await seconds(3.0)
	var moved: float = fposmod(main.engine.get_position_bars() - a, 8.0) * main.engine.get_seconds_per_bar()
	# The silent audio driver goes in steps of 93 ms and does not make up for one it misses. The wrong bar would be off by 0.75 s.
	check(absf(moved - 3.0) < 0.3, "in time (%.2f s in 3 s)" % moved)
	await shot("three")

	var temporary := DirAccess.create_temp("riff-graph-three")
	var path := temporary.get_current_dir().path_join("Waltz.riffgraph")
	main.choose_file = func(_what: String, then: Callable) -> void: then.call(path)
	await key(KEY_S, true)
	var blocks := song.blocks.duplicate()
	blocks.sort()
	main._start("", none, Song.all_off(), Song.full_volumes(), Song.all_off(), {})
	check(song.beats == 4 and tray.riffs[0].family == 0, "a song in four has its own riffs again")
	main.open_path(path)
	var back := song.blocks.duplicate()
	back.sort()
	check(song.beats == 3 and back == blocks and not main.is_unsaved(), "and a saved song opens in three")
	await seconds(0.5)
	check(await loudest(1.5) > -30.0, "and plays")
	# A sound of the player's own, in bars of three.
	main.add_sounds(PackedStringArray([ProjectSettings.globalize_path("res://").path_join("../tests/sounds/loop.mp3").simplify_path()]))
	await frames()
	while main.sounds.is_reading() or main.sounds.is_fitting():
		await process_frame
	await frames()
	check(main.sounds.all.size() == 1 and main.sounds.all[Sounds.FIRST].beats == 3 and song.length(Sounds.FIRST) in [2, 4], "a sound added here is cut into bars of three")
	await shot("sound_in_three")
	main.sound_window.close()


func _run() -> void:
	main = load("res://main.tscn").instantiate()
	var safe := DirAccess.create_temp("riff-graph-safe") # not the player's own
	main.recovery = Recovery.new(safe.get_current_dir())
	root.add_child(main)
	await frames(5)
	var song: Song = main.song
	var grid: GridView = main.grid
	var tray: Tray = main.tray
	var cell := func(track: int, bar: int) -> Vector2: return grid.global_position + grid.cell_center(track, bar)
	# Where to find a riff, once its family has been clicked.
	var tile := func(riff: int) -> Vector2:
		var family: int = tray.riffs[Song.plain(riff) - 1].family
		if tray.family != family:
			await click(tray.global_position + tray.family_rect(family).get_center())
		return tray.global_position + tray.tile_rect(riff).position + Vector2(60.0, 19.0)

	print("window ", root.size)
	var part: String = OS.get_cmdline_user_args()[1] if OS.get_cmdline_user_args().size() > 1 else ""
	if part in ["", "basics"]:
		await _basics(cell, tile)
	var blocks: Array[Vector3i] = [Vector3i(0, 0, 1), Vector3i(0, 2, 2), Vector3i(0, 8, 1), Vector3i(1, 0, 6), Vector3i(1, 4, 9), Vector3i(2, 0, 11), Vector3i(3, 0, 20), Vector3i(3, 12, 19), Vector3i(6, 4, 3 + Song.HALF_TIME)]
	if part in ["", "views"]:
		song.start_from(blocks.duplicate())
		await _views(cell, tile)
	if part in ["", "files"]:
		song.start_from(blocks.duplicate())
		await _song_files(cell)
	if part in ["", "sounds"]:
		await _own_sounds(cell)
	if part in ["", "swaps"]:
		await _swaps_and_matches(cell, tile)
		await _three_in_a_bar(cell, tile)
	if part in ["", "long"]:
		song.start_from(blocks.duplicate())
		await _long_songs(cell, tile)
		await _on_demand(tile)
	main.queue_free()
	await frames(4)
	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)


## Riffs are made when they are wanted, and forgotten when there are too many.
func _on_demand(tile: Callable) -> void:
	var song: Song = main.song
	var tray: Tray = main.tray
	var none: Array[Vector3i] = []
	main._start("", none, Song.all_off(), Song.full_volumes(), Song.all_off(), {})
	if main.playing:
		main.toggle_play()
	await seconds(0.3)
	var most := 0
	var slowest := 0
	var missing := 0
	for id in range(1, main._known.size() + 1):
		if not song.length(id):
			continue
		await move(await tile.call(id))
		var t0 := Time.get_ticks_msec()
		while main.engine.get_loaded_bytes() == 0 or main._shapes[id].is_empty():
			await process_frame
			if Time.get_ticks_msec() - t0 > 2000:
				missing += 1
				break
		slowest = maxi(slowest, Time.get_ticks_msec() - t0)
		main.engine.finish_loading()
		await frames(1)
		most = maxi(most, main.engine.get_loaded_bytes())
	check(missing == 0, "every riff shows its shape, at most %d ms after its tab is opened" % slowest)
	check(most > 64 << 20 and most < 134 << 20, "however many are listened to, no more than 128 MB of them are kept (%d MB)" % (most >> 20))
	await move(await tile.call(1))
	await seconds(0.5)
	await move(Vector2(4.0, 4.0))
	await seconds(0.5)
	check(await loudest(0.3) < -60.0, "no riff under the mouse, no sound")
	_at = await tile.call(2)
	await move(_at)
	check(await loudest(0.4) > -30.0, "and one that was forgotten is heard again")
	print("static memory %d MB" % (OS.get_static_memory_usage() >> 20))


## More than sixteen bars: getting there, painting there, and hearing it.
func _long_songs(cell: Callable, tile: Callable) -> void:
	var song: Song = main.song
	var grid: GridView = main.grid
	var map := func(bar: float) -> Vector2: return grid.global_position + grid.map_rect().position + Vector2(bar / grid.reach() * grid.map_rect().size.x, 6.0)
	check(grid.first == 0 and grid.reach() == 32, "the strip below the grid has room to go on")
	await move(map.call(4.0))
	check(main._hint_key == "map", "and says what it is")

	# Painting on past the right edge.
	await key(KEY_SPACE)
	await click(await tile.call(2))
	await move(cell.call(0, 10))
	await button(cell.call(0, 10), MOUSE_BUTTON_LEFT, true)
	for bar in range(10, 16):
		await move(cell.call(0, bar), MOUSE_BUTTON_MASK_LEFT)
	await move(Vector2(grid.global_position.x + grid.size.x + 8.0, cell.call(0, 0).y), MOUSE_BUTTON_MASK_LEFT)
	await seconds(1.5)
	await button(_at, MOUSE_BUTTON_LEFT, false)
	var painted := song.loop_bars()
	check(grid.first > 4 and painted >= 20 and range(10, grid.first + 14).all(func(bar: int) -> bool: return song.block_at(0, bar).z == 2), "a stroke held at the edge goes on into new bars (to %d)" % painted)
	await shot("long")
	await key(KEY_Z, true)
	check(song.loop_bars() == 16 and song.block_at(0, 20) == Song.NONE, "one undo takes it all back")

	await key(KEY_HOME)
	await move(cell.call(5, 3))
	await wheel(3)
	check(grid.first == 6, "the wheel moves along the song")
	await wheel(-1)
	await key(KEY_PAGEDOWN)
	check(grid.first == 16, "Page Down goes a page on, but not further than there is room")
	await click(cell.call(0, 18))
	check(song.block_at(0, 18) == Vector3i(0, 18, 2) and song.loop_bars() == 20, "a click there paints there")
	await key(KEY_HOME)
	await key(KEY_Z, true)
	check(grid.first == 16 and song.block_at(0, 18) == Song.NONE, "undoing something out of sight shows where it was")
	await key(KEY_Y, true)
	await move(map.call(20.0))
	await button(map.call(20.0), MOUSE_BUTTON_LEFT, true)
	await move(map.call(5.0), MOUSE_BUTTON_MASK_LEFT)
	await button(map.call(5.0), MOUSE_BUTTON_LEFT, false)
	check(grid.first == 1, "dragging the strip moves the view with it")

	var drawn := func() -> Array:
		var slowest := 0.0
		var count := 0
		var until := Time.get_ticks_msec() + 2500
		var last := Time.get_ticks_usec()
		while Time.get_ticks_msec() < until:
			await process_frame
			slowest = maxf(slowest, (Time.get_ticks_usec() - last) / 1000.0)
			last = Time.get_ticks_usec()
			count += 1
		return [count, slowest]
	await key(KEY_HOME)
	var before: Array = await drawn.call()

	# The longest song there can be, with every bar of every track in use.
	var full: Array[Vector3i] = []
	for t in Song.TRACKS:
		for bar in range(0, Song.BARS, 2):
			full.append(Vector3i(t, bar, 1 + (bar / 2 + t) % 3))
	song.start_from(full)
	await key(KEY_END)
	check(grid.first == Song.BARS - Style.BARS_SHOWN and grid.reach() == Song.BARS, "the longest song has %d bars, and End goes to its last" % Song.BARS)
	await click(cell.call(7, Song.BARS - 1), MOUSE_BUTTON_RIGHT)
	check(song.block_at(7, Song.BARS - 1) == Song.NONE and song.blocks.size() == full.size() - 1, "where it can be edited like any other")
	var t0 := Time.get_ticks_usec()
	song.place(7, Song.BARS - 1, 1)
	var edit := (Time.get_ticks_usec() - t0) / 1000.0
	check(edit < 100.0, "an edit of a song with 4,096 blocks takes %.0f ms" % edit)

	await click(grid.global_position + Vector2(Style.TRACK_HEADER + 15.5 * grid.bar_width(), 10.0))
	await move(Vector2(4.0, 4.0))
	await key(KEY_SPACE)
	await seconds(0.3)
	check(int(main.engine.get_position_bars()) == Song.BARS - 1 and await loudest(0.5) > -40.0, "its last bar is heard")
	await shot("longest")
	var after: Array = await drawn.call()
	check(main.engine.get_position_bars() < 4.0 and grid.first == 0, "then it starts again, and the view follows the music there")
	check(after[0] > before[0] * 0.6, "%d frames in 2.5 s, the slowest %.0f ms; %d and %.0f ms with a short song" % (after + before))
	grid.scroll_to(200)
	await seconds(0.5)
	check(grid.first == 200, "but stays where it is put")


func _basics(cell: Callable, tile: Callable) -> void:
	var song: Song = main.song
	var grid: GridView = main.grid
	var tray: Tray = main.tray
	check(main.playing and song.blocks.size() == 2, "opens on a beat that is already playing")
	check(await loudest(1.0) > -30.0, "the beat is audible")
	var a: float = main.engine.get_position_bars()
	var began := Time.get_ticks_usec() # a timer would count frames, and end early after a long one
	await seconds(3.0)
	var moved: float = fposmod(main.engine.get_position_bars() - a, 4.0) * main.engine.get_seconds_per_bar()
	var took := (Time.get_ticks_usec() - began) / 1e6
	check(took > 2.0 and absf(moved - took) < 0.2, "the playhead keeps real time (%.2f s in %.2f s)" % [moved, took]) # it moves in steps of 0.09 s here

	await click(cell.call(1, 1))
	check(song.block_at(1, 1) == Vector3i(1, 0, 6), "first click places the bass line in hand, from the start of the phrase")
	await click(await tile.call(11))
	check(main.brush == 11, "clicking a tile picks it up")
	await click(cell.call(2, 0))
	check(song.block_at(2, 3) == Vector3i(2, 0, 11), "a four-bar riff fills four bars")
	await key(KEY_Z, true)
	check(song.block_at(2, 0) == Song.NONE, "Ctrl+Z undoes it")
	await key(KEY_Y, true)
	check(song.block_at(2, 0) == Vector3i(2, 0, 11), "Ctrl+Y brings it back")

	check(tray.family == 2, "clicking a family name shows its riffs")

	# Drag a tile from the tray straight to the grid.
	await move(await tile.call(18))
	await button(await tile.call(18), MOUSE_BUTTON_LEFT, true)
	await move(cell.call(3, 3), MOUSE_BUTTON_MASK_LEFT)
	await button(cell.call(3, 3), MOUSE_BUTTON_LEFT, false)
	check(song.block_at(3, 2) == Vector3i(3, 2, 18), "a riff can be dragged from the tray, and snaps to every second bar")

	# Paint a run of two-bar blocks in one stroke.
	await move(cell.call(3, 5))
	await button(cell.call(3, 5), MOUSE_BUTTON_LEFT, true)
	for bar in range(5, 12):
		await move(cell.call(3, bar), MOUSE_BUTTON_MASK_LEFT)
	await button(cell.call(3, 11), MOUSE_BUTTON_LEFT, false)
	check(song.block_at(3, 10) == Vector3i(3, 10, 18) and song.block_at(3, 5) == Vector3i(3, 4, 18), "dragging paints copies end to end")
	await key(KEY_Z, true)
	check(song.block_at(3, 4) == Song.NONE, "the whole stroke undoes at once")
	await click(cell.call(3, 3), MOUSE_BUTTON_RIGHT)
	check(song.block_at(3, 2) == Song.NONE, "right-click erases")
	await key(KEY_Z, true)

	await key(KEY_1)
	check(grid.muted[0], "key 1 mutes track 1")
	await click(grid.global_position + Vector2(20.0, GridView.RULER + 8.0))
	check(not grid.muted[0], "clicking the track header unmutes it")
	await key(KEY_8)
	check(grid.muted[7] and not grid.muted[0], "key 8 mutes track 8")
	await key(KEY_9)
	await click(cell.call(7, 14))
	check(song.block_at(7, 14) == Vector3i(7, 14, 18), "the last track takes riffs like any other")
	await key(KEY_Z, true)
	await key(KEY_8)
	# Volume: drag the slider, then the wheel; the sound must follow.
	var knob := func(track: int) -> Vector2: return grid.global_position + grid.knob(track)
	await move(knob.call(0))
	check(main.hint.text.begins_with("Drag to set"), "the slider explains itself")
	await button(knob.call(0), MOUSE_BUTTON_LEFT, true)
	check(grid.volumes[0] == 100 and not grid.muted[0], "pressing the knob neither moves it nor mutes")
	await move(grid.global_position + Vector2(-50.0, 400.0), MOUSE_BUTTON_MASK_LEFT)
	check(grid.volumes[0] == 0, "the slider keeps hold outside its track and stops at 0")
	await move(grid.global_position + Vector2(GridView.KNOB + 0.4 * (GridView.SLIDER - GridView.KNOB * 2.0), 40.0), MOUSE_BUTTON_MASK_LEFT)
	await button(grid.global_position + Vector2(GridView.KNOB + 0.4 * (GridView.SLIDER - GridView.KNOB * 2.0), 40.0), MOUSE_BUTTON_LEFT, false)
	check(grid.volumes[0] == 50, "letting go at 50% leaves it there")
	main.toggle_mute(1)
	main.toggle_mute(2)
	main.toggle_mute(3)
	# Track 1 is empty after bar 4, so both times listen to its whole two-bar riff from the start.
	main.engine.seek_bar(0)
	await seconds(0.3)
	var half := await loudest(4.5)
	main.set_volume(0, 100)
	main.engine.seek_bar(0)
	await seconds(0.3)
	var loud := await loudest(4.5)
	check(absf(loud - half - 12.0) < 1.6, "50%% is a quarter of the level (%.1f dB against %.1f dB)" % [half, loud])
	for t: int in [1, 2, 3]:
		main.toggle_mute(t)
	await move(knob.call(0))
	await wheel(3)
	check(grid.volumes[0] == 85, "the wheel turns it down in steps of 5")
	await shot("volume")
	await wheel(-10)
	check(grid.volumes[0] == Song.LOUDEST, "and back up, stopping at the top")
	main.set_volume(0, 100)

	await click(grid.global_position + Vector2(Style.TRACK_HEADER + 2.5 * grid.bar_width(), 10.0))
	await frames(4)
	check(int(main.engine.get_position_bars()) in [2, 3], "clicking the ruler jumps there")

	for bar in [4, 8, 12]:
		for b: Vector3i in [Vector3i(0, 0, 1), Vector3i(0, 2, 2), Vector3i(1, 0, 6 if bar == 8 else 9), Vector3i(2, 0, 12 if bar == 8 else 15), Vector3i(3, 0, 19 if bar > 4 else 20)]:
			song.place(b.x, bar + b.y, b.z)
	main.engine.seek_bar(5)
	await move(await tile.call(13))
	await seconds(6.0)
	await shot("playing")
	await move(cell.call(2, 6))
	await shot("ghost")

	await click(await tile.call(20))
	await click(cell.call(3, 0))
	check(song.block_at(3, 3) == Vector3i(3, 0, 20), "a riff from another family can be placed")

	# Half time: a two-bar riff at half the speed.
	var slow_button := func(riff: int) -> Vector2:
		await tile.call(riff)
		return tray.global_position + tray.speed_rect(riff, Song.HALF_TIME).get_center()
	var heard: Array[int] = []
	var note_hover := func(riff: int) -> void: heard.append(riff)
	tray.hovered.connect(note_hover)
	var slow := 3 + Song.HALF_TIME
	await move(await slow_button.call(3))
	check(main.hint.text.begins_with("Half time"), "the half-time button explains itself")
	var held: int = main.brush
	await click(await slow_button.call(3))
	check(heard[-1] == slow and main.brush == held, "switching a riff to half time lets you hear it so")
	await shot("half_time")
	await click(await tile.call(3))
	check(main.brush == slow, "and it is picked up so")
	await click(cell.call(6, 6))
	check(song.block_at(6, 7) == Vector3i(6, 4, slow), "in half time it fills four bars, from the start of the phrase")
	await key(KEY_H)
	check(main.brush == 3 and tray.at_speed(3) == 3, "H switches the riff in hand back")
	await click(cell.call(6, 13))
	check(song.block_at(6, 13) == Vector3i(6, 12, 3), "to two bars")
	await key(KEY_ESCAPE)
	await click(cell.call(6, 5))
	check(main.brush == slow and tray.at_speed(3) == slow and tray.family == 0, "lifting a block brings its speed and family along")
	await key(KEY_H)
	main.set_brush(6)
	await key(KEY_H)
	check(main.brush == 6, "a four-bar riff has no half time")

	# The room around it all.
	var room: RoomSlider = main.room
	check(room.percent == 100, "the room is as it is")
	await move(room.global_position + room.knob())
	check(main.hint.text.begins_with("How much of the room"), "its slider explains itself")
	await shot("room")
	await button(_at, MOUSE_BUTTON_LEFT, true)
	await move(room.global_position + Vector2(RoomSlider.LEFT - 10.0, 12.0), MOUSE_BUTTON_MASK_LEFT)
	await button(_at, MOUSE_BUTTON_LEFT, false)
	check(room.percent == 0 and main.is_unsaved(), "it can be dragged down to nothing")
	await wheel(-2)
	check(room.percent == 10, "the wheel turns it up")
	main.set_room(100)

	# Double time: any riff, in half the bars.
	var fast := 3 + Song.DOUBLE_TIME
	await tile.call(3)
	var fast_button := tray.global_position + tray.speed_rect(3, Song.DOUBLE_TIME).get_center()
	await move(fast_button)
	check(main.hint.text.begins_with("Double time"), "the double-time button explains itself")
	await click(fast_button)
	check(heard[-1] == fast, "and lets you hear it so")
	await shot("double_time")
	await click(await tile.call(3))
	await click(cell.call(6, 9))
	await click(cell.call(6, 11))
	check(song.block_at(6, 9) == Vector3i(6, 9, fast) and song.block_at(6, 10) == Song.NONE and song.block_at(6, 11) == Vector3i(6, 11, fast), "a two-bar riff then fills one bar, and starts on any")
	await key(KEY_H)
	check(main.brush == slow, "from there H goes to half time")
	await key(KEY_D)
	await key(KEY_D)
	check(main.brush == 3, "and D to double time and back")
	main.set_brush(6)
	await key(KEY_D)
	await click(cell.call(1, 14))
	check(song.block_at(1, 15) == Vector3i(1, 14, 6 + Song.DOUBLE_TIME), "a four-bar riff fills two")
	await shot("double_placed")
	await key(KEY_D)
	tray.hovered.disconnect(note_hover)


func _views(cell: Callable, tile: Callable) -> void:
	var song: Song = main.song
	var grid: GridView = main.grid
	var tray: Tray = main.tray
	# Lead-ins: heard in the half bar before a riff first appears.
	var box := func(track: int) -> Vector2: return grid.global_position + grid.box_rect(track).get_center()
	for t in 7:
		if not grid.muted[t]:
			main.toggle_mute(t)
	main.set_brush(6)
	await click(cell.call(7, 4))
	await move(box.call(7))
	check(main.hint.text.begins_with("Lead-ins"), "the lead-in box explains itself")
	var before := func() -> float: # the second half of bar 4, as loud as it gets
		main.engine.seek_bar(3)
		while fposmod(main.engine.get_position_bars(), 16.0) < 3.55 or main.engine.get_position_bars() > 3.7:
			await process_frame
		return await loudest(0.6)
	var without: float = await before.call()
	await click(box.call(7))
	check(grid.leads[7] and not grid.muted[7], "a click ticks the box and nothing else")
	var with: float = await before.call()
	check(without < -60.0 and with > -30.0, "with it, the riff can be heard coming (%.1f dB against %.1f dB)" % [with, without])
	await shot("lead_in")
	await click(box.call(7))
	check(not grid.leads[7], "another click clears it")
	for t in 7:
		main.toggle_mute(t)

	# Every family, and a shelf too small for its riffs.
	for f in Style.FAMILY_NAMES.size():
		await click(tray.global_position + tray.family_rect(f).get_center())
		await shot("family_%d" % f)
		for riff in range(1, tray.riffs.size() + 1):
			if tray.riffs[riff - 1].family == f:
				tray.reveal(riff)
				tray._scroll_to(tray._goal, true)
				var r := tray.tile_rect(riff)
				if tray.family != f or not Rect2(0.0, Tray.LABEL, tray.size.x, tray.size.y - Tray.LABEL).encloses(r):
					check(false, "%s can be seen" % tray.riffs[riff - 1].name)
		check(is_zero_approx(tray._scroll_range()), "%s are all seen at once" % Style.FAMILY_NAMES[f])
	check(tray.family == Style.MY_SOUNDS, "all eight families and My sounds open and fit")
	await move(await tile.call(6))
	var tall := tray.size.y
	tray.size.y = Tray.LABEL + Tray.ROW
	var shelf := Rect2(0.0, Tray.LABEL, tray.size.x, tray.size.y - Tray.LABEL)
	await wheel(10)
	var last_bass := range(1, tray.riffs.size() + 1).filter(func(id: int) -> bool: return tray.riffs[id - 1].family == 1)[-1] as int
	check(shelf.encloses(tray.tile_rect(last_bass)) and not shelf.encloses(tray.tile_rect(6)), "a shelf with more riffs than room scrolls")
	check(tray.riff_at(Vector2(20.0, Tray.LABEL - 4.0)) == 0, "riffs hidden behind the family names cannot be picked")
	var strip := tray.global_position + Vector2(tray.size.x - 7.0, tray.size.y - 8.0)
	await move(strip)
	await button(strip, MOUSE_BUTTON_LEFT, true)
	await move(strip - Vector2(0.0, 200.0), MOUSE_BUTTON_MASK_LEFT)
	await button(strip - Vector2(0.0, 200.0), MOUSE_BUTTON_LEFT, false)
	check(shelf.encloses(tray.tile_rect(6)), "its scroll bar drags too")
	main.set_brush(40)
	await seconds(0.6)
	check(shelf.encloses(tray.tile_rect(40)), "and a riff in hand is brought into view")
	tray.size.y = tall
	await frames()

	# The balance window shares 100% between the tracks in use, and moves their sliders.
	var balance: Balance = main.balance
	var level := func(track: int, share: float) -> Vector2:
		return balance.global_position + Vector2(Balance.LEFT + share * Balance.LENGTH, balance.handle(track).y)
	main.set_volume(1, 50)
	var volumes := grid.volumes.duplicate()
	await click(main.balance_button.global_position + main.balance_button.size * 0.5)
	check(balance.visible and grid.volumes == volumes, "opening the balance window changes nothing")
	var whole := 0.0
	for share in balance.shares:
		whole += share
	check(absf(whole - 1.0) < 0.001 and is_zero_approx(balance.shares[4]) and absf(balance.shares[1] * 2.0 - balance.shares[0]) < 0.001, "it shows how the tracks in use share the whole now")
	await move(level.call(0, balance.shares[0]))
	await button(level.call(0, balance.shares[0]), MOUSE_BUTTON_LEFT, true)
	await move(level.call(0, 0.5), MOUSE_BUTTON_MASK_LEFT)
	check(grid.volumes[0] == 100 and absf(balance.shares[0] - 0.5) < 0.01 and grid.volumes[1] < 50 and grid.volumes[4] == 100, "giving a track half of it turns the others down, and leaves empty tracks alone")
	await shot("balance")
	await move(level.call(0, 1.3), MOUSE_BUTTON_MASK_LEFT)
	check(grid.volumes[0] == 100 and grid.volumes[1] == 0 and grid.volumes[2] == 0, "all of it leaves the others silent")
	await move(level.call(0, 0.1), MOUSE_BUTTON_MASK_LEFT)
	await button(level.call(0, 0.1), MOUSE_BUTTON_LEFT, false)
	check(grid.volumes[1] == 50 and grid.volumes[2] == 100 and grid.volumes[0] < 60, "and giving it back restores their proportions")
	await click(balance._even.global_position + Vector2(20.0, 16.0))
	check(grid.volumes == Song.full_volumes(), "Even gives every track the same")
	main.set_volume(2, 0)
	check(is_zero_approx(balance.shares[2]), "the window follows the sliders")
	var from := balance.position
	await move(balance.global_position + Vector2(40.0, 20.0))
	await button(balance.global_position + Vector2(40.0, 20.0), MOUSE_BUTTON_LEFT, true)
	await move(Vector2(200.0, 150.0), MOUSE_BUTTON_MASK_LEFT)
	await button(Vector2(200.0, 150.0), MOUSE_BUTTON_LEFT, false)
	check(balance.position.x < from.x and Rect2(Vector2.ZERO, main.size).encloses(balance.get_rect()), "it can be moved aside, and stays in the window")
	await key(KEY_B)
	check(not balance.visible, "B closes it")
	for t in Song.TRACKS:
		main.set_volume(t, 100)
	await move(Vector2(640, 66)) # or the riff under the mouse keeps playing

	# Stopped: silence, then a hover plays at once, then silence again.
	await key(KEY_SPACE)
	await seconds(2.6)
	check(await loudest(0.4) < -55.0, "Space stops the song")
	await move(await tile.call(1))
	check(await loudest(0.5) > -30.0, "hovering a riff plays it even while stopped")
	await move(Vector2(640, 66))
	await seconds(2.6)
	check(await loudest(0.4) < -55.0, "moving away stops the preview")

	root.size = Vector2i(1700, 1000)
	await frames(6)
	await key(KEY_SPACE)
	await seconds(2.0)
	await shot("large")
	root.size = Vector2i(1100, 800)
	await frames(6)
	await shot("narrow")
	root.size = Vector2i(1280, 720)
	await frames(6)
