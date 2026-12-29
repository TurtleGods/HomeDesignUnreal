# Packages the Windows application and writes the release attachment:
#   Saved\Release\Homeform-Windows.zip (+ .sha256)
# The ZIP holds only what an update replaces: the launcher, Engine, and the
# project's Binaries and Content. Projects, installed packs and settings that
# sit beside them in an installation are never part of it.
# Releases are Shipping builds. -Configuration Development keeps the log file
# and the test-only start-up options for checking a build before release.
param(
    [string]$EngineRoot = '',
    [ValidateSet('Development', 'Shipping')][string]$Configuration = 'Shipping',
    [string]$ArchiveDirectory = '',
    [switch]$SkipZip,
    [string]$Node = '',
    [switch]$IterativeCook = $true
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$EngineRoot) {
    $EngineRoot = @('F:\Epic\UE_5.9', (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'), (Join-Path $env:ProgramFiles 'Epic Games\UE_5.9')) |
        Where-Object { [IO.File]::Exists([IO.Path]::Combine($_, 'Engine\Binaries\Win64\UnrealEditor.exe')) } | Select-Object -First 1
    if (!$EngineRoot) { throw 'Unreal Engine 5.9 not found. Pass -EngineRoot with your installation path.' }
}
$project = Join-Path $root 'HomeformB09.uproject'
# The application builds furniture with Scripts\AiLab, which runs in its own copy of Node.js 22 or later.
if (!$Node) { $Node = (Get-Command node.exe -ErrorAction SilentlyContinue).Source }
if (!$Node -or [int]((& $Node -v) -replace '^v(\d+).*', '$1') -lt 22) { throw 'Node.js 22 or later not found. Pass -Node with the path of node.exe.' }
$lab = Join-Path $PSScriptRoot 'AiLab'
if (!(Test-Path -LiteralPath (Join-Path $lab 'node_modules\@img\sharp-win32-x64'))) { throw 'Run npm ci in Scripts\AiLab first.' }
$archive = if ($ArchiveDirectory) { [IO.Path]::GetFullPath((Join-Path $root $ArchiveDirectory)) } else { Join-Path $root 'Saved\Packaged' }
$bundled = Join-Path $root 'Content\Homeform\Packs'
# No pack travels with the application. Each one is a release of its own that
# the user downloads from the update list when they want it, so the application
# does not grow each time a pack does. A folder left by an older version of this
# script would be staged, so it is cleared first.
if (Test-Path -LiteralPath $bundled) { Remove-Item -LiteralPath $bundled -Recurse -Force }
if (Test-Path -LiteralPath (Join-Path $archive 'Windows')) { Remove-Item -LiteralPath (Join-Path $archive 'Windows') -Recurse -Force }
# Without ZenStore, UE 5.9 uses legacy iteration. Keep serialization versions
# in iterative output so changes to C++ types do not reuse unversioned assets.
$cookArgs = @('-cook', '-AdditionalCookerOptions=-NeverCookDir=/Game/Homeform/Models')
if ($IterativeCook) {
    $cookArgs += @('-iterate', '-VersionCookedContent')
}
& (Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat') BuildCookRun "-project=$project" -noP4 -platform=Win64 "-clientconfig=$Configuration" `
    -build @cookArgs -stage -pak -archive "-archivedirectory=$archive" -utf8output -unattended -ubtargs=-NoHotReloadFromIDE
if ($LASTEXITCODE -ne 0) { throw 'Packaging failed. See the UAT log above.' }
$windows = Join-Path $archive 'Windows'
if (!(Test-Path -LiteralPath (Join-Path $windows 'HomeformB09.exe'))) { throw "Packaged application not found in $windows." }

$maker = Join-Path $windows 'HomeformB09\Content\Homeform\Maker'
New-Item -ItemType Directory -Force -Path "$maker\AiLab", "$maker\AssetBuilders" | Out-Null
Copy-Item -LiteralPath $Node -Destination "$maker\node.exe"
Copy-Item -LiteralPath (Join-Path $lab 'NODE-LICENSE') -Destination $maker
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'AssetBuilders\furniture_assets.mjs') -Destination "$maker\AssetBuilders"
foreach ($name in @('make.mjs', 'agent.mjs', 'quality.mjs', 'reviewer.mjs', 'ai.mjs', 'modeler.mjs', 'functions.mjs', 'shapes.mjs', 'library.mjs', 'surfaces.mjs', 'kit.js', 'package.json', 'examples')) {
    Copy-Item -LiteralPath (Join-Path $lab $name) -Destination "$maker\AiLab" -Recurse
}
# Only what runs on Windows: robocopy because the paths are long.
& robocopy (Join-Path $lab 'node_modules') "$maker\AiLab\node_modules" /E /XD sharp-wasm32 '@emnapi' /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw 'Copying the furniture builder failed.' }
$global:LASTEXITCODE = 0
if ($Configuration -eq 'Development') { Copy-Item -LiteralPath (Join-Path $lab 'make-stand-in.mjs') -Destination "$maker\AiLab" }
# It must start from where it was put, without anything from this repository.
Push-Location "$maker\AiLab"
try { & "$maker\node.exe" --input-type=module -e "for(const f of ['make','agent','ai','modeler','functions'])await import('./'+f+'.mjs')" } finally { Pop-Location }
if ($LASTEXITCODE -ne 0) { throw 'The packaged furniture builder does not start.' }
if ($SkipZip) { Write-Output "Packaged: $windows"; return }

$release = Join-Path $root 'Saved\Release'
New-Item -ItemType Directory -Force -Path $release | Out-Null
$zipPath = Join-Path $release 'Homeform-Windows.zip'
Remove-Item -LiteralPath $zipPath -ErrorAction SilentlyContinue
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::Open($zipPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($entry in @('HomeformB09.exe', 'Engine', 'HomeformB09\Binaries', 'HomeformB09\Content', 'HomeformB09\Plugins')) {
        $path = Join-Path $windows $entry
        if (!(Test-Path -LiteralPath $path)) { continue }
        $files = if ((Get-Item -LiteralPath $path).PSIsContainer) { Get-ChildItem -LiteralPath $path -Recurse -File } else { Get-Item -LiteralPath $path }
        foreach ($file in $files) {
            # Debug symbols are not needed to run the application.
            if ($file.Extension -eq '.pdb') { continue }
            $name = $file.FullName.Substring($windows.Length + 1).Replace('\', '/')
            [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $name, [System.IO.Compression.CompressionLevel]::Optimal)
        }
    }
} finally { $zip.Dispose() }
$hash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
[System.IO.File]::WriteAllText("$zipPath.sha256", "$hash  Homeform-Windows.zip`n", (New-Object System.Text.UTF8Encoding($false)))
Write-Output "Packaged: $windows"
Write-Output ("Release attachment: {0} ({1:N0} MB), SHA-256 {2}" -f $zipPath, ((Get-Item -LiteralPath $zipPath).Length / 1MB), $hash)
