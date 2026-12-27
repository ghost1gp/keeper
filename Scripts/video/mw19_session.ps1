# Observador externo de sesion MW19 (seguro con Ricochet: no inyecta, no lee memoria, no toca el juego).
# Uso: powershell -File mw19_session.ps1   (dejarlo abierto; luego abrir MW19 desde Battle.net y grabar con OBS)
# Hace: espera a ModernWarfare.exe, copia config.cfg al iniciar, anota CPU/RAM/hilos cada 2 s, al cerrar
# el juego hace diff del cfg y escribe un resumen con horas de inicio/fin para alinear con el video de OBS.
param([string]$Out = "D:\Unreal Projects\keeper\Saved\mw19_sessions")

$players = "$env:USERPROFILE\Documents\Call of Duty Modern Warfare\players"
$stamp   = Get-Date -Format "yyyy-MM-dd HH-mm-ss"
$dir     = Join-Path $Out $stamp
New-Item -ItemType Directory -Force $dir | Out-Null
$log     = Join-Path $dir "session.log"
function L($m) { $l = "{0:HH:mm:ss.fff}  {1}" -f (Get-Date), $m; Add-Content $log $l; Write-Host $l }

L "Esperando ModernWarfare.exe (abrelo desde Battle.net)..."
while (-not ($p = Get-Process ModernWarfare -ErrorAction SilentlyContinue)) { Start-Sleep -Milliseconds 500 }
$p = $p | Select-Object -First 1
$start = Get-Date
L "Juego detectado PID $($p.Id). Inicio de sesion: $($start.ToString('yyyy-MM-dd HH:mm:ss.fff'))"

# Foto del cfg al iniciar
$before = Join-Path $dir "before"; New-Item -ItemType Directory $before | Out-Null
Get-ChildItem $players -File -ErrorAction SilentlyContinue | Copy-Item -Destination $before
L "Copiados $((Get-ChildItem $before).Count) archivos de players\ (antes)"

$csv = Join-Path $dir "process.csv"
"time,cpu_s,ws_mb,threads,handles,responding" | Set-Content $csv
while (-not $p.HasExited) {
    $p.Refresh()
    "{0:HH:mm:ss.fff},{1:N1},{2:N0},{3},{4},{5}" -f (Get-Date), $p.TotalProcessorTime.TotalSeconds, ($p.WorkingSet64/1MB), $p.Threads.Count, $p.HandleCount, $p.Responding | Add-Content $csv
    Start-Sleep -Seconds 2
}
$end = Get-Date
L "Juego cerrado. Fin: $($end.ToString('yyyy-MM-dd HH:mm:ss.fff'))  Duracion: $([int]($end-$start).TotalSeconds) s"

# Diff del cfg
$after = Join-Path $dir "after"; New-Item -ItemType Directory $after | Out-Null
Get-ChildItem $players -File -ErrorAction SilentlyContinue | Copy-Item -Destination $after
$diffFile = Join-Path $dir "cfg_diff.txt"
foreach ($f in Get-ChildItem $after -File) {
    $b = Join-Path $before $f.Name
    if (Test-Path $b) {
        $d = Compare-Object (Get-Content $b) (Get-Content $f.FullName)
        if ($d) { "== $($f.Name)" | Add-Content $diffFile; $d | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" } | Add-Content $diffFile }
    } else { "== $($f.Name) (archivo nuevo)" | Add-Content $diffFile }
}
if (Test-Path $diffFile) { L "Cambios de cfg en cfg_diff.txt" } else { L "Sin cambios de cfg" }

# Videos de OBS grabados durante la sesion (para alinear)
$vids = Get-ChildItem "$env:USERPROFILE\Videos" -Filter *.mp4 | Where-Object { $_.LastWriteTime -ge $start -and $_.CreationTime -le $end }
foreach ($v in $vids) { L "Video de la sesion: $($v.FullName)" }
L "Listo. Carpeta: $dir"
