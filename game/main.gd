extends Control
## Puts the pieces together: song model -> sound engine, mouse and keys -> song model.

const IDENTITY := "Oberon.RiffGraph" ## the same in installer/RiffGraph.iss
const HINTS := {
	"": "Hover a riff to hear it. Click it, then paint it on the grid.",
	"tray": "Click to pick this riff up, or drag it straight onto the grid.",
	"cell": "Click or drag to paint. Right-click erases.",
	"block": "Click to replace. Right-click erases.",
	"empty_hand": "Pick a riff below, or click a block to copy it.",
	"room": "How much of the room is heard around everything.",
	"ruler": "Click to jump to this bar.",
	"map": "The whole song: drag to move along it, or use the wheel.",
	"track": "Click to mute or unmute this track (or press 1 to 8).",
	"volume": "Drag to set this track's volume, or scroll.",
	"swap": "Swap one riff of this track for another, everywhere at once.",
	"beats": "Click for a song with three or four beats in a bar.",
	"lead": "Lead-ins: a riff's last beats run into its first block here.",
	"adjust": "Click to choose its part, tempo and key.",
	"add": "Click to add a WAV, MP3, FLAC or M4A file of your own.",
	"half": "Half time: half as fast, in twice the bars (or press H).",
	"double": "Double time: twice as fast, in half the bars (or press D).",
	"family": "Click to see these riffs.",
}

const NO_RIFF := {"name": "", "family": -1, "bars": 0}
const MATCH_WORDS: Array[String] = ["Not with this song", "Allowable", "Workable", "Good match"]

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
var room := RoomSlider.new()
var question := Question.new(_button)
var balance := Balance.new(_button)
var sounds: Sounds
var sound_window := SoundWindow.new(_button)
var new_button: Button
var open_button: Button
var save_button: Button
var export_button: Button
var play_button: Button
var undo_button: Button
var redo_button: Button
var clear_button: Button
var balance_button: Button

var _riffs := [] ## shared with the views: what this song can have. The player's sounds come and go in it
var _known: Array ## every riff there is, whatever its time signature
var _all_bars: PackedInt32Array ## Song.all_bars()
var swapping := Vector2i(-1, 0) ## the track and the riff on it that is being swapped for another
var _shapes: Array[PackedFloat32Array]
var _player := AudioStreamPlayer.new()
var _latency := 0.0
var _shelf := 0.0 ## height of the tray; the same for every time signature, so that nothing jumps
var _shown_position := 0.0
var _hint_key := ""
var _notice_until := 0 ## a notice covers the hints until this time, in ms

## Shows the file window to "save" or "open" a song, to "export" it, to pick a "folder" or a "sound", then calls
## `then` with the path. Tests replace it.
var choose_file: Callable = _choose_file
var _choosing := false
var _exporting := -1 ## the task that is writing sound files, or -1
var _export_work: SongExport
var _path := "" ## of the open song; empty until it is saved
var _saved := [] ## what _work() was when last saved

var recovery := Recovery.new()
var _recovery_works := true
var _kept := [] ## what _work() was when last kept safe


