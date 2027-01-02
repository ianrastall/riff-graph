class_name Style
## Colours, type and the few drawing helpers shared by every panel.

const PAPER := Color("121d24")
const RULE := Color(0.56, 0.83, 0.86, 0.07)
const RULE_BAR := Color(0.56, 0.83, 0.86, 0.16)
const RULE_PHRASE := Color(0.56, 0.83, 0.86, 0.34)
const INK := Color("edf3ec")
const INK_DIM := Color("8ba3a8")
const FAMILY_COLORS: Array[Color] = [Color("ff6f59"), Color("35c9a5"), Color("f7c548"), Color("b79bff"),
	Color("d99a6c"), Color("ff8fc0"), Color("62b6ff"), Color("a9d65b"), Color("e6e0c8")]
const FAMILY_NAMES: Array[String] = ["Drums", "Bass", "Chords", "Lead", "Percussion", "Strings", "Winds", "World", "My sounds"]
const MY_SOUNDS := 8 ## the last family

const MARGIN := 32.0
const MATCH_COLORS: Array[Color] = [Color("ef4d4d"), Color("f4cf47"), Color("4f9dff"), Color("45d07f")] ## clashing to good

const TRACK_HEADER := 168.0 ## space left of the first bar, shared by stage and grid
const BARS_SHOWN := 16 ## at a time, likewise

static var _font: SystemFont


## Bahnschrift ships with Windows and reads like lettering on a technical drawing.
static func font() -> Font:
	if _font == null:
		_font = SystemFont.new()
		_font.font_names = PackedStringArray(["Bahnschrift", "DIN Alternate", "Segoe UI", "sans-serif"])
		_font.font_weight = 500
	return _font


static func text(on: CanvasItem, at: Vector2, words: String, size: int, color: Color, width := -1.0) -> void:
	on.draw_string(font(), at, words, HORIZONTAL_ALIGNMENT_LEFT, width, size, color)


static func panel(on: CanvasItem, rect: Rect2, fill: Color, border := Color.TRANSPARENT, border_width := 0, corner := 5) -> void:
	var box := StyleBoxFlat.new()
	box.bg_color = fill
	box.set_corner_radius_all(corner)
	box.border_color = border
	box.set_border_width_all(border_width)
	box.draw(on.get_canvas_item(), rect)


## Like text(), but steps the size down until the words fit.
static func fitted(on: CanvasItem, at: Vector2, words: String, size: int, color: Color, width: float) -> void:
	while size > 9 and font().get_string_size(words, HORIZONTAL_ALIGNMENT_LEFT, -1, size).x > width:
		size -= 1
	text(on, at, words, size, color, width)


## A riff's loudness outline, mirrored around the middle of `rect`.
static func shape(on: CanvasItem, rect: Rect2, values: PackedFloat32Array, color: Color) -> void:
	if values.is_empty():
		return
	# Keep strokes at least 3 units apart, so small drawings stay even.
	var count := clampi(int(rect.size.x / 3.0), 1, values.size())
	var lines := PackedVector2Array()
	var dx := rect.size.x / count
	var mid := rect.get_center().y
	for i in count:
		var loudest := 0.0
		for k in range(i * values.size() / count, (i + 1) * values.size() / count):
			loudest = maxf(loudest, values[k])
		var x := rect.position.x + (i + 0.5) * dx
		var h := maxf(1.0, loudest * rect.size.y * 0.5)
		lines.append(Vector2(x, mid - h))
		lines.append(Vector2(x, mid + h))
	on.draw_multiline(lines, color, maxf(1.0, dx * 0.6))
