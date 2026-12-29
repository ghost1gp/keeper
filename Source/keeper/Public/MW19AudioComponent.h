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
#include "MW19Combat.h"
#include "MW19HitMarker.h"
#include "MW19AudioComponent.generated.h"

// Resultado de la lectura acústica del entorno alrededor del oyente (techo + 8 rayos horizontales).
USTRUCT(BlueprintType)
struct FMW19AcousticEnv
{
	GENERATED_BODY()

	// Hay techo cerca: habitación / bajo cubierta (usa AtmoInterior y ecos cortos) en vez de cielo abierto (AtmoExterior).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Audio") bool bIndoor = false;
	// 0 = totalmente encerrado, 1 = campo abierto (fracción de rayos que no chocan con nada).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Audio") float Openness = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Audio") float CeilingDistCm = 99999.f;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Audio") float NearestWallCm = 99999.f;
	// Distancia media a las paredes que sí chocaron (tamaño de la sala).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Audio") float MeanWallCm = 99999.f;
	// Retardo del eco de la sala = ida y vuelta a la pared media (s). Eco cercano en interior, lejano en cañón urbano.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Audio") float EchoDelaySec = 0.f;
	// Ganancia sugerida del eco (0-1): sube con el encierro.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Audio") float EchoGain = 0.f;
};

