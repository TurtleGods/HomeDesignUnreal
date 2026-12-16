param([switch]$Living,[switch]$Window,[switch]$Lighting,[switch]$Dining)
if (([int]$Living.IsPresent + [int]$Window.IsPresent + [int]$Lighting.IsPresent + [int]$Dining.IsPresent) -gt 1) { throw "Choose one collection" }
$ErrorActionPreference='Stop'
$Atlas="$PSScriptRoot/../SourceAssets/b03-tv"
$dest=[IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Release")
$cache=[IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Materials/b03-tv")
$packId='homeform-b03-tv-surfaces'
$label='客廳電視區'
$fileLabel='Surfaces'
if ($Living) {
    $cache=[IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Materials/b03-living")
    $packId='homeform-b03-living-surfaces'
    $label='沙發休憩區'
    $fileLabel='Living-Surfaces'
}
if ($Window) {
    $cache=[IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Materials/b03-window")
    $packId='homeform-b03-window-surfaces'
    $label='窗側裝潢'
    $fileLabel='Window-Surfaces'
}
if ($Lighting) {
    $cache=[IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Materials/b03-lighting")
    $packId='homeform-b03-lighting-surfaces'
    $label='照明與擺飾'
    $fileLabel='Lighting-Surfaces'
}
if ($Dining) {
    $cache=[IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Materials/b03-dining")
    $packId='homeform-b03-dining-surfaces'
    $label='餐廚中島區'
    $fileLabel='Dining-Surfaces'
}
New-Item -ItemType Directory -Force -Path $cache,$dest | Out-Null
$ids=@('cement','oak','lacquer','screen','graphite','back')
$names=@('暖灰白微水泥','淺橡木','暖白烤漆','黑色螢幕','石墨黑邊框','霧黑背蓋')
$options=@()
if ($Living) {
    $ids=@('walnut','linen','check','rug','black')
    $names=@('暖棕木紋','淺灰編織布','米白菱格布','灰白幾何地毯','霧黑烤漆')
    $options=@('living')
}
if ($Window) {
    $ids=@('taupe','rail','abswhite','vent','paint')
    $names=@('灰褐調光簾織布','深古銅霧面鋁軌','柔白冷氣外殼','炭灰出風口','暖白窗簾盒塗裝')
    $options=@('window')
}
if ($Lighting) {
    $ids=@('chalk','opal','champagne','porcelain','basalt','sage','earth')
    $names=@('暖白燈槽塗裝','乳白擴散罩','香檳金拉絲','米白斑點陶瓷','炭灰石托盤','鼠尾草綠葉片','深棕培養土')
    $options=@('lighting')
}
if ($Dining) {
    $ids=@('whitewash','oak','stone','terrazzo','marble','black','leather')
    $names=@('洗白木紋','淺橡木','淺灰石紋面板','米灰水磨石','白色大理石紋','霧黑烤漆','米白皮革')
    $options=@('dining')
}
& "$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319/csc.exe" /nologo /optimize /r:System.Drawing.dll "/out:$cache\Bake.exe" "$PSScriptRoot\B03Maps.cs"
if ($LASTEXITCODE) { throw 'Compiler failed' }
& "$cache\Bake.exe" $Atlas $cache @options
if ($LASTEXITCODE) { throw 'Map baking failed' }
$materials = for ($k=0; $k -lt $ids.Count; $k++) {
    $item = [ordered]@{Id=$ids[$k]; Name="B03 · $($names[$k])"; DefaultSize=1.8;NormalDepth=.8;RoughnessScale=1;MirrorRepeat=$true;SampleRegion=@(0,0,1,1);Sha256=@{}}
    if ($Living) { $item.DefaultSize=@(.9,.42,.45,1,.5)[$k]; $item.MirrorRepeat=$false }
    if ($Window) { $item.DefaultSize=@(.4,.6,.5,.5,1)[$k]; $item.NormalDepth=@(.45,.12,.08,.08,.18)[$k] }
    if ($Lighting) { $item.DefaultSize=@(.8,.2,.25,.16,.3,.12,.1)[$k]; $item.NormalDepth=@(.14,.06,.16,.23,.42,.18,.8)[$k] }
    if ($Dining) { $item.DefaultSize=@(1.8,1.8,1.2,.6,1.6,.5,.4)[$k]; $item.NormalDepth=@(.5,.8,.15,.1,.05,.1,.25)[$k] }
    foreach ($kind in 'Color','Normal','Roughness') {
        $file = "$($ids[$k])_$kind.png"
        $item[$kind]=$file
        $item.Sha256[$file]=(Get-FileHash "$cache/$file" -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    $item
}
$manifest=[ordered]@{Format='homeform-material-pack-v1';Id=$packId;Version='1.0.0';Name="B03 · ${label}材質";Materials=$materials}
[IO.File]::WriteAllText("$cache/catalog.json",($manifest | ConvertTo-Json -Depth 6))
$zip="$dest/Homeform-B03-$fileLabel-1.0.0.zip"
Add-Type -AssemblyName System.IO.Compression.FileSystem
$stream=[IO.File]::Create($zip)
try {
    $writer=[IO.Compression.ZipArchive]::new($stream,[IO.Compression.ZipArchiveMode]::Create)
    foreach ($file in @('catalog.json') + @($materials | ForEach-Object { $_.Sha256.Keys } | Sort-Object)) {
        $entry=$writer.CreateEntry($file,[IO.Compression.CompressionLevel]::NoCompression)
        $entry.LastWriteTime=[DateTimeOffset]::new(2026,1,1,0,0,0,[TimeSpan]::Zero)
        $out=$entry.Open()
        try { $bytes=[IO.File]::ReadAllBytes("$cache/$file"); $out.Write($bytes,0,$bytes.Length) } finally { $out.Dispose() }
    }
} finally { if ($writer) { $writer.Dispose() }; $stream.Dispose() }
(Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + [IO.Path]::GetFileName($zip) | Set-Content "$zip.sha256" -Encoding ascii
Get-Item $zip | Select-Object Name,Length
