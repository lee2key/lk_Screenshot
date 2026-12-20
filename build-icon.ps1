$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore, WindowsBase
[xml]$svg = Get-Content -Raw -LiteralPath "$PSScriptRoot\assets\logo.svg"
$viewBox = $svg.DocumentElement.GetAttribute('viewBox').Split(' ') | ForEach-Object { [double]::Parse($_, [Globalization.CultureInfo]::InvariantCulture) }
$visual = [Windows.Media.DrawingVisual]::new()
$drawing = $visual.RenderOpen()
try {
    foreach ($shape in $svg.DocumentElement.ChildNodes) {
        if ($shape.LocalName -notin 'rect', 'path') { continue }
        $brush = [Windows.Media.BrushConverter]::new().ConvertFromInvariantString($shape.GetAttribute('fill'))
        if ($shape.LocalName -eq 'rect') {
            $box = [Windows.Rect]::new(0, 0, [double]$shape.width, [double]$shape.height)
            $drawing.DrawRoundedRectangle($brush, $null, $box, [double]$shape.rx, [double]$shape.rx)
        } else {
            $drawing.DrawGeometry($brush, $null, [Windows.Media.Geometry]::Parse($shape.d))
        }
    }
} finally { $drawing.Close() }
$sizes = @(16, 20, 24, 32, 40, 48, 64, 128, 256)
$images = foreach ($size in $sizes) {
    $visual.Transform = [Windows.Media.ScaleTransform]::new($size / $viewBox[2], $size / $viewBox[3])
    $bitmap = [Windows.Media.Imaging.RenderTargetBitmap]::new($size, $size, 96, 96, [Windows.Media.PixelFormats]::Pbgra32)
    $bitmap.Render($visual)
    $encoder = [Windows.Media.Imaging.PngBitmapEncoder]::new()
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bitmap))
    $stream = [IO.MemoryStream]::new()
    try { $encoder.Save($stream); ,$stream.ToArray() } finally { $stream.Dispose() }
}
$writer = [System.IO.BinaryWriter]::new([System.IO.File]::Create((Join-Path $PSScriptRoot 'assets\app.ico')))
try {
    $writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i=0; $i -lt $sizes.Count; $i++) {
        $dimension = if ($sizes[$i] -eq 256) { 0 } else { $sizes[$i] }
        $writer.Write([byte]$dimension); $writer.Write([byte]$dimension)
        $writer.Write([byte]0); $writer.Write([byte]0)
        $writer.Write([uint16]1); $writer.Write([uint16]32)
        $writer.Write([uint32]$images[$i].Length); $writer.Write([uint32]$offset)
        $offset += $images[$i].Length
    }
    foreach ($bytes in $images) { $writer.Write([byte[]]$bytes) }
} finally { $writer.Dispose() }
