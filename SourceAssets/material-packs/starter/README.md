# Homeform Surfaces 1.0.0

[Download Homeform-Surfaces-1.0.0.zip](https://github.com/TurtleGods/IkeaDesign/releases/download/materials-starter-v1.0.0/Homeform-Surfaces-1.0.0.zip)
from [GitHub Releases](https://github.com/TurtleGods/IkeaDesign/releases/tag/materials-starter-v1.0.0).
Requires Homeform 0.1.3 or newer; earlier application versions cannot install material packs.

The application includes white plaster and a continuous white porcelain finish.
Select a floor, wall, column, ceiling panel or opening wall, then use **材質** in
the inspector. The default room also has floor/wall material selectors in **房間**.
Choose **純色** to return to the saved surface color.

**紋理寬** and **紋理長／高** are the physical size of one texture repeat in metres;
**紋理方向** rotates the texture independently of the object. These settings are
saved with the room and support Undo. Changing wall/floor dimensions does not
stretch the texture. The porcelain has no grout lines or simulated tile cuts.
Its repeat size controls surface detail, not individual tile dimensions.

The ZIP can also be installed using **匯入 → 安裝材質套件 ZIP…**. It is a separate
data-only format from furniture model packs. Installed versions are retained so
saved projects can pin their original material. Missing materials fall back to
the saved solid color without discarding the material selection.

## Sources and packaging

- [Plaster001](https://ambientcg.com/view?id=Plaster001), ambientCG, CC0-1.0.
- [Tiles107](https://ambientcg.com/view?id=Tiles107), ambientCG, CC0-1.0.
- [License](https://docs.ambientcg.com/license/).

Original 2K JPG Color, NormalGL and Roughness maps are in
`native/Materials/Starter`. No displacement or per-tile geometry is added.
The porcelain shader samples pixels 16..240 of one tile, excluding all grout and
bevels, then mirror repeats all three maps with corrected normal directions.
This approximates a continuous porcelain finish; it is not a construction plan.

Download `Plaster001_2K-JPG.zip` and `Tiles107_2K-JPG.zip` into
`.tools/material-sources`, then run `python tools/build_material_pack.py` to rebuild
the catalog, ZIP and SHA256 file. Archives contain data only; installation checks
paths, sizes, manifest parameters and every referenced texture's SHA256.
