extends SceneTree
# framestats.gd: exposure and color numbers for rendered frames (readable reference tool; run from scratch).
#
#   timeout 60 godot --headless --script <path>/framestats.gd -- work/models/pv/f1.png [more.png ...]
#
# Prints per frame: mean luma, 5th/95th percentile luma, % of pixels clipped to white / crushed to black,
# mean saturation, and the share of the frame covered by the single most common color (a big flat region:
# an untextured floor, sky or a mesh filling the view). Rough healthy ranges for a lit game frame: mean
# 0.3-0.6, p5 below 0.4 (true darks exist), p95 below 0.95, clipped under 3%, top color under 25%. Pale styles
# sit higher, night and synthwave lower; what matters is that shadows, mid-tones and lights are all present and
# the hero stands out. A high p5 means fog, glow or a pale wash has flattened the frame.

func _initialize() -> void:
	for path in OS.get_cmdline_user_args():
		var img := _load_any(path)
		if img == null:
			print(path, ": cannot decode")
			continue
		img.convert(Image.FORMAT_RGBA8)
		if img.get_width() > 480:
			img.resize(480, int(480.0 * img.get_height() / img.get_width()), Image.INTERPOLATE_BILINEAR)
		var lumas: Array[float] = []
		var sat := 0.0
		var hist := {}
		var clip := 0
		var crush := 0
		for y in range(img.get_height()):
			for x in range(img.get_width()):
				var c := img.get_pixel(x, y)
				var l := 0.299 * c.r + 0.587 * c.g + 0.114 * c.b
				lumas.append(l)
				sat += c.s
				if l > 0.97:
					clip += 1
				if l < 0.03:
					crush += 1
				var key := (int(c.r * 15.0) << 8) | (int(c.g * 15.0) << 4) | int(c.b * 15.0)
				hist[key] = int(hist.get(key, 0)) + 1
		lumas.sort()
		var n := lumas.size()
		var mean := 0.0
		for l in lumas:
			mean += l
		mean /= n
		var top := 0
		for k in hist:
			top = maxi(top, int(hist[k]))
		print("%s: mean=%.2f p5=%.2f p95=%.2f clipped=%.1f%% crushed=%.1f%% sat=%.2f top_color=%.0f%%" % [
			path.get_file(), mean, lumas[int(n * 0.05)], lumas[int(n * 0.95)], 100.0 * clip / n, 100.0 * crush / n,
			sat / n, 100.0 * top / n])
	quit(0)

func _load_any(path: String) -> Image:
	var bytes := FileAccess.get_file_as_bytes(path)
	if bytes.size() < 4:
		return null
	var img := Image.new()
	var err := ERR_FILE_UNRECOGNIZED
	if bytes[0] == 0x89 and bytes[1] == 0x50:
		err = img.load_png_from_buffer(bytes)
	elif bytes[0] == 0xFF and bytes[1] == 0xD8:
		err = img.load_jpg_from_buffer(bytes)
	return img if err == OK else null
