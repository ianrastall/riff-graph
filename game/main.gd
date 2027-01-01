extends Control
## Puts the pieces together: song model -> sound engine, mouse and keys -> song model.

const IDENTITY := "Oberon.RiffGraph" ## the same in installer/RiffGraph.iss
const HINTS := {
	"": "Hover a riff to hear it. Click it, then paint it on the grid. Scroll for more.",
	"tray": "Click to pick this riff up, or drag it straight onto the grid.",
	"cell": "Click or drag to paint. Right-click erases.",
	"block": "Click to replace. Right-click erases.",
	"empty_hand": "Pick a riff below, or click a block to copy it.",
	"ruler": "Click to jump to this bar.",
	"track": "Click to mute or unmute this track (or press 1 to 4).",
	"volume": "Drag to set this track's volume, or scroll.",
}

var engine := RiffEngine.new()
var song: Song
var playing := false
var brush := 0

var stage := Stage.new()
var grid := GridView.new()
var tray := Tray.new()
var hint := Label.new()
var title := Label.new()
var song_label := Label.new()
var question := Question.new(_button)
var new_button: Button
var open_button: Button
var save_button: Button
var play_button: Button
var undo_button: Button
var redo_button: Button
var clear_button: Button

var _player := AudioStreamPlayer.new()
var _latency := 0.0
var _shown_position := 0.0
var _hint_key := ""
var _notice_until := 0 ## a notice covers the hints until this time, in ms

## Asks where to save or what to open, then calls `then` with the path. Tests replace it.
var choose_file: Callable = _choose_file
var _choosing := false
var _path := "" ## of the open song; empty until it is saved
var _saved := [] ## what _work() was when last saved

var recovery := Recovery.new()
var _recovery_works := true


func _ready() -> void:
	if not engine.setup(AudioServer.get_mix_rate(), FileAccess.get_file_as_bytes("res://riff_kit.bin")):
		OS.alert("The sound engine could not start: its sounds are missing or damaged.", "Riff Graph")
		get_tree().quit(1)
		return

	var riffs := engine.get_riffs()
	var lengths := PackedInt32Array([0])
	var shapes: Array[PackedFloat32Array] = [PackedFloat32Array()]
	for i in riffs.size():
		lengths.append(riffs[i].bars)
		shapes.append(engine.get_riff_shape(i + 1, riffs[i].bars * 20))
	song = Song.new(lengths)
	for view in [stage, grid, tray]:
		view.riffs = riffs
		if view != tray:
			view.song = song
		if view != stage:
			view.shapes = shapes
		add_child(view)

	title.text = "Riff Graph"
	title.add_theme_font_size_override("font_size", 30)
	hint.add_theme_font_size_override("font_size", 15)
	hint.add_theme_color_override("font_color", Style.INK_DIM)
	hint.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	hint.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	song_label.add_theme_font_size_override("font_size", 13)
	song_label.add_theme_color_override("font_color", Style.INK_DIM)
	song_label.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	for label: Label in [title, hint, song_label]:
		label.add_theme_font_override("font", Style.font())
		add_child(label)
	play_button = _button("Play", toggle_play)
	undo_button = _button("Undo", song.undo)
	redo_button = _button("Redo", song.redo)
	clear_button = _button("Clear", song.clear)
	new_button = _button("New", new_song, "Start an empty song (Ctrl+N)")
	open_button = _button("Open", open_song, "Open a saved song (Ctrl+O)")
	save_button = _button("Save", save_song, "Save this song (Ctrl+S)\nSave a copy under a new name (Ctrl+Shift+S)")
	for b: Button in [play_button, undo_button, redo_button, clear_button, new_button, open_button, save_button]:
		add_child(b)
	add_child(question)
	get_tree().auto_accept_quit = false # so closing can offer to save first
	get_window().min_size = Vector2i(800, 450)
	get_window().files_dropped.connect(_on_files_dropped)
	if OS.has_feature("template") and DisplayServer.get_name() == "Windows":
		RiffDesktop.identify(DisplayServer.window_get_native_handle(DisplayServer.WINDOW_HANDLE), IDENTITY)
		_fit_window()

	song.changed.connect(_on_song_changed)
	tray.hovered.connect(func(riff: int) -> void:
		engine.audition(riff)
		_hint("tray" if riff else ""))
	tray.picked.connect(set_brush)
	tray.dragged.connect(grid.hover_global)
	tray.dropped.connect(grid.drop_global)
	grid.mute_pressed.connect(toggle_mute)
	grid.volume_dragged.connect(set_volume)
	grid.bar_pressed.connect(engine.seek_bar)
	grid.riff_lifted.connect(set_brush)
	grid.pointed.connect(func(what: String) -> void:
		_hint("empty_hand" if what in ["cell", "block"] and not brush else what))
	resized.connect(_layout)
	_layout()
	_hint("")

	# Open on a beat that is already playing, with a bass line in hand.
	song.place(0, 0, 2)
	song.place(0, 2, 2)
	song.forget_history()
	_mark_saved("")
	_on_song_changed()
	set_brush(6)
	_player.stream = engine
	add_child(_player)
	_player.play()
	_latency = AudioServer.get_output_latency()
	toggle_play()
	var wanted := song_from(OS.get_cmdline_user_args())
	var lost := recovery.start(song.riff_bars)
	if lost.has("error"):
		question.ask("Unsaved work from last time can't be brought back: %s" % lost.error, ["OK"])
	elif not lost.is_empty():
		_start(lost.path, lost.blocks, lost.muted, lost.volumes)
		_saved = [] # so it counts as unsaved, as it was
		_show_name()
		_notice("Brought back unsaved work on \"%s\"" % song_name(), 8000)
	if wanted:
		_offer_to_save(open_path.bind(wanted))
	var timer := Timer.new()
	timer.timeout.connect(_keep_safe)
	add_child(timer)
	timer.start(1.0)


