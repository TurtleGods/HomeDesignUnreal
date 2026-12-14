# Builds the release attachment for one object pack in SourceAssets\model-packs:
#   Saved\Release\<Id>-<version>.zip (+ .sha256)
# Besides the pack's own catalog.json and GLB models, the ZIP carries the models
# already converted for the packaged application:
#   prepared.pak   the cooked meshes, materials and textures of this pack
#   prepared.json  which prepared mesh belongs to which model
# The packaged application mounts prepared.pak when the pack is installed, so a
# pack published after the application still gets full-quality models without an
# application update. Without those two files the GLB models are read directly.
#
# Publish it as a GitHub release tagged models-<slug>-v<version>, where the pack
# id is homeform-<slug>, with the ZIP and its .sha256 as the only attachments.
param(
    [Parameter(Mandatory)][string]$Pack,
    [string]$EngineRoot = '',
    # Reuse what the last cook left in Saved\Cooked instead of cooking again.
    [switch]$SkipCook
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$EngineRoot) {
    $EngineRoot = @('F:\Epic\UE_5.9', (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'), (Join-Path $env:ProgramFiles 'Epic Games\UE_5.9')) |
        Where-Object { [IO.File]::Exists([IO.Path]::Combine($_, 'Engine\Binaries\Win64\UnrealEditor.exe')) } | Select-Object -First 1
    if (!$EngineRoot) { throw 'Unreal Engine 5.9 not found. Pass -EngineRoot with your installation path.' }
}
$binaries = Join-Path $EngineRoot 'Engine\Binaries\Win64'
$source = Join-Path $root "SourceAssets\model-packs\$Pack"
$manifestPath = Join-Path $source 'catalog.json'
if (!(Test-Path -LiteralPath $manifestPath)) { throw "No catalog.json in $source." }
$utf8 = New-Object System.Text.UTF8Encoding($false)
$manifest = [System.IO.File]::ReadAllText($manifestPath, $utf8) | ConvertFrom-Json
if ($manifest.id -notmatch '^homeform-[a-z0-9-]+$' -or $manifest.version -notmatch '^\d+\.\d+\.\d+$') { throw "Pack id must be homeform-<slug> and its version X.Y.Z (found $($manifest.id) $($manifest.version))." }

# 1. Convert every pack's models (already converted ones are skipped) and refresh the catalogue.
& (Join-Path $binaries 'UnrealEditor-Cmd.exe') (Join-Path $root 'SceneBuilder.uproject') /Engine/Maps/Entry "-ExecutePythonScript=$root\Scripts\import_catalog.py" -unattended -nosplash | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Model conversion failed. See Saved\Logs\SceneBuilder.log.' }
$catalog = [System.IO.File]::ReadAllText((Join-Path $root 'Content\Homeform\Data\catalog.json'), $utf8) | ConvertFrom-Json
$entries = @($catalog.models | Where-Object { $_.pack -eq $manifest.id -and $_.version -eq $manifest.version })
if ($entries.Count -ne $manifest.models.Count) { throw "Converted $($entries.Count) of $($manifest.models.Count) models of $($manifest.id) $($manifest.version)." }

# 2. Cook, as loose files.
$cooked = Join-Path $root 'Saved\Cooked\Windows\HomeformB09\Content'
if (!$SkipCook) {
    & (Join-Path $binaries 'UnrealEditor-Cmd.exe') (Join-Path $root 'HomeformB09.uproject') -run=cook -targetplatform=Windows -unattended -nosplash | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Cooking failed. See Saved\Logs\HomeformB09.log.' }
}

# 3. Pack this pack's cooked folders, at the paths the application loads them from.
$work = Join-Path $root "Saved\PackBuild\$($manifest.id)"
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Force -Path $work | Out-Null
$folders = $entries | ForEach-Object { ($_.mesh -replace '^/Game/', '') -replace '/[^/]+$', '' } | Sort-Object -Unique
$lines = New-Object System.Collections.Generic.List[string]
foreach ($folder in $folders) {
    $directory = Join-Path $cooked ($folder.Replace('/', '\'))
    if (!(Test-Path -LiteralPath $directory)) { throw "Not cooked: $directory. Run without -SkipCook." }
    foreach ($file in Get-ChildItem -LiteralPath $directory -Recurse -File) {
        $relative = $file.FullName.Substring($cooked.Length + 1).Replace('\', '/')
        $lines.Add(('"{0}" "../../../HomeformB09/Content/{1}"' -f $file.FullName, $relative))
    }
}
$response = Join-Path $work 'response.txt'
[System.IO.File]::WriteAllLines($response, $lines, $utf8)
$pak = Join-Path $work 'prepared.pak'
& (Join-Path $binaries 'UnrealPak.exe') $pak "-create=$response" | Out-Null
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $pak)) { throw 'UnrealPak failed.' }
[System.IO.File]::WriteAllText((Join-Path $work 'prepared.json'), (@{ version = 1; models = $entries } | ConvertTo-Json -Depth 20), $utf8)

# 4. The installable ZIP.
$release = Join-Path $root 'Saved\Release'
New-Item -ItemType Directory -Force -Path $release | Out-Null
$zipPath = Join-Path $release ("{0}-{1}.zip" -f $manifest.id, $manifest.version)
Remove-Item -LiteralPath $zipPath -ErrorAction SilentlyContinue
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::Open($zipPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    $add = { param($path, $name) [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $path, $name, [System.IO.Compression.CompressionLevel]::Optimal) }
    & $add $manifestPath 'catalog.json'
    foreach ($model in $manifest.models) { & $add (Join-Path $source $model.file) $model.file.Replace('\', '/') }
    foreach ($note in 'README.md', 'LICENSE.txt', 'RELEASE-NOTES.md') { if (Test-Path -LiteralPath (Join-Path $source $note)) { & $add (Join-Path $source $note) $note } }
    & $add $pak 'prepared.pak'
    & $add (Join-Path $work 'prepared.json') 'prepared.json'
} finally { $zip.Dispose() }
$name = Split-Path -Leaf $zipPath
$hash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
[System.IO.File]::WriteAllText("$zipPath.sha256", "$hash  $name`n", $utf8)
$slug = $manifest.id -replace '^homeform-', ''
Write-Output ("Pack attachment: {0} ({1:N1} MB), {2} models, SHA-256 {3}" -f $zipPath, ((Get-Item -LiteralPath $zipPath).Length / 1MB), $entries.Count, $hash)
Write-Output "Release tag: models-$slug-v$($manifest.version)"