func _ready() -> void:
	if not engine.setup(AudioServer.get_mix_rate(), SongExport.kit(), 4):
		OS.alert("The sound engine could not start: its sounds are missing or damaged.", "Riff Graph")
		get_tree().quit(1)
		return

	_known = engine.get_riffs()
	_all_bars = Song.all_bars(_known)
	_riffs.resize(Sounds.FIRST + Sounds.MOST - 1) # with room for the player's own
	_shapes.resize(_riffs.size() + 1)
	song = Song.new(PackedInt32Array())
	sounds = Sounds.new(engine, AudioServer.get_mix_rate())
	_load_riffs()
	for view in [stage, grid, tray]:
		view.riffs = _riffs
		if view != tray:
			view.song = song
		if view != stage:
			view.shapes = _shapes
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
	undo_button = _button("Undo", undo)
	redo_button = _button("Redo", redo)
	clear_button = _button("Clear", song.clear)
	balance_button = _button("Balance", toggle_balance, "Share 100% between the tracks (B)")
	new_button = _button("New", new_song, "Start an empty song (Ctrl+N)")
	open_button = _button("Open", open_song, "Open a saved song (Ctrl+O)")
	save_button = _button("Save", save_song, "Save this song (Ctrl+S)\nSave a copy under a new name (Ctrl+Shift+S)")
	export_button = _button("Export", export_song, "Make sound files of this song (Ctrl+E)")
	for b: Button in [play_button, undo_button, redo_button, clear_button, balance_button, new_button, open_button, save_button, export_button]:
		add_child(b)
	room.changed.connect(set_room)
	room.pointed.connect(func(inside: bool) -> void: _hint("room" if inside else ""))
	add_child(room)
	add_child(balance)
	add_child(sound_window)
	add_child(question)
	get_tree().auto_accept_quit = false # so closing can offer to save first
	get_window().min_size = Vector2i(800, 450)
	get_window().files_dropped.connect(_on_files_dropped)
	if OS.has_feature("template") and DisplayServer.get_name() == "Windows":
		RiffDesktop.identify(DisplayServer.window_get_native_handle(DisplayServer.WINDOW_HANDLE), IDENTITY)
		_fit_window()

	song.changed.connect(_on_song_changed)
	tray.hovered.connect(func(riff: int) -> void:
		if swapping.y:
			_try_swap(riff)
		else:
			_listen_to(riff)
		_hint("tray" if riff else ""))
	tray.shown_anew.connect(_show_matches)
	tray.add_pressed.connect(add_sound)
	tray.adjust_pressed.connect(adjust_sound)
	sounds.fitted.connect(_on_sound_fitted)
	sounds.imported.connect(_on_sound_imported)
	sounds.refused.connect(func(path: String, why: String) -> void:
		_notice("", 0)
		question.ask("\"%s\" can't be used: %s" % [path.get_file(), why], ["OK"]))
	sound_window.changed.connect(func() -> void:
		sounds.fit(sound_window.id)
		_show_name())
	sound_window.name_changed.connect(func() -> void:
		_list_sounds()
		_show_name())
	sound_window.remove_pressed.connect(remove_sound)
	sound_window.listen_toggled.connect(func() -> void: _listen_to(0))
	sound_window.closed.connect(func() -> void: _listen_to(0))
	tray.pointed.connect(_hint)
	tray.speed_pressed.connect(toggle_speed)
	tray.picked.connect(func(riff: int) -> void:
		if swapping.y:
			swap_for(riff)
		else:
			set_brush(riff))
	tray.dragged.connect(grid.hover_global)
	tray.dropped.connect(grid.drop_global)
	grid.mute_pressed.connect(toggle_mute)
	grid.volume_dragged.connect(set_volume)
	grid.lead_pressed.connect(toggle_lead)
	balance.balanced.connect(func(volumes: Array[int]) -> void:
		for track in Song.TRACKS:
			set_volume(track, volumes[track]))
	grid.bar_pressed.connect(engine.seek_bar)
	grid.riff_lifted.connect(func(riff: int) -> void:
		if swapping.y:
			start_swap(grid.pointed_cell().x, riff)
		else:
			set_brush(riff))
	grid.swap_pressed.connect(func(track: int) -> void:
		if swapping.x == track:
			end_swap()
		else:
			start_swap(track))
	grid.beats_pressed.connect(change_beats)
	grid.refused.connect(func(track: int) -> void: _notice(_why_not(track), 4000))
	grid.match_of = engine.get_match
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
	engine.finish_loading() # to begin with the first hit
	toggle_play()
	var wanted := song_from(OS.get_cmdline_user_args())
	var lost := recovery.start(_all_bars)
	if lost.has("error"):
		question.ask("Unsaved work from last time can't be brought back: %s" % lost.error, ["OK"])
	elif not lost.is_empty():
		_start(lost.path, lost.blocks, lost.muted, lost.volumes, lost.leads, lost.sounds, lost.beats, lost.room)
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
		hint.text = "Exporting... %d%%" % int(_export_work.progress * 100.0) if _exporting >= 0 else _hint_words()
	var news := engine.take_news()
	if not news.is_empty():
		_learn(news)
	grid.seconds_per_bar = engine.get_seconds_per_bar()
	grid.keep_up()
	stage.first = grid.first
	stage.plot()
	grid.queue_redraw()
	if sound_window.visible:
		sound_window.position_bars = at
		sound_window.queue_redraw()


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
	elif event.ctrl_pressed and key == KEY_E:
		export_song()
	elif key == KEY_SPACE:
		toggle_play()
	elif key in [KEY_PAGEUP, KEY_PAGEDOWN]:
		grid.scroll_to(grid.first + Style.BARS_SHOWN * (1 if key == KEY_PAGEDOWN else -1))
	elif key in [KEY_LEFT, KEY_RIGHT]:
		grid.scroll_to(grid.first + 4 * (1 if key == KEY_RIGHT else -1))
	elif key == KEY_HOME:
		grid.scroll_to(0)
	elif key == KEY_END:
		grid.scroll_to(song.loop_bars() - Style.BARS_SHOWN + 4)
	elif key == KEY_H and brush:
		toggle_speed(brush, Song.HALF_TIME)
	elif key == KEY_D and brush:
		toggle_speed(brush, Song.DOUBLE_TIME)
	elif key == KEY_B:
		toggle_balance()
	elif key == KEY_ESCAPE and sound_window.visible:
		sound_window.close()
	elif key == KEY_ESCAPE and swapping.y:
		end_swap()
	elif key == KEY_ESCAPE:
		set_brush(0)
	elif key >= KEY_1 and key < KEY_1 + Song.TRACKS:
		toggle_mute(key - KEY_1)
	elif event.ctrl_pressed and (key == KEY_Y or (key == KEY_Z and event.shift_pressed)):
		redo()
	elif event.ctrl_pressed and key == KEY_Z:
		undo()


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		if song == null:
			get_tree().quit()
		else: # a moment later: nodes cannot be added while this notice goes round
			_close.call_deferred()


