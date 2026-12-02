param(
	[string]$Suite = "all",          # all | movement | weapon | hands | hands_m4 | sway_ads | hip_spread | stance | replays (o varios separados por coma)
	[switch]$UpdateBaseline,         # escribe los valores actuales como línea base (solo Opus, después de revisar)
	[switch]$RealTime,               # sin paso de tiempo fijo (para ver tirones de carga); no se compara con la base
	[int]$TimeoutSec = 900
)
# Batería de pruebas de keeper. Lanza el juego en /Game/proto una vez por suite, con paso de tiempo fijo (60 Hz) y
# semilla fija, para que dos corridas del mismo código den los mismos números. El juego imprime las métricas en el
# log ([METRIC] <paso>.<clave>=<valor>); este script las junta, las compara con baseline.json y escribe un informe en
# Saved/TestReports/. Sale con código 1 si algo falla.
#
# Suites: Scripts/tests/suites/<suite>.txt (un paso de cg_autoTest por línea). "replays" se arma solo con cada
# grabación de Scripts/tests/recordings/*.rec.
#
# NO editar este archivo, las suites ni baseline.json para que una prueba pase: si una prueba falla, se arregla el juego.

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path "$PSScriptRoot\..\..").Path
$UE = "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe"
$Uproject = Join-Path $Root "keeper.uproject"
$SuitesDir = Join-Path $PSScriptRoot "suites"
$RecDir = Join-Path $PSScriptRoot "recordings"
$BaselinePath = Join-Path $PSScriptRoot "baseline.json"
$LogDir = Join-Path $Root "Saved\Logs"
$ReportDir = Join-Path $Root "Saved\TestReports"
New-Item -ItemType Directory -Force $ReportDir | Out-Null
$Inv = [System.Globalization.CultureInfo]::InvariantCulture

# Tolerancia por defecto según la clave (al crear la línea base).
function Get-DefaultTol([string]$Key, [double]$Value) {
	$a = [math]::Abs($Value)
	switch -Regex ($Key) {
		'\.frames$'              { return [double]::PositiveInfinity }
		'\.hand_mean$'           { return 0.1 }
		'\.hand_max$'            { return [math]::Max(0.5, 0.25 * $a) }
		'_pop$'                  { return [math]::Max(1.5, 0.25 * $a) }
		'\.ads_'                 { return 0.03 }
		'\.recoil_'              { return [math]::Max(0.1, 0.1 * $a) }
		'\.shots$'               { return 0 }
		'\.snd_'                 { return 0 }
		'\.audio_maxch$'         { return 0 }
		'\.spread_px'            { return 1.0 }
		'\.sight_osc_'           { return [math]::Max(1.0, 0.2 * $a) }
		'\.sight_'               { return 1.0 }
		'\.move_.*_time$'        { return [math]::Max(0.05, 0.1 * $a) }
		'\.move_'                { return [math]::Max(2.0, 0.05 * $a) }
		default                  { return [math]::Max(0.01, 0.1 * $a) }
	}
}

function Get-SuiteSteps([string]$Name) {
	if ($Name -eq "replays") {
		$steps = @("idle 6")
		foreach ($r in (Get-ChildItem $RecDir -Filter *.rec -ErrorAction SilentlyContinue | Sort-Object Name | Where-Object { -not $script:OneRec -or $_.BaseName.ToLower() -eq $script:OneRec })) {
			$n = $r.BaseName.ToLower()
			$steps += "name=rec_$n+replay=$n 0.1"
			$steps += "idle 1"
		}
		return $steps
	}
	$file = Join-Path $SuitesDir "$Name.txt"
	return Get-Content $file -Encoding UTF8 | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith("#") }
}

function Invoke-Suite([string]$Name) {
	$steps = Get-SuiteSteps $Name
	$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
	$log = if ($script:OneRec) { "test_$($Name)_$($script:OneRec).log" } else { "test_$Name.log" }
	$fixed = if ($RealTime) { "" } else { "-UseFixedTimeStep -FPS=60 " }
	$argline = '"' + $Uproject + '" /Game/proto -game -windowed -ResX=960 -ResY=540 ' + $fixed + '-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0 -log=' + $log + ' -ExecCmds="' + $cmds + '"'
	Write-Host "== $Name ($($steps.Count) pasos)"
	$p = Start-Process -FilePath $UE -ArgumentList $argline -PassThru
	if (-not $p.WaitForExit($TimeoutSec * 1000)) { Write-Host "   TIEMPO AGOTADO: el juego no terminó (no se cierra solo; revisar)"; return @{} }
	$m = @{}
	$logPath = Join-Path $LogDir $log
	foreach ($line in (Select-String -Path $logPath -Pattern '\[METRIC\] (\S+)=(-?[0-9.]+)')) {
		$g = $line.Matches[0].Groups
		$m["$Name." + $g[1].Value] = [double]::Parse($g[2].Value, $Inv)
	}
	Write-Host "   $($m.Count) métricas (log: Saved\Logs\$log)"
	return $m
}

