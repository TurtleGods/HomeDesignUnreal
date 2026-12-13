import json
from pathlib import Path
import sys
from glb_source import Glb

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]
source = root / "SourceAssets" / "model-packs"
output = Path(__file__).resolve().parents[1] / "Saved" / "ConversionChecks"
count = triangles = 0
errors = []
for catalog in source.glob("*/catalog.json"):
    for model in json.loads(catalog.read_text(encoding="utf-8-sig"))["models"]:
        try:
            converted = Glb(catalog.parent / model["file"]).export(output / model["id"], model["dimensions_m"])
            coordinates = [list(map(float, line.split()[1:])) for line in Path(converted["obj"]).read_text().splitlines() if line.startswith("v ")]
            sizes = [max(v[i] for v in coordinates)-min(v[i] for v in coordinates) for i in range(3)]
            expected = [model["dimensions_m"][i]*100 for i in (0, 2, 1)]
            assert all(abs(a-b) < .001 for a, b in zip(sizes, expected)), (sizes, expected)
            assert abs(min(v[2] for v in coordinates)) < .001
            assert converted["triangles"] > 0
            count += 1
            triangles += converted["triangles"]
        except Exception as error:
            errors.append((model["id"], str(error)))
print(json.dumps(dict(models=count, triangles=triangles, errors=errors), ensure_ascii=False))
assert not errors
