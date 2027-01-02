class_name GridView
extends Control
## The song on graph paper: eight tracks, and sixteen bars of it at a time. Left paints, right erases. The strip below
## is the whole song, with the part that is shown.

signal mute_pressed(track: int)
signal lead_pressed(track: int)
signal volume_dragged(track: int, percent: int)
signal bar_pressed(bar: int)
signal swap_pressed(track: int)
signal beats_pressed
signal refused(track: int) ## the riff in hand cannot go on this track
signal riff_lifted(riff: int) ## clicked a block with empty hands
signal pointed(what: String) ## "cell", "block", "track", "volume", "lead", "swap", "beats", "ruler", "map" or ""

const RULER := 26.0
const PAD := 3.0
const MAP := 18.0 ## height of the strip, with the gap above it
const MORE := 16 ## empty bars after the song that the view can go to
const QUIET := 3000 ## ms without the mouse before the view follows the music again
const EDGE := 6.0 ## how near the edge a stroke must come to push the view on
const SLIDER := 78.0 ## length of a volume slider
const KNOB := 5.0
const KNOB_DOWN := 9.0 ## from the middle of a row to its slider
const BOX := Rect2(112.0, -15.0, 12.0, 12.0) ## the lead-in checkbox, from the left middle of a row
const SWAP := Rect2(136.0, -17.0, 20.0, 16.0) ## the button for swapping, likewise
const BEATS := Rect2(0.0, 2.0, 44.0, 20.0) ## the time signature
const NOTCH := 5 ## volume moves in steps this big, so 100 is easy to hit

var song: Song
var riffs: Array = []
var shapes: Array[PackedFloat32Array] = []
var brush := 0
var muted := Song.all_off()
var leads := Song.all_off() ## tracks with lead-ins
var volumes := Song.full_volumes() ## percent
var levels := PackedFloat32Array() ## as in Stage
var position_bars := 0.0
var playing := false
var first := 0 ## bar on the left
var seconds_per_bar := 0.0

var swapping := Vector2i(-1, 0) ## the track and the riff on it that is being swapped for another
var match_of := Callable() ## (riff, other riffs) -> RiffEngine.get_match()

var _names: Array[String] = [] ## of the tracks
var _all_runs: Array[Array] = [] ## as _runs() gives them, or empty
var _in_use := Song.all_off() ## tracks with something on them
var _hover := Vector2i(-1, -1) ## (bar, track)
var _on_swap := false
var _on_beats := false
var _stroke := 0 ## mouse button being dragged, or 0
var _stroke_start := 0
var _on_box := false ## and over its checkbox
var _on_slider := false ## the mouse is over the volume slider of the track in _hover
var _sliding := -1 ## track whose volume is being dragged, or -1
var _mouse := Vector2(-1.0, -1.0)
var _moved := -QUIET ## when it last did, in ms
var _carrying := false ## a riff from the shelf is being dragged across
var _on_map := false
var _grip := -1.0 ## where the strip is held, in bars from the left of the part shown; -1 if it is not
var _following := true ## the view goes where the music is
var _next_push := 0 ## ms


func _ready() -> void:
	levels.resize(Song.TRACKS + 3)
	song.changed.connect(_look_at_tracks)
	_look_at_tracks()
	mouse_exited.connect(func() -> void:
		if not _stroke and _sliding < 0 and _grip < 0.0:
			_hover = Vector2i(-1, -1)
			_on_slider = false
			_on_box = false
			_on_swap = false
			_on_beats = false
			_on_map = false
			pointed.emit(""))


func _look_at_tracks() -> void:
	_names.clear()
	_all_runs.clear()
	for t in Song.TRACKS:
		_names.append(SongExport.track_name(song, t))
		_in_use[t] = song.main_riff(t) != 0


func bar_width() -> float:
	return (size.x - Style.TRACK_HEADER) / Style.BARS_SHOWN


func row_height() -> float:
	return (size.y - RULER - MAP) / Song.TRACKS


# --- Moving along the song ------------------------------------------------------
## How many bars the strip stands for: the song and some room to go on, or as far as the view has gone.
func reach() -> int:
	return mini(Song.BARS, maxi(song.loop_bars() + MORE, first + Style.BARS_SHOWN))


