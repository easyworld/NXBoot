# Optional asset conversion on Windows. Normal builds use the committed header.
# The bootloader has no image decoder and only a small amount of free IRAM.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot
$src = [System.Drawing.Bitmap]::new((Join-Path $root 'docs/images/nxboot.png'))
try {
    # Each 3 x 3 source block maps to one of two 32-level coverage ramps.
    $width = [int][Math]::Floor($src.Width / 3)
    $height = [int][Math]::Floor($src.Height / 3)
    if ($width -gt 1280 -or $height -gt 720) { throw 'Logo exceeds the panel' }
    $pixels = [byte[]]::new($width * $height)
    for ($y = 0; $y -lt $height; $y++) {
        for ($x = 0; $x -lt $width; $x++) {
            $red = $green = 0
            for ($v = 0; $v -lt 3; $v++) {
                for ($u = 0; $u -lt 3; $u++) {
                    $c = $src.GetPixel(3*$x+$u, 3*$y+$v)
                    $red += $c.R
                    $green += $c.G
                }
            }
            $mint = $green -gt 1.5 * $red
            $peak = if ($mint) { 232 } else { 255 }
            $level = [Math]::Min(31, [int](31*$green/(9*$peak)))
            if ($level -eq 0) { continue }
            if ($level -ge 30) { $level = 31 }
            $pixels[$y*$width+$x] = $level + 32*[int]$mint
        }
    }
} finally {
    $src.Dispose()
}

# High bits 00, 01 and 10 encode runs of black, white and mint, respectively.
# 11 encodes one antialiased edge pixel. Blank rows need no storage.
$first = 0
$end = $pixels.Length
while ($first -lt $end -and !$pixels[$first]) { $first++ }
if ($first -eq $end) { throw 'No logo pixels' }
while (!$pixels[$end-1]) { $end-- }
$first -= $first % $width
$rows = [int][Math]::Ceiling(($end-$first)/$width)
$stream = [Collections.Generic.List[byte]]::new()
for ($i = $first; $i -lt $end;) {
    $p = $pixels[$i]
    if ($p -ne 0 -and $p -ne 31 -and $p -ne 63) {
        $stream.Add(192 + $p)
        $i++
        continue
    }
    $tag = if (!$p) { 0 } elseif ($p -eq 31) { 64 } else { 128 }
    $n = 1
    while ($n -lt 64 -and $i+$n -lt $end -and $pixels[$i+$n] -eq $p) { $n++ }
    $stream.Add($tag+$n-1)
    $i += $n
}
$lines = @(
    '/* Generated from docs/images/nxboot.png by tools/pack-logo.ps1. */'
    "#define LOGO_WIDTH $width"
    "#define LOGO_HEIGHT $rows"
    'static const u8 logo_pixels[] = {'
    for ($i = 0; $i -lt $stream.Count; $i += 32) {
        '    ' + ($stream.GetRange($i,[Math]::Min(32,$stream.Count-$i)) -join ',') + ','
    }
    '};'
)
[IO.File]::WriteAllText((Join-Path $root 'hw/boot_logo.h'), ($lines -join "`n") + "`n", [Text.Encoding]::ASCII)
Write-Output "$width x $rows, $($stream.Count) bytes"
