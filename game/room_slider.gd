class_name RoomSlider
extends Control
## How much of the room is heard around all tracks. In the middle it is as loud as the room really is.

signal changed(percent: int)
signal pointed(inside: bool)

const LEFT := 48.0 ## where the line begins
const LENGTH := 130.0
const KNOB := 5.0
const NOTCH := 5

var percent := Song.ROOM

var _held := false
var _inside := false


func _init() -> void:
	size = Vector2(LEFT + LENGTH + 46.0, 24.0)
	mouse_entered.connect(_enter.bind(true))
	mouse_exited.connect(_enter.bind(false))


func _enter(inside: bool) -> void:
	_inside = inside
	pointed.emit(inside)
	queue_redraw()


func show_percent(value: int) -> void:
	percent = value
	queue_redraw()


func knob() -> Vector2:
	return Vector2(LEFT + KNOB + (LENGTH - KNOB * 2.0) * percent / Song.MOST_ROOM, size.y * 0.5)


func _set_percent(value: int) -> void:
	value = clampi(value, 0, Song.MOST_ROOM)
	if value != percent:
		show_percent(value)
		changed.emit(value)


func _slide_to(x: float) -> void:
	_set_percent(roundi(Song.MOST_ROOM * (x - LEFT - KNOB) / (LENGTH - KNOB * 2.0) / NOTCH) * NOTCH)


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion and _held:
		_slide_to(event.position.x)
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		_held = event.pressed
		if event.pressed:
			_slide_to(event.position.x)
		queue_redraw()
	elif event is InputEventMouseButton and event.pressed and not _held and event.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
		_set_percent(percent + (NOTCH if event.button_index == MOUSE_BUTTON_WHEEL_UP else -NOTCH))


func _draw() -> void:
	var at := knob()
	Style.text(self, Vector2(0.0, at.y + 5.0), "Room", 15, Style.INK_DIM)
	var middle := LEFT + LENGTH * 0.5
	draw_line(Vector2(middle, at.y - 6.0), Vector2(middle, at.y + 6.0), Style.RULE_PHRASE, 1.0) # as the room is
	draw_line(Vector2(LEFT, at.y), Vector2(LEFT + LENGTH, at.y), Style.RULE_BAR, 3.0)
	draw_line(Vector2(LEFT, at.y), at, Style.INK_DIM, 3.0)
	draw_circle(at, KNOB + (1.0 if _held or _inside else 0.0), Style.INK, true, -1.0, true)
	Style.text(self, Vector2(LEFT + LENGTH + 10.0, at.y + 5.0), "%d%%" % percent, 13, Style.INK_DIM)
