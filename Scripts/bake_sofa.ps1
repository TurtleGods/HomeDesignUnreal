$ErrorActionPreference='Stop'
$dir=[IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Materials/b03-sofa")
New-Item -ItemType Directory -Force -Path $dir | Out-Null
& "$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319/csc.exe" /nologo /optimize /r:System.Drawing.dll "/out:$dir\Weave.exe" "$PSScriptRoot\SofaWeave.cs"
if($LASTEXITCODE){throw 'Compilation failed'}
& "$dir/Weave.exe" "$dir/pebble"
if($LASTEXITCODE){throw 'Baking failed'}
