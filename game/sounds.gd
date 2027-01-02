class_name Sounds
extends RefCounted
## The player's own recordings. Each one is cut and fitted to the song, and is then a riff like any other.
## Reading and fitting go on in other threads; the music never waits for them.

signal fitted(id: int) ## a sound has just been made or changed, and can be heard
signal imported(id: int, steady: bool, cut_short: bool)
signal refused(path: String, why: String)

const FIRST := 512 ## RiffSound.FIRST_ID
const MOST := 16 ## RiffSound.MOST
const EXTENSIONS: Array[String] = ["wav", "mp3", "flac", "m4a"]
const SLOWEST := 40.0
const FASTEST := 240.0
const AROUND := 1.0 ## seconds kept in the song file on either side of the cut, for adjusting it later


class Sound:
	var name := ""
	var pcm := PackedByteArray() ## 16-bit stereo
	var rate := 48000
	var start := 0 ## of the cut, in frames
	var length := 0
	var bars := 2
	var semitones := 0
	var beats := 4 ## in a bar, as in its song
	var version := 0 ## goes up with every change

	func frames() -> int:
		return pcm.size() / 4

	func tempo() -> float:
		return bars * beats * 60.0 * rate / length

	func copy() -> Sound:
		var s := Sound.new()
		for what: String in ["name", "pcm", "rate", "start", "length", "bars", "semitones", "beats"]:
			s.set(what, get(what))
		return s

	## Changes the cut to the nearest possible one.
	func cut(new_start: int, new_length: int, new_bars := bars, new_semitones := semitones) -> void:
		bars = new_bars
		length = clampi(new_length, ceili(bars * beats * 60.0 * rate / FASTEST), floori(bars * beats * 60.0 * rate / SLOWEST))
		start = clampi(new_start, 0, maxi(0, frames() - 1))
		semitones = clampi(new_semitones, -12, 12)
		version += 1

	## Everything about it but the recording.
	func settings() -> Array:
		return [name, start, length, bars, semitones, pcm.size()]


var all := {} ## id -> Sound
var mix_rate := 48000.0
var beats := 4 ## in a bar
var _engine: RiffEngine
var _busy := {} ## id -> the version being fitted
var _tasks: Array[int] = []
var _reading := 0
var _round := 0 ## goes up when all sounds are exchanged, so that what was still being read is dropped


func _init(engine: RiffEngine = null, rate := 48000.0) -> void:
	_engine = engine
	mix_rate = rate


static func is_id(riff: int) -> bool:
	return Song.plain(riff) >= FIRST and Song.plain(riff) < FIRST + MOST


## The next unused id, or 0.
func free_id() -> int:
	for id in range(FIRST, FIRST + MOST):
		if not all.has(id):
			return id
	return 0


func ids() -> Array[int]:
	var found: Array[int] = []
	found.assign(all.keys())
	found.sort()
	return found


func settings() -> Array:
	return ids().map(func(id: int) -> Array: return [id, all[id].settings()])


func is_reading() -> bool:
	return _reading > 0


func is_fitting() -> bool:
	return not _busy.is_empty()


## "Pad 90bpm.wav" says it all. 0 if the name does not.
static func tempo_in(file_name: String) -> float:
	var words := RegEx.create_from_string("(?i)(?<![0-9.])([0-9]{2,3}(?:\\.[0-9]+)?)[ _-]?bpm")
	var found := words.search(file_name)
	var tempo := found.get_string(1).to_float() if found else 0.0
	return tempo if tempo >= SLOWEST and tempo <= FASTEST else 0.0


## Reads a file, finds a cut and gives it a place of its own.
func import(path: String) -> void:
	_reading += 1
	var now := _round
	var in_bar := beats
	_tasks.append(WorkerThreadPool.add_task(func() -> void:
		var found := RiffSound.read_file(path)
		if not found.has("error"):
			found.merge(RiffSound.listen(found.pcm, found.rate, tempo_in(path.get_file()), found.padded, in_bar))
			if found.copies == 2: # a single bar: one more of it makes two
				var half: int = found.length / 2
				var bar: PackedByteArray = found.pcm.slice(found.start * 4, (found.start + half) * 4)
				bar.resize(half * 4)
				found.pcm = bar + bar
				found.start = 0
				found.length = half * 2
		_read.call_deferred(path, found, now)))


func _read(path: String, found: Dictionary, which_round: int) -> void:
	_reading -= 1
	_clear_up()
	if which_round != _round:
		return
	if found.has("error"):
		refused.emit(path, found.error)
		return
	var id := free_id()
	if not id:
		refused.emit(path, "a song can hold %d sounds. Remove one first." % MOST)
		return
	var s := Sound.new()
	s.name = _own_name(tidy(path.get_file().get_basename()))
	s.pcm = found.pcm
	s.rate = found.rate
	s.beats = beats
	s.cut(found.start, found.length, found.bars, 0)
	all[id] = s
	fit(id)
	imported.emit(id, found.steady, found.cut_short)