func _close() -> void:
	if _exporting < 0:
		_offer_to_save(_quit)
		return
	question.ask("The export is not finished. Stop it?", ["Stop it", "Go on"], func(i: int) -> void:
		if i == 0:
			_export_work.stopped = true
			_offer_to_save(_quit))


func _quit() -> void:
	if _exporting >= 0:
		WorkerThreadPool.wait_for_task_completion(_exporting)
	sounds.finish()
	recovery.finish()
	get_tree().quit()


# --- Song files -------------------------------------------------------------
func is_unsaved() -> bool:
	if _path.is_empty() and song.blocks.is_empty() and sounds.all.is_empty():
		return false # nothing worth keeping
	return _work() != _saved


## Everything worth asking about before it is lost. Mutes are saved too, but they are mostly for listening.
func _work() -> Array:
	var blocks := song.blocks.duplicate()
	blocks.sort()
	return [blocks, grid.volumes.duplicate(), grid.leads.duplicate(), sounds.settings(), song.beats, room.percent]


func new_song() -> void:
	_offer_to_save(func() -> void: _start("", [], Song.all_off(), Song.full_volumes(), Song.all_off(), {}, song.beats))


func open_song() -> void:
	_offer_to_save(func() -> void: choose_file.call("open", open_path))


## The first song among some paths, or "".
func song_from(paths: PackedStringArray) -> String:
	for path in paths:
		if path.get_extension().to_lower() == SongFile.EXTENSION:
			return path
	return ""


func _on_files_dropped(paths: PackedStringArray) -> void:
	var path := song_from(paths)
	if question.visible or _choosing:
		return
	if path:
		_offer_to_save(open_path.bind(path))
	else:
		add_sounds(paths)


func open_path(path: String) -> void:
	var found := SongFile.read(path, _all_bars)
	if found.has("error"):
		question.ask("\"%s\" can't be opened: %s" % [path.get_file(), found.error], ["OK"])
		return
	_start(path, found.blocks, found.muted, found.volumes, found.leads, found.sounds, found.beats, found.room)
	_notice("Opened %s" % song_name())


## `then` is called only once the song is safely on disk.
func save_song(then := Callable()) -> void:
	if _path.is_empty():
		save_song_as(then)
	else:
		_save_to(_path, then)


func save_song_as(then := Callable()) -> void:
	choose_file.call("save", func(path: String) -> void:
		if path.get_extension().to_lower() == SongFile.EXTENSION:
			_save_to(path, then)
			return
		path += "." + SongFile.EXTENSION
		_unless_there([path], _save_to.bind(path, then)))


