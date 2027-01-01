extends SceneTree
## Draws game/icon.svg at every size Windows uses and writes game/icon.ico.
## Run: godot --headless --path game --script ../tools/make_icon.gd

const SIZES := [16, 20, 24, 32, 40, 48, 64, 128, 256]


func _initialize() -> void:
	var svg := FileAccess.get_file_as_bytes("res://icon.svg")
	var pictures: Array[PackedByteArray] = []
	for size: int in SIZES:
		var image := Image.new()
		image.load_svg_from_buffer(svg, size / 128.0)
		if image.get_width() != size:
			image.resize(size, size, Image.INTERPOLATE_LANCZOS)
		image.convert(Image.FORMAT_RGBA8)
		pictures.append(image.save_png_to_buffer() if size == 256 else _bitmap(image, size))

	var out := StreamPeerBuffer.new()
	out.put_u16(0)
	out.put_u16(1)
	out.put_u16(SIZES.size())
	var offset := 6 + 16 * SIZES.size()
	for i in SIZES.size():
		out.put_u8(SIZES[i] % 256)
		out.put_u8(SIZES[i] % 256)
		out.put_u16(0)
		out.put_u16(1)
		out.put_u16(32)
		out.put_u32(pictures[i].size())
		out.put_u32(offset)
		offset += pictures[i].size()
	for picture in pictures:
		out.put_data(picture)
	var file := FileAccess.open("res://icon.ico", FileAccess.WRITE)
	file.store_buffer(out.data_array)
	file.close()
	quit()


## Header, rows from the bottom up as BGRA, then an empty mask.
func _bitmap(image: Image, size: int) -> PackedByteArray:
	var out := StreamPeerBuffer.new()
	out.put_u32(40)
	out.put_32(size)
	out.put_32(size * 2)
	out.put_u16(1)
	out.put_u16(32)
	for i in 6:
		out.put_u32(0)
	for y in range(size - 1, -1, -1):
		for x in size:
			var c := image.get_pixel(x, y)
			for v: float in [c.b, c.g, c.r, c.a]:
				out.put_u8(roundi(v * 255.0))
	@warning_ignore("integer_division")
	for i in (size + 31) / 32 * 4 * size:
		out.put_u8(0)
	return out.data_array
