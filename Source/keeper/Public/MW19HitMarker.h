// MW19HitMarker.h
// Tipo de hitmarker que ve y oye el que dispara (estilo MW19): normal (torso / extremidades), crítico (cabeza / cuello) y baja.
#pragma once

#include "CoreMinimal.h"
#include "MW19HitMarker.generated.h"

UENUM(BlueprintType)
enum class EMW19HitMarker : uint8
{
	None,
	Normal,
	Headshot,
	Kill,
	KillHeadshot
};
