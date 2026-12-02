param([string]$Dir, [string]$Out, [int]$Cols = 4, [int]$TileW = 480, [string]$Filter = "*.jpg")
Add-Type -AssemblyName System.Drawing
$files = Get-ChildItem $Dir -Filter $Filter | Sort-Object Name
$first = [System.Drawing.Image]::FromFile($files[0].FullName)
$tileH = [int]($TileW * $first.Height / $first.Width); $first.Dispose()
$rows = [math]::Ceiling($files.Count / $Cols)
$bmp = New-Object System.Drawing.Bitmap ($Cols * $TileW), ($rows * $tileH)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$font = New-Object System.Drawing.Font "Arial", 12
$i = 0
foreach ($f in $files) {
  $img = [System.Drawing.Image]::FromFile($f.FullName)
  $x = ($i % $Cols) * $TileW; $y = [math]::Floor($i / $Cols) * $tileH
  $g.DrawImage($img, $x, $y, $TileW, $tileH); $img.Dispose()
  $lbl = ($f.BaseName -split '_')[-1]
  $g.FillRectangle([System.Drawing.Brushes]::Black, $x, $y, 60, 18)
  $g.DrawString($lbl, $font, [System.Drawing.Brushes]::Yellow, $x + 2, $y + 1); $i++
}
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Jpeg); "ok $i"
