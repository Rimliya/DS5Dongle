# SPDX-License-Identifier: MIT
# Rebuild the original application mark as a multi-resolution PNG icon.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$sizes=16,20,24,32,40,48,64,96,128,256
$images=New-Object 'System.Collections.Generic.List[byte[]]'
foreach ($size in $sizes) {
    $bmp=[Drawing.Bitmap]::new($size,$size)
    $g=[Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode='AntiAlias'
    $g.ScaleTransform(($size / 64.0),($size / 64.0))
    $path=[Drawing.Drawing2D.GraphicsPath]::new()
    $path.AddArc(1,1,28,28,180,90)
    $path.AddArc(35,1,28,28,270,90)
    $path.AddArc(35,35,28,28,0,90)
    $path.AddArc(1,35,28,28,90,90)
    $path.CloseFigure()
    $bg=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(18,24,37))
    $a=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(98,212,255))
    $g.FillPath($bg,$path)
    function Draw-DonglePolygon ($brush,[int[]]$coords) {
        $points = for ($i=0; $i -lt $coords.Count; $i+=2) {
            [Drawing.Point]::new($coords[$i],$coords[$i+1])
        }
        $g.FillPolygon($brush,[Drawing.Point[]]$points)
    }
    Draw-DonglePolygon $a @(20,14,38,14,32,23,14,23)
    Draw-DonglePolygon $a @(13,28,31,28,25,37,7,37)
    Draw-DonglePolygon $a @(19,42,37,42,31,51,13,51)
    Draw-DonglePolygon ([Drawing.Brushes]::White) @(42,14,56,32,42,51,33,51,47,32,33,14)
    $mem=[IO.MemoryStream]::new()
    $bmp.Save($mem,[Drawing.Imaging.ImageFormat]::Png)
    $images.Add($mem.ToArray())
    $mem.Dispose()
    $path.Dispose()
    $a.Dispose()
    $bg.Dispose()
    $g.Dispose()
    $bmp.Dispose()
}
$writer=[IO.BinaryWriter]::new([IO.File]::Create((Join-Path $PSScriptRoot 'DS5Dongle.ico')))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $offset=6+16*$sizes.Count
    for ($i=0;$i -lt $sizes.Count;$i++) {
        $writer.Write([byte]($sizes[$i]%256))
        $writer.Write([byte]($sizes[$i]%256))
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]$images[$i].Length)
        $writer.Write([uint32]$offset)
        $offset+=$images[$i].Length
    }
    foreach ($data in $images) { $writer.Write($data) }
} finally { $writer.Dispose() }
