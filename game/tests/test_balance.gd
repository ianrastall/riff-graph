extends SceneTree
## How the balance window shares the whole. Run: godot --headless --path game --script tests/test_balance.gd

var _failed := 0


func check(ok: bool, what: String) -> void:
	print("ok    " if ok else "FAIL  ", what)
	if not ok:
		_failed += 1


func whole(parts: PackedFloat32Array) -> float:
	var sum := 0.0
	for part in parts:
		sum += part
	return sum


func _initialize() -> void:
	var used: Array[bool] = [true, true, true, false]
	var volumes: Array[int] = [100, 50, 50, 70]
	var parts := Balance.split(used, volumes)
	check(parts == PackedFloat32Array([0.5, 0.25, 0.25, 0.0]), "100, 50 and 50 share as 50%, 25% and 25%; a track not in use has no part")
	check(Balance.sliders(parts, used, volumes) == volumes, "and go back to the same sliders")
	check(Balance.percentages(parts) == [50, 25, 25, 0], "the percentages say so")
	parts = Balance.give(parts, used, 0, 0.2)
	check(Balance.percentages(parts) == [20, 40, 40, 0] and Balance.sliders(parts, used, volumes) == [50, 100, 100, 70], "what one gives up, the others share")
	check(Balance.sliders(Balance.give(parts, used, 1, 1.0), used, volumes) == [0, 100, 0, 70], "one can have it all")
	var none: Array[int] = [0, 0, 0, 70]
	check(Balance.percentages(Balance.split(used, none)) == [34, 33, 33, 0], "three silent tracks count as equal, and still make exactly 100")
	var one: Array[bool] = [false, true, false, false]
	check(Balance.give(Balance.split(one, volumes), one, 1, 0.3)[1] == 1.0, "a track on its own has everything")
	var nobody: Array[bool] = [false, false, false, false]
	check(Balance.sliders(Balance.split(nobody, volumes), nobody, volumes) == volumes, "with no track in use nothing changes")

	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var sound := true
	for i in 3000:
		var who := Song.all_off()
		var loud := Song.full_volumes()
		for t in Song.TRACKS:
			who[t] = rng.randf() < 0.6
			loud[t] = rng.randi_range(0, 25) * 5
		if not who.has(true):
			continue
		var shared := Balance.split(who, loud)
		for k in 4:
			var t := rng.randi_range(0, Song.TRACKS - 1)
			if who[t]:
				shared = Balance.give(shared, who, t, rng.randf_range(-0.2, 1.2) if k else float(rng.randi_range(0, 1)))
		var percent := 0
		for p in Balance.percentages(shared):
			percent += p
			sound = sound and p >= 0
		var set := Balance.sliders(shared, who, loud)
		sound = sound and percent == 100 and absf(whole(shared) - 1.0) < 0.001
		for t in Song.TRACKS:
			sound = sound and (set[t] >= 0 and set[t] <= 100 if who[t] else set[t] == loud[t])
	check(sound, "3000 random mixes always make exactly 100% and legal volumes")
	print("FAILED: %d" % _failed if _failed else "all passed")
	quit(_failed)
