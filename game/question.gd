class_name Question
extends Control
## A question over the whole window, with a button for each answer. The music plays on.
## Enter gives the first answer, Esc the last.

var buttons: Array[Button] = []

var _words := ""
var _then: Callable
var _make_button: Callable ## (words, action) -> Button


func _init(make_button: Callable) -> void:
	_make_button = make_button
	visible = false
	set_anchors_preset(PRESET_FULL_RECT)
	resized.connect(_layout)


## Calls `then` with the number of the chosen answer. A new question replaces an open one.
func ask(words: String, answers: Array[String], then := Callable()) -> void:
	for b in buttons:
		b.queue_free()
	buttons.clear()
	_words = words
	_then = then
	for i in answers.size():
		var b: Button = _make_button.call(answers[i], answer.bind(i))
		add_child(b)
		buttons.append(b)
	visible = true
	_layout()
	queue_redraw()


func answer(i: int) -> void:
	visible = false
	if _then.is_valid():
		_then.call(i)


func press_key(key: int) -> void:
	if key in [KEY_ENTER, KEY_KP_ENTER]:
		answer(0)
	elif key == KEY_ESCAPE:
		answer(buttons.size() - 1)


func _panel() -> Rect2:
	var s := Vector2(minf(520.0, size.x - 40.0), 170.0)
	return Rect2(((size - s) * 0.5).floor(), s)


func _layout() -> void:
	var at := _panel().end - Vector2(20.0, 20.0 + 38.0)
	for i in range(buttons.size() - 1, -1, -1):
		at.x -= 110.0
		buttons[i].position = at
		buttons[i].size = Vector2(110.0, 38.0)
		at.x -= 8.0


func _draw() -> void:
	draw_rect(Rect2(Vector2.ZERO, size), Color(Style.PAPER, 0.72))
	var p := _panel()
	Style.panel(self, p, Style.PAPER.lightened(0.06), Style.RULE_PHRASE, 1)
	draw_multiline_string(Style.font(), p.position + Vector2(24.0, 42.0), _words, HORIZONTAL_ALIGNMENT_LEFT, p.size.x - 48.0, 18, 3, Style.INK)
