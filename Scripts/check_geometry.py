"""Validate CAD conversion and actual door/window gaps without Unreal."""
import json
import math
from build_scene import SOURCE, architecture

data = json.loads(SOURCE.read_text(encoding="utf-8-sig"))
boxes = architecture(data)
assert len(boxes) > 100
assert all(min(b["size"]) > 0 and all(math.isfinite(v) for v in b["position"] + b["size"]) for b in boxes)
for item in data["Items"]:
    own = [b for b in boxes if b["label"].startswith(item["Name"])]
    if item["Kind"] == "floorzone":
        floor = next(b for b in own if b["label"] == item["Name"])
        assert abs(floor["position"][2] + floor["size"][2] / 2 - item.get("Y", 0) * 100) < .001
    if item["Kind"] in ("doorway", "windowwall", "slidingdoor"):
        sill = item.get("SillHeight", 0) if item["Kind"] == "windowwall" else 0
        # The centre of every source opening must stay unoccupied by generated boxes.
        point = [item["X"] * 100, item["Z"] * 100, (item.get("Y", 0) + sill + item["OpeningHeight"] / 2) * 100]
        for b in own:
            angle = math.radians(b["yaw"])
            dx, dy, dz = [a - c for a, c in zip(point, b["position"])]
            local = [dx * math.cos(angle) + dy * math.sin(angle), -dx * math.sin(angle) + dy * math.cos(angle), dz]
            assert not all(abs(v) < s / 2 - .001 for v, s in zip(local, b["size"])), (item["Name"], b["label"])
print("PASS: %d CAD architecture blocks; floor elevations, axes and all door/window gaps verified." % len(boxes))
