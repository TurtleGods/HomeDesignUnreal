param(
    [string]$EngineRoot = '',
    [switch]$BuildScene,
    [switch]$Package,
    [switch]$EditorOnly
)
$ErrorActionPreference = 'Stop'
if (!$EngineRoot) {
    # Look in the usual install locations before asking for -EngineRoot.
    $EngineRoot = @('F:\Epic\UE_5.9', (Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'), (Join-Path $env:ProgramFiles 'Epic Games\UE_5.9')) |
        Where-Object { [IO.File]::Exists([IO.Path]::Combine($_, 'Engine\Binaries\Win64\UnrealEditor.exe')) } | Select-Object -First 1
    if (!$EngineRoot) { throw 'Unreal Engine 5.9 not found. Pass -EngineRoot with your installation path.' }
}
$projectFile = Join-Path $PSScriptRoot 'HomeformB09.uproject'
$editorExe = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
$commandExe = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$buildBat = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
if (!(Test-Path -LiteralPath $editorExe)) { throw "Unreal Engine not found: $EngineRoot. Pass -EngineRoot with your installation path." }
$buildArguments = @('HomeformB09Editor', 'Win64', 'Development', "-Project=$projectFile", '-WaitMutex')
$verifiedIsolation = $false
try {
    $openEditors = @(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe' OR Name='UnrealEditor-Cmd.exe'" -ErrorAction Stop)
    $verifiedIsolation = !($openEditors | Where-Object { [string]::IsNullOrEmpty($_.CommandLine) })
} catch { }
if ($verifiedIsolation) {
    if ($openEditors | Where-Object { $_.CommandLine.IndexOf($PSScriptRoot, [StringComparison]::OrdinalIgnoreCase) -ge 0 }) {
        throw 'This project is already open in Unreal. Save and close its editor before rebuilding.'
    }
    # Live Coding uses an engine-wide mutex, including unrelated projects.
    # Only bypass that IDE integration after verifying this checkout is closed.
    $buildArguments += '-NoHotReloadFromIDE'
}
& $buildBat @buildArguments
if ($LASTEXITCODE -ne 0) { throw 'C++ build failed. Install Visual Studio 2022 Game development with C++ and Windows SDK.' }
$mapFile = Join-Path $PSScriptRoot 'Content\B09\Maps\B09F14.umap'
if ($BuildScene -or !(Test-Path -LiteralPath $mapFile)) {
    & $commandExe $projectFile "-ExecutePythonScript=$PSScriptRoot\Scripts\build_scene.py" -unattended -nosplash -stdout -FullStdOutLogOutput
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $mapFile)) { throw 'Scene generation failed. See Saved\Logs\HomeformB09.log.' }
}
if ($Package) {
    $packageArguments = @('BuildCookRun', "-project=$projectFile", '-noP4', '-platform=Win64', '-clientconfig=Development', '-build', '-cook', '-stage', '-pak', '-archive', "-archivedirectory=$PSScriptRoot\Saved\Packaged")
    if ($verifiedIsolation) { $packageArguments += '-ubtargs=-NoHotReloadFromIDE' }
    & (Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat') @packageArguments
    if ($LASTEXITCODE -ne 0) { throw 'Packaging failed.' }
} else {
    $launchArgs = @(('"' + $projectFile + '"'), '/Game/B09/Maps/B09F14')
    if (!$EditorOnly) { $launchArgs += @('-game', '-windowed', '-ResX=1440', '-ResY=900') }
    # This is the interactive game/editor window the player needs to control.
    Start-Process -FilePath $editorExe -ArgumentList $launchArgs -WindowStyle Normal
}
