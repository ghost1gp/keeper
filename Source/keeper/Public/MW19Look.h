#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MW19Look.generated.h"

class APawn;
class APostProcessVolume;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class UExponentialHeightFogComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UTextureRenderTarget2D;

/**
 * Look cinematográfico de MW19 / MWII sobre cualquier mapa, sin tocar el .umap: volumen de postproceso propio y ajuste de sol y cielo en juego.
 * cg_look 0 = como estaba, 1 = MW19, 2 = MWII. Un actor con la etiqueta "MW19Look.Off" en el mapa lo apaga (el mapa trae su propia gradación).
 * Calibrado con las estadísticas de los videos (Docs/LOOK.md).
 */
UCLASS()
class KEEPER_API UMW19LookSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UMW19LookSubsystem, STATGROUP_Tickables); }

	/** Vuelve a aplicar en el próximo tick (cg_lookSet). */
	void Invalidate() { Applied = -1; }
	/** 0 = sano, 1 = casi muerto: apaga el color de la imagen. */
	void SetPain(float InPain) { Pain = InPain; }

	/** Lo que hace en la vista una granada, de 0 a 1 cada cosa: pantalla blanca, imagen del fogonazo pegada, borroso, doble y sin color.
	 *  Va aparte de la gradación: funciona también en los mapas que la apagan. */
	void SetBlast(float White, float Ghost, float Blur, float Double, float Desat);
	/** Saca la foto que queda pegada en la vista: lo que se veía cuando explotó la cegadora. */
	void CaptureGhost(const APawn* Viewer);
	/** Carga y compila el material sin que se vea (al aparecer), así la primera cegadora no traba el cuadro. */
	void WarmBlast() { if (EnsureBlast()) BlastWarm = 6; }
	/** El mundo borroso detrás de la pausa: entra y sale en un cuadro, como en MW19. */
	void SetMenuBlur(bool bOn);

private:
	void Apply(int32 Look);
	bool EnsureBlast();

	UPROPERTY() TObjectPtr<APostProcessVolume> Volume;
	UPROPERTY() TObjectPtr<APostProcessVolume> BlastVolume;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BlastMID;
	UPROPERTY() TObjectPtr<APostProcessVolume> MenuVolume;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> GhostCapture;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> GhostTex;
	int32 BlastWarm = 0;
	struct FSun { TWeakObjectPtr<UDirectionalLightComponent> Light; float Intensity, Indirect, Temperature, Angle, Scatter, Contact; FLinearColor Color; bool bUseTemperature; };
	struct FSky { TWeakObjectPtr<USkyLightComponent> Light; float Intensity; FLinearColor Color; };
	struct FAir { TWeakObjectPtr<USkyAtmosphereComponent> Air; float Mie; };
	struct FFog { TWeakObjectPtr<UExponentialHeightFogComponent> Fog; bool bVolumetric; float G, Extinction, Distance, Density; FColor Albedo; };
	TArray<FSun> Suns;
	TArray<FSky> Skies;
	TArray<FAir> Airs;
	TArray<FFog> Fogs;
	int32 Applied = -1;
	float GrainApplied = 1.f;
	bool bBlurApplied = false;
	float Pain = 0.f, PainApplied = -1.f;
	bool bOff = false, bBegun = false;
};
