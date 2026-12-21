# Package the approved transparent PNG as a multi-resolution Windows icon.
# The .ico is included in the repository so the build needs no extra image tools.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName WindowsBase, PresentationCore
$root = Split-Path -Parent $PSScriptRoot
$source = Join-Path $root 'docs\branding\photovisio.png'
$destination = Join-Path $root 'windows\photovisio.ico'
$image = [Windows.Media.Imaging.BitmapFrame]::Create([Uri]::new($source))
if ($image.PixelWidth -ne $image.PixelHeight -or $image.PixelWidth -lt 256) {
    throw 'Expected a square PNG of at least 256 pixels.'
}

# Scale from the master with premultiplied alpha to avoid fringes on dark surfaces.
$bitmap = [Windows.Media.Imaging.FormatConvertedBitmap]::new(
    $image, [Windows.Media.PixelFormats]::Pbgra32, $null, 0)
$sizes = 16,20,24,28,32,36,40,48,56,60,64,72,80,96,128,256
$buffer = [IO.MemoryStream]::new()
$writer = [IO.BinaryWriter]::new($buffer)
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    foreach ($size in $sizes) {
        $ratio = $size / $bitmap.PixelWidth
        $transform = [Windows.Media.ScaleTransform]::new($ratio, $ratio)
        $scaled = [Windows.Media.Imaging.TransformedBitmap]::new($bitmap, $transform)
        if ($scaled.PixelWidth -ne $size -or $scaled.PixelHeight -ne $size) {
            throw "Unexpected size for $size px"
        }
        $encoder = [Windows.Media.Imaging.PngBitmapEncoder]::new()
        $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($scaled))
        $png = [IO.MemoryStream]::new()
        try {
            $encoder.Save($png)
            # ICO encodes 256 as zero for the width and height bytes.
            $writer.Write([byte]($size % 256))
            $writer.Write([byte]($size % 256))
            $writer.Write([uint16]0)
            $writer.Write([uint16]1)
            $writer.Write([uint16]32)
            $writer.Write([uint32]$png.Length)
            $writer.Write([uint32]$offset)
            $next = $buffer.Position
            $buffer.Position = $offset
            $png.WriteTo($buffer)
            $offset = $buffer.Position
            $buffer.Position = $next
        } finally { $png.Dispose() }
    }
    $writer.Flush()
    [IO.File]::WriteAllBytes($destination, $buffer.ToArray())
} finally {
    $writer.Dispose()
    $buffer.Dispose()
}
