class_name SoundWindow
extends Control
## For one of the player's sounds: which part of the recording is used, how fast it was, and its key. Every change is
## heard at once, in time with the song.

signal changed ## the cut is another one
signal name_changed
signal remove_pressed
signal listen_toggled
signal closed

const SIZE := Vector2(660.0, 318.0)
const LEFT := 20.0
const WIDE := SIZE.x - LEFT * 2.0
const WHOLE := Rect2(LEFT, 50.0, WIDE, 22.0) ## all of the recording
const WAVE := Rect2(LEFT, 80.0, WIDE, 92.0) ## the cut and what is beside it
const BESIDE := 0.15 ## of the cut's length, on each side
const EDGE := 7.0 ## how near the mouse has to be to take hold of an end
const STEP := 0.01 ## seconds

var id := 0 ## 0 when closed
var sound: Sounds.Sound
var listening := true
var position_bars := 0.0
var color: Color = Style.FAMILY_COLORS[Style.MY_SOUNDS]
var note := "" ## what to know about this sound
var buttons := {} ## by what they do
var name_edit := LineEdit.new()

var _view := Vector2i.ZERO ## first and last frame shown in WAVE
var _peaks := PackedFloat32Array()
var _all_peaks := PackedFloat32Array()
var _held := "" ## "start", "end", "cut", "whole", "window" or ""
var _grab := Vector2.ZERO
var _before := Vector2i.ZERO ## start and length when the mouse took hold


func _init(make_button: Callable) -> void:
	visible = false
	size = SIZE
	position = Vector2(430.0, 180.0)
	name_edit.position = Vector2(LEFT - 4.0, 10.0)
	name_edit.size = Vector2(300.0, 30.0)
	name_edit.max_length = 40
	name_edit.add_theme_font_override("font", Style.font())
	name_edit.add_theme_font_size_override("font_size", 17)
	for look in ["normal", "focus"]:
		var box := StyleBoxFlat.new()
		box.bg_color = Style.PAPER
		box.border_color = Style.RULE_PHRASE if look == "normal" else Style.INK_DIM
		box.set_border_width_all(1)
		box.set_corner_radius_all(4)
		box.content_margin_left = 8.0
		name_edit.add_theme_stylebox_override(look, box)
	name_edit.text_submitted.connect(func(_words: String) -> void: name_edit.release_focus())
	name_edit.text_changed.connect(_rename)
	add_child(name_edit)
	var x := [0.0, 0.0]
	for row: Array in [
		["2", "2", 34, 0, 76, func() -> void: _length(2)], ["4", "4", 34, 0, -1, func() -> void: _length(4)],
		["slower", "-", 30, 0, 276, func() -> void: _tempo(-0.1)], ["faster", "+", 30, 0, -1, func() -> void: _tempo(0.1)],
		["half", "÷2", 40, 0, -1, func() -> void: _speed(0.5)], ["double", "x2", 40, 0, -1, func() -> void: _speed(2.0)],
		["own", "As recorded", 104, 0, -1, func() -> void: _own()],
		["beat_back", "- beat", 62, 1, 76, func() -> void: _move(-beat())], ["back", "-", 30, 1, -1, func() -> void: _move(-sound.rate * STEP)],
		["on", "+", 30, 1, -1, func() -> void: _move(sound.rate * STEP)], ["beat_on", "+ beat", 62, 1, -1, func() -> void: _move(beat())],
		["lower", "-", 30, 1, 440, func() -> void: _key(-1)], ["higher", "+", 30, 1, -1, func() -> void: _key(1)],
	]:
		var b: Button = make_button.call(row[1], row[5])
		if row[4] >= 0:
			x[row[3]] = row[4]
		b.position = Vector2(LEFT + x[row[3]], 184.0 + row[3] * 38.0)
		b.size = Vector2(row[2], 30.0)
		x[row[3]] += row[2] + 5.0
		b.add_theme_font_size_override("font_size", 14)
		b.pressed.connect(name_edit.release_focus) # so Space plays again
		buttons[row[0]] = b
		add_child(b)
	for row: Array in [["remove", "Remove", LEFT, func() -> void: remove_pressed.emit()], ["listen", "Quiet", SIZE.x - LEFT - 165.0, _toggle_listen], ["done", "Done", SIZE.x - LEFT - 80.0, close]]:
		var b: Button = make_button.call(row[1], row[3])
		b.position = Vector2(row[2], SIZE.y - 46.0)
		b.size = Vector2(80.0, 32.0)
		buttons[row[0]] = b
		add_child(b)


