param([string]$Video, [string]$OutDir, [double]$Start, [double]$End, [double]$Step, [int]$W = 0)
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null = [Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime]
$null = [Windows.Media.Editing.MediaComposition, Windows.Media.Editing, ContentType = WindowsRuntime]
$null = [Windows.Media.Editing.MediaClip, Windows.Media.Editing, ContentType = WindowsRuntime]
$asTask = ([System.WindowsRuntimeSystemExtensions].GetMethods() | ? { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]
function Await($op, [Type]$t) { $m = $asTask.MakeGenericMethod($t); $task = $m.Invoke($null, @($op)); $task.Wait(-1) | Out-Null; $task.Result }
$file = Await ([Windows.Storage.StorageFile]::GetFileFromPathAsync($Video)) ([Windows.Storage.StorageFile])
$clip = Await ([Windows.Media.Editing.MediaClip]::CreateFromFileAsync($file)) ([Windows.Media.Editing.MediaClip])
$comp = New-Object Windows.Media.Editing.MediaComposition
$cl = $comp.Clips; [System.Collections.Generic.ICollection[Windows.Media.Editing.MediaClip]].GetMethod("Add").Invoke($cl, @($clip))
"duration " + $clip.OriginalDuration.TotalSeconds
$props = $clip.GetVideoEncodingProperties()
"size " + $props.Width + "x" + $props.Height + " fps " + ($props.FrameRate.Numerator / [double]$props.FrameRate.Denominator)
if ($Step -le 0) { return }
if ($W -le 0) { $W = $props.Width }
$H = [int]($W * $props.Height / $props.Width)
$null = [Windows.Graphics.Imaging.BitmapDecoder, Windows.Graphics.Imaging, ContentType = WindowsRuntime]
$i = 0
for ($t = $Start; $t -le $End; $t += $Step) {
  $ts = [TimeSpan]::FromSeconds($t)
  $s = Await ($comp.GetThumbnailAsync($ts, $W, $H, [Windows.Media.Editing.VideoFramePrecision]::NearestFrame)) ([Windows.Graphics.Imaging.ImageStream])
  $ns = [System.IO.WindowsRuntimeStreamExtensions]::AsStreamForRead($s)
  $fs = [System.IO.File]::Create((Join-Path $OutDir ("f_{0:D5}_{1:F3}.jpg" -f $i, $t)))
  $ns.CopyTo($fs); $fs.Close(); $ns.Close(); $i++
}
"wrote $i"