func shows(bar: float) -> bool:
	return bar >= first and bar < first + Style.BARS_SHOWN


func scroll_to(bar: int) -> void:
	first = clampi(bar, 0, mini(Song.BARS, maxi(song.loop_bars() + MORE, first + Style.BARS_SHOWN)) - Style.BARS_SHOWN)
	_following = shows(position_bars)
	if _carrying or _stroke or _hover != Vector2i(-1, -1):
		_hover = cell_at(_mouse)


## Turns to the page that this bar is on, unless it can be seen.
func show_bar(bar: int) -> void:
	if not shows(bar):
		scroll_to(bar / Style.BARS_SHOWN * Style.BARS_SHOWN)


func map_rect() -> Rect2:
	return Rect2(Style.TRACK_HEADER, size.y - MAP + 6.0, size.x - Style.TRACK_HEADER, MAP - 6.0)


func _bar_on_map(x: float) -> float:
	return (x - Style.TRACK_HEADER) / map_rect().size.x * reach()


## Once a frame, before anything is drawn.
func keep_up() -> void:
	var now := Time.get_ticks_msec()
	if (_stroke or _carrying) and now >= _next_push:
		_next_push = now + 120
		var way := 1 if _mouse.x > size.x - EDGE else (-1 if _mouse.x < Style.TRACK_HEADER - EDGE else 0)
		if way and (_stroke or Rect2(Style.TRACK_HEADER - 60.0, 0.0, size.x, size.y).has_point(_mouse)):
			scroll_to(first + way)
			if _stroke: # it goes on along the edge
				_hover = cell_at(Vector2(size.x - 1.0 if way > 0 else Style.TRACK_HEADER, _mouse.y))
				_apply_stroke()
	if not playing or _stroke or _carrying or _grip >= 0.0:
		return
	if shows(position_bars):
		_following = true
	elif _following and now - _moved >= QUIET:
		show_bar(int(position_bars))


func cell_center(track: int, bar: int) -> Vector2:
	return Vector2(Style.TRACK_HEADER + (bar - first + 0.5) * bar_width(), RULER + (track + 0.5) * row_height())


## (bar, track); -1 in either part means the header or the ruler, and in both, somewhere else.
func cell_at(at: Vector2) -> Vector2i:
	if not Rect2(Vector2.ZERO, size - Vector2(0.0, MAP)).has_point(at):
		return Vector2i(-1, -1)
	return Vector2i(
		first + mini(Style.BARS_SHOWN - 1, floori((at.x - Style.TRACK_HEADER) / bar_width())) if at.x >= Style.TRACK_HEADER else -1,
		floori((at.y - RULER) / row_height()) if at.y >= RULER else -1)


## Middle of the knob for this track's volume.
func knob(track: int) -> Vector2:
	return Vector2(KNOB + (SLIDER - KNOB * 2.0) * volumes[track] / Song.LOUDEST, RULER + (track + 0.5) * row_height() + KNOB_DOWN)


func _slide_to(x: float) -> void:
	var percent := Song.LOUDEST * (x - KNOB) / (SLIDER - KNOB * 2.0)
	_set_volume(_sliding, roundi(percent / NOTCH) * NOTCH)


func _set_volume(track: int, percent: int) -> void:
	percent = clampi(percent, 0, Song.LOUDEST)
	if percent != volumes[track]:
		volume_dragged.emit(track, percent)


func hover_global(at: Vector2) -> void:
	_carrying = true
	_mouse = get_global_transform().affine_inverse() * at
	_hover = cell_at(_mouse)


