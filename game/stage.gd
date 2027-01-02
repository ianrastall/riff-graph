class_name Stage
extends Control
## The live graph. As the playhead crosses the song it plots how loud each track
## is, straight above the blocks that made the sound, and the paper beats in time.

const PER_BAR := 48

var song: Song
var riffs: Array = []
var levels := PackedFloat32Array() ## one per track, then low, mid, high
var position_bars := 0.0
var playing := false
var first := 0 ## bar on the left, as in the grid

var _trace: Array[PackedFloat32Array] = []
var _last := -1
var _fading := 1.0 ## the whole graph fades when the music stops


func _ready() -> void:
	mouse_filter = MOUSE_FILTER_IGNORE
	levels.resize(Song.TRACKS + 3)
	for t in Song.TRACKS:
		var p := PackedFloat32Array()
		p.resize(Song.BARS * PER_BAR)
		_trace.append(p)


func plot() -> void:
	var at := clampi(int(position_bars * PER_BAR), 0, Song.BARS * PER_BAR - 1)
	if playing:
		if _last < 0 and _fading < 1.0:
			for t in Song.TRACKS:
				_trace[t].fill(0.0)
		_fading = 1.0
		# Fill every column passed since the last frame, unless the playhead jumped.
		var from := _last + 1 if _last >= 0 and at > _last and at - _last < PER_BAR / 2 else at
		for t in Song.TRACKS:
			for i in range(from, at + 1):
				_trace[t][i] = levels[t]
		_last = at
	else:
		_last = -1
		_fading *= 0.93
	queue_redraw()


func _draw() -> void:
	var left := Style.TRACK_HEADER
	var bar_w := (size.x - left) / Style.BARS_SHOWN
	var at := position_bars - first ## of the playhead, in bars from the left
	var col := bar_w / PER_BAR
	var beat := fposmod(position_bars * song.beats, 1.0)
	var pulse := pow(1.0 - beat, 3.0) * (0.35 + 0.65 * levels[Song.TRACKS]) if playing else 0.0

	# Paper, pressed brighter by each beat.
	var step := bar_w / song.beats
	for q in Style.BARS_SHOWN * song.beats + 1:
		var near := exp(-absf(q / float(song.beats) - at) * 0.9) * pulse
		var rule := Style.RULE_BAR if q % song.beats == 0 else Style.RULE
		rule.a += near * 0.5
		draw_line(Vector2(left + q * step, 0), Vector2(left + q * step, size.y), rule, 1.0)
	var y := size.y
	while y >= 0.0:
		draw_line(Vector2(left, y), Vector2(size.x, y), Style.RULE, 1.0)
		y -= step

	var head := position_bars * PER_BAR
	var px := left + at * bar_w
	var seen := at >= 0.0 and at < Style.BARS_SHOWN
	for t in Song.TRACKS:
		var fill := PackedVector2Array()
		var fill_colors := PackedColorArray()
		var line := PackedVector2Array()
		var line_colors := PackedColorArray()
		for bar in range(first, mini(first + Style.BARS_SHOWN, Song.BARS)):
			var block := song.block_at(t, bar)
			var color := Style.INK_DIM if block == Song.NONE else Style.FAMILY_COLORS[riffs[Song.plain(block.z) - 1].family]
			for i in range(bar * PER_BAR, (bar + 1) * PER_BAR):
				# Fresh ink behind the playhead; last time round stays faint ahead of it.
				var ink := 0.3
				if i <= head:
					ink = maxf(0.45, 1.0 - (head - i) / (PER_BAR * 6.0))
				var high := _trace[t][i] * _fading
				var top := Vector2(left + (i - first * PER_BAR + 0.5) * col, size.y - 2.0 - high * (size.y - 24.0))
				fill.append(Vector2(top.x, size.y))
				fill.append(top)
				fill_colors.append(Color(color, ink * 0.16))
				line.append(top)
				line_colors.append(Color(color, ink * (0.9 if high > 0.01 else 0.0)))
		draw_multiline_colors(fill, fill_colors, col)
		draw_polyline_colors(line, line_colors, 2.0, true)

		var here := song.block_at(t, mini(int(position_bars), Song.BARS - 1))
		if playing and seen and here != Song.NONE and levels[t] > 0.01:
			var color := Style.FAMILY_COLORS[riffs[Song.plain(here.z) - 1].family]
			var ball := Vector2(px, size.y - 2.0 - levels[t] * (size.y - 24.0))
			draw_circle(ball, 10.0 + levels[t] * 22.0, Color(color, 0.18), true, -1.0, true)
			draw_circle(ball, 4.0 + levels[t] * 8.0, color, true, -1.0, true)

	if seen:
		draw_line(Vector2(px, 0), Vector2(px, size.y), Color(Style.INK, 0.35 + pulse * 0.6), 2.0)
