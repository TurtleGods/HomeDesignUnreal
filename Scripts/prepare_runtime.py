"""Prepare data-only files consumed by the packaged game."""
import json
from pathlib import Path
from build_scene import architecture

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "SourceAssets" / "Projects" / "B9.homeform.json"
data = json.loads(SOURCE.read_text(encoding="utf-8-sig"))
target = ROOT / "Content" / "Homeform" / "Data"
target.mkdir(parents=True, exist_ok=True)
boxes = architecture(data)
colors = {item["Id"]: item.get("Color", "") for item in data["Items"]}
for box in boxes:
    box["mesh"] = "/Game/B09/Geometry/SM_B09Block_" + "_".join(str(round(round(s, 3)*1000)) for s in box["size"])
    box["material_path"] = "/Game/B09/Materials/M_" + box["material"]
    # The colour the block was built for; a piece recoloured later is drawn at run time instead.
    box["color"] = colors.get(box.get("source_id"), "")
(target / "architecture.json").write_text(json.dumps(dict(version=1, boxes=boxes), ensure_ascii=False, indent=2), encoding="utf-8")
(target / "B9.homeform.json").write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
# Other examples are drawn from their project file at run time; they have no pre-built map.
for name in ("B03F07.homeform.json",):
    extra = json.loads((SOURCE.parent / name).read_text(encoding="utf-8-sig"))
    (target / name).write_text(json.dumps(extra, ensure_ascii=False, indent=2), encoding="utf-8")
print("Prepared %d runtime architecture parts" % len(boxes))
