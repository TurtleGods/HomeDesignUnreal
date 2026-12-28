# Offline scope check. Reads existing prepared paths without starting Unreal.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'pack_packages.ps1')
$catalog = Get-Content (Join-Path $root 'Content/Homeform/Data/catalog.json') -Encoding UTF8 -Raw | ConvertFrom-Json
$seen = @{}
foreach ($dir in Get-ChildItem (Join-Path $root 'SourceAssets/model-packs') -Directory) {
    $manifest = Get-Content (Join-Path $dir.FullName 'catalog.json') -Encoding UTF8 -Raw | ConvertFrom-Json
    $entries = @($catalog.models | Where-Object pack -eq $manifest.id)
    $packages = @(Get-PackPackages $root $manifest $entries)
    foreach ($package in $packages) {
        if ($seen.ContainsKey($package)) { throw "Shared package $package in $($dir.Name) and $($seen[$package])" }
        $seen[$package] = $dir.Name
    }
    if (@($packages -match '/SM_').Count -ne $entries.Count) { throw "Wrong mesh count for $($dir.Name)" }
    Write-Output "$($dir.Name): $($entries.Count) meshes, $($packages.Count) assets"
}
$ini = Get-Content (Join-Path $root 'Config/DefaultGame.ini')
if ($ini -match 'DirectoriesToAlwaysCook=.*"/Game(/Homeform(/Models(/.*)?)?)?/?"') {
    throw 'Application cook includes pack models.'
}

# Scan serialized package paths in the application's explicit cook roots.
# This catches direct imports even when the model directory itself is excluded.
foreach ($line in $ini) {
    if ($line -notmatch '^\+DirectoriesToAlwaysCook=\(Path="/Game/([^"]+)"\)') { continue }
    $directory = Join-Path $root "Content/$($Matches[1])"
    foreach ($asset in Get-ChildItem -LiteralPath $directory -Recurse -File) {
        if ($asset.Extension -notin '.umap', '.uasset') { continue }
        $names = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($asset.FullName))
        if ($names.Contains('/Game/Homeform/Models/')) { throw "Application asset references pack models: $($asset.FullName)" }
    }
}
Write-Output 'No direct model pack paths found in application cook roots.'
