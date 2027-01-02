extends SceneTree
## Plays the real game with real input events and checks what is heard and stored.
## Run one at a time (two game windows open together gave false failures); --resolution WxH tries other sizes.
## Run: godot --path game --audio-driver Dummy --script tests/playtest.gd -- <screenshot folder>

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
	main.choose_file = func(to_save: bool, then: Callable) -> void:
		asked.append(to_save)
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
	check(asked == [true] and main.is_unsaved(), "choosing Save and then backing out keeps the game open and the song unsaved")

	main.toggle_mute(1)
	main.set_volume(2, 40)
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

	main.set_volume(3, 120)
	check(main.is_unsaved(), "a volume change marks it unsaved")
	main.set_volume(3, 100)
	check(not main.is_unsaved(), "and putting it back clears the mark")

	await press.call(main.new_button)
	check(song.blocks.is_empty() and main.grid.volumes == [100, 100, 100, 100] and not main.grid.muted[1] and main.song_name() == "Untitled" and not song.can_undo(), "New starts an empty song")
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
	check(now == first and main.grid.muted[1] and main.grid.volumes == [100, 100, 40, 100] and main.song_name() == "First", "Open brings back every block, mute and volume")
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

	# Put the riff down in the middle of a stroke.
	main.set_brush(3)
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
	var tile := func(riff: int) -> Vector2: return tray.global_position + tray.tile_rect(riff).get_center()

	print("window ", root.size)
	check(main.playing and song.blocks.size() == 2, "opens on a beat that is already playing")
	check(await loudest(1.0) > -30.0, "the beat is audible")
	var a: float = main.engine.get_position_bars()
	await seconds(1.0)
	var moved: float = fposmod(main.engine.get_position_bars() - a, 4.0) * main.engine.get_seconds_per_bar()
	check(absf(moved - 1.0) < 0.12, "the playhead keeps real time (%.2f s in 1 s)" % moved)

	await click(cell.call(1, 1))
	check(song.block_at(1, 1) == Vector3i(1, 1, 6), "first click places the bass line in hand")
	await click(tile.call(11))
	check(main.brush == 11, "clicking a tile picks it up")
	await click(cell.call(2, 0))
	check(song.block_at(2, 3) == Vector3i(2, 0, 11), "a four-bar riff fills four bars")
	await key(KEY_Z, true)
	check(song.block_at(2, 0) == Song.NONE, "Ctrl+Z undoes it")
	await key(KEY_Y, true)
	check(song.block_at(2, 0) == Vector3i(2, 0, 11), "Ctrl+Y brings it back")

	# Drag a tile from the tray straight to the grid.
	await move(tile.call(18))
	await button(tile.call(18), MOUSE_BUTTON_LEFT, true)
	await move(cell.call(3, 2), MOUSE_BUTTON_MASK_LEFT)
	await button(cell.call(3, 2), MOUSE_BUTTON_LEFT, false)
	check(song.block_at(3, 2) == Vector3i(3, 2, 18), "a riff can be dragged from the tray")

	# Paint a run of two-bar blocks in one stroke.
	await move(cell.call(3, 4))
	await button(cell.call(3, 4), MOUSE_BUTTON_LEFT, true)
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
	await click(grid.global_position + Vector2(20.0, GridView.RULER + 20.0))
	check(not grid.muted[0], "clicking the track header unmutes it")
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
	await seconds(0.3)
	var half := await loudest(2.3)
	main.set_volume(0, 100)
	await seconds(0.3)
	var loud := await loudest(2.3)
	check(absf(loud - half - 12.0) < 1.6, "50%% is a quarter of the level (%.1f dB quieter)" % (loud - half))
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
	await move(tile.call(13))
	await seconds(6.0)
	await shot("playing")
	await move(cell.call(2, 6))
	await shot("ghost")

	await click(tile.call(20))
	await click(cell.call(3, 0))
	check(song.block_at(3, 3) == Vector3i(3, 0, 20), "a recorded riff from the last row can be placed")

	# The tray holds more riffs than it shows.
	var shelf := Rect2(0.0, Tray.LABEL, tray.size.x, tray.size.y - Tray.LABEL)
	var last := tray.riffs.size()
	var heard: Array[int] = []
	var note_hover := func(riff: int) -> void: heard.append(riff)
	tray.hovered.connect(note_hover)
	check(not shelf.encloses(tray.tile_rect(last)), "the last riff starts out of view")
	await move(tile.call(4))
	await shot("tray_top")
	await wheel(10)
	check(shelf.encloses(tray.tile_rect(last)) and is_equal_approx(tray.tile_rect(last).end.y, tray.size.y), "the wheel scrolls to the last riff and stops there")
	var under := tray.riff_at(_at - tray.global_position)
	check(under > 4 and heard[-1] == under, "the riff that arrives under the mouse is the one heard")
	check(tray.riff_at(Vector2(20.0, Tray.LABEL - 4.0)) == 0, "riffs hidden behind the family names cannot be picked")
	await shot("tray_end")
	for riff: int in [36, 40, 44, 48]:
		await click(tile.call(riff))
		check(main.brush == riff, "%s can be picked up" % tray.riffs[riff - 1].name)
	await move(tile.call(44))
	await button(tile.call(44), MOUSE_BUTTON_LEFT, true)
	await move(cell.call(2, 0), MOUSE_BUTTON_MASK_LEFT)
	await button(cell.call(2, 0), MOUSE_BUTTON_LEFT, false)
	check(song.block_at(2, 3) == Vector3i(2, 0, 44), "a riff can be dragged off the scrolled tray")
	await move(tile.call(last))
	await wheel(-10)
	check(shelf.encloses(tray.tile_rect(1)) and not shelf.encloses(tray.tile_rect(last)), "scrolling back returns to the top")
	var bar := tray.global_position + Vector2(tray.size.x - 7.0, Tray.LABEL + 10.0)
	await move(bar)
	await button(bar, MOUSE_BUTTON_LEFT, true)
	await move(bar + Vector2(0.0, 60.0), MOUSE_BUTTON_MASK_LEFT)
	var partway := -tray.tile_rect(1).position.y + Tray.LABEL
	await move(bar + Vector2(0.0, 400.0), MOUSE_BUTTON_MASK_LEFT)
	await button(bar + Vector2(0.0, 400.0), MOUSE_BUTTON_LEFT, false)
	check(partway > 20.0 and shelf.encloses(tray.tile_rect(last)), "the scroll bar drags too")
	await key(KEY_ESCAPE)
	await click(cell.call(0, 0)) # Dusty Kit, from the top row
	await seconds(0.6)
	check(main.brush == 2 and shelf.encloses(tray.tile_rect(2)), "lifting a block brings its riff into view")
	await move(tile.call(2))
	await wheel(-10)
	await move(Vector2(640, 66)) # or the riff under the mouse keeps playing
	tray.hovered.disconnect(note_hover)

	# Stopped: silence, then a hover plays at once, then silence again.
	await key(KEY_SPACE)
	await seconds(2.6)
	check(await loudest(0.4) < -55.0, "Space stops the song")
	await move(tile.call(1))
	check(await loudest(0.5) > -30.0, "hovering a riff plays it even while stopped")
	await move(Vector2(640, 66))
	await seconds(2.6)
	check(await loudest(0.4) < -55.0, "moving away stops the preview")

	root.size = Vector2i(1700, 1000)
	await frames(6)
	await key(KEY_SPACE)
	await seconds(2.0)
	await shot("large")
	check(tray.tile_rect(last).end.y >= tray.size.y - 0.5 or tray.tile_rect(1).position.y == Tray.LABEL, "a taller window leaves no gap under the tray")
	root.size = Vector2i(1100, 800)
	await frames(6)
	await shot("narrow")
	root.size = Vector2i(1280, 720)
	await frames(6)
	await _song_files(cell)
	main.queue_free()
	await frames(4)
	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)
