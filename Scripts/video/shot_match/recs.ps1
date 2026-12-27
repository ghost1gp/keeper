param([string]$Weapon,[string]$Tag,[string]$Fits,[string]$Pose='ads',[string]$Extra='',[switch]$World)
# graba keeper disparando con el MISMO calendario de tiros que las escenas del video (fit_<escena>.json)
$s=Split-Path $MyInvocation.MyCommand.Path; $py='C:\Users\gusty\AppData\Local\Programs\Python\Python312\python.exe'
$steps=& $py "$s\sched.py" $Fits $Pose
$mute = "cg_casingMaxSounds 0;snd_hitMarkerVolume 0;snd_hitMarkerHeadVolume 0;snd_hitMarkerKillVolume 0;snd_fleshLayerVolume 0;set MW19AudioComponent ImpactMaxDistanceCm 1;cg_impactFX 0;snd_iwDebug 1"
if($World){$mute='snd_iwDebug 1'}
if($Extra){$mute="$mute;$Extra"}
$a=@("idle 5","exec=cg_giveWeapon~$Weapon 3",$(if($World){"idle 1"}else{"look_up 1"})); foreach($e in $mute.Split(';')){$a+="exec=$($e.Trim().Replace(' ','~')) 0.05"}
$a+=@("idle 0.5","arec 0.5","$(if($Pose -eq 'ads'){'ads'}else{'idle'}) 1.0")+$steps+@("idle 1.5","arecstop=$Tag 0.5","idle 0.5")
$cmds=(($a|%{"cg_autoTest $_"})+@("cg_autoTest quit")) -join ","
$p=Start-Process "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0 -log='+$Tag+'.log -ExecCmds="'+$cmds+'"') -PassThru
$p.WaitForExit(500000)|Out-Null; Copy-Item "D:\Unreal Projects\keeper\Saved\AudioRec\$Tag.wav" "$s\$Tag.wav"
