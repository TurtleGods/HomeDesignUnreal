"""Build the optional, independently installable Homeform environment pack."""
from pathlib import Path
import hashlib
import json
import subprocess
import zipfile
from urllib.parse import quote

root = Path(__file__).resolve().parents[1] / "Saved"
source = root / "Scenery"
source.mkdir(parents=True, exist_ok=True)
pack = dict(format="homeform-environment-pack-v1", id="homeform-landscapes",
            name="窗外環景 · 奇姆肯特商圈與馬爾地夫", version="1.4.0", environments=[])
# Retain the city slot for existing designs. Scale the entire sphere, including the nadir.
title = "Шымкент, Тауке-хана-Кунаева сферопанорама.jpg"
filename = quote(title.replace(" ", "_"))
original = source / "shymkent-original.jpg"
if not original.exists():
    subprocess.run(["curl.exe", "-fsSL", "--retry", "2",
                    "https://upload.wikimedia.org/wikipedia/commons/f/fa/" + filename,
                    "-o", str(original)], check=True)
if hashlib.sha256(original.read_bytes()).hexdigest() != "dd73811259775232337488ca3e9d052e5309883731df454eeeb10d8e37461378":
    raise ValueError(original)
city = source / "hotel_rooftop_balcony.jpg"
subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(original),
                "-vf", "scale=8192:4096:flags=lanczos,format=yuvj444p",
                "-frames:v", "1", "-q:v", "2", str(city)], check=True)
pack["environments"].append(dict(
    id=city.stem, name="奇姆肯特商圈", file=city.name, sunAzimuth=-26, sunElevation=42,
    sha256=hashlib.sha256(city.read_bytes()).hexdigest(), title=title, author="Nikolai Bulykin",
    source="https://commons.wikimedia.org/wiki/File:" + filename,
    license="CC-BY-SA-4.0", licenseUrl="https://creativecommons.org/licenses/by-sa/4.0/",
    changes="Resized from 14400 x 7200 to 8192 x 4096 and re-encoded as JPEG."))

# The 360-degree master combines ten independently generated views.
island = source / "maldives.jpg"
master = Path(__file__).parent / "Scenery" / "maldives-8k.jpg"
island.write_bytes(master.read_bytes())
pack["environments"].append(dict(
    id=island.stem, name="馬爾地夫", file=island.name, sunAzimuth=180, sunElevation=45,
    sha256=hashlib.sha256(island.read_bytes()).hexdigest(), title="Maldives-inspired lagoon",
    source="AI-generated fictional scene", changes="Stitched, horizon aligned and resampled to 8192 x 4096."))

output = root / "Release" / f"Homeform-Landscapes-{pack['version']}.zip"
output.parent.mkdir(exist_ok=True)
with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("catalog.json", json.dumps(pack, ensure_ascii=False, indent=2))
    for item in pack["environments"]:
        z.write(source/item["file"], item["file"])
print(output, output.stat().st_size)
