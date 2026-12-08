// MW19MantleComponent.h
// Componente independiente de Mantle / Vault estilo MW19.
// Detecta obstáculos mediante trazas geométricas (forward sweep + downward ledge trace + clearance check),
// selecciona automáticamente el tier de altura correspondiente (24/32/48/64/72 in) para Viewmodel (VM) y Cuerpo (TP),
// y ejecuta la traslación suave de la cápsula sincronizada con el clip, con calibración fina de contacto (margen 0,1 cm).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UObject/ObjectKey.h"
#include "MW19MantleComponent.generated.h"

struct FStreamableHandle;

class UAnimSequence;
class UCurveFloat;
class ACharacter;
class UCharacterMovementComponent;

UENUM(BlueprintType)
enum class EMW19MantleTier : uint8
{
	None        UMETA(DisplayName = "None"),
	Low_24      UMETA(DisplayName = "24 in (~61 cm)"),
	LowMed_32   UMETA(DisplayName = "32 in (~81 cm)"),
	Medium_48   UMETA(DisplayName = "48 in (~122 cm)"),
	High_64     UMETA(DisplayName = "64 in (~163 cm)"),
	Extreme_72  UMETA(DisplayName = "72+ in (~183-203 cm)")
};

USTRUCT(BlueprintType)
struct FMantleTierConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Tier")
	EMW19MantleTier Tier = EMW19MantleTier::None;

	// Rango de alturas del obstáculo desde el piso actual hasta el borde superior (cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Tier")
	float MinHeightCm = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Tier")
	float MaxHeightCm = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Tier")
	float NominalHeightCm = 0.f;

	// Duración base de respaldo si el clip no está cargado; si hay clip válido se usa su PlayLength().
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Tier")
	float FallbackDuration = 0.65f;

	// Clips de Viewmodel (brazo izquierdo / base) y mano derecha/cámara (_rhand).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Clips")
	TSoftObjectPtr<UAnimSequence> VMClip;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Clips")
	TSoftObjectPtr<UAnimSequence> VMRHandClip;

	// Clip de cuerpo en tercera persona (TP).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Clips")
	TSoftObjectPtr<UAnimSequence> BodyClip;

	// Variantes opcionales para Vault (pasar por encima de un obstáculo angosto).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Clips")
	TSoftObjectPtr<UAnimSequence> VaultVMClip;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Clips")
	TSoftObjectPtr<UAnimSequence> VaultVMRHandClip;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Clips")
	TSoftObjectPtr<UAnimSequence> VaultBodyClip;

	// Calibración fina de contacto (margen exacto de 0,1 cm respecto de la geometría).
	// Offset de las manos en VM para que apoyen al ras sobre el borde del muro sin atravesar ni flotar.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Calibration")
	FVector VMHandLedgeOffset = FVector(0.f, 0.f, 0.1f);

	// Offset de las manos en TP sobre el borde del muro.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Calibration")
	FVector TPHandLedgeOffset = FVector(0.f, 0.f, 0.1f);

	// Offset vertical de los pies en TP al apoyar encima del obstáculo al terminar (+0,1 cm al ras).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Calibration")
	float TPFootTopOffsetZ = 0.1f;

	// Distancia horizontal desde la cara del muro hasta donde apoya la cápsula al aterrizar encima.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mantle|Calibration")
	float LedgeLandingInsetCm = 18.f;
};

USTRUCT(BlueprintType)
struct FMantleDetectionResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	bool bValid = false;

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	bool bIsVault = false;

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	EMW19MantleTier SelectedTier = EMW19MantleTier::None;

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	float ObstacleHeightCm = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	FVector WallImpactPoint = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	FVector WallNormal = FVector::BackwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	FVector LedgeTopPoint = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	FVector TargetCapsuleLocation = FVector::ZeroVector;

	// Vault: grosor medido del muro (cara de adelante a cara de atrás, cm). TargetCapsuleLocation es el aterrizaje del otro lado.
	UPROPERTY(BlueprintReadOnly, Category = "Mantle")
	float VaultThicknessCm = 0.f;
};

// Quién mueve la cápsula: Full = este equipo (dueño local o servidor de su propio pawn); FollowClient = el servidor de un
// cliente remoto (modo de vuelo y colisión como el cliente, la posición la manda el cliente); Visual = proxies simulados
// (solo reloj y clips para la animación; la posición llega por el movimiento replicado).
enum class EMW19MantleDrive : uint8 { Full, FollowClient, Visual };

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMW19MantleStarted, EMW19MantleTier, Tier, bool, bIsVault);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMW19MantleEnded, EMW19MantleTier, Tier);