## Files the file window has not asked about are not replaced without a question.
func _unless_there(paths: Array, then: Callable) -> void:
	var there := paths.filter(func(path: String) -> bool: return FileAccess.file_exists(path))
	if there.is_empty():
		then.call()
		return
	var words := "\"%s\" already exists. Replace it?" % there[0].get_file()
	if there.size() > 1:
		words = "%d of these files already exist, \"%s\" among them. Replace them?" % [there.size(), there[0].get_file()]
	question.ask(words, ["Replace", "Cancel"], func(i: int) -> void:
		if i == 0:
			then.call())


func song_name() -> String:
	return _path.get_file().get_basename() if _path else "Untitled"


func _save_to(path: String, then: Callable) -> void:
	song.end_edit() # in case of a save in the middle of a brush stroke
	if not SongFile.write_bytes(path, _file_bytes()):
		question.ask("\"%s\" could not be saved there. Try another folder." % path.get_file(), ["OK"])
		return
	_mark_saved(path)
	_notice("Saved %s" % song_name())
	if then.is_valid():
		then.call()


## Asks what to make, then where, and leaves the work to another thread. The music plays on.
func export_song() -> void:
	if _exporting >= 0:
		return
	song.end_edit()
	var work := SongExport.new(song, grid.muted, grid.volumes, grid.leads, sounds.all, room.percent)
	if work.tracks().is_empty():
		question.ask("There is nothing to export: no track with riffs can be heard.", ["OK"])
		return
	question.ask("Export \"%s\" as WAV, 24-bit and 48 kHz? Muted tracks are left out." % song_name(), ["Whole song", "Each track", "Cancel"], func(i: int) -> void:
		if i == 0:
			choose_file.call("export", func(path: String) -> void:
				if path.get_extension().to_lower() == SongExport.EXTENSION:
					_export(work, {RiffEngine.ALL_TRACKS: path})
					return
				path += "." + SongExport.EXTENSION
				_unless_there([path], _export.bind(work, {RiffEngine.ALL_TRACKS: path})))
		elif i == 1:
			choose_file.call("folder", func(folder: String) -> void:
				var paths := work.track_paths(folder, song_name())
				_unless_there(paths.values(), _export.bind(work, paths))))


func _export(work: SongExport, paths: Dictionary) -> void:
	export_button.disabled = true
	_notice("", 0) # how far it is comes in place of the hints
	_export_work = work
	_exporting = WorkerThreadPool.add_task(func() -> void: _exported.call_deferred(work.write(paths), paths))


func _exported(failed: String, paths: Dictionary) -> void:
	WorkerThreadPool.wait_for_task_completion(_exporting)
	_exporting = -1
	export_button.disabled = false
	if _export_work.stopped:
		return
	if failed.is_empty():
		_notice("Exported %s" % (paths.values()[0].get_file() if paths.size() == 1 else "%d tracks" % paths.size()), 5000)
		return
	var words := "\"%s\" could not be written. The disk may be full, or the file open in another program." % failed.get_file()
	_notice(words, 8000)
	if not question.visible: # never in place of another question
		question.ask(words, ["OK"])


func _start(path: String, blocks: Array[Vector3i], muted: Array[bool], volumes: Array[int], leads: Array[bool], its_sounds: Dictionary, beats := 4, its_room := Song.ROOM) -> void:
	sound_window.close()
	end_swap()
	if Sounds.is_id(brush):
		set_brush(0)
	song.start_from([]) # before the sounds in it go
	sounds.start_from({})
	_set_beats(beats)
	sounds.start_from(its_sounds)
	_list_sounds()
	grid.leads.assign(leads)
	song.start_from(blocks)
	engine.finish_loading()
	engine.seek_bar(0)
	grid.first = 0
	set_room(its_room)
	for track in Song.TRACKS:
		set_volume(track, volumes[track])
		if grid.muted[track] != muted[track]:
			toggle_mute(track)
	_mark_saved(path)


func _file_bytes() -> PackedByteArray:
	return SongFile.to_bytes(song.blocks, grid.muted, grid.volumes, grid.leads, _riffs, sounds.all, song.beats, room.percent)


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
		_kept = []
		return
	var now := [_path, _work(), grid.muted.duplicate()]
	if _recovery_works and now == _kept:
		return # with sounds of the player's own it can be some megabytes
	var works := recovery.keep(_path, _file_bytes())
	_kept = now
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


