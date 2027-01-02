class_name Song
extends RefCounted
## The arrangement: which riff sits where, plus undo. Knows nothing about sound or drawing.

signal changed

const TRACKS := 8
const BARS := 1024 ## the longest song: the engine's BARS
const STEPS_BACK := 300 ## that can be undone
const HALF_TIME := 1024 ## added to the id of a two-bar riff, it lasts four: the engine's HALF_TIME
const DOUBLE_TIME := 2048 ## added to the id of any riff, it lasts half as long
const SPEEDS := [0, HALF_TIME, DOUBLE_TIME]
const LOUDEST := 125 ## track volume in percent; 100 is as recorded
const ROOM := 100 ## how much of the room is heard, in percent: as it is
const MOST_ROOM := 200
const NONE := Vector3i(-1, -1, 0)

## Blocks as (track, first bar, riff id). Never overlapping.
var blocks: Array[Vector3i] = []
## Length in bars for each riff id; index 0 is unused.
var riff_bars: PackedInt32Array
## What sort of riff each is, by id; empty if that does not matter.
var families: PackedInt32Array
var beats := 4 ## in a bar: 3 or 4

## For every bar of every track, one track after the other: riff | bar in riff << 16, or 0. What `blocks` says, for finding
## things in long songs, and for the engine.
var cells := PackedInt32Array()

var _tracks: Array[Dictionary] = [] ## what is known about each track; empty until somebody asks, after a change
var _undo: Array = []
var _redo: Array = []
var _before: Array[Vector3i] = []
var _editing := false


func _init(lengths: PackedInt32Array, sorts := PackedInt32Array(), beats_in_bar := 4) -> void:
	families = sorts
	beats = beats_in_bar
	riff_bars = lengths.duplicate()
	riff_bars.resize(maxi(lengths.size(), Sounds.FIRST + Sounds.MOST)) # nothing until there are sounds
	cells.resize(TRACKS * BARS)


# --- Keeping track ------------------------------------------------------------
func _add(block: Vector3i) -> void:
	blocks.append(block)
	_mark(block, true)


func _remove(block: Vector3i) -> void:
	if block != NONE:
		blocks.erase(block)
		_mark(block, false)


func _mark(block: Vector3i, there: bool) -> void:
	var at := block.x * BARS + block.y
	for i in length(block.z):
		cells[at + i] = (block.z | i << 16) if there else 0
	_tracks.clear()


## To be called when `blocks` has been changed in any other way.
func _look_again() -> void:
	cells.fill(0)
	for b in blocks:
		_mark(b, true)
	_tracks.clear()


## {"sort": its one family, or ANY, or MIXED; "riffs": each once; "bars": {plain riff: how many it fills};
## "first": {plain riff: its first block}; "end": the bar after the last}
func _track(track: int) -> Dictionary:
	if _tracks.is_empty():
		for t in TRACKS:
			_tracks.append({"sort": ANY, "riffs": PackedInt32Array(), "bars": {}, "first": {}, "end": 0})
		for b in blocks:
			var its := _tracks[b.x]
			var id := plain(b.z)
			var long := length(b.z)
			its.end = maxi(its.end, b.y + long)
			its.bars[id] = its.bars.get(id, 0) + long
			if not its.first.has(id) or b.y < its.first[id].y:
				its.first[id] = b
			if not its.riffs.has(b.z):
				its.riffs.append(b.z)
				var sort := sort_of(b.z)
				if sort != ANY:
					its.sort = sort if its.sort in [ANY, sort] else MIXED
	return _tracks[track]


## Every riff on a track once, at each speed it has there.
func riffs_on(track: int) -> PackedInt32Array:
	return _track(track).riffs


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
	return riff & ~(HALF_TIME | DOUBLE_TIME)


## What is added to its id for its speed: one of SPEEDS, or something that is no speed.
static func speed_of(riff: int) -> int:
	return riff - plain(riff)


## What goes after its name.
static func speed_sign(riff: int) -> String:
	return {HALF_TIME: " ½", DOUBLE_TIME: " ×2"}.get(speed_of(riff), "")


## Length in bars of a riff at its speed; 0 if there is no such riff.
static func bars_of(riff: int, lengths: PackedInt32Array) -> int:
	var id := plain(riff)
	if riff <= 0 or id <= 0 or id >= lengths.size():
		return 0
	match riff - id:
		0:
			return lengths[id]
		HALF_TIME:
			return 4 if lengths[id] == 2 else 0
		DOUBLE_TIME:
			return lengths[id] / 2
	return 0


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
	_look_again()
	changed.emit()


# --- Tracks hold one sort of riff ---------------------------------------------
const ANY := -1 ## a track that is empty, or has only the player's own sounds: they can go anywhere
const MIXED := -2 ## in songs from before this rule

func sort_of(riff: int) -> int:
	var id := plain(riff)
	return ANY if Sounds.is_id(id) or id >= families.size() else families[id]


