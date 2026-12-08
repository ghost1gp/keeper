// MW19AudioComponent.h
// Sistema de audio completo estilo Call of Duty (MW19 / MWII - IW8/IW9):
// - Impactos 3D con atenuación logarítmica realista, filtro pasa-bajos (LPF) por distancia y retardo por velocidad del sonido (343 m/s).
// - Bullet crack / whiz-by supersónico cuando un proyectil pasa cerca del oyente.
// - Pasos por superficie (PhysicalMaterial + fallback por nombre de material) con variación anti-metralleta y curvas 3D por postura.
// - Foley de movimiento completo: caminata lenta/ADS, jog, sprint, crouch, prone crawl, salto, aterrizaje escalado, slide (start/loop/stop) y mantle por tier.
// - Capa paralela de Gear Foley (equipo táctico/chaleco) modulada por velocidad.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "MW19AudioComponent.generated.h"

class USoundBase;
class USoundAttenuation;
class UAudioComponent;

UENUM(BlueprintType)
enum class EMW19AudioSurface : uint8
{
	Concrete,
	Dirt,
	Grass,
	Wood,
	Metal,
	Water,
	Glass,
	Flesh,
	Gravel,
	Sand,
	Mud,
	Carpet,
	Plaster,
	Brick,
	Cloth
};