func _process(_delta: float) -> void:
	if song == null:
		return
	# The engine reports where it has mixed up to; shift that to what the ears hear now.
	var loop := float(song.loop_bars())
	var at := engine.get_position_bars()
	if playing:
		at += (AudioServer.get_time_since_last_mix() - _latency) / engine.get_seconds_per_bar()
		if at < 0.0:
			at = at + loop if _shown_position > loop * 0.5 else 0.0
	_shown_position = at
	var levels := engine.get_levels()
	for view in [stage, grid]:
		view.position_bars = at
		view.levels = levels
		view.playing = playing
	if Time.get_ticks_msec() >= _notice_until:
		hint.text = HINTS[_hint_key]
	stage.plot()
	grid.queue_redraw()


func _unhandled_key_input(event: InputEvent) -> void:
	if not event.pressed or event.echo or song == null:
		return
	var key: int = event.keycode
	if question.visible:
		question.press_key(key)
	elif event.ctrl_pressed and key == KEY_N:
		new_song()
	elif event.ctrl_pressed and key == KEY_O:
		open_song()
	elif event.ctrl_pressed and key == KEY_S:
		if event.shift_pressed:
			save_song_as()
		else:
			save_song()
	elif key == KEY_SPACE:
		toggle_play()
	elif key == KEY_ESCAPE:
		set_brush(0)
	elif key >= KEY_1 and key <= KEY_4:
		toggle_mute(key - KEY_1)
	elif event.ctrl_pressed and (key == KEY_Y or (key == KEY_Z and event.shift_pressed)):
		song.redo()
	elif event.ctrl_pressed and key == KEY_Z:
		song.undo()


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		if song == null:
			get_tree().quit()
		else: # a moment later: nodes cannot be added while this notice goes round
			_offer_to_save.call_deferred(_quit)


func _quit() -> void:
	recovery.finish()
	get_tree().quit()


# --- Song files -------------------------------------------------------------
func is_unsaved() -> bool:
	if _path.is_empty() and song.blocks.is_empty():
		return false # nothing worth keeping
	return _work() != _saved


## Everything worth asking about before it is lost. Mutes are saved too, but they are mostly for listening.
func _work() -> Array:
	var blocks := song.blocks.duplicate()
	blocks.sort()
	return [blocks, grid.volumes.duplicate()]


func new_song() -> void:
	_offer_to_save(func() -> void: _start("", [], [false, false, false, false], [100, 100, 100, 100]))


func open_song() -> void:
	_offer_to_save(func() -> void: choose_file.call(false, open_path))


## The first song among some paths, or "".
func song_from(paths: PackedStringArray) -> String:
	for path in paths:
		if path.get_extension().to_lower() == SongFile.EXTENSION:
			return path
	return ""


