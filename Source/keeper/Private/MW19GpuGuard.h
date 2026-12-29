// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

/**
 * Falla conocida de Unreal 5.5 con las RTX 30 y 40: en el primer cuadro después de cargar un mapa la placa se cuelga (DXGI_ERROR_DEVICE_HUNG) si el
 * recorte de sombras de Nanite corre a la vez que Lumen en la cola de cálculo paralela. Se carga con Lumen fuera de esa cola (WindowsEngine.ini) y
 * vuelve a ella cuando el mapa ya se vio un rato: así no se pagan los 1,2 ms por cuadro que cuesta en Armistice.
 */
namespace MW19GpuGuard
{
	void Register();
}
