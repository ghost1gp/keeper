// MW19LoadingScreen.h
// Pantalla de carga: foto del mapa, modo y consejos. La primera parte (el motor carga el nivel y el juego está detenido) la dibuja Slate en su
// propio hilo, con el MoviePlayer del motor; la segunda (la partida arma la navegación y los bots), el HUD. Las dos salen de Paint() y llevan el
// mismo reloj, así que el pasaje de una a otra no se nota.
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class UTexture2D;
enum class EMW19Mode : uint8;

namespace MW19Loading
{
	struct FInfo
	{
		/** En mayúsculas. Un mapa que no está en la tabla (el menú) va sin foto y con el nombre del juego. */
		FString Mode, Map;
		TStrongObjectPtr<UTexture2D> Picture, Badge;
		FVector2D PictureSize = FVector2D(16.0, 9.0);
	};
	/** Lo que corresponde a un mapa y un modo. */
	FInfo For(const FString& MapName, EMW19Mode Mode);

	/** Con qué se dibuja: Canvas o Slate. Todo en px de pantalla. */
	struct IPainter
	{
		virtual ~IPainter() = default;
		/** T nulo = recuadro liso. */
		virtual void Image(UTexture2D* T, float X, float Y, float W, float H, const FLinearColor& K) = 0;
		virtual void Text(const FString& T, float X, float CenterY, float Cap, const FLinearColor& K, FName Face, float Wide) = 0;
	};
	void Paint(IPainter& P, const FInfo& I, float W, float H);

	/** Modo de la partida que se está por abrir (con el nombre del mapa solo no se sabe). */
	void SetNextMode(EMW19Mode Mode);
	/** La pantalla sigue puesta hasta que las texturas de lo que se va a ver terminan de llegar (si no, el nivel aparece borroso uno o dos segundos). */
	bool IsHolding(const UWorld* World);
	/** Por cuadro, desde que hay algo que mirar. Verdadero una sola vez: cuando la pantalla se puede sacar. */
	bool TickHold(const UWorld* World);
	/** Se engancha a la carga de mapas. Una vez, al arrancar el módulo. */
	void Register();
}