func _choose_file(what: String, then: Callable) -> void:
	if _choosing:
		return
	_choosing = true
	var sound := what in ["export", "folder", "sound"]
	var heading: String = {"save": "Save song", "open": "Open song", "export": "Export song", "folder": "Choose a folder for the tracks", "sound": "Add a sound"}[what]
	var mode: DisplayServer.FileDialogMode = {"open": DisplayServer.FILE_DIALOG_MODE_OPEN_FILE, "sound": DisplayServer.FILE_DIALOG_MODE_OPEN_FILE, "folder": DisplayServer.FILE_DIALOG_MODE_OPEN_DIR}.get(what, DisplayServer.FILE_DIALOG_MODE_SAVE_FILE)
	var suggested := ""
	if what in ["save", "export"]:
		suggested = "%s.%s" % [song_name() if _path else "My song", SongExport.EXTENSION if sound else SongFile.EXTENSION]
	var folder := _path.get_base_dir() if _path else OS.get_system_dir(OS.SYSTEM_DIR_MUSIC if sound else OS.SYSTEM_DIR_DOCUMENTS)
	var kinds := PackedStringArray(["*.%s;WAV sound" % SongExport.EXTENSION if sound else "*.%s;Riff Graph songs" % SongFile.EXTENSION])
	if what == "sound":
		kinds = PackedStringArray([",".join(Sounds.EXTENSIONS.map(func(e: String) -> String: return "*." + e)) + ";Sounds"])
	var error := DisplayServer.file_dialog_show(heading, folder, suggested, false, mode, PackedStringArray() if what == "folder" else kinds,
		func(chosen: bool, paths: PackedStringArray, _filter: int) -> void:
			_choosing = false
			if chosen and not paths.is_empty():
				then.call(paths[0]))
	if error != OK:
		_choosing = false
		question.ask("Windows could not show its file window.", ["OK"])


# --- Time signature ----------------------------------------------------------
## Riffs in four do not fit into three, nor the other way round, so this is for an empty song.
func change_beats() -> void:
	var beats := 7 - song.beats
	if song.blocks.is_empty() and sounds.all.is_empty():
		_start(_path, [], grid.muted.duplicate(), grid.volumes.duplicate(), grid.leads.duplicate(), {}, beats, room.percent)
		if _path:
			_saved = [] # the file has the other time signature
			_show_name()
		_notice("%d beats in a bar, with riffs of their own" % beats, 4000)
		return
	question.ask("Riffs in %d/4 can't be played in %d/4. Start a new song in %d/4?" % [song.beats, beats, beats], ["New song", "Cancel"], func(i: int) -> void:
		if i == 0:
			_offer_to_save(func() -> void: _start("", [], Song.all_off(), Song.full_volumes(), Song.all_off(), {}, beats)))


func _set_beats(beats: int) -> void:
	if beats == song.beats:
		return
	set_brush(0)
	_player.stop()
	engine.setup(AudioServer.get_mix_rate(), SongExport.kit(), beats)
	song.beats = beats
	sounds.beats = beats
	_load_riffs()
	for track in Song.TRACKS:
		engine.set_muted(track, grid.muted[track])
		engine.set_volume(track, SongExport.gain(grid.volumes[track]))
	engine.set_room(room.percent / 100.0)
	engine.set_playing(playing)
	_player.play()


## Everything that depends on which riffs there are.
func _load_riffs() -> void:
	_riffs.fill(NO_RIFF)
	_shapes.fill(PackedFloat32Array())
	var bars := Song.bars_for(_all_bars, song.beats)
	song.riff_bars = bars.duplicate()
	song.riff_bars.resize(Sounds.FIRST + Sounds.MOST)
	song.families = PackedInt32Array([-1])
	for id in range(1, bars.size()):
		song.families.append(_known[id - 1].family)
		if bars[id]:
			_riffs[id - 1] = _known[id - 1]
	if tray.riffs:
		tray.arrange()
		_show_matches()


## More is known about these riffs now: their shapes, and how they go with others.
func _learn(news: PackedInt32Array) -> void:
	for riff in news:
		if Song.plain(riff) == riff or _shapes[Song.plain(riff)].is_empty():
			_shapes[Song.plain(riff)] = engine.get_riff_shape(riff)
	_show_matches()