func drop_global(at: Vector2) -> void:
	_carrying = false
	var c := cell_at(get_global_transform().affine_inverse() * at)
	if c.x >= 0 and c.y >= 0 and brush:
		if song.takes(c.y, brush):
			song.place(c.y, c.x, brush)
		else:
			refused.emit(c.y)


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouse:
		_mouse = event.position
		_moved = Time.get_ticks_msec()
	if event is InputEventMouseMotion:
		if _grip >= 0.0:
			scroll_to(roundi(_bar_on_map(event.position.x) - _grip))
			return
		if _sliding >= 0:
			_slide_to(event.position.x)
			return
		_hover = cell_at(event.position)
		_on_slider = _is_on_slider(event.position)
		_on_box = _is_on_box(event.position)
		_on_swap = _is_on_swap(event.position)
		_on_beats = BEATS.has_point(event.position)
		_on_map = map_rect().has_point(event.position)
		if _stroke:
			_apply_stroke()
		else:
			pointed.emit(_what_is_at(_hover))
	elif event is InputEventMouseButton:
		if _grip >= 0.0:
			if event.button_index == MOUSE_BUTTON_LEFT and not event.pressed:
				_grip = -1.0
		elif _sliding >= 0:
			if event.button_index == MOUSE_BUTTON_LEFT and not event.pressed:
				_sliding = -1
				_hover = cell_at(event.position)
				_on_slider = _is_on_slider(event.position)
		elif event.pressed and not _stroke and event.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
			var c := cell_at(event.position)
			if c.x < 0 and c.y >= 0:
				_set_volume(c.y, volumes[c.y] + (NOTCH if event.button_index == MOUSE_BUTTON_WHEEL_UP else -NOTCH))
			else:
				scroll_to(first + (-2 if event.button_index == MOUSE_BUTTON_WHEEL_UP else 2))
		elif event.pressed and not _stroke and event.button_index in [MOUSE_BUTTON_WHEEL_LEFT, MOUSE_BUTTON_WHEEL_RIGHT]:
			scroll_to(first + (-1 if event.button_index == MOUSE_BUTTON_WHEEL_LEFT else 1))
		elif event.pressed and event.button_index == MOUSE_BUTTON_LEFT and not _stroke and map_rect().has_point(event.position):
			var bar := _bar_on_map(event.position.x)
			if not shows(bar): # beside the part shown: there first
				scroll_to(roundi(bar - Style.BARS_SHOWN * 0.5))
			_grip = clampf(_bar_on_map(event.position.x) - first, 0.0, Style.BARS_SHOWN)
		elif event.pressed and event.button_index == MOUSE_BUTTON_LEFT and not _stroke and _is_on_slider(event.position):
			_hover = cell_at(event.position)
			_on_slider = true
			_sliding = _hover.y
			_slide_to(event.position.x)
		elif event.pressed and event.button_index == MOUSE_BUTTON_LEFT and not _stroke and _is_on_box(event.position):
			lead_pressed.emit(cell_at(event.position).y)
		elif event.pressed and event.button_index == MOUSE_BUTTON_LEFT and not _stroke and _is_on_swap(event.position):
			swap_pressed.emit(cell_at(event.position).y)
		elif event.pressed and event.button_index == MOUSE_BUTTON_LEFT and not _stroke and BEATS.has_point(event.position):
			beats_pressed.emit()
		elif event.pressed and not _stroke and event.button_index in [MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT]:
			_press(event.button_index, cell_at(event.position))
		elif not event.pressed and event.button_index == _stroke:
			_stroke = 0
			song.end_edit()


## The lower half of a track's header, as far as the slider goes.
func _is_on_slider(at: Vector2) -> bool:
	var c := cell_at(at)
	return c.x < 0 and c.y >= 0 and at.x <= SLIDER + 4.0 and at.y >= RULER + (c.y + 0.5) * row_height()


## The checkbox, with some room around it.
func box_rect(track: int) -> Rect2:
	return Rect2(BOX.position + Vector2(0.0, RULER + (track + 0.5) * row_height()), BOX.size)


func _is_on_box(at: Vector2) -> bool:
	var c := cell_at(at)
	return c.x < 0 and c.y >= 0 and box_rect(c.y).grow(5.0).has_point(at)


func swap_rect(track: int) -> Rect2:
	return Rect2(SWAP.position + Vector2(0.0, RULER + (track + 0.5) * row_height()), SWAP.size)


func _is_on_swap(at: Vector2) -> bool:
	var c := cell_at(at)
	return c.x < 0 and c.y >= 0 and swap_rect(c.y).grow(3.0).has_point(at) and _in_use[c.y]


## What is under the mouse, for hints: (track, bar), or -1 for both.
func pointed_cell() -> Vector2i:
	return Vector2i(_hover.y, _hover.x) if _hover.x >= 0 and _hover.y >= 0 else Vector2i(-1, -1)


