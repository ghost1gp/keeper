param([string]$Video, [string]$OutDir, [string]$Name = "pista")
# Lista las pistas de audio del video y exporta cada una a <Name>_<i>.wav (WinRT MediaComposition, sin ffmpeg).
# Con OBS el juego suele quedar en una pista distinta de la primera (audio.ps1 solo toma la primera).
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null = [Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime]
$null = [Windows.Storage.StorageFolder, Windows.Storage, ContentType = WindowsRuntime]
$null = [Windows.Media.Editing.MediaComposition, Windows.Media.Editing, ContentType = WindowsRuntime]
$null = [Windows.Media.Editing.MediaClip, Windows.Media.Editing, ContentType = WindowsRuntime]
$null = [Windows.Media.MediaProperties.MediaEncodingProfile, Windows.Media.MediaProperties, ContentType = WindowsRuntime]
$m = [System.WindowsRuntimeSystemExtensions].GetMethods()
$asTask = ($m | ? { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]
$asTaskOP = ($m | ? { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperationWithProgress`2' })[0]
function Await($op, [Type]$t) { $x = $asTask.MakeGenericMethod($t).Invoke($null, @($op)); $x.Wait(-1) | Out-Null; $x.Result }
$src = Await ([Windows.Storage.StorageFile]::GetFileFromPathAsync($Video)) ([Windows.Storage.StorageFile])
$fol = Await ([Windows.Storage.StorageFolder]::GetFolderFromPathAsync($OutDir)) ([Windows.Storage.StorageFolder])
$clip = Await ([Windows.Media.Editing.MediaClip]::CreateFromFileAsync($src)) ([Windows.Media.Editing.MediaClip])
$tracks = $clip.EmbeddedAudioTracks
"pistas de audio: " + $tracks.Count
for ($i = 0; $i -lt $tracks.Count; $i++) {
	$t = $tracks[$i]; $p = $t.GetAudioEncodingProperties()
	"  $i : $($p.Subtype) $($p.SampleRate) Hz $($p.ChannelCount) canales $($p.Bitrate) bps"
	$c = Await ([Windows.Media.Editing.MediaClip]::CreateFromFileAsync($src)) ([Windows.Media.Editing.MediaClip])
	$c.SelectedEmbeddedAudioTrackIndex = $i
	$comp = New-Object Windows.Media.Editing.MediaComposition
	[System.Collections.Generic.ICollection[Windows.Media.Editing.MediaClip]].GetMethod("Add").Invoke($comp.Clips, @($c))
	$dst = Await ($fol.CreateFileAsync("$($Name)_$i.wav", [Windows.Storage.CreationCollisionOption]::ReplaceExisting)) ([Windows.Storage.StorageFile])
	$prof = [Windows.Media.MediaProperties.MediaEncodingProfile]::CreateWav([Windows.Media.MediaProperties.AudioEncodingQuality]::High)
	$prof.Video = $null
	$op = $comp.RenderToFileAsync($dst, [Windows.Media.Editing.MediaTrimmingPreference]::Precise, $prof)
	$x = $asTaskOP.MakeGenericMethod([Windows.Media.Transcoding.TranscodeFailureReason], [double]).Invoke($null, @($op)); $x.Wait(-1) | Out-Null
	"    -> $($Name)_$i.wav ($($x.Result))"
}