$all = @("movement", "weapon", "hands", "hands_m4", "sway_ads", "hip_spread", "stance")
if (Get-ChildItem $RecDir -Filter *.rec -ErrorAction SilentlyContinue) { $all += "replays" }
$run = if ($Suite -eq "all") { $all } else { $Suite.Split(",") | ForEach-Object { $_.Trim() } }

$now = @{}
$script:OneRec = $null
foreach ($s in $run) {
	# Cada grabación en su propia sesión: la repetición es exacta solo si arranca del estado inicial del juego (en la misma
	# sesión, la segunda repetición arrancaba con otra arma, munición y retroceso: 14 cm de diferencia al final).
	if ($s -eq "replays") {
		foreach ($r in (Get-ChildItem $RecDir -Filter *.rec | Sort-Object Name)) {
			$script:OneRec = $r.BaseName.ToLower()
			(Invoke-Suite $s).GetEnumerator() | ForEach-Object { $now[$_.Key] = $_.Value }
		}
		$script:OneRec = $null
		continue
	}
	(Invoke-Suite $s).GetEnumerator() | ForEach-Object { $now[$_.Key] = $_.Value }
}

$base = @{}
if (Test-Path $BaselinePath) {
	$j = Get-Content $BaselinePath -Raw -Encoding UTF8 | ConvertFrom-Json
	foreach ($p in $j.metrics.PSObject.Properties) { $base[$p.Name] = $p.Value }
}

if ($UpdateBaseline) {
	$out = [ordered]@{}
	foreach ($k in ($base.Keys | Sort-Object)) { if (-not ($run -contains $k.Split(".")[0])) { $out[$k] = $base[$k] } }  # las suites corridas se reemplazan enteras
	foreach ($k in ($now.Keys | Sort-Object)) {
		$tol = if ($base.ContainsKey($k) -and $base[$k].tol -ne $null) { $base[$k].tol } else { Get-DefaultTol $k $now[$k] }
		if ($tol -isnot [string] -and [double]::IsInfinity([double]$tol)) { $tol = "inf" }
		$out[$k] = [ordered]@{ value = [math]::Round($now[$k], 4); tol = $tol }
	}
	$doc = [ordered]@{ updated = (Get-Date -Format "yyyy-MM-dd HH:mm"); note = "Linea base de Scripts/tests/run_tests.ps1. Solo la actualiza Opus despues de revisar un cambio."; metrics = $out }
	$doc | ConvertTo-Json -Depth 5 | Set-Content $BaselinePath -Encoding UTF8
	$base = @{}; foreach ($q in $doc.metrics.GetEnumerator()) { $base[$q.Key] = [pscustomobject]$q.Value }
	Write-Host "Línea base actualizada: $($now.Count) métricas -> $BaselinePath"
}

# Comparación e informe.
$rows = @(); $fail = 0; $pass = 0; $new = 0; $missing = 0
foreach ($k in (($now.Keys + $base.Keys) | Sort-Object -Unique)) {
	$suiteOfKey = $k.Split(".")[0]
	if (-not ($run -contains $suiteOfKey)) { continue }
	if (-not $now.ContainsKey($k)) { $rows += "| $k | $($base[$k].value) | — | — | FALTA |"; $missing++; continue }
	if (-not $base.ContainsKey($k)) { $rows += "| $k | — | $([math]::Round($now[$k],4)) | — | NUEVA |"; $new++; continue }
	$b = [double]$base[$k].value
	$tol = if ($base[$k].tol -eq "inf") { [double]::PositiveInfinity } else { [double]$base[$k].tol }
	$d = $now[$k] - $b
	$ok = $RealTime -or ([math]::Abs($d) -le $tol + 1e-6)
	if ($ok) { $pass++ } else { $fail++ }
	$rows += "| $k | $b | $([math]::Round($now[$k],4)) | $([math]::Round($d,4)) (±$tol) | $(if ($ok) {'pasa'} else {'**FALLA**'}) |"
}
$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$commit = (git -C $Root log -1 --format="%h %s" 2>$null)
$dirty = (git -C $Root status --porcelain -- Source Config 2>$null | Measure-Object).Count
$report = @(
	"# Pruebas de keeper — $stamp",
	"",
	"- Commit: $commit$(if ($dirty -gt 0) { " (con $dirty archivos de Source/Config sin commitear)" })",
	"- Suites: $($run -join ', ')$(if ($RealTime) { ' — TIEMPO REAL: no se compara contra la base' })",
	"- Resultado: **$pass pasan, $fail fallan, $missing faltan, $new nuevas**",
	"",
	"| Métrica | Base | Ahora | Diferencia | Estado |",
	"|---|---|---|---|---|"
) + ($rows | Sort-Object { if ($_ -match 'FALLA|FALTA') { 0 } else { 1 } })
$reportPath = Join-Path $ReportDir "report_$stamp.md"
$report | Set-Content $reportPath -Encoding UTF8
Write-Host ""
Write-Host "Resultado: $pass pasan, $fail fallan, $missing faltan, $new nuevas"
Write-Host "Informe: $reportPath"
if ($fail -gt 0 -or $missing -gt 0) { exit 1 } else { exit 0 }
