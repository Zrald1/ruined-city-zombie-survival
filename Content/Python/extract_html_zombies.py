"""Extract embedded zombie GLBs from the reference HTML.

Writes binary artifacts only under Intermediate/htmlzombie/ and prints a JSON
summary of their glTF contents. Uses explicit byte writes (Windows text mode
and PowerShell string rewrites are unsafe for non-ASCII/binary content).
"""
from pathlib import Path
import base64, json, re, struct, sys

HTML = Path(r"C:\Users\Zrald\Downloads\level_1_ruined_city_hardcore_mode_pro_3d_edition (4).html")
OUT = Path(r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\htmlzombie")
NAMES = {
    "ZOMBIE_GLB_B64": "zombie_mixamo",
    "CRAWLER_GLB_B64": "zombie_crawler",
    "VARIANT_GLB_B64": "zombie_variant",
}

def parse_glb(data: bytes):
    if len(data) < 20 or data[:4] != b"glTF":
        raise ValueError("not a binary glTF")
    version, total_len = struct.unpack_from("<II", data, 4)
    if total_len != len(data):
        raise ValueError(f"GLB length mismatch header={total_len} actual={len(data)}")
    off = 12
    json_doc = None
    chunks = []
    while off + 8 <= len(data):
        clen, ctype = struct.unpack_from("<II", data, off)
        off += 8
        payload = data[off:off+clen]
        off += clen
        chunks.append({"type": hex(ctype), "length": clen})
        if ctype == 0x4E4F534A:
            json_doc = json.loads(payload.decode("utf-8"))
    if json_doc is None:
        raise ValueError("missing JSON chunk")
    return version, chunks, json_doc

def main():
    s = HTML.read_bytes().decode("utf-8", "ignore")
    OUT.mkdir(parents=True, exist_ok=True)
    summary = {}
    for const_name, stem in NAMES.items():
        m = re.search(r"const\s+" + re.escape(const_name) + r"\s*=\s*\"([A-Za-z0-9+/=]+)\"", s)
        if not m:
            summary[stem] = {"error": "constant not found"}
            continue
        data = base64.b64decode(m.group(1))
        glb_path = OUT / f"{stem}.glb"
        glb_path.write_bytes(data)
        version, chunks, doc = parse_glb(data)
        meta = {
            "file": str(glb_path),
            "bytes": len(data),
            "gltf_version": version,
            "generator": doc.get("asset", {}).get("generator"),
            "scene_nodes": len(doc.get("scenes", [{}])[0].get("nodes", [])),
            "nodes": len(doc.get("nodes", [])),
            "meshes": len(doc.get("meshes", [])),
            "primitives": sum(len(x.get("primitives", [])) for x in doc.get("meshes", [])),
            "materials": [x.get("name", f"material_{i}") for i, x in enumerate(doc.get("materials", []))],
            "skins": len(doc.get("skins", [])),
            "images": len(doc.get("images", [])),
            "animations": [x.get("name", f"animation_{i}") for i, x in enumerate(doc.get("animations", []))],
            "chunks": chunks,
        }
        joint_names = []
        if doc.get("skins"):
            joints = doc["skins"][0].get("joints", [])
            nodes = doc.get("nodes", [])
            joint_names = [nodes[j].get("name", f"joint_{j}") for j in joints[:12]]
        meta["first_joints"] = joint_names
        summary[stem] = meta
    out_json = OUT / "extract_summary.json"
    out_json.write_bytes(json.dumps(summary, indent=2).encode("utf-8"))
    print(json.dumps(summary, indent=2))

if __name__ == "__main__":
    main()