UCLASS(ClassGroup = (MW19), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class KEEPER_API UMW19MantleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMW19MantleComponent();

	// ---------------- API PRINCIPAL ----------------
	// Intenta detectar un obstáculo frente al jugador e iniciar el mantle/vault.
	UFUNCTION(BlueprintCallable, Category = "MW19|Mantle")
	bool TryStartMantle();

	// Evalúa si hay un obstáculo válido sin iniciar el mantle.
	UFUNCTION(BlueprintCallable, Category = "MW19|Mantle")
	bool CanMantle(FMantleDetectionResult& OutResult) const;

	// Arranca un mantle ya detectado (en el dueño, o en el servidor con la detección que mandó el cliente).
	bool StartMantle(const FMantleDetectionResult& Detection, EMW19MantleDrive Drive);
	// Proxies simulados: mismo tier y variante, solo animación.
	bool StartMantleVisual(EMW19MantleTier Tier, bool bVault);
	EMW19MantleDrive GetMantleDrive() const { return Drive; }
	// Servidor de un cliente remoto: el cliente avisó que terminó.
	void FinishFromRemote() { if (bIsMantling) FinishMantle(); }
	bool IsVaulting() const { return bIsMantling && bCurrentVault; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	bool IsMantling() const { return bIsMantling; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	UAnimSequence* GetCurrentMantleVMClip() const { return CurrentVMClip; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	UAnimSequence* GetCurrentMantleVMRHandClip() const { return CurrentVMRHandClip; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	UAnimSequence* GetCurrentMantleBodyClip() const { return CurrentBodyClip; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	EMW19MantleTier GetCurrentMantleTier() const { return CurrentTier; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	float GetMantleTimeElapsed() const { return MantleTimeElapsed; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	float GetMantleDuration() const { return ActiveMantleDuration; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	float GetMantleAlpha() const { return ActiveMantleDuration > KINDA_SMALL_NUMBER ? FMath::Clamp(MantleTimeElapsed / ActiveMantleDuration, 0.f, 1.f) : 0.f; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	FVector GetCurrentVMHandOffset() const { return ActiveVMHandOffset; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	FVector GetCurrentTPHandOffset() const { return ActiveTPHandOffset; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	float GetCurrentTPFootOffsetZ() const { return ActiveTPFootOffsetZ; }

	UFUNCTION(BlueprintPure, Category = "MW19|Mantle", meta = (BlueprintThreadSafe))
	const FMantleDetectionResult& GetLastDetectionResult() const { return LastDetection; }

	// Clips de cuerpo de todos los tiers ya cargados (precarga asíncrona en BeginPlay): el cuerpo TP los hornea de a uno por
	// cuadro antes del primer mantle, en vez de todo junto en el cuadro en que se aprieta salto.
	const TArray<TObjectPtr<UAnimSequence>>& GetPreloadedBodyClips() const { return PreloadedBodyClips; }

	UPROPERTY(BlueprintAssignable, Category = "MW19|Mantle")
	FOnMW19MantleStarted OnMantleStarted;

	UPROPERTY(BlueprintAssignable, Category = "MW19|Mantle")
	FOnMW19MantleEnded OnMantleEnded;

	// ---------------- CONFIGURACIÓN DE DETECCIÓN ----------------
	// Canal de colisión para detectar muros y bordes.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

	// Distancia máxima hacia adelante para detectar un muro (cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection", meta = (ClampMin = "20"))
	float MaxDetectionDistance = 95.f;

	// Radio del sweep frontal para detectar el obstáculo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection", meta = (ClampMin = "5"))
	float ForwardSweepRadius = 18.f;

	// Ángulo máximo entre la dirección del jugador y la normal contraria del muro (grados).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection", meta = (ClampMin = "10", ClampMax = "85"))
	float MaxApproachAngleDeg = 55.f;

	// Altura mínima y máxima mantleable (cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection", meta = (ClampMin = "10"))
	float MinMantleHeightCm = 35.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection", meta = (ClampMin = "50"))
	float MaxMantleHeightCm = 215.f;

	// Componente Z mínimo de la normal superior para considerarla superficie caminable.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection", meta = (ClampMin = "0.3", ClampMax = "1.0"))
	float MinWalkableNormalZ = 0.7f;

	// Margen exacto de contacto al ras sobre la superficie (0,1 cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Calibration", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float SurfaceContactMarginCm = 0.1f;

	// Grosor máximo de muro para considerarlo Vault (pasar de largo) en lugar de Climb-On.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Detection", meta = (ClampMin = "10"))
	float MaxVaultThicknessCm = 65.f;

	// Vault: separación (cm) entre la cara de atrás del muro y el borde de la cápsula al aterrizar.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Vault")
	float VaultLandingClearanceCm = 30.f;

	// Vault: caída máxima (cm) del piso del otro lado respecto del piso de partida; más abajo no se cruza (se sube encima).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Vault")
	float MaxVaultDropCm = 150.f;

	// Vault: altura (cm) de la base de la cápsula sobre el borde al pasar por arriba.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Vault")
	float VaultArcClearanceCm = 4.f;

	// ---------------- CURVAS Y TIERS ----------------
	// Curvas opcionales para modular el avance vertical y horizontal (0..1 -> 0..1).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Motion")
	TObjectPtr<UCurveFloat> VerticalMotionCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Motion")
	TObjectPtr<UCurveFloat> HorizontalMotionCurve = nullptr;

	// Velocidad horizontal conservada al terminar un vault/mantle (cm/s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Motion")
	float ExitForwardBoostSpeed = 240.f;

	// Tabla de tiers por altura (24, 32, 48, 64, 72+ in).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Tiers")
	TArray<FMantleTierConfig> MantleTiers;

	// Dibuja trazas de depuración de detección, altura medida y cápsula objetivo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Mantle|Debug")
	bool bDrawDebug = false;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void InitDefaultTiers();
	const FMantleTierConfig* SelectTierForHeight(float HeightCm) const;
	const FMantleTierConfig* FindTierConfig(EMW19MantleTier Tier) const;
	EMW19MantleDrive Drive = EMW19MantleDrive::Full;
	bool bCurrentVault = false;
	// Curvas de avance sacadas del tag_origin del clip de cuerpo (0..1 en 32 tramos): la cápsula sube y avanza al ritmo del
	// clip, así los pies y las manos del cuerpo TP apoyan donde el clip los pone. Vacías = curvas por defecto.
	TArray<float> ClipVCurve, ClipHCurve;
	void BuildClipCurves();
	void BuildClipCurvesUncached();
	// Curvas por clip (las 33 muestras del tag_origin con datos crudos se sacaban en cada mantle).
	struct FClipCurveCache { TArray<float> V, H; FVector Travel = FVector::ZeroVector; float A1 = 0.35f, A2 = 0.65f; int32 Mode = -1; };
	TMap<FObjectKey, FClipCurveCache> CurveCache;
	// Precarga asíncrona de los clips de todos los tiers (antes LoadSynchronous en el cuadro del salto: tirón de 3 clips).
	void PreloadClips();
	void OnClipsPreloaded();
	TSharedPtr<FStreamableHandle> PreloadHandle;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> PreloadedClips;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> PreloadedBodyClips;
	// Velocidad con que se llegó al borde (cm/s, hacia el muro) y lugar libre hasta el muro (cm): la cápsula sigue un poco con
	// esa inercia en vez de frenar en seco al empezar (cg_mantleEntryCarry).
	float EntrySpeed = 0.f;
	float EntryGap = 0.f;
	float EntryCarry(float Time) const;
	float SampleCurve(const TArray<float>& Curve, float Alpha) const;
	float SavedMaxFlySpeed = -1.f;
	// Vault: tramos del alfa en que la cápsula ya está arriba del borde (sale del pico del tag_origin del clip; si no, 0,35/0,65)
	// y avance horizontal (cm, sobre la dirección al aterrizaje) al empezar y al terminar de pasar por arriba.
	float VaultA1 = 0.35f, VaultA2 = 0.65f;
	float VaultH1 = 0.f, VaultH2 = 0.f, VaultHL = 1.f, VaultApexZ = 0.f;
	FVector VaultPos(float Alpha) const;
public:
	// Desplazamiento total del tag_origin del clip de cuerpo (cm, X adelante / Z arriba) para el log.
	FVector ClipRootTravel = FVector::ZeroVector;
private:
	void FinishMantle();
	void UpdateCapsuleTransform(float Alpha);

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> OwnerMovement = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CurrentVMClip = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CurrentVMRHandClip = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CurrentBodyClip = nullptr;

	bool bIsMantling = false;
	EMW19MantleTier CurrentTier = EMW19MantleTier::None;
	FMantleDetectionResult LastDetection;

	float MantleTimeElapsed = 0.f;
	float ActiveMantleDuration = 0.65f;
	FVector MantleStartLocation = FVector::ZeroVector;
	FVector MantleLedgeApexLocation = FVector::ZeroVector;
	FVector MantleTargetLocation = FVector::ZeroVector;
	FVector MantleForwardDir = FVector::ForwardVector;

	FVector ActiveVMHandOffset = FVector(0.f, 0.f, 0.1f);
	FVector ActiveTPHandOffset = FVector(0.f, 0.f, 0.1f);
	float ActiveTPFootOffsetZ = 0.1f;

	ECollisionEnabled::Type SavedCollisionEnabled = ECollisionEnabled::QueryAndPhysics;
	FVector LastCapsulePos = FVector::ZeroVector;
	FVector LastCapsuleVel = FVector::ZeroVector;
	bool bSavedCollisionCaptured = false;
};
