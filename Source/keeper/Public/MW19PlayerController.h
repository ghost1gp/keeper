// MW19PlayerController.h
// La persona de esta máquina: le pasa al personaje lo que hacen el teclado, el ratón y el mando, y recuerda con cuál se está jugando.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MW19Loadout.h"
#include "MW19PlayerController.generated.h"

UCLASS()
class KEEPER_API AMW19PlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	using APlayerController::InputKey;
	virtual bool InputKey(const FInputKeyParams& Params) override;

	/** Pasa al otro equipo: cambia de lugar con un bot y los dos reaparecen. No cuenta como muerte. */
	UFUNCTION(Server, Reliable)
	void Server_ChangeTeam();
	/** Con qué aparece la próxima vez. En la práctica y en la cuenta regresiva cambia en el momento. */
	UFUNCTION(Server, Reliable)
	void Server_SetLoadout(const FMW19Loadout& Loadout);

protected:
	/** Con las teclas de este cuadro ya leídas y antes de girar la vista: lo que se mueve el ratón se ve en este mismo cuadro. */
	virtual void PostProcessInput(const float DeltaTime, const bool bGamePaused) override;
};
