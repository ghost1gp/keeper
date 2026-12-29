# Arma el juego sin editor (Windows). Deja la carpeta lista para jugar en Saved/StagedBuilds/Windows.
#
#   Scripts\package.ps1                      compila, cocina y arma en Development (con consola de comandos)
#   Scripts\package.ps1 -Conf Shipping       versión final: sin consola ni comandos cg_*
#   Scripts\package.ps1 -Rapido              solo cocina lo que cambió desde la vez anterior
#   Scripts\package.ps1 -SoloArmar           no cocina: vuelve a armar con lo ya cocinado
#   Scripts\package.ps1 -Copiar E:\keeper    además copia el resultado a esa carpeta
#
# Los detalles y problemas conocidos están en Docs/PACKAGING.md.
param(
	[ValidateSet("Development", "Shipping")][string]$Conf = "Development",
	[switch]$Rapido,
	[switch]$SoloArmar,
	[string]$Copiar = "",
	[string]$Engine = "D:\Program Files\Epic Games\UE_5.5"
)
$Root = Split-Path $PSScriptRoot -Parent
$Args2 = @("BuildCookRun", "-project=$Root\keeper.uproject", "-noP4", "-utf8output", "-unattended", "-platform=Win64", "-clientconfig=$Conf",
	"-build", "-skipbuildeditor", "-stage", "-pak", "-iostore", "-compressed", "-prereqs", "-nodebuginfo")
if ($SoloArmar) { $Args2 += "-skipcook" }
else
{
	$Args2 += "-cook"
	# Solo DirectX 12: los sombreadores de DirectX 11 duplicarían el tiempo y el tamaño, y el juego usa Lumen y Nanite.
	$Args2 += "-AdditionalCookerOptions=-ini:Engine:[/Script/WindowsTargetPlatform.WindowsTargetSettings]:-D3D11TargetedShaderFormats=PCD3D_SM5"
	if ($Rapido) { $Args2 += "-iterate" }
}
if ($Copiar) { $Args2 += @("-archive", "-archivedirectory=$Copiar") }
$T = Get-Date
# El editor (el que cocina) se compila aparte: RunUAT exige los .pdb de todos los complementos y IWToUE vino ya compilado, sin el suyo.
if (-not $SoloArmar)
{
	& "$Engine\Engine\Build\BatchFiles\Build.bat" keeperEditor Win64 Development "-Project=$Root\keeper.uproject" -WaitMutex -NoHotReload
	if ($LASTEXITCODE -ne 0) { "El editor no compila"; exit $LASTEXITCODE }
}
& "$Engine\Engine\Build\BatchFiles\RunUAT.bat" @Args2
$Code = $LASTEXITCODE
"Terminó en {0:n1} min con código {1}" -f ((Get-Date) - $T).TotalMinutes, $Code
exit $Code