func open(which: int, what: Sounds.Sound, words := "") -> void:
	id = which
	sound = what
	note = words
	name_edit.text = sound.name
	_all_peaks = RiffSound.peaks(sound.pcm, 0, sound.frames(), int(WIDE / 2.0))
	_held = ""
	visible = true
	_look_around()


func close() -> void:
	if not visible:
		return
	name_edit.release_focus()
	visible = false
	id = 0
	closed.emit()


func keep_inside(space: Vector2) -> void:
	position = position.clamp(Vector2.ZERO, (space - SIZE).max(Vector2.ZERO)).floor()


func beat() -> float:
	return sound.length / float(sound.bars * sound.beats)


# --- Changes ----------------------------------------------------------------
func _cut(start: float, length: float, bars := sound.bars, semitones := sound.semitones) -> void:
	var old := sound.settings()
	sound.cut(roundi(start), roundi(length), bars, semitones)
	if sound.settings() != old:
		note = ""
		changed.emit()
	if _held.is_empty() or _held == "whole":
		_look_around()
	queue_redraw()


func _length(bars: int) -> void:
	_cut(sound.start, sound.length * float(bars) / sound.bars, bars)


func _tempo(by: float) -> void:
	_cut(sound.start, sound.bars * sound.beats * 60.0 * sound.rate / (snappedf(sound.tempo(), 0.1) + by))


func _speed(times: float) -> void:
	var tempo := sound.tempo() * times
	if tempo >= Sounds.SLOWEST and tempo <= Sounds.FASTEST:
		_cut(sound.start, sound.length / times)


func _own() -> void:
	_cut(sound.start, RiffSound.own_length(sound.bars, sound.beats, sound.rate))


func _move(by: float) -> void:
	_cut(sound.start + by, sound.length)


func _key(by: int) -> void:
	_cut(sound.start, sound.length, sound.bars, sound.semitones + by)


func _rename(words: String) -> void:
	if sound and words.strip_edges() and Sounds.tidy(words) != sound.name:
		sound.name = Sounds.tidy(words)
		name_changed.emit()


func _toggle_listen() -> void:
	listening = not listening
	buttons.listen.text = "Quiet" if listening else "Listen"
	listen_toggled.emit()


# --- The pictures -----------------------------------------------------------
func _look_around() -> void:
	var beside := int(sound.length * BESIDE)
	_view = Vector2i(sound.start - beside, sound.start + sound.length + beside)
	_peaks = RiffSound.peaks(sound.pcm, _view.x, _view.y, int(WIDE / 2.0))
	queue_redraw()


func x_of(frame: float) -> float:
	return WAVE.position.x + (frame - _view.x) / (_view.y - _view.x) * WIDE


func _what_is_at(at: Vector2) -> String:
	if WHOLE.grow_side(SIDE_BOTTOM, 4.0).has_point(at):
		return "whole"
	if not WAVE.grow(EDGE).has_point(at):
		return "window"
	if absf(at.x - x_of(sound.start)) <= EDGE:
		return "start"
	return "end" if absf(at.x - x_of(sound.start + sound.length)) <= EDGE else "cut"


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		var by: float = (event.position.x - _grab.x) / WIDE * (_view.y - _view.x)
		match _held:
			"window":
				position += event.position - _grab
				keep_inside(get_parent_area_size())
			"whole":
				_cut((event.position.x - WHOLE.position.x) / WIDE * sound.frames(), sound.length)
			"cut": # the paper moves under the cut, as a tape would
				_cut(_before.x - by, _before.y)
				var moved := sound.start - _before.x
				var beside := int(sound.length * BESIDE)
				_view = Vector2i(_before.x + moved - beside, _before.x + moved + sound.length + beside)
				_peaks = RiffSound.peaks(sound.pcm, _view.x, _view.y, int(WIDE / 2.0))
			"start":
				var end := _before.x + _before.y
				var start := clampf(_before.x + by, 0.0, end - 1.0)
				_cut(start, end - start)
				if sound.start + sound.length != end: # the tempo can go no further
					_cut(end - sound.length, sound.length)
			"end":
				_cut(_before.x, maxf(1.0, _before.y + by))
			_:
				var what := _what_is_at(event.position)
				mouse_default_cursor_shape = CURSOR_HSIZE if what in ["start", "end"] else (CURSOR_DRAG if what in ["cut", "whole"] else CURSOR_ARROW)
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		if event.pressed:
			name_edit.release_focus()
			_held = _what_is_at(event.position)
			_grab = event.position
			_before = Vector2i(sound.start, sound.length)
			if _held == "whole":
				_cut((event.position.x - WHOLE.position.x) / WIDE * sound.frames(), sound.length)
		elif _held:
			_held = ""
			_look_around()


