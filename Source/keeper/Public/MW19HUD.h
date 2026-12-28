// MW19HUD.h
// HUD provisorio estilo shooter militar: retícula de cadera de 4 líneas centrada en el 0,0 de la
// pantalla que se abre con la dispersión real del arma y se desvanece al apuntar, punto central
// opcional, brújula, munición y modo de disparo como en MW19. Todo dibujado con Canvas (sin assets).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "MW19HUD.generated.h"

class UTexture2D;
struct FSlateFontInfo;
enum class EMW19DamageKind : uint8;
enum class EMW19Key : uint8;

UCLASS()
class AMW19HUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;
	/** Hay un menú abierto: el teclado y el mando son suyos, no del personaje. */
	bool IsMenuOpen() const;

	/** Texto con la tipografía del HUD. CapPx = alto de las mayúsculas a 1080p, CenterY = su centro. Devuelve el ancho en px.
	 *  Face: "Default", "Light" (títulos de menú) o "Bold". Align: 0 = X es el borde izquierdo, 0,5 = el centro, 1 = el derecho.
	 *  Wide estira a lo ancho: la letra del HUD de MW19 es más ancha que la DIN del sistema. */
	float DrawUIText(const FString& Text, float X, float CenterY, float CapPx, const FLinearColor& Color, float UIScale, FName Face = TEXT("Default"), float Align = 0.f, float Shadow = 0.5f, float Wide = 1.f) const;
	/** Nombre que se muestra de un personaje, bot o maniquí. */
	static FString NameOf(const AActor* A);
	/** Icono del arma o equipo de una baja. */
	static UTexture2D* KillIcon(const UObject* Weapon, EMW19DamageKind Kind);
	/** Tarjeta de jugador de un personaje (0 = la de fábrica). */
	static int32 CardOf(const AActor* A);
	static float MeasureUIText(const FString& Text, float CapPx, float UIScale, FName Face = TEXT("Default"));
	/** Tecla o botón que tiene puesta una acción (según se use el teclado o el mando): recuadro blanco con la letra. H = alto a 1080p.
	 *  Align: 0 = X es el borde izquierdo, 0,5 = el centro. Devuelve el ancho en px. */
	float DrawKey(EMW19Key Key, float X, float CenterY, float H, float UIScale, float Alpha = 1.f, float Align = 0.f) const;
	static float MeasureKey(EMW19Key Key, float H, float UIScale);
	/** La misma tecla con cualquier nombre (MW19Keys::KeyLabel). */
	float DrawKey(const FString& Label, float X, float CenterY, float H, float UIScale, float Alpha = 1.f, float Align = 0.f) const;
	static float MeasureKey(const FString& Label, float H, float UIScale);
	/** Emblema (calavera con galones) y tarjeta, de 90 px de alto. K = px de pantalla por px de 1080p. Show < 1: aparecen de a cuadraditos sueltos. */
	void DrawEmblemAndCard(int32 Card, float X, float Y, float K, float Alpha, float Show = 1.f) const;
	/** Los botones de un mando con una sola letra van en un círculo. */
	static bool IsRoundKey(const FString& Label);
	/** La tipografía de DrawUIText, para lo que se dibuja con Slate (pantalla de carga). */
	static FSlateFontInfo UIFont(float CapPx, float UIScale, FName Face);

	// Texturas de las líneas de la retícula (importadas desde pngs/ con Scripts/import_hud_pngs.py).
	// Cada una trae dos segmentos con borde oscuro; se recorta uno por UV. Sin textura se dibujan
	// rectángulos simples.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	TObjectPtr<UTexture2D> CrossHalfHorizontal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	TObjectPtr<UTexture2D> CrossHalfVertical;

	// Escala de los segmentos de textura (1 = tamaño nativo del PNG a 1080p).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	float TextureSegmentScale = 1.5f;

	// ---- Retícula ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	FLinearColor CrosshairColor = FLinearColor(1.f, 1.f, 1.f, 0.9f);

	// Largo y grosor de cada línea (px a 1080p; escala con la resolución).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	float LineLength = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	float LineThickness = 2.f;

	// Separación mínima desde el centro aunque el spread sea 0.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	float MinGap = 6.f;

	// Punto central (útil para revisar el centrado del ADS). Se ve también apuntando.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	bool bShowCenterDot = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	float CenterDotSize = 2.f;

	// Depuración: escribe bajo la retícula la dispersión actual en grados (la misma que usa el
	// cono de las balas), el máximo de la postura, el bloom y la separación en píxeles.
	// También por consola: cg_debugSpread 1.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD|Debug")
	bool bDebugSpread = false;

	// ---- Munición ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HUD")
	bool bShowAmmo = true;

