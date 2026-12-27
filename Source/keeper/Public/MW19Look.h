#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MW19Look.generated.h"

class APostProcessVolume;
class UDirectionalLightComponent;
class USkyLightComponent;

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

private:
	void Apply(int32 Look);

	UPROPERTY() TObjectPtr<APostProcessVolume> Volume;
	struct FSun { TWeakObjectPtr<UDirectionalLightComponent> Light; float Intensity, Indirect, Temperature; bool bUseTemperature; };
	struct FSky { TWeakObjectPtr<USkyLightComponent> Light; float Intensity; };
	TArray<FSun> Suns;
	TArray<FSky> Skies;
	int32 Applied = -1;
	float Pain = 0.f, PainApplied = -1.f;
	bool bOff = false, bBegun = false;
};
