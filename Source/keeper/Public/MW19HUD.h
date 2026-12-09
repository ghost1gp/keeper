// MW19HUD.h
// HUD provisorio estilo shooter militar: retícula de cadera de 4 líneas centrada en el 0,0 de la
// pantalla que se abre con la dispersión real del arma y se desvanece al apuntar, punto central
// opcional, y munición abajo a la derecha. Todo dibujado con Canvas (sin assets).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "MW19HUD.generated.h"

class UTexture2D;

UCLASS()
class AMW19HUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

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
	void DrawAmmo(float UIScale);
	// Aviso de arma en el piso (silueta + "Mantén [F] para cambiar por <arma>"), como en MW19.
	void DrawWeaponPickupPrompt(float CenterX, float CenterY, float UIScale);
	void DrawSpreadDebug(float CenterX, float CenterY, float UIScale, float GapPx);
	// Hitmarker estilo MW19 en el centro exacto: cruz diagonal blanca (normal), con acento dorado (cabeza) o roja (baja).
	void DrawHitMarker(float CenterX, float CenterY, float UIScale);
};
