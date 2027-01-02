class_name Song
extends RefCounted
## The arrangement: which riff sits where, plus undo. Knows nothing about sound or drawing.

signal changed

const TRACKS := 8
const BARS := 16
const HALF_TIME := 1024 ## added to the id of a two-bar riff, it lasts four: the engine's HALF_TIME
const LOUDEST := 125 ## track volume in percent; 100 is as recorded
const NONE := Vector3i(-1, -1, 0)

## Blocks as (track, first bar, riff id). Never overlapping.
var blocks: Array[Vector3i] = []
## Length in bars for each riff id; index 0 is unused.
var riff_bars: PackedInt32Array
## What sort of riff each is, by id; empty if that does not matter.
var families: PackedInt32Array
var beats := 4 ## in a bar: 3 or 4

var _undo: Array = []
var _redo: Array = []
var _before: Array[Vector3i] = []
var _editing := false


func _init(lengths: PackedInt32Array, sorts := PackedInt32Array(), beats_in_bar := 4) -> void:
	families = sorts
	beats = beats_in_bar
	riff_bars = lengths.duplicate()
	riff_bars.resize(maxi(lengths.size(), Sounds.FIRST + Sounds.MOST)) # nothing until there are sounds


## The length of every riff by id, from RiffEngine.get_riffs(); below 0 for those with three beats in a bar.
static func all_bars(riffs: Array) -> PackedInt32Array:
	var all := PackedInt32Array([0])
	for info: Dictionary in riffs:
		all.append(info.bars if info.beats == 4 else -info.bars)
	return all


## The same with only the riffs that a song with this time signature can have.
static func bars_for(all: PackedInt32Array, beats_in_bar: int) -> PackedInt32Array:
	var found := all.duplicate()
	for i in found.size():
		found[i] = maxi(0, found[i] if beats_in_bar == 4 else -found[i])
	return found


## The id of a riff whatever its speed.
static func plain(riff: int) -> int:
	return riff & ~HALF_TIME


## Length in bars of a riff at its speed; 0 if there is no such riff.
static func bars_of(riff: int, lengths: PackedInt32Array) -> int:
	var id := plain(riff)
	if riff <= 0 or id <= 0 or id >= lengths.size():
		return 0
	if riff == id:
		return lengths[id]
	return 4 if lengths[id] == 2 else 0


func length(riff: int) -> int:
	return bars_of(riff, riff_bars)


## One of the player's sounds now has this many bars; 0 if it is gone. Blocks that no longer have room go, also from
## the steps that can be undone.
func set_sound_bars(id: int, bars: int) -> void:
	if riff_bars[id] == bars:
		return
	end_edit()
	riff_bars[id] = bars
	for blocks_then: Array in [blocks] + _undo + _redo:
		var kept: Array[Vector3i] = []
		var taken := {}
		for b: Vector3i in blocks_then:
			if plain(b.z) != id:
				kept.append(b)
				for bar in range(b.y, b.y + length(b.z)):
					taken[Vector2i(b.x, bar)] = true
		for b: Vector3i in blocks_then:
			if plain(b.z) != id or bars == 0:
				continue
			var block := Vector3i(b.x, b.y, b.z if length(b.z) else id)
			var long := length(block.z)
			var places := range(block.y, block.y + long).map(func(bar: int) -> Vector2i: return Vector2i(b.x, bar))
			if block.y % long == 0 and block.y + long <= BARS and not places.any(func(at: Vector2i) -> bool: return taken.has(at)):
				kept.append(block)
				for place_ in places:
					taken[place_] = true
		blocks_then.assign(kept)
	changed.emit()


# --- Tracks hold one sort of riff ---------------------------------------------
const ANY := -1 ## a track that is empty, or has only the player's own sounds: they can go anywhere
const MIXED := -2 ## in songs from before this rule

func sort_of(riff: int) -> int:
	var id := plain(riff)
	return ANY if Sounds.is_id(id) or id >= families.size() else families[id]


## The one family of riffs on this track; or ANY, or MIXED. `but` is a riff that does not count.
func sort_on(track: int, but := 0) -> int:
	var found := ANY
	for b in blocks:
		var sort := sort_of(b.z)
		if b.x != track or sort == ANY or plain(b.z) == but:
			continue
		if found != ANY and found != sort:
			return MIXED
		found = sort
	return found


func takes(track: int, riff: int, but := 0) -> bool:
	var sort := sort_of(riff)
	return sort == ANY or sort_on(track, but) in [ANY, MIXED, sort]


