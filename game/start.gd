extends Node
## Opens the game, or says plainly why it cannot. main.gd needs the sound engine even to load.


func _ready() -> void:
	if not ClassDB.class_exists("RiffEngine"):
		OS.alert("riff_engine.dll is missing or damaged. Please install Riff Graph again.", "Riff Graph")
		get_tree().quit(1)
	elif "--check" in OS.get_cmdline_user_args():
		_check()
	else:
		get_tree().change_scene_to_file.call_deferred("res://main.tscn")


## For installer/test.ps1: plays for a moment and prints the song, then exit code 0 if it was heard and any song named was opened.
func _check() -> void:
	var main: Node = load("res://main.tscn").instantiate()
	get_tree().root.add_child.call_deferred(main)
	await get_tree().create_timer(2.5).timeout
	var ok: bool = main.playing and main.engine.get_position_bars() > 0.3
	var loudest := 0.0
	for level: float in main.engine.get_levels():
		loudest = maxf(loudest, level)
	var wanted: String = main.song_from(OS.get_cmdline_user_args())
	if wanted:
		ok = ok and main.song_name() == wanted.get_file().get_basename()
	print("song: ", main.song_label.text)
	get_tree().quit(0 if ok and loudest > 0.05 else 1)