## "Loop" if no other sound is called that, or "Loop 2" and so on.
func _own_name(wanted: String) -> String:
	var taken := all.values().map(func(s: Sound) -> String: return s.name)
	var name := wanted
	var n := 2
	while name in taken:
		name = "%s %d" % [wanted, n]
		n += 1
	return name


## A name fit for a tile and a file.
static func tidy(words: String) -> String:
	var name := ""
	for c in words.replace("_", " ").strip_edges().left(40):
		name += c if c.unicode_at(0) >= 32 else " "
	return name if name.strip_edges() else "Sound"


## Makes the sound again after a change. While one is being made, only the last change counts.
func fit(id: int) -> void:
	if _busy.has(id) or not all.has(id):
		return
	var s: Sound = all[id].copy()
	_busy[id] = all[id].version
	var now := _round
	_tasks.append(WorkerThreadPool.add_task(func() -> void:
		_made.call_deferred(id, made_from(s, mix_rate), now)))


static func made_from(s: Sound, rate: float) -> RiffSound:
	return RiffSound.fit(s.pcm, s.rate, s.start, s.length, s.bars, s.semitones, s.beats, rate)


func _made(id: int, sound: RiffSound, which_round: int) -> void:
	_clear_up()
	if which_round != _round:
		return
	var version: int = _busy.get(id, -1)
	_busy.erase(id)
	if not all.has(id):
		return
	if sound:
		shape = sound.get_shape(all[id].bars * 20)
		if _engine:
			_engine.set_sound(id, sound)
		fitted.emit(id)
	if all[id].version != version:
		fit(id)


var shape := PackedFloat32Array() ## of the sound that `fitted` is about


func remove(id: int) -> void:
	all.erase(id)
	if _engine:
		_engine.set_sound(id, null)


## Exchanges all sounds for those of another song: {id: Sound}.
func start_from(sounds: Dictionary) -> void:
	_round += 1
	_busy.clear()
	for id in ids():
		remove(id)
	for id: int in sounds:
		all[id] = sounds[id]
		fit(id)


## Puts every sound into an engine, here and now. For export, on a thread of its own.
static func give(sounds: Dictionary, engine: RiffEngine, rate: float) -> bool:
	for id: int in sounds:
		var made := made_from(sounds[id], rate)
		if made == null:
			return false
		engine.set_sound(id, made)
	return true


func copies() -> Dictionary:
	var found := {}
	for id in ids():
		found[id] = all[id].copy()
	return found


func finish() -> void:
	_round += 1
	for task in _tasks:
		WorkerThreadPool.wait_for_task_completion(task)
	_tasks.clear()


func _clear_up() -> void:
	_tasks = _tasks.filter(func(task: int) -> bool:
		if not WorkerThreadPool.is_task_completed(task):
			return true
		WorkerThreadPool.wait_for_task_completion(task)
		return false)


# --- In song files ----------------------------------------------------------
## What the song file keeps of a recording: the cut and a little around it.
static func excerpt(s: Sound) -> Sound:
	var around := roundi(AROUND * s.rate)
	var from := maxi(0, s.start - around)
	var kept := s.copy()
	kept.pcm = s.pcm.slice(from * 4, mini(s.frames(), s.start + s.length + around) * 4)
	kept.start = s.start - from
	return kept


static func to_line(id: int, s: Sound) -> String:
	return '    {"sound": %d, "name": %s, "rate": %d, "frames": %d, "start": %d, "length": %d, "bars": %d, "semitones": %d}' % [
		id - FIRST + 1, JSON.stringify(s.name), s.rate, s.frames(), s.start, s.length, s.bars, s.semitones]


## {id: Sound} from the lines of a song file and the recordings that follow it, or {"error": ...} if anything is wrong.
static func from_lines(lines: Variant, recordings: PackedByteArray, in_bar: int) -> Dictionary:
	var found := {}
	var wrong := {"error": true}
	if not lines is Array or lines.size() > MOST:
		return wrong
	var at := 0
	for line: Variant in lines:
		if not line is Dictionary or not line.get("name") is String or not SongFile.whole(line.get("sound"), 1, MOST):
			return wrong
		for what: String in ["rate", "frames", "start", "length", "bars", "semitones"]:
			if not SongFile.whole(line.get(what), -12 if what == "semitones" else 0, 1 << 27):
				return wrong
		var s := Sound.new()
		s.name = tidy(line.name)
		s.pcm = recordings.slice(at, at + int(line.frames) * 4)
		at += int(line.frames) * 4
		s.rate = int(line.rate)
		s.start = int(line.start)
		s.length = int(line.length)
		s.bars = int(line.bars)
		s.semitones = int(line.semitones)
		s.beats = in_bar
		var id := FIRST + int(line.sound) - 1
		if found.has(id) or s.frames() != int(line.frames) or not RiffSound.is_cut(s.pcm, s.rate, s.start, s.length, s.bars, s.semitones, s.beats):
			return wrong
		found[id] = s
	return found if at == recordings.size() else wrong