func _on_files_dropped(paths: PackedStringArray) -> void:
	var path := song_from(paths)
	if path and not question.visible and not _choosing:
		_offer_to_save(open_path.bind(path))


func open_path(path: String) -> void:
	var found := SongFile.read(path, song.riff_bars)
	if found.has("error"):
		question.ask("\"%s\" can't be opened: %s" % [path.get_file(), found.error], ["OK"])
		return
	_start(path, found.blocks, found.muted, found.volumes)
	_notice("Opened %s" % song_name())


## `then` is called only once the song is safely on disk.
func save_song(then := Callable()) -> void:
	if _path.is_empty():
		save_song_as(then)
	else:
		_save_to(_path, then)


func save_song_as(then := Callable()) -> void:
	choose_file.call(true, func(path: String) -> void:
		if path.get_extension().to_lower() == SongFile.EXTENSION:
			_save_to(path, then)
			return
		path += "." + SongFile.EXTENSION
		if not FileAccess.file_exists(path):
			_save_to(path, then)
			return
		question.ask("\"%s\" already exists. Replace it?" % path.get_file(), ["Replace", "Cancel"], func(i: int) -> void:
			if i == 0:
				_save_to(path, then)))


func song_name() -> String:
	return _path.get_file().get_basename() if _path else "Untitled"


func _save_to(path: String, then: Callable) -> void:
	song.end_edit() # in case of a save in the middle of a brush stroke
	if not SongFile.write(path, SongFile.to_text(song.blocks, grid.muted, grid.volumes, tray.riffs)):
		question.ask("\"%s\" could not be saved there. Try another folder." % path.get_file(), ["OK"])
		return
	_mark_saved(path)
	_notice("Saved %s" % song_name())
	if then.is_valid():
		then.call()


func _start(path: String, blocks: Array[Vector3i], muted: Array[bool], volumes: Array[int]) -> void:
	song.start_from(blocks)
	engine.seek_bar(0)
	for track in Song.TRACKS:
		set_volume(track, volumes[track])
		if grid.muted[track] != muted[track]:
			toggle_mute(track)
	_mark_saved(path)


func _mark_saved(path: String) -> void:
	_path = path
	_saved = _work()
	_show_name()


func _show_name() -> void:
	song_label.text = song_name() + (" (not saved)" if is_unsaved() else "")
	get_window().title = "%s%s - Riff Graph" % ["*" if is_unsaved() else "", song_name()]


## Every second: unsaved work goes to the safety copy, if it changed.
func _keep_safe() -> void:
	if not is_unsaved():
		recovery.drop()
		return
	var works := recovery.keep(_path, SongFile.to_text(song.blocks, grid.muted, grid.volumes, tray.riffs))
	if _recovery_works and not works:
		_notice("Your unsaved work can't be protected: the disk may be full. Save it soon.", 8000)
	_recovery_works = works


func _offer_to_save(then: Callable) -> void:
	if not is_unsaved():
		then.call()
		return
	question.ask("Save changes to \"%s\" first?" % song_name(), ["Save", "Don't save", "Cancel"], func(i: int) -> void:
		if i == 0:
			save_song(then)
		elif i == 1:
			then.call())


func _choose_file(to_save: bool, then: Callable) -> void:
	if _choosing:
		return
	_choosing = true
	var mode := DisplayServer.FILE_DIALOG_MODE_SAVE_FILE if to_save else DisplayServer.FILE_DIALOG_MODE_OPEN_FILE
	var suggested := (_path.get_file() if _path else "My song." + SongFile.EXTENSION) if to_save else ""
	var folder := _path.get_base_dir() if _path else OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS)
	var error := DisplayServer.file_dialog_show("Save song" if to_save else "Open song", folder, suggested, false, mode,
		PackedStringArray(["*.%s;Riff Graph songs" % SongFile.EXTENSION]),
		func(chosen: bool, paths: PackedStringArray, _filter: int) -> void:
			_choosing = false
			if chosen and not paths.is_empty():
				then.call(paths[0]))
	if error != OK:
		_choosing = false
		question.ask("Windows could not show its file window.", ["OK"])


# --- Playing ----------------------------------------------------------------
func toggle_play() -> void:
	playing = not playing
	engine.set_playing(playing)
	play_button.text = "Stop" if playing else "Play"


