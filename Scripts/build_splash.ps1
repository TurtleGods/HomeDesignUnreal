# Render the project's vector mark into the native Unreal startup bitmap.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore, WindowsBase
$root = Split-Path -Parent $PSScriptRoot
[xml]$logo = Get-Content -Raw -LiteralPath (Join-Path $root 'pigeon-pack.svg')
$width = 737
$height = 381
$visual = [Windows.Media.DrawingVisual]::new()
$ctx = $visual.RenderOpen()
function Write-SplashLine($text, $y, $size, $color, $family = 'Segoe UI') {
    $line = [Windows.Media.FormattedText]::new($text, [Globalization.CultureInfo]::InvariantCulture,
        [Windows.FlowDirection]::LeftToRight, [Windows.Media.Typeface]::new($family),
        [double]$size, [Windows.Media.Brush]$color, 1.0)
    $ctx.DrawText($line, [Windows.Point]::new(($width - $line.Width)/2, $y - $line.Height/2))
}
$ctx.DrawRectangle([Windows.Media.Brush]'#10171f', $null, [Windows.Rect]::new(0,0,$width,$height))
$view = $logo.svg.viewBox -split '\s+'
$scale = [Math]::Min(110.0 / $view[2], 78.0 / $view[3])
$ctx.PushTransform([Windows.Media.TranslateTransform]::new(($width - $scale*$view[2])/2, 62 - $scale*$view[3]/2))
$ctx.PushTransform([Windows.Media.ScaleTransform]::new($scale,$scale))
foreach ($path in $logo.svg.path) {
    $shape = [Windows.Media.Geometry]::Parse('F1 ' + $path.d)
    $ctx.DrawGeometry([Windows.Media.Brushes]::White,$null,$shape)
}
$ctx.Pop()
$ctx.Pop()
Write-SplashLine 'PIGEON PACKET' 125 25 '#ffffff' 'Segoe UI Semibold'
Write-SplashLine '鴿 子 封 包' 163 16 '#eff5fa' 'Microsoft JhengHei'
Write-SplashLine 'Interior Studio' 217 20 '#ffffff' 'Segoe UI Semibold'
Write-SplashLine 'Professional 3D Interior Design Software' 249 15 '#98b4cb'
Write-SplashLine 'Initializing rendering engine...' 302 13 '#98b4cb'
Write-SplashLine '© 2026 Pigeon Packet. All rights reserved.' 354 12 '#63839f'
$ctx.Close()
$bitmap = [Windows.Media.Imaging.RenderTargetBitmap]::new($width,$height,96,96,[Windows.Media.PixelFormats]::Pbgra32)
$bitmap.Render($visual)
$rgb = [Windows.Media.Imaging.FormatConvertedBitmap]::new($bitmap,[Windows.Media.PixelFormats]::Bgr24,$null,0)
$folder = Join-Path $root 'Content/Splash'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$encoder = [Windows.Media.Imaging.BmpBitmapEncoder]::new()
$encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($rgb))
$file = [IO.File]::Create((Join-Path $folder 'Splash.bmp'))
try { $encoder.Save($file) } finally { $file.Dispose() }
