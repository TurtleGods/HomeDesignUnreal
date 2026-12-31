$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$envDir = Join-Path $root 'Saved/RoomTools'
$python = Join-Path $envDir 'Scripts/python.exe'
if (!(Test-Path $python)) {
    uv venv --python 3.11 $envDir
    if ($LASTEXITCODE) { throw "Python environment setup failed." }
}
uv pip install --python $python -r "$PSScriptRoot/requirements.txt"
if ($LASTEXITCODE) { throw "Python dependency installation failed." }
$dir = Join-Path $envDir 'clip-b32'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$revision = '6b7c523703ae26e39be4b03774966f8571c7f523'
$files = @{
    'onnx/text_model_quantized.onnx' = '73baab855d406190da9faa498cfedf65f15cf309f4cc7385b7b032e6d08e5c3a'
    'onnx/vision_model_quantized.onnx' = '583fd1110a514667812fee7d684952aaf82a99b959760c8d7dca7e0ab9839299'
    'tokenizer.json' = 'F7F3B7AF117D467B58374797691A6438D3E6B9E9CEF800DFD5DCED7F697A90CD'
}
foreach ($file in $files.Keys) {
    $dest = Join-Path $dir ([IO.Path]::GetFileName($file))
    if ((Test-Path $dest) -and (Get-FileHash $dest).Hash -eq $files[$file]) { continue }
    curl.exe -fsSL --retry 2 --max-time 480 "https://huggingface.co/Xenova/clip-vit-base-patch32/resolve/$revision/$file" -o "$dest.part"
    if ($LASTEXITCODE -or (Get-FileHash "$dest.part").Hash -ne $files[$file]) { throw "Download or checksum failed for $file" }
    Move-Item -LiteralPath "$dest.part" -Destination $dest -Force
}
