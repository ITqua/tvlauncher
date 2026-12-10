# Generates res\icon{16,32,48,256}.ico (one PNG image each) for the exe.
# Look: indigo rounded square (launcher palette), white TV outline with stand, red play triangle (accent #E11D48).
# Run: powershell -NoProfile -ExecutionPolicy Bypass -File tools\make_icon.ps1
Add-Type -AssemblyName System.Drawing
$res = Join-Path $PSScriptRoot '..\res'
New-Item -ItemType Directory -Force $res | Out-Null

function RoundRect([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $p = New-Object Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); $p
}

foreach ($s in 16, 32, 48, 256) {
    $bmp = New-Object Drawing.Bitmap $s, $s, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'
    $k = $s / 256.0
    # background
    $bg = RoundRect 0 0 $s $s (56 * $k)
    $grad = New-Object Drawing.Drawing2D.LinearGradientBrush (New-Object Drawing.PointF 0, 0), (New-Object Drawing.PointF 0, $s), `
        ([Drawing.Color]::FromArgb(255, 0x3B, 0x33, 0x8C)), ([Drawing.Color]::FromArgb(255, 0x12, 0x10, 0x2E))
    $g.FillPath($grad, $bg)
    # TV screen outline (thicker at small sizes so it survives)
    $sw = [Math]::Max(1.5, 14 * $k); if ($s -le 16) { $sw = 1.6 }
    $tv = RoundRect (40 * $k) (58 * $k) (176 * $k) (118 * $k) (18 * $k)
    $pen = New-Object Drawing.Pen ([Drawing.Color]::White), $sw
    $pen.LineJoin = 'Round'
    $g.DrawPath($pen, $tv)
    # stand
    $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
    $g.DrawLine($pen, (96 * $k), (206 * $k), (160 * $k), (206 * $k))
    # play triangle
    $tri = [Drawing.PointF[]]@(
        (New-Object Drawing.PointF (108 * $k), (88 * $k)),
        (New-Object Drawing.PointF (108 * $k), (146 * $k)),
        (New-Object Drawing.PointF (156 * $k), (117 * $k)))
    $g.FillPolygon((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 0xE1, 0x1D, 0x48))), $tri)
    $g.Dispose()

    # .ico with a single PNG image
    $ms = New-Object IO.MemoryStream
    $bmp.Save($ms, [Drawing.Imaging.ImageFormat]::Png)
    $png = $ms.ToArray()
    $out = New-Object IO.MemoryStream
    $w = New-Object IO.BinaryWriter $out
    $w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]1)
    $dim = if ($s -ge 256) { 0 } else { $s }
    $w.Write([Byte]$dim); $w.Write([Byte]$dim); $w.Write([Byte]0); $w.Write([Byte]0)
    $w.Write([UInt16]1); $w.Write([UInt16]32); $w.Write([UInt32]$png.Length); $w.Write([UInt32]22)
    $w.Write($png); $w.Flush()
    [IO.File]::WriteAllBytes((Join-Path $res "icon$s.ico"), $out.ToArray())
    if ($s -eq 256) { $bmp.Save((Join-Path $res 'icon_preview.png')) }
    $bmp.Dispose()
}