## The one family of riffs on this track; or ANY, or MIXED. `but` is a riff that does not count.
func sort_on(track: int, but := 0) -> int:
	if but == 0:
		return _track(track).sort
	var found := ANY
	for riff in riffs_on(track):
		var sort := sort_of(riff)
		if sort == ANY or plain(riff) == but:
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
	var its := _track(track)
	var best := 0
	for id: int in its.bars:
		var more: int = its.bars[id] - its.bars.get(best, 0)
		if more > 0 or (more == 0 and its.first[id].y < its.first[best].y):
			best = id
	return best


func count_of(track: int, riff: int) -> int:
	return blocks.filter(func(b: Vector3i) -> bool: return b.x == track and plain(b.z) == plain(riff)).size()


## The song with one riff in place of another, wherever that is on the track, each block at its speed if the new riff has
## it. A shorter one comes as often as there is room. A longer one goes to the line it belongs on, if nothing else is in
## its way; otherwise the old riff stays.
func swapped(track: int, from: int, to: int) -> Array[Vector3i]:
	if not takes(track, to, plain(from)):
		return blocks.duplicate()
	var result: Array[Vector3i] = []
	var old: Array[Vector3i] = []
	for b in blocks:
		if b.x == track and plain(b.z) == plain(from):
			old.append(b)
		else:
			result.append(b)
	old.sort()
	var stays := {} # blocks of the old riff that have to
	var news: Array[Vector3i] = []
	var again := true
	while again: # one that stays can be in the way of another
		again = false
		news.clear()
		var taken := {} # bar -> the block there; so far what does not grow
		var growing := {} # old block -> the new one
		for b in old:
			var riff := plain(to) + speed_of(b.z)
			if not length(riff):
				riff = plain(to)
			var long := length(riff)
			if not stays.has(b) and long > length(b.z):
				growing[b] = Vector3i(track, b.y / long * long, riff)
				continue
			for i in 1 if stays.has(b) else length(b.z) / long:
				news.append(b if stays.has(b) else Vector3i(track, b.y + i * long, riff))
			for bar in range(b.y, b.y + length(b.z)):
				taken[bar] = b
		for b: Vector3i in growing:
			var block: Vector3i = growing[b]
			var places := range(block.y, block.y + length(block.z))
			if places.any(func(bar: int) -> bool: return taken.get(bar, block) != block or not plain(block_at(track, bar).z) in [0, plain(from)]):
				stays[b] = true
				again = true
				continue
			if taken.get(block.y) != block: # several old ones can become the same new one
				news.append(block)
			for bar: int in places:
				taken[bar] = block
	result.append_array(news)
	return result


## Says how many blocks changed.
func swap(track: int, from: int, to: int) -> int:
	var before := count_of(track, from)
	var after := swapped(track, from, to)
	_in_edit(func() -> void:
		blocks.assign(after)
		_look_again())
	return before - count_of(track, from) if plain(from) != plain(to) else 0


## Riffs that are heard on other tracks somewhere between these bars; all tracks of `but_sort` are left out too.
func heard_with(track: int, from: int, to: int, but_sort := ANY) -> PackedInt32Array:
	var found := PackedInt32Array()
	for t in TRACKS:
		if t == track or (but_sort != ANY and sort_on(t) == but_sort):
			continue
		if from <= 0 and to >= _track(t).end:
			for riff in riffs_on(t):
				if not found.has(riff):
					found.append(riff)
			continue
		var bar := maxi(from, 0)
		while bar < mini(to, BARS):
			var b := block_at(t, bar)
			if b != NONE and not found.has(b.z):
				found.append(b.z)
			bar = bar + 1 if b == NONE else b.y + length(b.z)
	return found


## A copy to try something with.
func with_blocks(others: Array[Vector3i]) -> Song:
	var copy := Song.new(riff_bars, families, beats)
	copy.blocks.assign(others)
	copy._look_again()
	return copy


## Blocks that a lead-in can run into: where each riff first appears on this track, unless that is the very start.
func lead_ins(track: int) -> Array[Vector3i]:
	var its := _track(track)
	if not its.has("leads"):
		var found: Array[Vector3i] = []
		for b: Vector3i in its.first.values():
			if b.y > 0:
				found.append(b)
		found.sort()
		its.leads = found
	return its.leads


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
	if track < 0 or track >= TRACKS or bar < 0 or bar >= BARS:
		return NONE
	var cell := cells[track * BARS + bar]
	return Vector3i(track, bar - (cell >> 16), cell & 0xffff) if cell else NONE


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
			_remove(block_at(track, b))
		_add(block))


func erase_at(track: int, bar: int) -> void:
	var block := block_at(track, bar)
	if block != NONE:
		_in_edit(func() -> void: _remove(block))


func clear() -> void:
	if not blocks.is_empty():
		_in_edit(func() -> void:
			blocks.clear()
			_look_again())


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
		if _undo.size() > STEPS_BACK:
			_undo.pop_front()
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
	_look_again()
	forget_history()
	changed.emit()


func forget_history() -> void:
	_undo.clear()
	_redo.clear()


## The song loops at the end of its last four-bar phrase, so it never runs into silence.
func loop_bars() -> int:
	var end := 1
	for t in TRACKS:
		end = maxi(end, _track(t).end)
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
	_look_again()
	changed.emit()
