# Starter furniture model pack

This pack starts with a manually constructed **visual approximation** of the
[MICKE white desk, product 803.542.76](https://www.ikea.com.tw/zh/products/home-workspace/home-desks/micke-art-80354276).
The published product dimensions are 105 × 50 × 75 cm. Geometry such as panel
thicknesses, internal construction, and the cable opening is inferred. The
model is for room layout and visualization, not manufacturing or assembly.

Download **Homeform-Starter-Model-Pack.zip** from the
[GitHub Release](https://github.com/TurtleGods/IkeaDesign/releases/tag/models-starter-v1.0.0).
In Homeform Studio choose **匯入 → 安裝物件套件 ZIP…**, select the ZIP without
extracting it, and confirm its name, version and model count. Then choose a model
under **物件 → 已安裝套件** to place it at its declared dimensions. The ZIP works
on Windows, Apple Silicon Macs and Intel Macs. Older Homeform versions can still
extract the archive and import an individual GLB from `models/`.

Packs install under `user://model-packs/<id>/<version>/`. Reinstalling the same
ZIP is harmless; changing a package requires a new version. Installed versions
coexist. Saved room files copy their model assets alongside the project so they
remain portable. This first installer supports offline ZIP selection; it does
not download packs automatically or execute package scripts.

The `catalog.json` format is `homeform-model-pack-v1` with a stable package ID,
version, name and model list. Each model has a stable ID, name, relative GLB path,
`dimensions_m` in **width, height, depth** order, and an optional SHA-256 checksum.
GLBs must embed their textures and buffers. The installer accepts at most 512 MiB
of compressed or expanded data and 5,000 ZIP entries, validates paths and model
hashes, and only publishes the installed directory after validation completes.

To rebuild all models in this pack after editing a definition in `source/`:

```powershell
python tools/build_model_pack.py
```

After checking and committing a new version, push a tag matching its catalog
version, such as `models-starter-v1.0.0`. The `Publish starter model pack` workflow
builds the ZIP from source, verifies the model/catalog against Git, and publishes
the ZIP with a `.sha256` checksum as GitHub Release assets. Generated ZIPs and
checksums are not tracked in Git. Package releases do not replace the application's latest release.

This pack contains independently authored geometry and materials. It contains
no IKEA image, logo, or original 3D asset, and is not affiliated with IKEA.
The product name and number identify the reference item. Rights and licensing
for redistribution of this model pack have not yet been selected.