func _what_is_at(c: Vector2i) -> String:
	if c.x < 0 and c.y < 0:
		return "beats" if _on_beats else ("map" if _on_map else "")
	if c.y < 0:
		return "ruler"
	if c.x < 0:
		return "volume" if _on_slider else ("lead" if _on_box else ("swap" if _on_swap else "track"))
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
	if button == MOUSE_BUTTON_LEFT and not song.takes(c.y, brush):
		refused.emit(c.y)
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
	var length := song.length(brush)
	var bar := _stroke_start + floori(float(_hover.x - _stroke_start) / length) * length
	if bar >= 0 and bar + length <= Song.BARS:
		song.place(_hover.y, bar, brush)


## Only the part of it that can be seen.
func _block_rect(track: int, bar: int, bars: int) -> Rect2:
	var w := bar_width()
	var from := maxi(bar - first, 0)
	var to := mini(bar + bars - first, Style.BARS_SHOWN)
	return Rect2(Style.TRACK_HEADER + from * w, RULER + track * row_height(), (to - from) * w, row_height()).grow(-PAD)


func _draw() -> void:
	var w := bar_width()
	var h := row_height()
	var loop := song.loop_bars()
	var right := Style.TRACK_HEADER + Style.BARS_SHOWN * w
	var bottom := RULER + Song.TRACKS * h

	# Graph paper: a fine rule per beat, stronger per bar, strongest per phrase.
	var beats := song.beats
	for q in Style.BARS_SHOWN * beats + 1:
		var x := Style.TRACK_HEADER + q * w / beats
		draw_line(Vector2(x, RULER), Vector2(x, bottom),
			Style.RULE_PHRASE if (q + first * beats) % (beats * 4) == 0 else (Style.RULE_BAR if q % beats == 0 else Style.RULE), 1.0)
	for t in Song.TRACKS + 1:
		draw_line(Vector2(Style.TRACK_HEADER, RULER + t * h), Vector2(right, RULER + t * h), Style.RULE_BAR, 1.0)

	for bar in range(first, mini(first + Style.BARS_SHOWN, Song.BARS)):
		var now := playing and int(position_bars) == bar
		Style.text(self, Vector2(Style.TRACK_HEADER + (bar - first) * w + 4.0, 17.0), str(bar + 1), 14,
			Style.INK if now else (Style.INK_DIM if bar < loop else Style.INK_DIM * Color(1, 1, 1, 0.45)))

	Style.panel(self, BEATS, Style.PAPER.lightened(0.08), Style.INK if _on_beats and _hover == Vector2i(-1, -1) else Style.RULE_PHRASE, 1, 4)
	Style.text(self, Vector2(11.0, 17.0), "%d/4" % beats, 14, Style.INK)
	Style.text(self, Vector2(84.0, 17.0), "Lead-in", 12, Style.INK_DIM)
	Style.text(self, Vector2(134.0, 17.0), "Swap", 12, Style.INK_DIM)
	for t in Song.TRACKS:
		var y := RULER + t * h
		var over := _hover == Vector2i(-1, t)
		var beside := "%d%%" % volumes[t] if over and _on_slider else ("Muted" if muted[t] else ("Mute" if over else ""))
		Style.fitted(self, Vector2(0.0, y + h * 0.5 - 3.0), _names[t], 16, Style.INK_DIM if muted[t] else Style.INK, 108.0)
		Style.text(self, Vector2(SLIDER + 10.0, y + h * 0.5 + KNOB_DOWN + 4.0), beside, 12, Style.FAMILY_COLORS[0] if beside == "Muted" else Style.INK_DIM)
		var k := knob(t)
		var full := KNOB + (SLIDER - KNOB * 2.0) * 100.0 / Song.LOUDEST
		draw_line(Vector2(full, k.y - 5.0), Vector2(full, k.y + 5.0), Style.RULE_PHRASE, 1.0) # as recorded
		draw_line(Vector2(0.0, k.y), Vector2(SLIDER, k.y), Style.RULE_BAR, 3.0)
		draw_line(Vector2(0.0, k.y), k, Style.RULE_PHRASE if muted[t] else Style.INK_DIM, 3.0)
		draw_circle(k, KNOB + (1.0 if over and _on_slider else 0.0), Style.INK_DIM if muted[t] else Style.INK, true, -1.0, true)
		var box := box_rect(t)
		Style.panel(self, box, Style.INK_DIM if leads[t] else Style.PAPER, Style.INK if over and _on_box else Style.RULE_PHRASE, 1, 2)
		if _in_use[t]:
			var at := swap_rect(t)
			var live := swapping.x == t
			Style.panel(self, at, Style.INK_DIM if live else Style.PAPER, Style.INK if over and _on_swap else Style.RULE_PHRASE, 1, 3)
			var ink := Style.PAPER if live else Style.INK_DIM
			var mid := at.get_center()
			for s: float in [-1.0, 1.0]: # one arrow each way
				var tip := mid + Vector2(6.0 * s, 3.0 * s)
				draw_line(mid + Vector2(-6.0 * s, 3.0 * s), tip, ink, 1.5, true)
				draw_line(tip, tip + Vector2(-3.0 * s, -2.5), ink, 1.5, true)
				draw_line(tip, tip + Vector2(-3.0 * s, 2.5), ink, 1.5, true)
		if leads[t]:
			draw_polyline(PackedVector2Array([box.position + Vector2(2.5, 6.0), box.position + Vector2(5.0, 9.0), box.position + Vector2(9.5, 3.0)]), Style.PAPER, 2.0, true)
			for b in song.lead_ins(t):
				if b.y > first and b.y <= first + Style.BARS_SHOWN:
					_draw_lead(b, w)
		if not muted[t]:
			var bar_h := (h - 12.0) * levels[t]
			draw_rect(Rect2(Style.TRACK_HEADER - 14.0, y + h - 6.0 - bar_h, 4.0, bar_h), Style.INK_DIM)

	for t in Song.TRACKS:
		var bar := first
		while bar < first + Style.BARS_SHOWN:
			var b := song.block_at(t, bar)
			if b == Song.NONE:
				bar += 1
			else:
				_draw_block(b)
				bar = b.y + song.length(b.z)

	if shows(loop):
		var x := Style.TRACK_HEADER + (loop - first) * w
		draw_line(Vector2(x, 4.0), Vector2(x, bottom), Style.INK_DIM, 1.0)
		Style.text(self, Vector2(x + w - 30.0, 17.0), "loop", 13, Style.INK_DIM)
	_draw_map(loop)

	if brush and _hover.x >= 0 and _hover.y >= 0 and not _stroke:
		var r := _block_rect(_hover.y, song.fit(_hover.x, brush), song.length(brush))
		var color := Style.FAMILY_COLORS[riffs[Song.plain(brush) - 1].family]
		if not song.takes(_hover.y, brush):
			Style.panel(self, r, Color(Style.INK_DIM, 0.1), Style.INK_DIM, 1)
			draw_line(r.position + Vector2(4.0, 4.0), r.end - Vector2(4.0, 4.0), Style.INK_DIM, 1.0, true)
		else:
			var others := song.heard_with(_hover.y, song.fit(_hover.x, brush), song.fit(_hover.x, brush) + song.length(brush))
			Style.panel(self, r, color * Color(1, 1, 1, 0.22), color if others.is_empty() or not match_of.is_valid() else Style.MATCH_COLORS[match_of.call(brush, others).x], 2)

	if shows(position_bars):
		var px := Style.TRACK_HEADER + (position_bars - first) * w
		draw_line(Vector2(px, 0.0), Vector2(px, bottom), Style.INK if playing else Style.INK_DIM, 2.0)


