class_name Tray
extends Control
## The shelf of riffs, one family at a time. Hover to hear one in time, press to pick it up.

signal hovered(riff: int) ## 0 when the mouse leaves
signal picked(riff: int)
signal speed_pressed(riff: int, speed: int) ## the riff as it is now, and the button: Song.HALF_TIME or DOUBLE_TIME
signal pointed(what: String) ## "half", "double", "adjust", "add", "family", "tray" or ""
signal add_pressed
signal shown_anew ## another family, or a riff at another speed
signal adjust_pressed(riff: int)
signal dragged(at: Vector2) ## global position, while carrying a riff off the shelf
signal dropped(at: Vector2)

const LABEL := 34.0 ## height of the row of family names
const GAP := 8.0
const COLUMNS := 6
const SOUND_COLUMNS := 5 ## wider tiles, for one more button
const TILE := 32.0
const ROW := TILE + 4.0
const SQUARES := 33.0 ## room at the right end of a tile for the squares that count its bars
const BAR := 20.0 ## strip for the scroll bar, right of the tiles
const FADE := 14.0
const SPEED := Vector2(22.0, 20.0) ## size of the buttons for half and double time
const ADJUST := Vector2(50.0, 20.0)

var riffs: Array = []
var shapes: Array[PackedFloat32Array] = []
var brush := 0
var family := 0
var _hover := 0
var _over := "" ## what `pointed` last said
var _over_family := -1
var _carrying := false
var _speed := {} ## riffs switched to another speed -> which
var matches := {} ## riff -> how it goes with the song, as RiffEngine.get_match()
var swapping := 0 ## the riff that another one is to replace, or 0
var _places := {} ## riff -> (column, row) within its family
var _counts: Array[int] = [] ## riffs in each family
var _scroll := 0.0 ## how far down the shelf we are
var _goal := 0.0 ## where the scroll is gliding to
var _mouse := Vector2(-1, -1) ## where the mouse is, or (-1, -1) when it is elsewhere
var _grab := -1.0 ## where on the scroll handle the mouse holds it, or -1


func _ready() -> void:
	clip_contents = true
	arrange()
	mouse_exited.connect(func() -> void:
		_mouse = Vector2(-1, -1)
		_over_family = -1
		queue_redraw()
		_point("")
		if not _carrying:
			_set_hover(0))
	resized.connect(func() -> void: _scroll_to(_goal, true))


## To be called when `riffs` has changed.
func arrange() -> void:
	_places.clear()
	_counts.resize(Style.FAMILY_NAMES.size())
	_counts.fill(0)
	for id in range(1, riffs.size() + 1):
		var f: int = riffs[id - 1].family
		if f >= 0:
			_places[id] = Vector2i(_counts[f] % _columns(f), _counts[f] / _columns(f))
			_counts[f] += 1
		else:
			_speed.erase(id)
	_counts[Style.MY_SOUNDS] += 1 # the tile for adding one
	_scroll_to(_goal, true)
	if not _carrying and _mouse.x >= 0.0:
		_set_hover(riff_at(_mouse))


func _columns(which: int) -> int:
	return SOUND_COLUMNS if which == Style.MY_SOUNDS else COLUMNS


## Rows of tiles in a family.
func _rows(which: int) -> int:
	return ceili(float(_counts[which]) / _columns(which))


## This riff at the speed it is set to.
func at_speed(id: int) -> int:
	return id + _speed.get(id, 0)


func set_speed(riff: int) -> void:
	var id := Song.plain(riff)
	if at_speed(id) == riff:
		return
	if riff == id:
		_speed.erase(id)
	else:
		_speed[id] = Song.speed_of(riff)
	if _hover and Song.plain(_hover) == id:
		_set_hover(riff)
	queue_redraw()
	shown_anew.emit()


func show_family(which: int) -> void:
	if which != family:
		family = which
		_scroll_to(0.0, true)
		shown_anew.emit()
		if not _carrying:
			_set_hover(riff_at(_mouse))


func family_rect(which: int) -> Rect2:
	var w := (size.x - BAR) / _counts.size()
	return Rect2(which * w, 0.0, w, LABEL - 6.0)


## Where a riff lies while its family is shown.
func tile_rect(riff: int) -> Rect2:
	return _place_rect(_places[Song.plain(riff)], _columns(riffs[Song.plain(riff) - 1].family))


func _place_rect(place: Vector2i, columns: int) -> Rect2:
	var w := (size.x - BAR - GAP * (columns - 1)) / columns
	return Rect2(place.x * (w + GAP), LABEL + place.y * ROW - _scroll, w, TILE)


## The tile for adding a sound, after the last one.
func add_rect() -> Rect2:
	var n := _counts[Style.MY_SOUNDS] - 1
	return _place_rect(Vector2i(n % SOUND_COLUMNS, n / SOUND_COLUMNS), SOUND_COLUMNS)