private:
	void DrawCrosshair(float CenterX, float CenterY, float UIScale, float GapPx, float Alpha);
	// Siempre visibles (MW19HUDStatus.cpp): silueta, munición y modo de disparo; brújula; nombre del enemigo bajo la mira.
	void DrawAmmo(float UIScale);
	void DrawCompass(float CenterX, float UIScale) const;
	// Letal y táctica, aviso de granada viva y círculo de cocinar (MW19HUDEquipment.cpp).
	void DrawEquipment(float UIScale) const;
	void DrawGrenadeWarning(float CenterX, float CenterY, float UIScale) const;
	void DrawCook(float CenterX, float CenterY, float UIScale) const;
	void DrawEnemyName(float CenterX, float CenterY, float UIScale);
	TWeakObjectPtr<AActor> NamedEnemy;
	float NamedTime = -100.f;
	TSharedPtr<class FMW19Minimap> Minimap;		// MW19Minimap.cpp
	// Aviso de arma en el piso (silueta + "Mantén [F] para cambiar por <arma>"), como en MW19.
	void DrawWeaponPickupPrompt(float CenterX, float CenterY, float UIScale);
	void DrawSpreadDebug(float CenterX, float CenterY, float UIScale, float GapPx);
	// Hitmarker estilo MW19 en el centro exacto: cruz diagonal blanca (normal), con acento dorado (cabeza) o roja (baja).
	void DrawHitMarker(float CenterX, float CenterY, float UIScale);
	void DrawHitMarkerMW19(float CenterX, float CenterY, float UIScale, float CrossGapPx);
	// Aviso de puntaje de MW19 al costado de la mira: "+125" y debajo las líneas (ELIMINACIÓN, DISPARO A LA CABEZA...).
	void DrawScoreFeed(float CenterX, float CenterY, float UIScale);
	// Daño y muerte (MW19HUDDamage.cpp).
	void DrawPain();
	void DrawDamageArcs(float CenterX, float CenterY, float UIScale) const;
	void DrawDeath(float CenterX, float CenterY, float UIScale);
	void DrawSpawnFade();
	void DrawFullscreen(const TCHAR* Texture, float Alpha) const;
	/** Tarjeta de jugador de MW19 abajo en el medio: título, nombre, emblema y tarjeta. Left: borde del panel (px de 1920); Zoom: alrededor de su centro. */
	void DrawCard(const FString& Title, const FString& Name, int32 Card, float CenterX, float UIScale, float Alpha, float Left = 750.f, float Zoom = 1.f) const;
	/** Tabla de arriba a la derecha al morir: quién te pegó, cuánto daño y cuántos impactos (MWII). */
	void DrawAttackers(const struct FMW19KillInfo& K, float UIScale, float Alpha) const;
	float DeathCutTime = -100.f;
	void DrawFeedText(const FString& Text, float X, float CenterY, float CapPx, float Alpha, float UIScale) const;
	struct FFeedLine { FString Text; float Start = 0.f; };
	TArray<FFeedLine> FeedLines;
	int32 FeedScore = 0;
	float FeedScoreTime = -100.f;   // último golpe del número
	float FeedSeenKill = -1.f;      // HitMarkerTime de la última baja ya anotada
	/** Puntos que todavía no salieron: MW19 los muestra 0,2 s después del golpe. */
	struct FPendingScore { float At = 0.f; int32 Points = 0; TArray<FString> Lines; };
	TArray<FPendingScore> PendingScores;
	/** Lo de la partida (MW19HUDMatch.cpp). Nulo en práctica. */
	friend struct FMW19MatchHUD;
	friend class FMW19Pause;
	TSharedPtr<class FMW19Pause> Pause;
	TSharedPtr<struct FMW19MatchHUD> Match;
	/** Rombos rojos de los enemigos que disparan, sobre la brújula. */
	void DrawCompassShots(float CenterX, float UIScale);
	struct FCompassShot { uint8 Fire = 0; float Since = -100.f, Last = -100.f; };
	TMap<TWeakObjectPtr<const AActor>, FCompassShot> CompassShots;
};
