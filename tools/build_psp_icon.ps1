# Rebuild the original 144x80 XMB tile using Windows GDI+.
Add-Type -AssemblyName System.Drawing
$bmp = New-Object Drawing.Bitmap 144,80
$g = [Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.Clear([Drawing.Color]::Transparent)
function New-TileBrush($Color) {
    return [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml($Color))
}
function Draw-RoundedTile($Brush,[int]$X,[int]$Y,[int]$Width,[int]$Height,[int]$D) {
    $shape = [Drawing.Drawing2D.GraphicsPath]::new()
    $shape.AddArc($X,$Y,$D,$D,180,90)
    $shape.AddArc(($X+$Width-$D),$Y,$D,$D,270,90)
    $shape.AddArc(($X+$Width-$D),($Y+$Height-$D),$D,$D,0,90)
    $shape.AddArc($X,($Y+$Height-$D),$D,$D,90,90)
    $shape.CloseFigure()
    $g.FillPath($Brush,$shape)
    $shape.Dispose()
}
$bg = [Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Rectangle]::new(0,0,144,80),[Drawing.Color]::FromArgb(50,56,74),[Drawing.Color]::FromArgb(12,15,25),45)
$ink = New-TileBrush '#1A1D29'
$gold = New-TileBrush '#FFB847'
$cream = New-TileBrush '#FFF3D6'
$white = New-TileBrush '#FFFDF5'
Draw-RoundedTile $bg 1 1 142 78 22
Draw-RoundedTile $cream 42 21 15 38 5
Draw-RoundedTile $white 60 14 15 45 5
$g.FillRectangle($ink,46,26,7,2)
$g.FillRectangle($ink,46,30,7,2)
$g.FillEllipse($ink,64,47,7,7)
$g.FillRectangle($ink,64,19,7,3)
$state = $g.Save()
$g.TranslateTransform(85,41)
$g.RotateTransform(-18)
Draw-RoundedTile $gold -5 -20 16 39 5
$g.FillRectangle($ink,-1,-15,8,2)
$g.FillRectangle($ink,-1,10,8,3)
$g.Restore($state)
Draw-RoundedTile $cream 38 62 68 4 4
$bmp.Save([IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\plugin\icon.png')), [Drawing.Imaging.ImageFormat]::Png)
foreach ($item in @($bg,$ink,$gold,$white,$cream,$g,$bmp)) { $item.Dispose() }