func _is_on_add(at: Vector2) -> bool:
	return family == Style.MY_SOUNDS and at.y >= LABEL and at.y < size.y and add_rect().has_point(at)


## The button that opens the window for a sound.
func adjust_rect(riff: int) -> Rect2:
	var r := tile_rect(riff)
	return Rect2(Vector2(r.end.x - SQUARES - SPEED.x * 2.0 - 9.0 - ADJUST.x, r.get_center().y - ADJUST.y * 0.5), ADJUST)


func _adjust_at(at: Vector2) -> int:
	var riff := riff_at(at)
	return riff if Sounds.is_id(riff) and adjust_rect(riff).grow(3.0).has_point(at) else 0


## The button for half or double time.
func speed_rect(riff: int, speed: int) -> Rect2:
	var r := tile_rect(riff)
	return Rect2(Vector2(r.end.x - SQUARES - SPEED.x * (1.0 if speed == Song.DOUBLE_TIME else 2.0) - (0.0 if speed == Song.DOUBLE_TIME else 3.0), r.get_center().y - SPEED.y * 0.5), SPEED)


func _has(riff: int, speed: int) -> bool:
	return speed == Song.DOUBLE_TIME or riffs[Song.plain(riff) - 1].bars == 2


func hovered_riff() -> int:
	return _hover


func riff_at(at: Vector2) -> int:
	if at.y < LABEL or at.y >= size.y:
		return 0
	for id in range(1, riffs.size() + 1):
		if riffs[id - 1].family == family and tile_rect(id).has_point(at):
			return at_speed(id)
	return 0


## The speed whose button is there, or 0.
func _speed_at(at: Vector2) -> int:
	var riff := riff_at(at)
	for speed: int in [Song.HALF_TIME, Song.DOUBLE_TIME]:
		if riff and _has(riff, speed) and speed_rect(riff, speed).grow_individual(1.0, 4.0, 1.0, 4.0).has_point(at):
			return speed
	return 0


## Shows the riff's family at the riff's speed, and glides just far enough to see the whole tile.
func reveal(riff: int) -> void:
	set_speed(riff)
	show_family(riffs[Song.plain(riff) - 1].family)
	var top: float = _places[Song.plain(riff)].y * ROW
	_scroll_to(clampf(_goal, top + TILE - _view(), top))


## The height at which every family can be seen without scrolling.
func full_height() -> float:
	return LABEL + range(_counts.size()).map(_rows).max() * ROW


func _view() -> float:
	return size.y - LABEL


func _scroll_range() -> float:
	return maxf(0.0, _rows(family) * ROW - (ROW - TILE) - _view())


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
		if _carrying and swapping:
			pass
		elif _carrying:
			dragged.emit(get_global_transform() * event.position)
			if not get_rect().has_point(get_transform() * event.position):
				_set_hover(0)
		elif _grab >= 0.0:
			_drag_handle(event.position.y)
		else:
			_look()
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		if event.pressed:
			var riff := riff_at(event.position)
			if _speed_at(event.position):
				speed_pressed.emit(riff, _speed_at(event.position))
			elif _adjust_at(event.position):
				adjust_pressed.emit(riff)
			elif _is_on_add(event.position):
				add_pressed.emit()
			elif riff:
				_carrying = true
				picked.emit(riff)
			elif _family_at(event.position) >= 0:
				show_family(_family_at(event.position))
			elif event.position.x >= size.x - BAR and event.position.y >= LABEL and _scroll_range() > 0.0:
				var handle := _handle()
				var on_it: bool = event.position.y >= handle.position.y and event.position.y < handle.end.y
				_grab = event.position.y - handle.position.y if on_it else handle.size.y * 0.5
				_drag_handle(event.position.y)
		elif _carrying:
			_carrying = false
			if swapping: # it was only clicked
				_look()
				return
			dropped.emit(get_global_transform() * event.position)
			_look()
		elif _grab >= 0.0:
			_grab = -1.0
			_look()
			queue_redraw()
	elif event is InputEventMouseButton and event.pressed and not _carrying and _grab < 0.0:
		if event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			_scroll_to(_goal + ROW * event.factor)
		elif event.button_index == MOUSE_BUTTON_WHEEL_UP:
			_scroll_to(_goal - ROW * event.factor)


func _family_at(at: Vector2) -> int:
	for f in _counts.size():
		if family_rect(f).has_point(at):
			return f
	return -1


func _look() -> void:
	_set_hover(riff_at(_mouse))
	_over_family = _family_at(_mouse)
	_point({Song.HALF_TIME: "half", Song.DOUBLE_TIME: "double"}[_speed_at(_mouse)] if _speed_at(_mouse) else ("adjust" if _adjust_at(_mouse) else ("add" if _is_on_add(_mouse) else "tray" if _hover else ("family" if _over_family >= 0 else ""))))
	queue_redraw()


func _point(what: String) -> void:
	if what != _over:
		_over = what
		pointed.emit(what)


