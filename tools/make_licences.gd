extends SceneTree
## Writes the licences of Godot and everything inside it, as this version of Godot states them.
## Run: godot --headless --path game --script ../tools/make_licences.gd

func _initialize() -> void:
	var lines := PackedStringArray(["Godot Engine %s" % Engine.get_version_info().string, "https://godotengine.org", "", Engine.get_license_text(), "", "WORK OF OTHERS IN GODOT", ""])
	for part: Dictionary in Engine.get_copyright_info():
		lines.append(part.name)
		for piece: Dictionary in part.parts:
			for who: String in piece.copyright:
				lines.append("    (c) " + who)
			lines.append("    Licence: " + piece.license)
		lines.append("")
	var texts := Engine.get_license_info()
	for licence: String in texts:
		lines.append_array(["=".repeat(70), licence, "", texts[licence], ""])
	var file := FileAccess.open(ProjectSettings.globalize_path("res://").path_join("../installer/licences/Godot.txt"), FileAccess.WRITE)
	file.store_string("\n".join(lines))
	file.close()
	quit()