func _draw() -> void:
	if sound == null:
		return
	Style.panel(self, Rect2(Vector2.ZERO, SIZE), Style.PAPER.lightened(0.06), Style.RULE_PHRASE, 1)
	Style.text(self, Vector2(340.0, 31.0), note if note else "Drag the sound, or the ends of the cut.", 13, Style.INK_DIM, 304.0)

	Style.panel(self, WHOLE, Style.PAPER, Color.TRANSPARENT, 0, 3)
	var from := WHOLE.position.x + float(sound.start) / sound.frames() * WIDE
	var to := minf(WHOLE.end.x, WHOLE.position.x + float(sound.start + sound.length) / sound.frames() * WIDE)
	draw_rect(Rect2(from, WHOLE.position.y, maxf(2.0, to - from), WHOLE.size.y), Color(color, 0.3))
	_wave(WHOLE, _all_peaks, Color(color, 0.7))

	Style.panel(self, WAVE, Style.PAPER, Color.TRANSPARENT, 0, 3)
	var a := x_of(sound.start)
	var b := x_of(sound.start + sound.length)
	var shown_a := maxf(a, WAVE.position.x)
	var shown_b := minf(b, WAVE.end.x)
	draw_rect(Rect2(shown_a, WAVE.position.y, maxf(0.0, shown_b - shown_a), WAVE.size.y), Color(color, 0.12))
	for q in sound.bars * sound.beats + 1:
		var x := x_of(sound.start + q * beat())
		if x >= WAVE.position.x and x <= WAVE.end.x:
			draw_line(Vector2(x, WAVE.position.y), Vector2(x, WAVE.end.y), Style.RULE_PHRASE if q % sound.beats == 0 else Style.RULE_BAR, 1.0)
	_wave(WAVE, _peaks, color)
	for x: float in [a, b]:
		if x >= WAVE.position.x - 1.0 and x <= WAVE.end.x + 1.0:
			draw_line(Vector2(x, WAVE.position.y), Vector2(x, WAVE.end.y), Style.INK, 2.0)
			draw_rect(Rect2(x - 4.0, WAVE.position.y, 8.0, 8.0), Style.INK)
	if listening:
		var x := x_of(sound.start + fposmod(position_bars, sound.bars) / sound.bars * sound.length)
		if x >= WAVE.position.x and x <= WAVE.end.x:
			draw_line(Vector2(x, WAVE.position.y), Vector2(x, WAVE.end.y), Color(Style.INK, 0.6), 1.0)

	Style.text(self, Vector2(LEFT, 204.0), "Bars", 14, Style.INK_DIM)
	for bars in [2, 4]:
		if sound.bars == bars:
			var button: Button = buttons[str(bars)]
			draw_rect(Rect2(button.position + Vector2(4.0, 31.0), Vector2(button.size.x - 8.0, 3.0)), color)
	Style.text(self, Vector2(LEFT + 172.0, 204.0), "%.1f BPM" % sound.tempo(), 16, Style.INK)
	Style.text(self, Vector2(LEFT, 242.0), "Start", 14, Style.INK_DIM)
	Style.text(self, Vector2(LEFT + 300.0, 242.0), "Key", 14, Style.INK_DIM)
	Style.text(self, Vector2(LEFT + 336.0, 242.0), "as it is" if sound.semitones == 0 else "%+d semitone%s" % [sound.semitones, "" if absi(sound.semitones) == 1 else "s"], 14, Style.INK, 100.0)


func _wave(rect: Rect2, peaks: PackedFloat32Array, ink: Color) -> void:
	var lines := PackedVector2Array()
	var mid := rect.get_center().y
	for i in peaks.size():
		var h := maxf(0.5, peaks[i] * (rect.size.y * 0.5 - 2.0))
		var x := rect.position.x + (i + 0.5) * rect.size.x / peaks.size()
		lines.append(Vector2(x, mid - h))
		lines.append(Vector2(x, mid + h))
	draw_multiline(lines, ink, 1.0)