static func clock(seconds: float) -> String:
	return "%d:%02d" % [int(seconds) / 60, int(seconds) % 60]


## The whole song in small, the part of it that is shown, and where the music is.
func _draw_map(loop: int) -> void:
	var r := map_rect()
	var per_bar := r.size.x / reach()
	Style.text(self, Vector2(0.0, r.end.y - 2.0), "%s of %s" % [clock(position_bars * seconds_per_bar), clock(loop * seconds_per_bar)], 12, Style.INK_DIM)
	draw_rect(r, Style.PAPER.lightened(0.05))
	draw_rect(Rect2(r.position, Vector2(loop * per_bar, r.size.y)), Style.PAPER.lightened(0.1))
	var thin := r.size.y / Song.TRACKS
	for t in Song.TRACKS:
		for run in _runs(t):
			draw_rect(Rect2(r.position + Vector2(run.x * per_bar, t * thin), Vector2(maxf(1.0, (run.y - run.x) * per_bar), thin)), Color(Style.FAMILY_COLORS[run.z], 0.3 if muted[t] else 0.9))
	var shown := Rect2(r.position.x + first * per_bar, r.position.y, Style.BARS_SHOWN * per_bar, r.size.y).grow_individual(0.0, 2.0, 0.0, 2.0)
	Style.panel(self, shown, Color(Style.INK, 0.12), Style.INK if _on_map or _grip >= 0.0 else Style.INK_DIM, 1, 3)
	draw_line(Vector2(r.position.x + position_bars * per_bar, r.position.y - 2.0), Vector2(r.position.x + position_bars * per_bar, r.end.y + 2.0), Style.INK, 1.5)


