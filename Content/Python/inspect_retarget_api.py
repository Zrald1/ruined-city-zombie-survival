import json
import os
import unreal

OUT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\retarget_api.json"
interesting = [n for n in dir(unreal) if any(k in n.lower() for k in ("ikrig", "retarget", "animation"))]
report = {"unreal_names": interesting, "classes": {}}
for name in interesting:
    try:
        obj = getattr(unreal, name)
        report["classes"][name] = [m for m in dir(obj) if not m.startswith("_")]
    except Exception as exc:
        report["classes"][name] = [f"ERR {type(exc).__name__}: {exc}"]
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as f:
    json.dump(report, f, indent=2)
unreal.log("RETARGET_API_WRITTEN " + OUT)