func toggle_mute(track: int) -> void:
	grid.muted[track] = not grid.muted[track]
	engine.set_muted(track, grid.muted[track])


func set_volume(track: int, percent: int) -> void:
	grid.volumes[track] = percent
	engine.set_volume(track, pow(percent / 100.0, 2.0)) # squared, so the slider feels even to the ear
	_show_name()


func set_brush(riff: int) -> void:
	brush = riff
	grid.brush = riff
	tray.brush = riff
	if riff:
		tray.reveal(riff)
	tray.queue_redraw()


func _on_song_changed() -> void:
	for track in Song.TRACKS:
		for bar in Song.BARS:
			var b := song.block_at(track, bar)
			engine.set_cell(track, bar, b.z, 0 if b == Song.NONE else bar - b.y)
	engine.set_loop_bars(song.loop_bars())
	undo_button.disabled = not song.can_undo()
	redo_button.disabled = not song.can_redo()
	clear_button.disabled = song.blocks.is_empty()
	_show_name()


func _hint(key: String) -> void:
	_hint_key = key


func _notice(words: String, duration := 2500) -> void:
	hint.text = words
	_notice_until = Time.get_ticks_msec() + duration


func _button(words: String, action: Callable, tip := "") -> Button:
	var b := Button.new()
	b.text = words
	b.tooltip_text = tip
	b.focus_mode = Control.FOCUS_NONE # so Space always means play/stop
	b.pressed.connect(action)
	b.add_theme_font_override("font", Style.font())
	b.add_theme_font_size_override("font_size", 16)
	for look: Array in [["normal", 0.10], ["hover", 0.22], ["pressed", 0.32], ["disabled", 0.04]]:
		var box := StyleBoxFlat.new()
		box.bg_color = Style.PAPER.lerp(Style.RULE_BAR * Color(1, 1, 1, 0) + Color(0.56, 0.83, 0.86), look[1])
		box.set_corner_radius_all(5)
		b.add_theme_stylebox_override(look[0], box)
	b.add_theme_color_override("font_color", Style.INK)
	b.add_theme_color_override("font_disabled_color", Color(Style.INK_DIM, 0.5))
	return b


## The window is laid out for 1280 x 720 at 100%. On a denser screen that would be tiny.
func _fit_window() -> void:
	var window := get_window()
	var screen := DisplayServer.screen_get_usable_rect(window.current_screen)
	var wanted := Vector2(1280, 720) * maxf(1.0, DisplayServer.screen_get_dpi(window.current_screen) / 96.0)
	var fits := minf(1.0, minf(screen.size.x * 0.95 / wanted.x, screen.size.y * 0.9 / wanted.y))
	window.size = Vector2i(wanted * fits)
	window.position = screen.position + (screen.size - window.size) / 2


func _layout() -> void:
	var m := Style.MARGIN
	var w := size.x - m * 2.0
	title.position = Vector2(m, 18.0)
	title.size = Vector2(170.0, 40.0)
	var x := size.x - m
	for b: Button in [save_button, open_button, new_button, clear_button, redo_button, undo_button, play_button]:
		x -= 62.0
		b.position = Vector2(x, 20.0)
		b.size = Vector2(62.0, 36.0)
		x -= 16.0 if b == new_button else 5.0
	song_label.position = Vector2(m + 2.0, 50.0)
	song_label.size = Vector2(w * 0.5, 18.0)
	hint.position = Vector2(m + 184.0, 20.0)
	hint.size = Vector2(x - hint.position.x - 16.0, 36.0)

	# The tray and grid grow gently with the window; the stage takes the rest.
	var extra := maxf(0.0, size.y - 720.0)
	var tray_h := 220.0 + extra * 0.25
	var grid_h := 254.0 + extra * 0.35
	tray.position = Vector2(m, size.y - 20.0 - tray_h)
	tray.size = Vector2(w + Tray.BAR, tray_h) # the scroll bar sits in the margin
	grid.position = Vector2(m, tray.position.y - 16.0 - grid_h)
	grid.size = Vector2(w, grid_h)
	stage.position = Vector2(m, 72.0)
	stage.size = Vector2(w, grid.position.y - 72.0)


func _draw() -> void:
	draw_rect(Rect2(Vector2.ZERO, size), Style.PAPER)