# --- What goes with what -----------------------------------------------------
## How each riff on the shelf goes with the rest of the song; or with the other tracks, while swapping.
func _show_matches() -> void:
	tray.matches.clear()
	for id in range(1, _riffs.size() + 1):
		if _riffs[id - 1].family == tray.family:
			var riff := tray.at_speed(id)
			tray.matches[riff] = engine.get_match(riff, _heard_with(riff))
	tray.queue_redraw()


func _heard_with(riff: int) -> PackedInt32Array:
	var found := PackedInt32Array()
	if swapping.y == 0: # as if it went on a track with others of its sort
		for other in song.heard_with(-1, 0, Song.BARS, song.sort_of(riff)):
			if Song.plain(other) != Song.plain(riff):
				found.append(other)
		return found
	for b in song.blocks:
		if b.x == swapping.x and Song.plain(b.z) == swapping.y:
			for other in song.heard_with(b.x, b.y, b.y + song.length(b.z)):
				if not found.has(other):
					found.append(other)
	return found


func _match_words(goes: Vector3i) -> String:
	if goes.y == 0:
		return ""
	if goes.x == 3:
		return "Good match."
	return "%s: %s %s." % [MATCH_WORDS[goes.x], "its notes rub against" if goes.z == 0 else "it covers", _riffs[Song.plain(goes.y) - 1].name]


func _why_not(track: int) -> String:
	return "This track has %s. Put %s on a track of their own." % [Style.FAMILY_NAMES[song.sort_on(track)].to_lower(), Style.FAMILY_NAMES[song.sort_of(brush)].to_lower()]


func _hint_words() -> String:
	var words: String = HINTS[_hint_key]
	if swapping.y:
		words = "Hover a riff to hear it in place of %s, click to swap. Esc ends." % _riffs[swapping.y - 1].name
	if _hint_key == "tray" and tray.hovered_riff():
		var goes := _match_words(tray.matches.get(tray.hovered_riff(), Vector3i(3, 0, 0)))
		return goes + " " + ("Click to swap." if swapping.y else "Click or drag it onto the grid.") if goes else words
	if _hint_key in ["cell", "block"] and brush:
		var at := grid.pointed_cell()
		if at.x < 0:
			return words
		if not song.takes(at.x, brush):
			return _why_not(at.x)
		var bar := song.fit(at.y, brush)
		var goes := _match_words(engine.get_match(brush, song.heard_with(at.x, bar, bar + song.length(brush))))
		return goes + " " + words if goes else words
	return words


# --- One riff for another, everywhere -----------------------------------------
func start_swap(track: int, riff := 0) -> void:
	riff = Song.plain(riff) if riff else song.main_riff(track)
	if track < 0 or riff == 0:
		return
	set_brush(0)
	_set_swapping(Vector2i(track, riff))
	tray.reveal(riff)
	_show_matches()


func end_swap() -> void:
	if swapping.y == 0:
		return
	_try_swap(0)
	_set_swapping(Vector2i(-1, 0))
	_show_matches()


func _set_swapping(what: Vector2i) -> void:
	swapping = what
	grid.swapping = what
	tray.swapping = what.y


## Lets the song be heard with this riff in place of the other; with 0, as it is.
func _try_swap(riff: int) -> void:
	if riff == 0 or not song.takes(swapping.x, riff, swapping.y):
		SongExport.tell(engine, song, grid.leads)
		engine.audition(riff)
		return
	SongExport.tell(engine, song.with_blocks(song.swapped(swapping.x, swapping.y, riff)), grid.leads)
	var here := song.block_at(swapping.x, clampi(int(_shown_position), 0, Song.BARS - 1))
	engine.audition(0 if playing and here != Song.NONE and Song.plain(here.z) == swapping.y else riff)


