class_name GridView
extends Control
## The song on graph paper: four tracks by sixteen bars. Left paints, right erases.

signal mute_pressed(track: int)
signal volume_dragged(track: int, percent: int)
signal bar_pressed(bar: int)
signal riff_lifted(riff: int) ## clicked a block with empty hands
signal pointed(what: String) ## "cell", "block", "track", "volume", "ruler" or ""

const RULER := 26.0
const PAD := 3.0
const SLIDER := 78.0 ## length of a volume slider
const KNOB := 5.0
const NOTCH := 5 ## volume moves in steps this big, so 100 is easy to hit

var song: Song
var riffs: Array = []
var shapes: Array[PackedFloat32Array] = []
var brush := 0
var muted: Array[bool] = [false, false, false, false]
var volumes: Array[int] = [100, 100, 100, 100] ## percent
var levels: PackedFloat32Array = [0, 0, 0, 0, 0, 0, 0]
var position_bars := 0.0
var playing := false

var _hover := Vector2i(-1, -1) ## (bar, track)
var _stroke := 0 ## mouse button being dragged, or 0
var _stroke_start := 0
var _on_slider := false ## the mouse is over the volume slider of the track in _hover
var _sliding := -1 ## track whose volume is being dragged, or -1


func _ready() -> void:
	mouse_exited.connect(func() -> void:
		if not _stroke and _sliding < 0:
			_hover = Vector2i(-1, -1)
			_on_slider = false
			pointed.emit(""))


func bar_width() -> float:
	return (size.x - Style.TRACK_HEADER) / Song.BARS


func row_height() -> float:
	return (size.y - RULER) / Song.TRACKS


func cell_center(track: int, bar: int) -> Vector2:
	return Vector2(Style.TRACK_HEADER + (bar + 0.5) * bar_width(), RULER + (track + 0.5) * row_height())


## (bar, track); -1 in either part means the header or the ruler.
func cell_at(at: Vector2) -> Vector2i:
	if not Rect2(Vector2.ZERO, size).has_point(at):
		return Vector2i(-1, -1)
	return Vector2i(
		floori((at.x - Style.TRACK_HEADER) / bar_width()) if at.x >= Style.TRACK_HEADER else -1,
		floori((at.y - RULER) / row_height()) if at.y >= RULER else -1)


## Middle of the knob for this track's volume.
func knob(track: int) -> Vector2:
	return Vector2(KNOB + (SLIDER - KNOB * 2.0) * volumes[track] / Song.LOUDEST, RULER + (track + 0.5) * row_height() + 13.0)


func _slide_to(x: float) -> void:
	var percent := Song.LOUDEST * (x - KNOB) / (SLIDER - KNOB * 2.0)
	_set_volume(_sliding, roundi(percent / NOTCH) * NOTCH)


func _set_volume(track: int, percent: int) -> void:
	percent = clampi(percent, 0, Song.LOUDEST)
	if percent != volumes[track]:
		volume_dragged.emit(track, percent)


func hover_global(at: Vector2) -> void:
	_hover = cell_at(get_global_transform().affine_inverse() * at)


func drop_global(at: Vector2) -> void:
	var c := cell_at(get_global_transform().affine_inverse() * at)
	if c.x >= 0 and c.y >= 0 and brush:
		song.place(c.y, c.x, brush)


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		if _sliding >= 0:
			_slide_to(event.position.x)
			return
		_hover = cell_at(event.position)
		_on_slider = _is_on_slider(event.position)
		if _stroke:
			_apply_stroke()
		else:
			pointed.emit(_what_is_at(_hover))
	elif event is InputEventMouseButton:
		if _sliding >= 0:
			if event.button_index == MOUSE_BUTTON_LEFT and not event.pressed:
				_sliding = -1
				_hover = cell_at(event.position)
				_on_slider = _is_on_slider(event.position)
		elif event.pressed and not _stroke and event.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
			var c := cell_at(event.position)
			if c.x < 0 and c.y >= 0:
				_set_volume(c.y, volumes[c.y] + (NOTCH if event.button_index == MOUSE_BUTTON_WHEEL_UP else -NOTCH))
		elif event.pressed and event.button_index == MOUSE_BUTTON_LEFT and not _stroke and _is_on_slider(event.position):
			_hover = cell_at(event.position)
			_on_slider = true
			_sliding = _hover.y
			_slide_to(event.position.x)
		elif event.pressed and not _stroke and event.button_index in [MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT]:
			_press(event.button_index, cell_at(event.position))
		elif not event.pressed and event.button_index == _stroke:
			_stroke = 0
			song.end_edit()


## The lower half of a track's header, as far as the slider goes.
func _is_on_slider(at: Vector2) -> bool:
	var c := cell_at(at)
	return c.x < 0 and c.y >= 0 and at.x <= SLIDER + 4.0 and at.y >= RULER + (c.y + 0.5) * row_height()


func _what_is_at(c: Vector2i) -> String:
	if c.x < 0 and c.y < 0:
		return ""
	if c.y < 0:
		return "ruler"
	if c.x < 0:
		return "volume" if _on_slider else "track"
	return "cell" if song.block_at(c.y, c.x) == Song.NONE else "block"


func _press(button: int, c: Vector2i) -> void:
	_hover = c
	if c.x < 0 or c.y < 0:
		if button == MOUSE_BUTTON_LEFT and c.y >= 0:
			mute_pressed.emit(c.y)
		elif button == MOUSE_BUTTON_LEFT and c.x >= 0:
			bar_pressed.emit(c.x)
		return
	if button == MOUSE_BUTTON_LEFT and not brush:
		var block := song.block_at(c.y, c.x)
		if block != Song.NONE:
			riff_lifted.emit(block.z)
		return
	_stroke = button
	song.begin_edit()
	if button == MOUSE_BUTTON_LEFT:
		_stroke_start = song.fit(c.x, brush)
	_apply_stroke()


