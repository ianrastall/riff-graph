class_name Tray
extends Control
## The shelf of riffs. Hover to hear one in time, press to pick it up, scroll for more.

signal hovered(riff: int) ## 0 when the mouse leaves
signal picked(riff: int)
signal dragged(at: Vector2) ## global position, while carrying a riff off the shelf
signal dropped(at: Vector2)

const LABEL := 24.0
const GAP := 8.0
const TILE := 38.0 ## at the usual window size the last row shows by half: a sign there is more
const ROW := TILE + 5.0
const BAR := 20.0 ## strip for the scroll bar, right of the tiles
const FADE := 14.0

var riffs: Array = []
var shapes: Array[PackedFloat32Array] = []
var brush := 0
var _hover := 0
var _carrying := false
var _places: Array[Vector2i] = [] ## (family, row) of each riff
var _rows := 0
var _scroll := 0.0 ## how far down the shelf we are
var _goal := 0.0 ## where the scroll is gliding to
var _mouse := Vector2(-1, -1) ## where the mouse is, or (-1, -1) when it is elsewhere
var _grab := -1.0 ## where on the scroll handle the mouse holds it, or -1


func _ready() -> void:
	clip_contents = true
	var used := [0, 0, 0, 0]
	for info: Dictionary in riffs:
		_places.append(Vector2i(info.family, used[info.family]))
		used[info.family] += 1
	_rows = used.max()
	mouse_exited.connect(func() -> void:
		_mouse = Vector2(-1, -1)
		if not _carrying:
			_set_hover(0))
	resized.connect(func() -> void: _scroll_to(_goal, true))


func tile_rect(riff: int) -> Rect2:
	var place := _places[riff - 1]
	var w := (size.x - BAR - GAP * 3.0) / 4.0
	return Rect2(place.x * (w + GAP), LABEL + place.y * ROW - _scroll, w, TILE)


func riff_at(at: Vector2) -> int:
	if at.y < LABEL or at.y >= size.y:
		return 0
	for riff in range(1, riffs.size() + 1):
		if tile_rect(riff).has_point(at):
			return riff
	return 0


## Glides just far enough to show the whole tile.
func reveal(riff: int) -> void:
	var top := _places[riff - 1].y * ROW
	_scroll_to(clampf(_goal, top + TILE - _view(), top))


func _view() -> float:
	return size.y - LABEL


func _scroll_range() -> float:
	return maxf(0.0, _rows * ROW - (ROW - TILE) - _view())


func _scroll_to(to: float, at_once := false) -> void:
	_goal = clampf(to, 0.0, _scroll_range())
	if at_once:
		_scroll = _goal
	queue_redraw()


func _process(delta: float) -> void:
	if _scroll == _goal:
		return
	_scroll = lerpf(_goal, _scroll, exp(-20.0 * delta))
	if absf(_scroll - _goal) < 0.5:
		_scroll = _goal
		# A different riff may have come to rest under the mouse.
		if not _carrying and _grab < 0.0 and _mouse.x >= 0.0:
			_set_hover(riff_at(_mouse))
	queue_redraw()


func _handle() -> Rect2:
	var h := maxf(24.0, _view() * _view() / (_view() + _scroll_range()))
	var y := (_view() - h) * _scroll / maxf(1.0, _scroll_range())
	return Rect2(size.x - 10.0, LABEL + y, 6.0, h)


func _drag_handle(y: float) -> void:
	_scroll_to((y - _grab - LABEL) / maxf(1.0, _view() - _handle().size.y) * _scroll_range(), true)


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouse:
		_mouse = event.position
	if event is InputEventMouseMotion:
		if _carrying:
			dragged.emit(get_global_transform() * event.position)
			if not get_rect().has_point(get_transform() * event.position):
				_set_hover(0)
		elif _grab >= 0.0:
			_drag_handle(event.position.y)
		else:
			_set_hover(riff_at(event.position))
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		if event.pressed:
			var riff := riff_at(event.position)
			if riff:
				_carrying = true
				picked.emit(riff)
			elif event.position.x >= size.x - BAR and event.position.y >= LABEL and _scroll_range() > 0.0:
				var handle := _handle()
				var on_it: bool = event.position.y >= handle.position.y and event.position.y < handle.end.y
				_grab = event.position.y - handle.position.y if on_it else handle.size.y * 0.5
				_drag_handle(event.position.y)
		elif _carrying:
			_carrying = false
			dropped.emit(get_global_transform() * event.position)
			_set_hover(riff_at(event.position))
		elif _grab >= 0.0:
			_grab = -1.0
			_set_hover(riff_at(event.position))
			queue_redraw()
	elif event is InputEventMouseButton and event.pressed and not _carrying and _grab < 0.0:
		if event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			_scroll_to(_goal + ROW * event.factor)
		elif event.button_index == MOUSE_BUTTON_WHEEL_UP:
			_scroll_to(_goal - ROW * event.factor)


func _set_hover(riff: int) -> void:
	if riff != _hover:
		_hover = riff
		hovered.emit(riff)
		queue_redraw()


func _draw() -> void:
	for riff in range(1, riffs.size() + 1):
		var r := tile_rect(riff)
		if r.end.y <= LABEL or r.position.y >= size.y:
			continue
		var info: Dictionary = riffs[riff - 1]
		var color := Style.FAMILY_COLORS[info.family]
		var lit := riff == _hover
		var fill := Style.PAPER.lerp(color, 0.42 if lit else 0.17)
		Style.panel(self, r, fill, Style.INK if riff == brush else color * Color(1, 1, 1, 0.35), 2 if riff == brush else 1)
		Style.text(self, r.position + Vector2(12.0, r.size.y * 0.5 + 6.0), info.name, 16, Style.INK, 118.0)
		# One square per bar says how long the riff is, in the grid's own units.
		for b in info.bars:
			draw_rect(Rect2(r.end.x - 12.0 - (info.bars - b) * 11.0, r.get_center().y - 4.0, 8.0, 8.0), color)
		var wave := Rect2(r.position + Vector2(134.0, 5.0), Vector2(r.size.x - 134.0 - 66.0, r.size.y - 10.0))
		if wave.size.x > 20.0:
			Style.shape(self, wave, shapes[riff], color * Color(1, 1, 1, 0.95 if lit else 0.55))

	# The family names stay put; tiles slide away beneath them.
	draw_rect(Rect2(0.0, 0.0, size.x, LABEL), Style.PAPER)
	for f in 4:
		var x := f * ((size.x - BAR - GAP * 3.0) / 4.0 + GAP)
		Style.text(self, Vector2(x + 2.0, 15.0), Style.FAMILY_NAMES[f], 15, Style.FAMILY_COLORS[f])
	if _scroll_range() > 0.0:
		_fade(LABEL, LABEL + minf(FADE, _scroll))
		_fade(size.y, size.y - minf(FADE, _scroll_range() - _scroll))
		var handle := _handle()
		Style.panel(self, Rect2(handle.position.x, LABEL, handle.size.x, _view()), Style.RULE)
		Style.panel(self, handle, Style.INK_DIM if _grab >= 0.0 else Style.RULE_PHRASE)


## Paper at `edge`, thinning to nothing at `to`.
func _fade(edge: float, to: float) -> void:
	if is_equal_approx(edge, to):
		return
	var w := size.x - BAR
	var clear := Color(Style.PAPER, 0.0)
	draw_polygon(PackedVector2Array([Vector2(0, edge), Vector2(w, edge), Vector2(w, to), Vector2(0, to)]),
		PackedColorArray([Style.PAPER, Style.PAPER, clear, clear]))