class USoundBase;
class USoundAttenuation;
class UAudioComponent;
class USceneComponent;
class USubmixEffectFilterPreset;
class UMW19BlastLimiterPreset;
class USoundSubmix;
enum class EMW19EquipmentKind : uint8;
enum class EMW19Surface : uint8;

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

	// ---------------- ACÚSTICA: INTERIOR / EXTERIOR ----------------
	// Techo a menos de esta distancia (cm) = interior (mismo criterio que Reflections.IndoorCeilingDistance de las armas).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Acoustics", meta = (ClampMin = "100.0"))
	float IndoorCeilingDistanceCm = 600.f;

	// Alcance (cm) de los 8 rayos horizontales que miden el tamaño de la sala.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Acoustics", meta = (ClampMin = "200.0"))
	float EnvRayLengthCm = 3000.f;

	// Segundos que se reutiliza la lectura del entorno (los rayos no se lanzan en cada paso).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Acoustics", meta = (ClampMin = "0.0"))
	float EnvCacheSec = 0.25f;

	// Volumen base del eco de los impactos (interior: eco cercano; exterior encajonado y lejano: eco lejano).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Acoustics", meta = (ClampMin = "0.0"))
	float ImpactEchoVolume = 0.28f;

	// ---------------- ACÚSTICA: OCLUSIÓN ----------------
	// Un muro entre la fuente y el oyente baja la ganancia entre estos dB (1 pared .. 3+ paredes) y aplica un LPF entre estos Hz.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Occlusion", meta = (ClampMin = "0.0"))
	float OcclusionGainDbMin = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Occlusion", meta = (ClampMin = "0.0"))
	float OcclusionGainDbMax = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Occlusion", meta = (ClampMin = "100.0"))
	float OcclusionLPFMaxHz = 1200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Occlusion", meta = (ClampMin = "100.0"))
	float OcclusionLPFMinHz = 700.f;
	// Los pasos de otros jugadores solo se ocluyen más allá de esta distancia (cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Occlusion", meta = (ClampMin = "0.0"))
	float FarFootstepOcclusionCm = 600.f;

	// ---------------- RESPIRACIÓN / FATIGA / DOLOR ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Breath", meta = (ClampMin = "0.0"))
	float BreathVolume = 0.8f;
	// Segundos de sprint acumulados para llegar a fatiga total (super sprint cuenta 1,6x).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Audio|Breath", meta = (ClampMin = "1.0"))
	float FatigueFullSec = 8.f;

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

	// ---------------- HITMARKERS ----------------
	// Sonido del hitmarker para el que disparó: 2D, claro, con pitch 0,98-1,02. Normal = mp_hit_marker_v2a/c; Headshot = el mismo
	// + capa mrk_headshot; Kill = iw8_killsound_test_141 + el tic (y la capa de headshot si fue a la cabeza).
	// Devuelve cuántas capas sonaron (para el log de pruebas).
	int32 PlayHitMarker(EMW19HitMarker Type);
	// Acento 3D de baja por la cabeza (blt_imp_flesh_kill_head_accent, IW9) en el punto de impacto, con la acústica del resto.
	void PlayKillHeadAccent(const FVector& Where);
	/** Daño recibido por el jugador de esta máquina (2D): carne + golpe + grave, distinto en la cabeza y con poca vida. */
	void PlayDamageTaken(EMW19DamageKind Kind, float Damage, bool bHead, bool bDeathsDoor);
	/** Muerte del jugador de esta máquina. */
	void PlayOwnDeath();
	/** Sonido 2D del jugador de /Game/_main/audio/health. */
	UAudioComponent* PlayHealth(const TCHAR* Name, float Volume, float Pitch = 1.f);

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

	// ---------------- CUERPO A CUERPO ----------------
	/** Golpe al aire (melee_attack_*). En primera persona suena sin espacio; el de los demás, en su lugar. */
	void PlayMeleeSwing(const struct FMW19MeleeStats& S, bool bFirstPerson);
	/** Golpe contra un cuerpo (melee_character_*) o contra el mundo (melee_world_*, según la superficie). */
	void PlayMeleeImpact(const struct FMW19MeleeStats& S, const FVector& Where, EMW19AudioSurface Surface, bool bFlesh, bool bFatal, bool bFirstPerson);

	// ---------------- EQUIPO ARROJADIZO (MW19AudioEquipment.cpp) ----------------
	/** El componente del jugador de esta máquina: es el que oye lo que hacen los objetos del mundo. */
	static UMW19AudioComponent* Local(const UWorld* World);
	/** Un disparo de otro, por capas según la distancia: cerca, mecánica, medio, lejos y muy lejos, con el aire de afuera o de adentro. */
	void PlayRemoteShot(const class UWeaponReceiverDataAsset* Gun, const FVector& Where);
	/** Pique contra una superficie, o quedar quieta / clavada (bRest). */
	void PlayGrenadeTouch(EMW19EquipmentKind Kind, const FVector& Where, EMW19AudioSurface Surface, float Speed, bool bRest);
	/** Pitido del semtex o zumbido del cuchillo, pegado al objeto. Null en los que vuelan callados. */
	UAudioComponent* StartGrenadeLoop(EMW19EquipmentKind Kind, USceneComponent* On);
	void PlayEquipmentPickup(EMW19EquipmentKind Kind);
	/** Un arma que cae al piso o rebota (Speed: cm/s contra la superficie). */
	void PlayWeaponDrop(const class UWeaponReceiverDataAsset* Gun, const FVector& Where, EMW19AudioSurface Surface, float Speed);
	/** Alguien levanta un arma. bOwn: la persona de esta máquina. */
	void PlayWeaponPickup(const class UWeaponReceiverDataAsset* Gun, const FVector& Where, bool bOwn);
	/** Balas juntadas al pasar por encima de un arma igual a la propia. */
	void PlayAmmoPickup();
	/** Explosión por capas: cuerpo, chasquido, graves, escombros, sala o cielo abierto y las colas lejanas. Late: segundos que ya pasaron. */
	void PlayExplosion(EMW19EquipmentKind Kind, const FVector& Where, EMW19Surface Surface, float Late = 0.f);
	/** Un sonido de las manos de otro jugador (la anilla, el brazo), en su lugar. */
	void PlayEquipmentCue(USoundBase* Sound, const FVector& Where, float Volume);
	/** Oído aturdido: Amount apaga el mundo (0..1) y Tone es el pitido de la cegadora. Se llama en cada cuadro; 0, 0 lo saca. */
	void SetDeafness(float Amount, float Tone);

	// ---------------- ACÚSTICA ----------------
	/**
	 * Lee el entorno desde Origin: un rayo hacia arriba (techo) y 8 horizontales. Resultado cacheado EnvCacheSec.
	 * Úsalo al disparar o recibir impactos para elegir AtmoInterior/AtmoExterior y escalar EchoNear/EchoFar.
	 */
	UFUNCTION(BlueprintCallable, Category = "MW19|Audio|Acoustics")
	FMW19AcousticEnv QueryAcousticEnvironment(const FVector& Origin, bool bForceRefresh = false);

	/**
	 * Traza de visibilidad acústica (ECC_Visibility) de la fuente al oyente. Devuelve true si hay geometría en medio y
	 * entrega la ganancia lineal (6-10 dB menos) y el LPF (1200-700 Hz) que corresponden al número de paredes.
	 */
	bool ComputeAcousticObstruction(const FVector& SourceLoc, float& OutGain, float& OutLPFHz, int32* OutBlockers = nullptr) const;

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

	// Explosiones y oído aturdido.
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> BlastNearAttenuation;
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> BlastFarAttenuation;
	UPROPERTY(Transient)
	TObjectPtr<UMW19BlastLimiterPreset> BlastLimiter;
	int32 BlastBusDevice = INDEX_NONE;
	/** SMX_Blast con su limitador puesto. Todas las capas de las explosiones salen por ahí. */
	USoundSubmix* GetBlastBus() { return GetLimitedBus(TEXT("SMX_Blast"), BlastLimiter, BlastBusDevice, 0.95f); }
	USoundSubmix* GetLimitedBus(const TCHAR* Name, TObjectPtr<UMW19BlastLimiterPreset>& Limiter, int32& ForDevice, float Ceiling, float Drive = 1.f, float Dense = 0.f);
	// Disparos de los demás (MW19RemoteFire.cpp).
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> RemoteNearAttenuation;
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> RemoteFarAttenuation;
	UPROPERTY(Transient)
	TObjectPtr<UMW19BlastLimiterPreset> RemoteLimiter;
	int32 RemoteBusDevice = INDEX_NONE;
	UPROPERTY(Transient)
	TObjectPtr<class USoundConcurrency> RemoteShotLimit;
	UPROPERTY(Transient)
	TObjectPtr<class USoundConcurrency> RemoteTailLimit;
	UPROPERTY(Transient)
	TObjectPtr<USubmixEffectFilterPreset> DeafFilter;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> DeafTone;
	bool bDeafFilterOn = false;
	float LastDeafness = 0.f, LastDeafTone = 0.f;
	USoundBase* EquipmentSound(const TCHAR* Group, int32 Max);
	void SpawnWorldSound(USoundBase* Sound, const FVector& Where, float Volume, float Pitch, float Delay, USoundAttenuation* Attenuation, float LpfHz, class USoundConcurrency* Limit = nullptr);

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

	// Lectura del entorno cacheada.
	FMW19AcousticEnv CachedEnv;
	FVector CachedEnvOrigin = FVector(1e9);
	double CachedEnvTime = -100.0;

	// Respiración / fatiga / dolor (solo el jugador local, en 2D).
	float SprintTimeSec = 0.f;
	float NextBreathTime = 0.f;
	float PrevHealth = -1.f;
	float NextPainBreathTime = 0.f;
	float LastPainInitTime = -10.f;
	int32 RecoveryBreathsLeft = 0;
	bool bBreathInhale = true;
	bool bPrevSprinting = false;
	bool bPrevSuperSprint = false;
	bool bPainBreathing = false;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> DeathsDoorLoop;
	void StopDeathsDoor(float FadeSec);
	void TickBreathAudio(float DeltaTime, const class AMW19Character* Char, const class UMW19MovementComponent* Move, bool bSprintingNow, bool bSuperNow);
	void PlayBreath(const TCHAR* Prefix, int32 MaxVars, float Volume, float Pitch = 1.f);
	float ReadOwnerFloat(const TCHAR* PropName, float Default) const;

	// Reproduce con oclusión opcional (LPF por componente + ganancia) y atenuación 3D.
	UAudioComponent* PlaySpatial(USoundBase* Sound, const FVector& Loc, float Volume, float Pitch, USoundAttenuation* Attenuation, bool bOcclude) const;
	void ScheduleImpactSound(USoundBase* Sound, const FVector& Point, float Volume, float Pitch, float DelaySec, bool bOcclude);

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
