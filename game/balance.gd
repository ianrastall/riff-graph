class_name Balance
extends Control
## A small window that shares 100% between the tracks in use. Giving one more takes it from the others, in
## proportion, and the volume sliders follow: the biggest share plays at 100%, the rest in relation to it.

signal balanced(volumes: Array[int])

const ROW := 26.0
const TOP := 44.0
const LEFT := 78.0 ## where the bars begin
const LENGTH := 170.0 ## of a bar at 100%
const SIZE := Vector2(310.0, TOP + ROW * Song.TRACKS + 56.0)

var shares := PackedFloat32Array() ## of 1, per track

var _used := Song.all_off()
var _volumes := Song.full_volumes() ## as last shown or sent
var _colors: Array[Color] = []
var _before := PackedFloat32Array() ## the shares when the drag began, so that nothing is lost on the way
var _held := -1 ## track being dragged, or -1
var _hover := -1
var _moving := false
var _grab := Vector2.ZERO
var _even: Button
var _close: Button


func _init(make_button: Callable) -> void:
	visible = false
	size = SIZE
	position = Vector2(938.0, 300.0)
	_even = make_button.call("Even", func() -> void: _send(split(_used, Song.full_volumes())))
	_close = make_button.call("Close", func() -> void: visible = false)
	for b: Button in [_even, _close]:
		b.size = Vector2(70.0, 32.0)
		add_child(b)
	_even.position = Vector2(SIZE.x - 164.0, SIZE.y - 44.0)
	_close.position = Vector2(SIZE.x - 86.0, SIZE.y - 44.0)
	mouse_exited.connect(func() -> void:
		_hover = -1
		queue_redraw())


# --- The sums ---------------------------------------------------------------
## What part of the whole each track in use has now.
static func split(used: Array[bool], volumes: Array[int]) -> PackedFloat32Array:
	var parts := PackedFloat32Array()
	parts.resize(volumes.size())
	var whole := 0.0
	for t in volumes.size():
		whole += volumes[t] if used[t] else 0
	for t in volumes.size():
		if used[t]:
			parts[t] = volumes[t] / whole if whole > 0.0 else 1.0 / used.count(true)
	return parts


## Gives one track this share; the others keep their proportions in what is left.
static func give(parts: PackedFloat32Array, used: Array[bool], track: int, share: float) -> PackedFloat32Array:
	var given := parts.duplicate()
	var others := used.count(true) - 1
	if others < 1:
		return given # alone, it has everything
	share = clampf(share, 0.0, 1.0)
	var rest := 1.0 - parts[track]
	for t in parts.size():
		if t == track:
			given[t] = share
		elif used[t]:
			given[t] = (1.0 - share) * (parts[t] / rest if rest > 0.0001 else 1.0 / others)
	return given


## The sliders for these shares. Tracks that are not in use keep theirs.
static func sliders(parts: PackedFloat32Array, used: Array[bool], volumes: Array[int]) -> Array[int]:
	var most := 0.0
	for share in parts:
		most = maxf(most, share)
	var found := volumes.duplicate()
	for t in parts.size():
		if used[t] and most > 0.0:
			found[t] = roundi(parts[t] / most * 100.0)
	return found


## Whole percentages that still make exactly 100.
static func percentages(parts: PackedFloat32Array) -> Array[int]:
	var found: Array[int] = []
	var order := []
	var left := 100
	for t in parts.size():
		var percent := parts[t] * 100.0
		found.append(floori(percent + 0.001))
		left -= found[t]
		order.append([found[t] - percent, t])
	order.sort()
	for i in order.size():
		if left > 0 and parts[order[i][1]] > 0.0:
			found[order[i][1]] += 1
			left -= 1
	return found


# --- The window -------------------------------------------------------------
func show_mix(used: Array[bool], volumes: Array[int], colors: Array[Color]) -> void:
	_colors = colors
	if shares.is_empty() or used != _used or volumes != _volumes:
		_used = used.duplicate()
		_volumes = volumes.duplicate()
		shares = split(_used, _volumes)
	_even.disabled = not _used.has(true)
	queue_redraw()


func keep_inside(space: Vector2) -> void:
	position = position.clamp(Vector2.ZERO, (space - SIZE).max(Vector2.ZERO)).floor()


## Middle of the handle of this track's bar.
func handle(track: int) -> Vector2:
	return Vector2(LEFT + shares[track] * LENGTH, TOP + (track + 0.5) * ROW)


func _send(parts: PackedFloat32Array) -> void:
	shares = parts
	_volumes = sliders(shares, _used, _volumes)
	balanced.emit(_volumes.duplicate())
	queue_redraw()


func _track_at(at: Vector2) -> int:
	var t := floori((at.y - TOP) / ROW)
	return t if t >= 0 and t < Song.TRACKS and _used[t] and at.x >= LEFT - 8.0 and at.x <= LEFT + LENGTH + 8.0 else -1


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		if _held >= 0:
			_send(give(_before, _used, _held, (event.position.x - LEFT) / LENGTH))
		elif _moving:
			position += event.position - _grab
			keep_inside(get_parent_area_size())
		else:
			_hover = _track_at(event.position)
			queue_redraw()
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		if not event.pressed:
			_held = -1
			_moving = false
		elif _track_at(event.position) >= 0:
			_held = _track_at(event.position)
			_before = shares.duplicate()
			_send(give(_before, _used, _held, (event.position.x - LEFT) / LENGTH))
		elif event.position.y < TOP:
			_moving = true
			_grab = event.position
	elif event is InputEventMouseButton and event.pressed and event.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
		var t := _track_at(event.position)
		if t >= 0 and _held < 0:
			_send(give(shares, _used, t, shares[t] + (0.01 if event.button_index == MOUSE_BUTTON_WHEEL_UP else -0.01)))


var names: Array[String] = [] ## of the tracks


func _draw() -> void:
	Style.panel(self, Rect2(Vector2.ZERO, SIZE), Style.PAPER.lightened(0.06), Style.RULE_PHRASE, 1)
	Style.text(self, Vector2(16.0, 28.0), "Balance", 18, Style.INK)
	if not _used.has(true):
		Style.text(self, Vector2(16.0, TOP + 20.0), "Put some riffs on the tracks first.", 14, Style.INK_DIM)
		return
	Style.text(self, Vector2(96.0, 28.0), "the tracks share 100%", 13, Style.INK_DIM)
	var percent := percentages(shares)
	for t in Song.TRACKS:
		var y := TOP + (t + 0.5) * ROW
		Style.text(self, Vector2(16.0, y + 5.0), names[t], 14, Style.INK if _used[t] else Color(Style.INK_DIM, 0.45))
		draw_line(Vector2(LEFT, y), Vector2(LEFT + LENGTH, y), Style.RULE_BAR if _used[t] else Style.RULE, 4.0)
		if not _used[t]:
			continue
		var at := handle(t)
		draw_line(Vector2(LEFT, y), at, _colors[t], 4.0)
		draw_circle(at, 7.0 if t == _held or t == _hover else 6.0, _colors[t], true, -1.0, true)
		Style.text(self, Vector2(LEFT + LENGTH + 14.0, y + 5.0), "%d%%" % percent[t], 14, Style.INK)
