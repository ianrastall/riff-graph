class_name Song
extends RefCounted
## The arrangement: which riff sits where, plus undo. Knows nothing about sound or drawing.

signal changed

const TRACKS := 4
const BARS := 16
const LOUDEST := 125 ## track volume in percent; 100 is as recorded
const NONE := Vector3i(-1, -1, 0)

## Blocks as (track, first bar, riff id). Never overlapping.
var blocks: Array[Vector3i] = []
## Length in bars for each riff id; index 0 is unused.
var riff_bars: PackedInt32Array

var _undo: Array = []
var _redo: Array = []
var _before: Array[Vector3i] = []
var _editing := false


func _init(lengths: PackedInt32Array) -> void:
	riff_bars = lengths


func block_at(track: int, bar: int) -> Vector3i:
	for b in blocks:
		if b.x == track and bar >= b.y and bar < b.y + riff_bars[b.z]:
			return b
	return NONE


## Where a riff lands if dropped on `bar`: pulled back so its tail stays on the grid.
func fit(bar: int, riff: int) -> int:
	return clampi(bar, 0, BARS - riff_bars[riff])


func place(track: int, bar: int, riff: int) -> void:
	if track < 0 or track >= TRACKS or riff <= 0 or riff >= riff_bars.size():
		return
	var block := Vector3i(track, fit(bar, riff), riff)
	if blocks.has(block):
		return
	_in_edit(func() -> void:
		for b in range(block.y, block.y + riff_bars[riff]):
			blocks.erase(block_at(track, b))
		blocks.append(block))


func erase_at(track: int, bar: int) -> void:
	var block := block_at(track, bar)
	if block != NONE:
		_in_edit(func() -> void: blocks.erase(block))


func clear() -> void:
	if not blocks.is_empty():
		_in_edit(func() -> void: blocks.clear())


## Everything between begin_edit() and end_edit() becomes one undo step.
func begin_edit() -> void:
	if not _editing:
		_editing = true
		_before = blocks.duplicate()


func end_edit() -> void:
	if not _editing:
		return
	_editing = false
	if _before != blocks:
		_undo.append(_before)
		_redo.clear()
		changed.emit()


func can_undo() -> bool:
	return not _undo.is_empty()


func can_redo() -> bool:
	return not _redo.is_empty()


func undo() -> void:
	end_edit()
	_step(_undo, _redo)


func redo() -> void:
	end_edit()
	_step(_redo, _undo)


## Swaps in a whole song, with no way back.
func start_from(song_blocks: Array[Vector3i]) -> void:
	_editing = false
	blocks.assign(song_blocks)
	forget_history()
	changed.emit()


func forget_history() -> void:
	_undo.clear()
	_redo.clear()


## The song loops at the end of its last four-bar phrase, so it never runs into silence.
func loop_bars() -> int:
	var end := 1
	for b in blocks:
		end = maxi(end, b.y + riff_bars[b.z])
	return ceili(end / 4.0) * 4


func _in_edit(action: Callable) -> void:
	var single := not _editing
	begin_edit()
	action.call()
	if single:
		end_edit()
	else:
		changed.emit()


func _step(from: Array, to: Array) -> void:
	if from.is_empty():
		return
	to.append(blocks.duplicate())
	blocks.assign(from.pop_back())
	changed.emit()
