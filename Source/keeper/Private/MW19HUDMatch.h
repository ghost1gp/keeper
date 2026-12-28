// MW19HUDMatch.h
// La parte del HUD que solo existe en una partida. La crea AMW19HUD cuando el modo no es práctica. Ver Docs/MATCH.md.
#pragma once

#include "CoreMinimal.h"
#include "MW19Match.h"

class AMW19HUD;
class UCanvas;
class UTexture2D;

struct FMW19MatchHUD
{
	explicit FMW19MatchHUD(AMW19HUD& In) : H(In) {}

	/** Una vez por cuadro, antes que nada: lee los avisos nuevos y hace sonar lo que toca. Falso si la pantalla ya quedó completa (cargando, final). */
	bool Begin(const AMW19GameState& Game);
	/** Marcador, bajas, carteles, compañeros. bAlive: con la vista propia (sin eso no van la cuenta regresiva ni el aviso de fuera de zona). */
	void Draw(bool bAlive);
	/** Pantalla de carga con el Canvas: sigue donde la dejó Slate. */
	static void DrawLoading(const AMW19HUD& HUD, UCanvas& Canvas, EMW19Mode Mode);
	/** Tabla con Tab, encima de todo. */
	void DrawBoard();
	/** El cartel del modo, al comenzar: el aviso del armamento espera a que se vaya. */
	static bool IsBannerUp(const AMW19GameState& Game);
	/** Con la tabla abierta no van ni la mira ni los nombres: se verían a través. */
	bool IsBoardOpen() const { return BoardAlpha > 0.5f; }

private:
	AMW19HUD& H;
	// Del cuadro actual.
	UCanvas* C = nullptr;
	const AMW19GameState* G = nullptr;
	const AMW19PlayerState* Me = nullptr;
	const class AMW19Character* Body = nullptr;
	float S = 1.f, CX = 0.f, Now = 0.f;

	int32 SeenEvents = 0;
	/** Mi última baja: caja "N.ª BAJA", franja roja y tarjeta del caído. */
	float KillAt = -100.f;
	int32 KillNumber = 0, VictimCard = 0;
	FString VictimName;
	/** Carteles de arriba a la derecha, de a uno. */
	struct FSplash { float At = 0.f; FString Title, Name; int32 Card = 0; bool bFriend = true; };
	TArray<FSplash> Splashes;
	/** Dónde cayó un compañero. */
	struct FFallen { FVector Where = FVector::ZeroVector; float Time = 0.f; };
	TArray<FFallen> Fallen;
	/** Compañeros a la vista (la traza va cinco veces por segundo). */
	struct FPlate { float Next = 0.f, Seen = 0.f, Free = 1.f; bool bSeen = false; };
	TMap<TWeakObjectPtr<const AActor>, FPlate> Plates;

	EMW19Phase LastPhase = EMW19Phase::Loading;
	bool bKnowPhase = false;
	int32 LastTick = -1, LastBoundsTick = -1;
	float BoardAlpha = 0.f, StingAt = -1.f;

	void ReadEvents();
	void Sounds();
	void Play(const TCHAR* Name, float Volume) const;
	void AddSplash(const FString& Title, const AMW19PlayerState* Who);
	bool IsFriend(const APlayerState* P) const { return P && !AMW19GameState::AreEnemies(Me, P); }
	FLinearColor NameColor(const APlayerState* P, float A) const;
	/** De un lado a la izquierda, "del otro" a la derecha: puntaje propio y del rival. */
	void GetScores(int32& Mine, int32& Theirs) const;

	void ScoreBlock() const;
	void KillFeed() const;
	void KillNotice() const;
	void Splash();
	void Teammates();
	void Countdown() const;
	void Banner() const;
	void Bounds() const;
	void Ending() const;
	void Board(float A, bool bFinal) const;
	/** Una tabla de jugadores. Devuelve el alto que ocupó. */
	float Table(float X, float Y, float W, const TArray<AMW19PlayerState*>& Rows, float RowH, const FLinearColor& Tint, float A) const;
	/** Texto con las coordenadas de 1920 x 1080 tomadas desde el centro de la pantalla. */
	float Text(const FString& T, float X, float Y, float Cap, const FLinearColor& K, float Align = 0.f, const TCHAR* Face = TEXT("Default"), float Wide = 1.f) const;
	float PX(float X) const { return CX + (X - 960.f) * S; }
};
