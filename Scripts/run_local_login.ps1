param([switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$auth = Join-Path (Split-Path -Parent $root) 'AuthService'
$editor = Join-Path $HOME 'Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'
$url = 'http://127.0.0.1:5187'
$db = Get-Content -LiteralPath (Join-Path $auth '.env') | Where-Object { $_ -match '^AUTH_DB_CONNECTION=' }
if (@($db).Count -ne 1 -or $db -notmatch '^AUTH_DB_CONNECTION="?Host=(localhost|127\.0\.0\.1);') {
    throw 'Expected a local AuthService PostgreSQL connection.'
}
if (Get-NetTCPConnection -LocalPort 5187 -State Listen -ErrorAction SilentlyContinue) { throw 'Port 5187 is in use.' }
& dotnet build (Join-Path $auth 'auth-service.csproj') --no-restore -v:q
if ($LASTEXITCODE) { throw 'Build failed' }
$info = New-Object System.Diagnostics.ProcessStartInfo
$info.FileName = 'dotnet'
$info.WorkingDirectory = $auth
$info.Arguments = "bin\Debug\net9.0\auth-service.dll --urls $url"
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$info.EnvironmentVariables['MIGRATE_ON_STARTUP'] = 'false'
$info.EnvironmentVariables['ConnectionStrings__AuthDb'] = ($db -split '=',2)[1].Trim('"')
$server = [Diagnostics.Process]::Start($info)
try {
    $ready = $false
    for ($i=0; $i -lt 40; $i++) {
        Start-Sleep -Milliseconds 500
        if ($server.HasExited) { throw 'Local AuthService stopped unexpectedly.' }
        try { $cfg = Invoke-RestMethod "$url/api/desktop/homeform/google" -TimeoutSec 2 } catch { continue }
        if ($cfg.clientId -like '*.apps.googleusercontent.com') { $ready = $true; break }
    }
    if (!$ready) { throw 'Homeform OAuth settings unavailable.' }
    Write-Output 'Local AuthService is ready. Desktop OAuth client configured.'
    if (!$CheckOnly) {
        $game = Start-Process -FilePath $editor -ArgumentList @("`"$root\HomeformB09.uproject`"",'-game','-HomeformLocalAuth','-windowed','-nosplash') -PassThru
        $game.WaitForExit()
    }
} finally {
    if (!$server.HasExited) { $server.Kill(); $server.WaitForExit() }
    $server.Dispose()
}
