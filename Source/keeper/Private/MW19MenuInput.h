// MW19MenuInput.h
// Lo que hace una persona en un menú, leído una vez por cuadro: flechas con repetición, pestañas, aceptar, atrás y ratón, igual con teclado, ratón
// o mando. También los sonidos del menú y el renglón que se está escribiendo. Lo usan el nivel del menú, la pausa y las opciones.
#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UWorld;

/** Lo que se aprieta además de las flechas; cada uno con sus teclas y su botón (tabla en MW19MenuInput.cpp). */
enum class EMW19MenuKey : uint8 { Accept, Back, Gunsmith, Remove, RemoveAll, Range, Reset, Preview, Details, Favorite, Num };

/** Un lugar que se toca con el ratón, en px a 1080p. */
struct FMW19MenuHit
{
	FBox2D Rect;
	uint8 Kind = 0;
	int32 Arg = 0;
	bool operator==(const FMW19MenuHit& O) const { return Kind == O.Kind && Arg == O.Arg; }
};

struct FMW19MenuInput
{
	/** -1, 0 o 1 en el cuadro en que toca moverse; manteniendo se repite. */
	int32 DX = 0, DY = 0;
	/** Segundos que lleva apretado un costado: los deslizadores pasan a saltos grandes. */
	float HeldX = 0.f;
	/** -1 = pestaña anterior, 1 = siguiente. */
	int32 Tab = 0;
	/** 1 = hacia arriba. */
	int32 Wheel = 0;
	bool bAccept = false, bBack = false;
	/** Puntero en px a 1080p; con X < 0 no hay. */
	FVector2D Mouse = FVector2D(-1.0, -1.0), Drag = FVector2D::ZeroVector;
	bool bMoved = false, bClick = false, bDown = false;

	/** bTyping: se está escribiendo; las letras no mueven nada. */
	void Read(APlayerController& PC, float DeltaTime, bool bTyping = false);
	/** Lo de arriba que está bajo el puntero (el último dibujado), o nulo. */
	const FMW19MenuHit* Over(const TArray<FMW19MenuHit>& Hits) const;
	/** Olvida lo que venía apretado: al abrir un menú. */
	void Reset() { *this = FMW19MenuInput(); }

	static bool Pressed(const APlayerController& PC, EMW19MenuKey Key);
	/** "ESC", "ENTER"... o el botón del mando, según con qué se esté jugando. */
	static FString Label(EMW19MenuKey Key);
	/** Pestaña anterior y siguiente. */
	static FString TabLabel(int32 Dir);
	/** Con el menú abierto el ratón queda suelto y a la vista (salvo que se use el mando). */
	static void SetMenuMode(APlayerController& PC, bool bMenu);

private:
	struct FRepeat { int32 Dir = 0; float Time = 0.f, Next = 0.f; int32 Step(int32 Want, bool bNew, float DeltaTime); };
	FRepeat RepeatX, RepeatY;
	int32 StickX = 0, StickY = 0;
	bool bPlaced = false;
};

/** Sonidos del menú, los de la pausa de MW19 a su volumen (Docs/OPTIONS.md). */
enum class EMW19MenuSound : uint8 { Move, Adjust, Tab, Select, Equip, Back, Deny, Open, Num };
namespace MW19MenuSound { void Play(const UWorld* World, EMW19MenuSound Sound); }

/** El renglón que se está escribiendo: uno solo por vez. Las letras llegan de UMW19ViewportClient. */
namespace MW19Text
{
	/** bNumber: solo cifras y coma, y la primera reemplaza lo que había. */
	void Open(const FString& Start, int32 MaxLength, bool bNumber);
	void Close();
	bool IsOpen();
	const FString& Get();
	/** Todavía no se tocó: se dibuja marcado. */
	bool IsFresh();
	/** Falso: no hay nada abierto. */
	bool Type(TCHAR Letter);
}