# --- One riff for another -------------------------------------------------------
## The riff that this track has most of; the first one if that is not clear. 0 if the track is empty.
func main_riff(track: int) -> int:
	var bars := {}
	var sorted := blocks.duplicate()
	sorted.sort()
	for b: Vector3i in sorted:
		if b.x == track:
			bars[plain(b.z)] = bars.get(plain(b.z), 0) + length(b.z)
	var best := 0
	for id: int in bars:
		if bars[id] > bars.get(best, 0):
			best = id
	return best


func count_of(track: int, riff: int) -> int:
	return blocks.filter(func(b: Vector3i) -> bool: return b.x == track and plain(b.z) == plain(riff)).size()


## The song with one riff in place of another, wherever that is on the track. Where four bars come for two, they take the
## whole phrase if nothing else is in it, and otherwise the old riff stays. Two for four come twice.
func swapped(track: int, from: int, to: int) -> Array[Vector3i]:
	var result: Array[Vector3i] = []
	var old: Array[Vector3i] = []
	for b in blocks:
		if b.x == track and plain(b.z) == plain(from):
			old.append(b)
		else:
			result.append(b)
	old.sort()
	if not takes(track, to, plain(from)):
		return blocks.duplicate()
	var short := riff_bars[plain(to)] == 2
	for b in old:
		var news: Array[Vector3i] = []
		if short and length(b.z) == 2:
			news = [Vector3i(track, b.y, plain(to))]
		elif short and b.z != plain(b.z):
			news = [Vector3i(track, b.y, plain(to) + HALF_TIME)]
		elif short:
			news = [Vector3i(track, b.y, plain(to)), Vector3i(track, b.y + 2, plain(to))]
		elif length(b.z) == 4:
			news = [Vector3i(track, b.y, plain(to))]
		else:
			var start := b.y / 4 * 4
			var others := blocks.any(func(o: Vector3i) -> bool: return o.x == track and plain(o.z) != plain(from) and o.y < start + 4 and o.y + length(o.z) > start)
			news = [b if others else Vector3i(track, start, plain(to))]
		for block in news:
			if not result.has(block):
				result.append(block)
	return result


## Says how many blocks changed.
func swap(track: int, from: int, to: int) -> int:
	var before := count_of(track, from)
	var after := swapped(track, from, to)
	_in_edit(func() -> void: blocks.assign(after))
	return before - count_of(track, from) if plain(from) != plain(to) else 0


## Riffs that are heard on other tracks somewhere between these bars; all tracks of `but_sort` are left out too.
func heard_with(track: int, from: int, to: int, but_sort := ANY) -> PackedInt32Array:
	var found := PackedInt32Array()
	for b in blocks:
		if b.x != track and b.y < to and b.y + length(b.z) > from and not found.has(b.z) and (but_sort == ANY or sort_on(b.x) != but_sort):
			found.append(b.z)
	return found


## A copy to try something with.
func with_blocks(others: Array[Vector3i]) -> Song:
	var copy := Song.new(riff_bars, families, beats)
	copy.blocks.assign(others)
	return copy


## Blocks that a lead-in can run into: where each riff first appears on this track, unless that is the very start.
func lead_ins(track: int) -> Array[Vector3i]:
	var found: Array[Vector3i] = []
	var met := {}
	var sorted := blocks.duplicate()
	sorted.sort()
	for b: Vector3i in sorted:
		if b.x == track and not met.has(plain(b.z)):
			met[plain(b.z)] = true
			if b.y > 0:
				found.append(b)
	return found


## Mutes, lead-ins and volumes as a new song has them.
static func all_off() -> Array[bool]:
	var all: Array[bool] = []
	all.resize(TRACKS)
	return all


static func full_volumes() -> Array[int]:
	var all: Array[int] = []
	all.resize(TRACKS)
	all.fill(100)
	return all


func block_at(track: int, bar: int) -> Vector3i:
	for b in blocks:
		if b.x == track and bar >= b.y and bar < b.y + length(b.z):
			return b
	return NONE


## Where a riff lands if dropped on `bar`: back at a multiple of its own length, so that a two-bar riff
## may start halfway through a phrase but a four-bar one only where a phrase does, and its chords agree
## with the rest. Songs from before this rule keep their blocks where they are.
func fit(bar: int, riff: int) -> int:
	var bars := length(riff)
	return clampi(bar, 0, BARS - bars) / bars * bars


func place(track: int, bar: int, riff: int) -> void:
	if track < 0 or track >= TRACKS or not length(riff) or not takes(track, riff):
		return
	var block := Vector3i(track, fit(bar, riff), riff)
	if blocks.has(block):
		return
	_in_edit(func() -> void:
		for b in range(block.y, block.y + length(riff)):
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
		end = maxi(end, b.y + length(b.z))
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
