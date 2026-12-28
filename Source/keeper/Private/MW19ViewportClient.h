// MW19ViewportClient.h
// La ventana del juego: le pasa las letras al renglón que se está escribiendo en un menú (MW19Text). Las teclas sueltas no alcanzan: no saben de
// mayúsculas, acentos ni de la distribución del teclado.
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "MW19ViewportClient.generated.h"

UCLASS()
class UMW19ViewportClient : public UGameViewportClient
{
	GENERATED_BODY()

public:
	virtual bool InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character) override;
	virtual bool InputKey(const FInputKeyEventArgs& Args) override;
	virtual bool InputAxis(FViewport* InViewport, FInputDeviceId Device, FKey Key, float Delta, float DeltaTime, int32 NumSamples, bool bGamepad) override;
};
