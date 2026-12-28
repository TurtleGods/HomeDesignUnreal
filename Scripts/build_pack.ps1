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
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9-]+$')][string]$Pack,
    [string]$EngineRoot = '',
    # Reuse this pack's verified previous cook instead of cooking again.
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

. (Join-Path $PSScriptRoot 'pack_packages.ps1')

# 1. Convert only this pack. Keep its temporary catalogue outside Content.
$work = Join-Path $root "Saved\PackBuild\$Pack"
New-Item -ItemType Directory -Force -Path $work | Out-Null
$prepared = Join-Path $work 'prepared.json'
Remove-Item -LiteralPath $prepared -ErrorAction SilentlyContinue
$previous = $env:HF_BUILD_PACK
try {
    $env:HF_BUILD_PACK = $Pack
    & (Join-Path $binaries 'UnrealEditor-Cmd.exe') (Join-Path $root 'SceneBuilder.uproject') /Engine/Maps/Entry "-ExecutePythonScript=$root\Scripts\import_catalog.py" -unattended -nosplash | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Model conversion failed. See Saved\Logs\SceneBuilder.log.' }
} finally {
    $env:HF_BUILD_PACK = $previous
}
$entries = @(([IO.File]::ReadAllText($prepared, $utf8) | ConvertFrom-Json).models)
$packages = @(Get-PackPackages $root $manifest $entries)
$list = Join-Path $work 'packages.txt'
[IO.File]::WriteAllLines($list, [string[]]$packages, $utf8)

# 2. UE 5.9 takes long package names. Enumerate the local materials and textures
# explicitly so neither project startup requests nor reference traversal widen the cook.
$output = Join-Path $work 'Cooked\Windows'
$cooked = Join-Path $output 'HomeformB09\Content'
$stamp = Join-Path $work 'cook-inputs.txt'
$inputs = @($manifestPath, $prepared, $list, (Join-Path $EngineRoot 'Engine\Build\Build.version'))
$inputs += Get-ChildItem -LiteralPath (Join-Path $root 'Config') -Filter '*.ini' -File | Sort-Object Name | ForEach-Object FullName
$inputs += foreach ($package in $packages) { Join-Path $root ("Content/" + $package.Substring(6) + '.uasset') }
$fingerprint = ((Get-FileHash -LiteralPath $inputs -Algorithm SHA256).Hash -join "`n")
if ($SkipCook) {
    if (!(Test-Path -LiteralPath $stamp) -or [IO.File]::ReadAllText($stamp) -ne $fingerprint) {
        throw "No matching cook for $Pack. Run without -SkipCook."
    }
} else {
    Remove-Item -LiteralPath $stamp -ErrorAction SilentlyContinue
    & (Join-Path $binaries 'UnrealEditor-Cmd.exe') (Join-Path $root 'HomeformB09.uproject') -run=cook -targetplatform=Windows -CookSkipRequests -DisableUnsolicitedPackages "-PackageListFile=$list" "-OutputDir=$output" -unattended -nosplash | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Cooking failed. See Saved\Logs\HomeformB09.log.' }
}

# 3. Include only listed packages and their sidecars, at the original mount paths.
$lines = New-Object System.Collections.Generic.List[string]
foreach ($package in $packages) {
    $stem = $package.Substring(6)
    if (!(Test-Path -LiteralPath (Join-Path $cooked "$stem.uasset"))) { throw "Not cooked: $package. Run without -SkipCook." }
    $directory = Join-Path $cooked (Split-Path -Parent $stem)
    foreach ($file in Get-ChildItem -LiteralPath $directory -Filter "$(Split-Path -Leaf $stem).*" -File) {
        $relative = $file.FullName.Substring($cooked.Length + 1).Replace('\', '/')
        $lines.Add(('"{0}" "../../../HomeformB09/Content/{1}"' -f $file.FullName, $relative))
    }
}
[IO.File]::WriteAllText($stamp, $fingerprint, $utf8)
$response = Join-Path $work 'response.txt'
[System.IO.File]::WriteAllLines($response, $lines, $utf8)
$pak = Join-Path $work 'prepared.pak'
& (Join-Path $binaries 'UnrealPak.exe') $pak "-create=$response" | Out-Null
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $pak)) { throw 'UnrealPak failed.' }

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
