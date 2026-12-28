function Get-PackPackages($Root, $Manifest, $Entries) {
    if (!$Entries.Count -or $Entries.Count -ne $Manifest.models.Count) { throw 'Empty or incomplete model selection.' }
    $expected = @($Manifest.models | ForEach-Object { $Manifest.id + "/" + $_.id })
    $packages = foreach ($entry in $Entries) {
        $folder = $entry.id -creplace '[^A-Za-z0-9_]', '_'
        if ($entry.pack -ne $Manifest.id -or $entry.version -ne $Manifest.version -or
            $entry.id -notin $expected -or $entry.mesh -notmatch "^/Game/Homeform/Models/$folder/(r_[a-z0-9_]+/)*SM_\w+\.SM_\w+$") {
            throw "Invalid prepared model: $($entry.id)"
        }
        $path = $entry.mesh.Split('.')[0]
        $directory = Join-Path $Root ('Content/' + $path.Substring(6))
        if (!(Test-Path -LiteralPath "$directory.uasset")) { throw "Missing mesh: $path" }
        $path
        # The importer writes M_* and T_* beside the selected mesh. Nested
        # revision directories and old, unlisted model folders are not roots.
        foreach ($file in Get-ChildItem -LiteralPath (Split-Path -Parent $directory) -File -Filter '*.uasset') {
            if ($file.BaseName -match '^[MT]_') { $path.Substring(0, $path.LastIndexOf('/')+1) + $file.BaseName }
        }
    }
    if (@($Entries.id | Sort-Object -Unique).Count -ne $Entries.Count) { throw 'Duplicate model IDs.' }
    $packages | Sort-Object -Unique
}