## Stretches of a track with one sort of riff and no gap: (first bar, bar after it, family). Kept until the song changes.
func _runs(track: int) -> Array[Vector3i]:
	if _all_runs.is_empty():
		for t in Song.TRACKS:
			var found: Array[Vector3i] = []
			var bar := 0
			while bar < song.loop_bars():
				var b := song.block_at(t, bar)
				if b == Song.NONE:
					bar += 1
					continue
				var family: int = riffs[Song.plain(b.z) - 1].family
				var end := b.y + song.length(b.z)
				if not found.is_empty() and found[-1].y == b.y and found[-1].z == family:
					found[-1].y = end
				else:
					found.append(Vector3i(b.y, end, family))
				bar = end
			_all_runs.append(found)
	return _all_runs[track]


## A wedge that rises over the half bar before the block.
func _draw_lead(b: Vector3i, w: float) -> void:
	var r := Rect2(Style.TRACK_HEADER + (b.y - first) * w, RULER + b.x * row_height(), w, row_height()).grow(-PAD)
	var color := Style.INK_DIM if muted[b.x] else Style.FAMILY_COLORS[riffs[Song.plain(b.z) - 1].family]
	var from := Vector2(r.position.x - PAD - w * 0.5, r.end.y)
	draw_colored_polygon(PackedVector2Array([from, Vector2(r.position.x - 1.0, r.position.y + 4.0), Vector2(r.position.x - 1.0, r.end.y)]), Color(color, 0.55))


func _draw_block(b: Vector3i) -> void:
	var info: Dictionary = riffs[Song.plain(b.z) - 1]
	var bars := song.length(b.z)
	var color := Style.FAMILY_COLORS[info.family]
	var r := _block_rect(b.x, b.y, bars)
	var live: bool = playing and position_bars >= b.y and position_bars < b.y + bars
	var glow := levels[b.x] if live and not muted[b.x] else 0.0
	if muted[b.x]:
		color = color.lerp(Style.INK_DIM, 0.75)
	var chosen := swapping.x == b.x and swapping.y == Song.plain(b.z)
	Style.panel(self, r.grow(glow * 2.5), Style.PAPER.lerp(color, 0.34 + glow * 0.45), Style.INK if chosen else color, 2 if chosen else 1)
	# Its wave, from the first bar of it that can be seen to the last.
	var wave := shapes[Song.plain(b.z)]
	var from := maxi(first - b.y, 0)
	var to := mini(first + Style.BARS_SHOWN - b.y, bars)
	if to - from < bars:
		wave = wave.slice(from * wave.size() / bars, to * wave.size() / bars)
	var tall := r.size.y >= 46.0 # room for the name above the wave; otherwise it is written over a fainter one
	Style.shape(self, Rect2(r.position + Vector2(4.0, 20.0), r.size - Vector2(8.0, 24.0)) if tall else r.grow(-4.0), wave, color * Color(1, 1, 1, 0.8 if tall else 0.4))
	var sign := Song.speed_sign(b.z)
	var base := r.position.y + 15.0 if tall else r.get_center().y + 5.0
	if r.size.x < 80.0 and sign: # its name gives way
		Style.text(self, Vector2(r.end.x - 17.0, base), sign.strip_edges(), 12, Style.INK)
		Style.fitted(self, Vector2(r.position.x + 4.0, base), info.name, 12, Style.INK, r.size.x - 22.0)
	else:
		Style.fitted(self, Vector2(r.position.x + 6.0, base), info.name + sign, 13, Style.INK, r.size.x - 9.0)