func swap_for(riff: int) -> void:
	var old := swapping
	if Song.plain(riff) == old.y:
		return
	if not song.takes(old.x, riff, old.y):
		_notice("This track also has other %s, so it can't take that." % Style.FAMILY_NAMES[song.sort_on(old.x, old.y)].to_lower(), 4000)
		return
	_set_swapping(Vector2i(old.x, Song.plain(riff))) # first, so that the song is shown as it will be
	var changed := song.swap(old.x, old.y, riff)
	engine.audition(0)
	if changed == 0:
		_set_swapping(old)
	var left := song.count_of(old.x, old.y)
	_notice("Swapped %s for %s%s. Ctrl+Z undoes it." % [_riffs[old.y - 1].name, _riffs[Song.plain(riff) - 1].name, ", except where there is no room" if left else ""] if changed else "There is no room for four bars there.", 5000)
	_show_matches()


# --- The player's own sounds -------------------------------------------------
func add_sound() -> void:
	choose_file.call("sound", func(path: String) -> void: add_sounds(PackedStringArray([path])))


func add_sounds(paths: PackedStringArray) -> void:
	for path in paths:
		if path.get_extension().to_lower() in Sounds.EXTENSIONS:
			_notice("Listening to %s..." % path.get_file(), 60000)
			sounds.import(path)


func adjust_sound(riff: int, note := "") -> void:
	var id := Song.plain(riff)
	sound_window.open(id, sounds.all[id], note)
	sound_window.move_to_front()
	question.move_to_front()
	_listen_to(0)


func remove_sound() -> void:
	var id := sound_window.id
	var uses := song.blocks.filter(func(b: Vector3i) -> bool: return Song.plain(b.z) == id).size()
	var go := func(i: int) -> void:
		if i != 0:
			return
		sound_window.close()
		if Song.plain(brush) == id:
			set_brush(0)
		song.set_sound_bars(id, 0)
		sounds.remove(id)
		_list_sounds()
		_show_name()
	if uses == 0:
		go.call(0)
	else:
		question.ask("Remove \"%s\" and its %s from the song? This can't be undone." % [sounds.all[id].name, "block" if uses == 1 else "%d blocks" % uses], ["Remove", "Cancel"], go)


func _on_sound_imported(id: int, steady: bool, cut_short: bool) -> void:
	_notice("Added %s" % sounds.all[id].name)
	_list_sounds()
	tray.reveal(id)
	var note := "" if steady else "No steady beat was found: it plays as recorded."
	adjust_sound(id, "Only its first ten minutes are used." if cut_short else note)
	_show_name()


func _on_sound_fitted(id: int) -> void:
	_shapes[id] = sounds.shape
	_list_sounds()
	SongExport.tell(engine, song, grid.leads) # the engine plays a sound only once it has it
	if sound_window.id == id:
		_listen_to(0)


## Makes the views and the song agree with the sounds there are.
func _list_sounds() -> void:
	for id in range(Sounds.FIRST, Sounds.FIRST + Sounds.MOST):
		var s: Sounds.Sound = sounds.all.get(id)
		_riffs[id - 1] = {"name": s.name, "family": Style.MY_SOUNDS, "bars": s.bars} if s else NO_RIFF
		if s == null:
			_shapes[id] = PackedFloat32Array()
		song.set_sound_bars(id, s.bars if s else 0)
		if Song.plain(brush) == id and not song.length(brush):
			set_brush(id if s else 0) # four bars have no half time
	tray.arrange()
	_show_matches()
	_update_balance()


## What is under the mouse; else the sound that is being adjusted.
func _listen_to(riff: int) -> void:
	engine.audition(riff if riff else (sound_window.id if sound_window.visible and sound_window.listening else 0))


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
	engine.set_volume(track, SongExport.gain(percent))
	_update_balance()
	_show_name()


func set_room(percent: int) -> void:
	room.show_percent(percent)
	engine.set_room(percent / 100.0)
	_show_name()


func toggle_lead(track: int) -> void:
	grid.leads[track] = not grid.leads[track]
	SongExport.tell(engine, song, grid.leads)
	_show_name()


## Switches a riff between its own speed and this one, in the tray and in hand.
func toggle_speed(riff: int, speed: int) -> void:
	var other := Song.plain(riff) + (0 if Song.speed_of(riff) == speed else speed)
	if not song.length(other):
		return
	tray.set_speed(other)
	if brush == riff:
		set_brush(other)


func toggle_balance() -> void:
	balance.visible = not balance.visible
	_update_balance()


