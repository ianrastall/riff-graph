extends SceneTree
## Work that was not saved when the game ended. Run: godot --headless --path game --script tests/test_recovery.gd
## It starts the real game a second time, edits a song there, and kills it.

var _failed := 0


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func seconds(s: float) -> void:
	await create_timer(s).timeout


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() == 2:
		_be_killed.call_deferred(args[0], args[1])
	else:
		_run.call_deferred()


func open_game(folder: String) -> Control:
	var main: Control = load("res://main.tscn").instantiate()
	main.recovery = Recovery.new(folder)
	root.add_child(main)
	await process_frame
	return main


func close_game(main: Control) -> void: ## as the player does, short of ending this program
	main.recovery.finish()
	main.queue_free()
	await process_frame


## The other game: opens a song, changes it, and waits for the end.
func _be_killed(folder: String, song_path: String) -> void:
	var main := await open_game(folder)
	main.open_path(song_path)
	main.song.place(7, 4, 32)
	main.set_volume(1, 60)
	main.toggle_mute(2)
	main.toggle_lead(7)


func _run() -> void:
	var temporary := DirAccess.create_temp("riff-graph") # deletes itself afterwards
	var folder := temporary.get_current_dir().path_join("recovery")
	var slot := folder.path_join("recovery-0.riffgraph")
	var song_path := temporary.get_current_dir().path_join("Été \"1\".riffgraph".replace('"', "'"))
	var riffs: Array = RiffEngine.new().get_riffs()
	var bars := PackedInt32Array([0])
	check(Song.HALF_TIME == RiffEngine.HALF_TIME and Song.DOUBLE_TIME == RiffEngine.DOUBLE_TIME, "the song and the engine agree on half and double time")
	for info: Dictionary in riffs:
		bars.append(info.bars if info.beats == 4 else -info.bars)
	var nothing := Song.all_off()
	var full := Song.full_volumes()
	var first: Array[Vector3i] = [Vector3i(0, 0, 1)]
	var on_disk := SongFile.to_text(first, nothing, full, nothing, riffs)
	SongFile.write(song_path, on_disk)

	# Killed, with unsaved work.
	var game := OS.create_process(OS.get_executable_path(), ["--headless", "--path", ProjectSettings.globalize_path("res://"), "--script", "tests/test_recovery.gd", "--", folder, song_path])
	for i in 200:
		await seconds(0.1)
		if FileAccess.file_exists(slot):
			break
	check(FileAccess.file_exists(slot), "unsaved work is copied within moments")
	var second := await open_game(folder)
	check(not second.is_unsaved() and second.song_name() == "Untitled", "a second window does not take the work of one that is open")
	await close_game(second)
	OS.kill(game)
	await seconds(0.5)
	var main := await open_game(folder)
	check(main.song.block_at(7, 4) == Vector3i(7, 4, 32) and main.song.block_at(0, 0) == Vector3i(0, 0, 1), "after the game is killed, the next start brings the song back")
	check(main.grid.volumes == [100, 60, 100, 100, 100, 100, 100, 100] and main.grid.muted == [false, false, true, false, false, false, false, false] and main.grid.leads == [false, false, false, false, false, false, false, true], "with its volumes, mutes and lead-ins")
	check(main._path == song_path and main.is_unsaved() and "Brought back" in main.hint.text, "under its own name, as unsaved, and says so")
	check(FileAccess.get_file_as_string(song_path) == on_disk, "the file of the song itself is as it was")
	check(FileAccess.file_exists(slot), "the copy stays until the work is saved")
	main.save_song()
	await seconds(1.3)
	check(DirAccess.get_files_at(folder).is_empty(), "saving removes it")
	check(SongFile.read(song_path, bars).blocks.has(Vector3i(7, 4, 32)), "and the work is in the song")
	await close_game(main)

	# Ends that are as they should be, and starts with nothing to bring back.
	main = await open_game(folder)
	check(not main.is_unsaved() and main.song.blocks.size() == 2, "then the game opens as always")
	main.song.place(1, 0, 6)
	await seconds(1.3)
	check(FileAccess.file_exists(slot), "a song without a name is kept too")
	await close_game(main)
	check(DirAccess.get_files_at(folder).is_empty(), "closing the game on purpose leaves nothing behind")

	# Two lost at once; each start brings back one.
	var a := Recovery.new(folder)
	var b := Recovery.new(folder)
	a.start(bars)
	b.start(bars)
	check(a.keep("", on_disk.to_utf8_buffer()) and b.keep("D:/b.riffgraph", on_disk.to_utf8_buffer()) and DirAccess.get_files_at(folder).size() == 2, "two windows keep their work apart")
	for lost: Recovery in [a, b]:
		RiffDesktop.release(lost._claim_on(lost._file)) # as if both had been killed
	var c := Recovery.new(folder)
	var d := Recovery.new(folder)
	var e := Recovery.new(folder)
	check(c.start(bars).get("path") == "" and d.start(bars).get("path") == "D:/b.riffgraph" and e.start(bars).is_empty(), "and both are found again, once each")
	for done: Recovery in [c, d, e]:
		done.finish()
	check(DirAccess.get_files_at(folder).is_empty(), "nothing is left of them")

	# Ended between checking the new copy and putting it in place.
	SongFile.write(slot, on_disk)
	DirAccess.rename_absolute(slot, slot + ".saving")
	c = Recovery.new(folder)
	check(c.start(bars).get("blocks") == first, "a copy that was not yet in place is found")
	c.finish()

	# Damaged.
	var junk := FileAccess.open(slot, FileAccess.WRITE)
	junk.store_string(on_disk.left(40))
	junk.close()
	main = await open_game(folder)
	check(main.question.visible and not main.is_unsaved(), "a damaged copy is reported, and the game opens")
	check(FileAccess.file_exists(slot + ".unreadable"), "and is set aside, not thrown away")
	await close_game(main)

	# Nowhere to write.
	var blocked := temporary.get_current_dir().path_join("blocked")
	SongFile.write(blocked, "a file where the folder should be")
	main = await open_game(blocked)
	main.song.place(1, 0, 6)
	main._keep_safe()
	check("can't be protected" in main.hint.text, "the player is told when no copy can be kept")
	await close_game(main)

	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)