func _apply_stroke() -> void:
	if _hover.x < 0 or _hover.y < 0:
		return
	if _stroke == MOUSE_BUTTON_RIGHT:
		song.erase_at(_hover.y, _hover.x)
		return
	if not brush:
		return # the riff was put down in the middle of a stroke
	# Copies painted in one drag sit end to end, counted from where it began.
	var length := song.riff_bars[brush]
	var bar := _stroke_start + floori(float(_hover.x - _stroke_start) / length) * length
	if bar >= 0 and bar + length <= Song.BARS:
		song.place(_hover.y, bar, brush)


func _block_rect(track: int, bar: int, bars: int) -> Rect2:
	var w := bar_width()
	return Rect2(Style.TRACK_HEADER + bar * w, RULER + track * row_height(), bars * w, row_height()).grow(-PAD)


func _draw() -> void:
	var w := bar_width()
	var h := row_height()
	var loop := song.loop_bars()
	var right := Style.TRACK_HEADER + Song.BARS * w

	# Graph paper: a fine rule per beat, stronger per bar, strongest per phrase.
	for q in Song.BARS * 4 + 1:
		var x := Style.TRACK_HEADER + q * w / 4.0
		draw_line(Vector2(x, RULER), Vector2(x, size.y),
			Style.RULE_PHRASE if q % 16 == 0 else (Style.RULE_BAR if q % 4 == 0 else Style.RULE), 1.0)
	for t in Song.TRACKS + 1:
		draw_line(Vector2(Style.TRACK_HEADER, RULER + t * h), Vector2(right, RULER + t * h), Style.RULE_BAR, 1.0)

	for bar in Song.BARS:
		var now := playing and int(position_bars) == bar
		Style.text(self, Vector2(Style.TRACK_HEADER + bar * w + 4.0, 17.0), str(bar + 1), 14,
			Style.INK if now else (Style.INK_DIM if bar < loop else Style.INK_DIM * Color(1, 1, 1, 0.45)))

	for t in Song.TRACKS:
		var y := RULER + t * h
		var over := _hover == Vector2i(-1, t)
		var beside := "%d%%" % volumes[t] if over and _on_slider else ("Muted" if muted[t] else ("Mute" if over else ""))
		Style.text(self, Vector2(0.0, y + h * 0.5 - 5.0), "Track %d" % (t + 1), 16, Style.INK_DIM if muted[t] else Style.INK)
		Style.text(self, Vector2(55.0, y + h * 0.5 - 5.0), beside, 12, Style.FAMILY_COLORS[0] if beside == "Muted" else Style.INK_DIM)
		var k := knob(t)
		var full := KNOB + (SLIDER - KNOB * 2.0) * 100.0 / Song.LOUDEST
		draw_line(Vector2(full, k.y - 5.0), Vector2(full, k.y + 5.0), Style.RULE_PHRASE, 1.0) # as recorded
		draw_line(Vector2(0.0, k.y), Vector2(SLIDER, k.y), Style.RULE_BAR, 3.0)
		draw_line(Vector2(0.0, k.y), k, Style.RULE_PHRASE if muted[t] else Style.INK_DIM, 3.0)
		draw_circle(k, KNOB + (1.0 if over and _on_slider else 0.0), Style.INK_DIM if muted[t] else Style.INK, true, -1.0, true)
		if not muted[t]:
			var bar_h := (h - 16.0) * levels[t]
			draw_rect(Rect2(Style.TRACK_HEADER - 14.0, y + h - 8.0 - bar_h, 4.0, bar_h), Style.INK_DIM)

	for b in song.blocks:
		_draw_block(b, w)

	if loop < Song.BARS:
		var x := Style.TRACK_HEADER + loop * w
		draw_line(Vector2(x, 4.0), Vector2(x, size.y), Style.INK_DIM, 1.0)
		Style.text(self, Vector2(x + w - 30.0, 17.0), "loop", 13, Style.INK_DIM)

	if brush and _hover.x >= 0 and _hover.y >= 0 and not _stroke:
		var r := _block_rect(_hover.y, song.fit(_hover.x, brush), song.riff_bars[brush])
		var color := Style.FAMILY_COLORS[riffs[brush - 1].family]
		Style.panel(self, r, color * Color(1, 1, 1, 0.22), color, 1)

	var px := Style.TRACK_HEADER + position_bars * w
	draw_line(Vector2(px, 0.0), Vector2(px, size.y), Style.INK if playing else Style.INK_DIM, 2.0)


func _draw_block(b: Vector3i, w: float) -> void:
	var info: Dictionary = riffs[b.z - 1]
	var color := Style.FAMILY_COLORS[info.family]
	var r := _block_rect(b.x, b.y, info.bars)
	var live: bool = playing and position_bars >= b.y and position_bars < b.y + info.bars
	var glow := levels[b.x] if live and not muted[b.x] else 0.0
	if muted[b.x]:
		color = color.lerp(Style.INK_DIM, 0.75)
	Style.panel(self, r.grow(glow * 2.5), Style.PAPER.lerp(color, 0.34 + glow * 0.45), color, 1)
	Style.shape(self, Rect2(r.position + Vector2(4.0, 20.0), r.size - Vector2(8.0, 24.0)), shapes[b.z], color * Color(1, 1, 1, 0.8))
	Style.fitted(self, r.position + Vector2(6.0, 15.0), info.name, 13, Style.INK, r.size.x - 9.0)