UENUM(BlueprintType)
enum class EMW19AudioGait : uint8
{
	WalkSlowADS,
	Walk,
	Jog,
	Sprint,
	SuperSprint,
	CrouchWalk,
	ProneCrawl
};

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class KEEPER_API UMW19AudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMW19AudioComponent();

	// ---------------- CONFIGURACIÓN BALÍSTICA ----------------
	// Velocidad del sonido en cm/s (343 m/s = 34300 cm/s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Ballistics", meta = (ClampMin = "1000.0"))
	float SpeedOfSoundCmPerSec = 34300.f;

	// Distancia máxima (cm) a la que se escucha un impacto de bala (350 m = 35000 cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Ballistics", meta = (ClampMin = "1000.0"))
	float ImpactMaxDistanceCm = 35000.f;

	// Radio (cm) hasta el cual el impacto conserva todo su brillo (sin LPF).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Ballistics", meta = (ClampMin = "100.0"))
	float ImpactLPFMinRadiusCm = 1500.f;

	// Radio (cm) máximo de LPF (300 m = 30000 cm): a esta distancia suena lejano/apagado (~900 Hz).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Ballistics", meta = (ClampMin = "1000.0"))
	float ImpactLPFMaxRadiusCm = 30000.f;

	// Radio máximo (cm) para detectar que una bala pasó cerca del oyente y disparar bullet crack / whiz-by.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Ballistics", meta = (ClampMin = "50.0"))
	float WhizByDetectRadiusCm = 600.f;

	// ---------------- CONFIGURACIÓN MOVIMIENTO ----------------
	// Distancia (cm) de la traza hacia abajo desde los pies para detectar PhysicalMaterial.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Movement", meta = (ClampMin = "10.0"))
	float FootTraceLengthCm = 55.f;

	// Multiplicador general de volumen de pasos y foley.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Movement", meta = (ClampMin = "0.0"))
	float MasterMovementVolume = 1.f;

	// Multiplicador de la capa paralela de equipo táctico / chaleco (Gear Foley).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Movement", meta = (ClampMin = "0.0"))
	float GearFoleyVolume = 0.75f;

	// ---------------- API PÚBLICA: BALÍSTICA ----------------
	/**
	 * Reproduce el impacto de bala exactamente en Hit.ImpactPoint con atenuación 3D logarítmica,
	 * LPF por distancia, selección por PhysicalMaterial (o fallback por nombre de material)
	 * y retardo físico por velocidad del sonido (distancia al oyente / 34300.f).
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Ballistics")
	void PlayBulletImpactAtLocation(const FHitResult& Hit, FVector MuzzleLocation);

	/**
	 * Evalúa si un segmento de bala [SegmentStart, SegmentEnd] pasó cerca del oyente local
	 * y reproduce el crack supersónico / whiz-by en el punto más cercano de la trayectoria.
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Ballistics")
	void CheckAndPlayBulletWhizBy(const FVector& SegmentStart, const FVector& SegmentEnd, float MaxDetectRadius = -1.f);

	/**
	 * Reproduce directamente un crack supersónico en una posición 3D (útil para disparos de otros jugadores).
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Ballistics")
	void PlayBulletCrackAtLocation(const FVector& Location, float ClosestDistanceCm = 200.f);

	// ---------------- API PÚBLICA: PASOS Y FOLEY ----------------
	/**
	 * Detecta superficie bajo los pies y postura/velocidad actual del personaje, alternando pie izquierdo/derecho,
	 * con variación aleatoria de pitch/volumen y capa paralela de Gear Foley.
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void PlayFootstep();

	/**
	 * Variante explícita de paso indicando el gait/postura y el pie.
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void PlayFootstepWithGait(EMW19AudioGait Gait, bool bLeftFoot = true);

	/**
	 * Despegue de salto (paso de impulso + capa de equipo táctico).
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void PlayJump();

	/**
	 * Aterrizaje escalado por velocidad de caída (FallSpeed en cm/s, positivo).
	 * Incluye impacto de superficie + capa de equipo/chaleco proporcional al golpe.
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void PlayLand(float FallSpeed);

	/**
	 * Inicia el audio de deslizamiento: start por superficie + loop continuo espacializado + foley de equipo.
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void StartSlideAudio();

	/**
	 * Detiene el loop de deslizamiento con fade-out y dispara el stop por superficie + foley de equipo.
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void StopSlideAudio();

	/**
	 * Audio de trepado / vault según Tier (1 = bajo/32in, 2 = medio/48in, 3+ = alto/56in+).
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void PlayMantleAudio(int32 Tier);

	/**
	 * Cambio de postura (agacharse, cuerpo a tierra, levantarse).
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Movement")
	void PlayStanceChangeAudio(bool bToProne, bool bStandingUp);

	// ---------------- UTILIDADES ----------------
	UFUNCTION(BlueprintPure, Category = "MW19|Audio")
	EMW19AudioSurface DetectSurfaceFromHit(const FHitResult& Hit) const;

	UFUNCTION(BlueprintPure, Category = "MW19|Audio")
	EMW19AudioSurface DetectFootSurface(FHitResult& OutHit) const;

	UFUNCTION(BlueprintPure, Category = "MW19|Audio")
	EMW19AudioGait DetectCurrentGait() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	// Perfiles de atenuación 3D generados/configurados en runtime (con caída logarítmica + LPF por distancia).
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> ImpactAttenuation;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> WhizByAttenuation;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> FootstepWalkAttenuation;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> FootstepSprintAttenuation;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> FootstepCrouchAttenuation;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> FootstepProneAttenuation;

	// Loop activo durante el slide.
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SlideLoopComponent;

	bool bNextFootLeft = true;
	bool bSlideActive = false;

	// Estado del frame anterior para detectar eventos de movimiento (jugador local y remotos).
	float StrideAccumCm = 0.f;
	float PeakFallSpeed = 0.f;
	bool bPrevOnGround = true;
	bool bPrevFalling = false;
	bool bPrevSliding = false;
	bool bStateInitialized = false;
	int32 PrevStance = 0; // 0 de pie, 1 agachado, 2 tumbado, 3 slide (sin sonido de postura)
	void TickMovementAudio(float DeltaTime);

	// Anti-metralleta: último índice elegido por grupo.
	TMap<FString, int32> LastVariationMap;

	void InitAttenuationProfiles();
	USoundAttenuation* CreateLogAttenuation(float InnerRadius, float FalloffDistance, float LPFMin, float LPFMax, float LPFMinFreq, float LPFMaxFreq);
	USoundAttenuation* GetAttenuationForGait(EMW19AudioGait Gait) const;

	USoundBase* PickRandomSound(const FString& Folder, const FString& Prefix, int32 MaxVariations, bool bTwoDigitSuffix = true);
	USoundBase* LoadSoundCached(const FString& AssetPath) const;

	bool IsLocallyControlledOwner() const;
	FVector GetListenerLocation() const;
	FVector GetFeetLocation() const;
	float GetOwnerHorizontalSpeed() const;

	void PlayMovementSound(USoundBase* Sound, const FVector& Location, float Volume, float Pitch, USoundAttenuation* Attenuation, bool bForce3D = false) const;
	void PlayGearFoleyLayer(EMW19AudioGait Gait, float IntensityMultiplier = 1.f);
	void SpawnImpactAtPointImmediate(UWorld* World, USoundBase* Sound, const FVector& Point, float Volume, float Pitch) const;
};