func _set_hover(riff: int) -> void:
	if riff != _hover:
		_hover = riff
		hovered.emit(riff)
		queue_redraw()


func _draw() -> void:
	var color := Style.FAMILY_COLORS[family]
	for id in range(1, riffs.size() + 1):
		var info: Dictionary = riffs[id - 1]
		if info.family != family:
			continue
		var r := tile_rect(id)
		if r.end.y <= LABEL or r.position.y >= size.y:
			continue
		var riff := at_speed(id)
		var lit := riff == _hover
		var fill := Style.PAPER.lerp(color, 0.42 if lit else 0.17)
		var held := riff == brush or id == swapping
		var goes: Vector3i = matches.get(riff, Vector3i(3, 0, 0))
		if goes.x == 0 and not lit:
			fill = Style.PAPER.lerp(color, 0.05) # not for this song
		Style.panel(self, r, fill, Style.INK if held else color * Color(1, 1, 1, 0.35), 2 if held else 1)
		if goes.y:
			Style.panel(self, Rect2(r.position + Vector2(5.0, 7.0), Vector2(4.0, r.size.y - 14.0)), Style.MATCH_COLORS[goes.x], Color.TRANSPARENT, 0, 2)
		# One square per bar says how long the riff is, in the grid's own units.
		var bars: int = {Song.HALF_TIME: info.bars * 2, Song.DOUBLE_TIME: info.bars / 2}.get(Song.speed_of(riff), info.bars)
		for b in bars:
			draw_rect(Rect2(r.end.x - 5.0 - (bars - b) * 6.0, r.get_center().y - 2.5, 4.5, 5.0), color)
		var right := SQUARES
		for speed: int in [Song.HALF_TIME, Song.DOUBLE_TIME]:
			if not _has(id, speed):
				continue
			right += SPEED.x + 3.0
			var button := speed_rect(id, speed)
			var on := Song.speed_of(riff) == speed
			var on_it := lit and _over == ("half" if speed == Song.HALF_TIME else "double")
			Style.panel(self, button, color if on else Style.PAPER.lerp(color, 0.12), Style.INK if on_it else color * Color(1, 1, 1, 0.5), 1, 4)
			Style.text(self, button.position + Vector2(5.0 if speed == Song.HALF_TIME else 3.5, 15.0), Song.speed_sign(speed).strip_edges(), 15 if speed == Song.HALF_TIME else 14, Style.PAPER if on else Style.INK_DIM)
		right += 3.0
		if family == Style.MY_SOUNDS:
			right = SQUARES + SPEED.x * 2.0 + 9.0 + ADJUST.x + 6.0
			var button := adjust_rect(id)
			Style.panel(self, button, Style.PAPER.lerp(color, 0.12), Style.INK if lit and _over == "adjust" else color * Color(1, 1, 1, 0.5), 1, 4)
			Style.text(self, button.position + Vector2(6.0, 14.0), "Adjust", 13, Style.INK_DIM)
		# The shape lies behind the name, as it does in the grid.
		var wave := Rect2(r.position + Vector2(13.0, 4.0), Vector2(r.size.x - 13.0 - right, r.size.y - 8.0))
		Style.shape(self, wave, shapes[id], color * Color(1, 1, 1, 0.55 if lit else 0.3))
		Style.fitted(self, r.position + Vector2(15.0, r.size.y * 0.5 + 5.0), info.name, 15, Color(Style.INK, 0.5) if goes.x == 0 and not lit else Style.INK, r.size.x - 15.0 - right)


	if family == Style.MY_SOUNDS:
		var r := add_rect()
		Style.panel(self, r, Style.PAPER.lerp(color, 0.2 if _over == "add" else 0.05), color * Color(1, 1, 1, 0.5), 1)
		Style.text(self, r.position + Vector2(12.0, r.size.y * 0.5 + 6.0), "+  Add a sound", 16, Style.INK)
		if _counts[family] == 1:
			Style.text(self, Vector2(r.end.x + 20.0, r.position.y + r.size.y * 0.5 + 6.0), "Or drop a WAV, MP3, FLAC or M4A file on the window. It becomes a riff for this song.", 15, Style.INK_DIM)

	# The family names stay put; tiles slide away beneath them.
	draw_rect(Rect2(0.0, 0.0, size.x, LABEL), Style.PAPER)
	draw_line(Vector2(0.0, LABEL - 7.0), Vector2(size.x - BAR, LABEL - 7.0), Style.RULE_BAR, 1.0)
	for f in _counts.size():
		var r := family_rect(f)
		var shown := f == family
		Style.text(self, Vector2(r.position.x + 2.0, 17.0), Style.FAMILY_NAMES[f], 16,
			Style.FAMILY_COLORS[f] if shown or f == _over_family else Color(Style.FAMILY_COLORS[f], 0.6))
		if shown:
			draw_rect(Rect2(r.position.x, LABEL - 9.0, r.size.x - 12.0, 3.0), Style.FAMILY_COLORS[f])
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