func _update_balance() -> void:
	var used := Song.all_off()
	var colors: Array[Color] = []
	colors.resize(Song.TRACKS)
	for b in song.blocks:
		if not used[b.x]:
			colors[b.x] = Style.FAMILY_COLORS[tray.riffs[Song.plain(b.z) - 1].family]
		used[b.x] = true
	balance.names.assign(range(Song.TRACKS).map(func(t: int) -> String: return SongExport.track_name(song, t)))
	balance.show_mix(used, grid.volumes, colors)


func set_brush(riff: int) -> void:
	if riff:
		end_swap()
	brush = riff
	grid.brush = riff
	tray.brush = riff
	if riff:
		tray.reveal(riff)
	tray.queue_redraw()


func undo() -> void:
	_go_back(song.undo)


func redo() -> void:
	_go_back(song.redo)


## In a long song the change may be somewhere else: go and see it.
func _go_back(step: Callable) -> void:
	var was := song.cells.duplicate()
	step.call()
	var changed := Song.BARS
	for track in Song.TRACKS:
		for bar in range(grid.first, grid.first + Style.BARS_SHOWN):
			if was[track * Song.BARS + bar] != song.cells[track * Song.BARS + bar]:
				return
	for i in was.size():
		if was[i] != song.cells[i]:
			changed = mini(changed, i % Song.BARS)
	if changed < Song.BARS:
		grid.show_bar(changed)


func _on_song_changed() -> void:
	SongExport.tell(engine, song, grid.leads)
	for track in Song.TRACKS:
		for riff in song.riffs_on(track): # only asks for what is missing
			if not Sounds.is_id(Song.plain(riff)) and _shapes[Song.plain(riff)].is_empty():
				engine.get_riff_shape(riff)
	if swapping.y and song.count_of(swapping.x, swapping.y) == 0:
		end_swap() # it was erased, or an undo took it away
	_update_balance()
	_show_matches()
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


## The window opens at 1280 x 800 at 100%; the layout works from 1280 x 720 up. On a denser screen that would be tiny.
func _fit_window() -> void:
	var window := get_window()
	var screen := DisplayServer.screen_get_usable_rect(window.current_screen)
	var wanted := Vector2(1280, 800) * maxf(1.0, DisplayServer.screen_get_dpi(window.current_screen) / 96.0)
	var fits := minf(1.0, minf(screen.size.x * 0.95 / wanted.x, screen.size.y * 0.9 / wanted.y))
	window.size = Vector2i(wanted * fits)
	window.position = screen.position + (screen.size - window.size) / 2


func _layout() -> void:
	var m := Style.MARGIN
	var w := size.x - m * 2.0
	title.position = Vector2(m, 18.0)
	title.size = Vector2(170.0, 40.0)
	var x := size.x - m
	for b: Button in [export_button, save_button, open_button, new_button, balance_button, clear_button, redo_button, undo_button, play_button]:
		var wide := 76.0 if b == balance_button else 62.0
		x -= wide
		b.position = Vector2(x, 20.0)
		b.size = Vector2(wide, 36.0)
		x -= 16.0 if b == new_button else 5.0
	song_label.position = Vector2(m + 2.0, 50.0)
	song_label.size = Vector2(174.0, 18.0)
	room.position = Vector2(m + 184.0, 20.0)
	hint.position = Vector2(m + 184.0, 47.0)
	hint.size = Vector2(x - hint.position.x - 12.0, 22.0)

	# The tray shows all riffs of a family at once, as long as that leaves room for the rest. The grid grows with the
	# window; the stage takes what is left.
	var extra := maxf(0.0, size.y - 720.0)
	_shelf = maxf(_shelf, tray.full_height())
	var tray_h := minf(_shelf, size.y * 0.36)
	var grid_h := 304.0 + extra * 0.55
	tray.position = Vector2(m, size.y - 20.0 - tray_h)
	tray.size = Vector2(w + Tray.BAR, tray_h) # the scroll bar sits in the margin
	grid.position = Vector2(m, tray.position.y - 16.0 - grid_h)
	grid.size = Vector2(w, grid_h)
	stage.position = Vector2(m, 72.0)
	stage.size = Vector2(w, grid.position.y - 72.0)
	balance.keep_inside(size)
	sound_window.keep_inside(size)


func _draw() -> void:
	draw_rect(Rect2(Vector2.ZERO, size), Style.PAPER)
