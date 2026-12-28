# Reference only: builders for effect silhouettes. The mesh gives the shape (arc, ring, dome, ribbon); the
# shader paints energy on it through UVs. Build once, reuse; never rebuild per frame except ribbons.
class_name FxMesh

# Crescent in the XZ plane (3D) or XY (2D, `flat2d`), opening toward -Z / -Y. UV.x runs along the swing,
# UV.y from inner (0) to outer (1) radius. `lift` arches the outer edge up for a 3D swing with volume.
static func crescent(arc_deg: float, r_in: float, r_out: float, segs: int = 40, lift: float = 0.0, flat2d: bool = false) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var half := deg_to_rad(arc_deg) * 0.5
	for i in segs:
		var u0 := float(i) / segs
		var u1 := float(i + 1) / segs
		var quad := [[u0, 0.0], [u0, 1.0], [u1, 1.0], [u0, 0.0], [u1, 1.0], [u1, 0.0]]
		for q in quad:
			var u: float = q[0]
			var v: float = q[1]
			var ang := lerpf(-half, half, u)
			var rad := lerpf(r_in, r_out, v)
			var arch := sin(u * PI) * lift * v
			var pos := Vector3(sin(ang) * rad, -cos(ang) * rad, 0.0) if flat2d else Vector3(sin(ang) * rad, arch, -cos(ang) * rad)
			st.set_uv(Vector2(u, v))
			st.set_normal(Vector3.BACK if flat2d else Vector3.UP)
			st.add_vertex(pos)
	return st.commit()

# Unit hemisphere (radius 1) for blast shells; scale the MeshInstance3D to size it.
static func dome(segs: int = 32, rings: int = 8) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for r in rings:
		for s in segs:
			var pts := []
			for c in [[s, r], [s + 1, r], [s + 1, r + 1], [s, r], [s + 1, r + 1], [s, r + 1]]:
				var az := TAU * float(c[0]) / segs
				var el := PI * 0.5 * float(c[1]) / rings
				var p := Vector3(cos(az) * cos(el), sin(el), sin(az) * cos(el))
				st.set_normal(p)
				st.set_uv(Vector2(float(c[0]) / segs, float(c[1]) / rings))
				st.add_vertex(p)
	return st.commit()

# A camera-facing or ground quad of size `s` (PlaneMesh faces up; QuadMesh faces +Z).
static func quad(s: float, ground: bool = false) -> Mesh:
	if ground:
		var pm := PlaneMesh.new()
		pm.size = Vector2(s, s)
		return pm
	var qm := QuadMesh.new()
	qm.size = Vector2(s, s)
	return qm
