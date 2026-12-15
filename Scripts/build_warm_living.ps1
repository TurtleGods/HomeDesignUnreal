param([string]$Atlas = "$PSScriptRoot/../SourceAssets/warm-living/atlas.png")
$ErrorActionPreference = 'Stop'
$dest = [IO.Path]::GetFullPath("$PSScriptRoot/../Saved/Materials")
$cache = Join-Path $dest warm-living
New-Item -ItemType Directory -Force -Path $cache | Out-Null
@'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;

class WarmLiving {
    const int N=512, Overlap=88;
    static int Byte(double v) { return (int)Math.Max(0,Math.Min(255,Math.Round(v))); }
    static double Weight(int x) {
        if (x>=Overlap) return 1;
        double t=x/(Overlap-1.0);
        return t*t*(3-2*t);
    }
    static double Mix(double a,double b,double w) { return a*w+b*(1-w); }
    static void Main(string[] args) {
        using(var atlas=new Bitmap(args[0])) {
            if(atlas.Width!=1254 || atlas.Height!=1254) throw new InvalidDataException("Expected 1254 square source");
            for(int k=0;k<4;k++) Bake(atlas,k,Path.Combine(args[1],args[2+k]));
        }
    }
    static void Bake(Bitmap atlas,int k,string prefix) {
        int left=13+k%2*627, top=13+k/2*627;
        double[,] h=new double[N,N];
        double strength=new double[]{1.5,.85,1.1,1.3}[k];
        double rough=new double[]{.87,.82,.49,.91}[k];
        double contrast=new double[]{.72,.67,.95,.83}[k];
        double[,] mid={{73,69,67},{179,79,34},{206,152,97},{219,200,176}};
        using(var color=new Bitmap(N,N))
        using(var normal=new Bitmap(N,N))
        using(var gloss=new Bitmap(N,N)) {
            // Overlap opposing borders. Wrapped derivatives use the final blended height.
            for(int x=0;x<N;x++) for(int y=0;y<N;y++) {
                int u=left+x,v=top+y, a=x<Overlap?u+N:u,b=y<Overlap?v+N:v;
                Color p=atlas.GetPixel(u,v),q=atlas.GetPixel(a,v),r=atlas.GetPixel(u,b),s=atlas.GetPixel(a,b);
                int[] rgb=new int[3];
                for(int c=0;c<3;c++) {
                    int shift=16-8*c;
                    double z=Mix(Mix(p.ToArgb()>>shift&255,q.ToArgb()>>shift&255,Weight(x)),
                                 Mix(r.ToArgb()>>shift&255,s.ToArgb()>>shift&255,Weight(x)),Weight(y));
                    rgb[c]=Byte(mid[k,c]+contrast*(z-mid[k,c]));
                    h[x,y]+=(z-mid[k,c])/765.0;
                }
                color.SetPixel(x,y,Color.FromArgb(rgb[0],rgb[1],rgb[2]));
                int value=Byte(255*(rough-.31*h[x,y]));
                gloss.SetPixel(x,y,Color.FromArgb(value,value,value));
            }
            for(int x=0;x<N;x++) for(int y=0;y<N;y++) {
                double dx=strength*(h[(x+N-1)%N,y]-h[(x+1)%N,y]);
                double dy=strength*(h[x,(y+1)%N]-h[x,(y+N-1)%N]);
                double f=127.5/Math.Sqrt(1+dx*dx+dy*dy);
                normal.SetPixel(x,y,Color.FromArgb(Byte(127.5+dx*f),Byte(127.5+dy*f),Byte(127.5+f)));
            }
            color.Save(prefix+"_Color.png",ImageFormat.Png);
            normal.Save(prefix+"_Normal.png",ImageFormat.Png);
            gloss.Save(prefix+"_Roughness.png",ImageFormat.Png);
        }
    }
}
'@ | Set-Content "$cache\Bake.cs" -Encoding UTF8
$ids = @('charcoal_weave','caramel_velvet','natural_oak','cream_plaster')
$names = @('深灰編織布','焦糖橘絨布','天然橡木','暖米色礦物塗料')
& "$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319/csc.exe" /nologo /optimize /r:System.Drawing.dll "/out:$cache\Bake.exe" "$cache\Bake.cs"
if ($LASTEXITCODE) { throw 'Compiler failed' }
& "$cache\Bake.exe" $Atlas $cache @ids
if ($LASTEXITCODE) { throw 'Map baking failed' }
$materials = for ($k=0; $k -lt 4; $k++) {
    $item = [ordered]@{Id=$ids[$k]; Name="暖居 · $($names[$k])"; DefaultSize=@(.17,.22,.65,1.1)[$k];NormalDepth=.8;RoughnessScale=1;MirrorRepeat=$false;SampleRegion=@(0,0,1,1);Sha256=@{}}
    foreach ($kind in 'Color','Normal','Roughness') {
        $file = "$($ids[$k])_$kind.png"
        $item[$kind]=$file
        $item.Sha256[$file]=(Get-FileHash "$cache/$file" -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    $item
}
$manifest=[ordered]@{Format='homeform-material-pack-v1';Id='homeform-warm-living';Version='1.0.0';Name='Homeform · 暖居 Warm Living';Materials=$materials}
[IO.File]::WriteAllText("$cache/catalog.json",($manifest | ConvertTo-Json -Depth 6))
$zip="$dest/Homeform-warm-living-1.0.0.zip"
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
