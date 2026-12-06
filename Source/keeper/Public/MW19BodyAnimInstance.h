// MW19BodyAnimInstance.h
// Animación del cuerpo de tercera persona (lo que ven los demás jugadores, y la sombra/reflejo propios).
//
// Evaluación nativa (sin AnimGraph): cada cuadro arma la pose por nombre de hueso, así sirve para cualquier agente de IW
// (white_dummy, red_dummy...) aunque cada uno tenga su propio esqueleto.
//   1. Locomoción por postura (de pie / agachado / cuerpo a tierra), cada una con su idle y sus andares en 8 direcciones,
//      mezcladas por velocidad y dirección, con la fase sincronizada y la velocidad de reproducción sacada del avance real
//      de cada clip (tag_origin). Las posturas se funden entre sí.
//   1b. Salto: despegue -> en el aire (bucle) -> aterrizaje, quieto o corriendo en 8 direcciones.
//   2. ADS: aditivo del arma (iw9_mp_addoff_ar_<arma>_ads) pesado con la entrada/salida de ADS.
//   3. Acciones de torso (disparo, recarga normal/vacía, inspect, subir arma): reemplazan los huesos que trae el clip, con
//      fundido de entrada/salida.
//   4. Pitch de la mira repartido en la columna y el cuello.
// Búsqueda de clips por prioridad: wm_ (world model) -> iw9_mp_ -> iw8 (sdr_mp_ / mp_) -> vm_ del arma (solo dedos).
//   5. Muerte: clip según postura, zona del impacto y dirección del tiro (sdr_mp_exposed_*_death*, sdr_mp_strafe_jog_*_death*,
//      sdr_mp_death_inair_*), sobre todo el cuerpo y con el avance de tag_origin. El dueño pasa a ragdoll al rato (MW19Ragdoll).
// Malla del cuerpo en primera persona: otra instancia con SetPoseSource copia la pose (sin el pitch de la mira) y arquea hacia
// atrás la columna de arriba, el cuello y los brazos (truco de IW) para que el dueño vea piernas y abdomen enteros sin que el
// pecho, los brazos ni el cuello entren en cámara.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "MW19BodyAnimInstance.generated.h"

class UAnimSequence;
class AMW19Character;

// Acción de tercera persona (lo que se replica a los demás jugadores).
UENUM(BlueprintType)
enum class EMW19TPAction : uint8
{
	None,
	Reload,
	ReloadEmpty,
	Inspect,
	Raise,
	Lower
};

// Postura del cuerpo (replicada en FMW19TPAnimState).
UENUM(BlueprintType)
enum class EMW19TPStance : uint8
{
	Stand,
	Crouch,
	Prone
};

// Estado de tercera persona que el dueño manda al servidor y el servidor replica a los demás (COND_SkipOwner).
USTRUCT(BlueprintType)
struct FMW19TPAnimState
{
	GENERATED_BODY()

	// Última acción de torso y un contador que cambia cada vez que empieza una (así se repite la misma acción).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") EMW19TPAction Action = EMW19TPAction::None;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") uint8 ActionSeq = 0;
	// +1 por cada disparo.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") uint8 FireCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") bool bAiming = false;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") bool bSprinting = false;
	// Agachado (también deslizando) o cuerpo a tierra. El salto no va acá: los demás lo ven por el modo de movimiento replicado.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") EMW19TPStance Stance = EMW19TPStance::Stand;

	bool operator==(const FMW19TPAnimState& O) const
	{
		return Action == O.Action && ActionSeq == O.ActionSeq && FireCount == O.FireCount && bAiming == O.bAiming && bSprinting == O.bSprinting
			&& Stance == O.Stance;
	}
	bool operator!=(const FMW19TPAnimState& O) const { return !(*this == O); }
};

// Zona de la muerte (elige el clip): cabeza, torso, pierna o brazo de cada lado (los brazos usan los clips de torso).
UENUM()
enum class EMW19DeathZone : uint8
{
	Head,
	Torso,
	LegLeft,
	LegRight,
	ArmLeft,
	ArmRight
};

// Lo que hace falta para la muerte de un cuerpo (se replica con el multicast de la muerte del personaje).
USTRUCT()
struct FMW19DeathInfo
{
	GENERATED_BODY()

	UPROPERTY() EMW19TPStance Stance = EMW19TPStance::Stand;
	UPROPERTY() bool bInAir = false;
	UPROPERTY() EMW19DeathZone Zone = EMW19DeathZone::Torso;
	// Dirección en la que viajaba la bala (mundo) y punto / hueso del impacto.
	UPROPERTY() FVector_NetQuantizeNormal ShotDir = FVector::BackwardVector;
	UPROPERTY() FVector_NetQuantize HitPoint = FVector::ZeroVector;
	UPROPERTY() FName HitBone;
	// Velocidad del cuerpo al morir (mundo, cm/s): corriendo usa los clips de muerte del jog.
	UPROPERTY() FVector_NetQuantize10 Velocity = FVector::ZeroVector;
	// Para que todas las máquinas elijan la misma variante.
	UPROPERTY() uint8 Variant = 0;

	// Zona de muerte a partir de la zona de daño y el hueso (lado _le / _ri).
	static EMW19DeathZone ZoneFromHit(uint8 WeaponHitZone, FName Bone);
};

// Clip muestreado a cuadros fijos (pose local por hueso), independiente del esqueleto.
struct FMW19BakedClip
{
	FString Name;
	float FrameRate = 30.f;
	int32 NumFrames = 0;
	TArray<FName> Bones;
	TArray<FTransform> Frames;      // NumFrames * Bones.Num()
	FVector RootMotion = FVector::ZeroVector; // avance de tag_origin en todo el clip (espacio del componente)
	bool bAdditive = false;
	float GetLength() const { return NumFrames > 1 ? float(NumFrames - 1) / FrameRate : 0.f; }
};

struct FMW19BodyAnimInstanceProxy : public FAnimInstanceProxy
{
	FMW19BodyAnimInstanceProxy() {}
	FMW19BodyAnimInstanceProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FTransform> Pose; // espacio local, índice de hueso de la malla
};

UCLASS(Transient, NotBlueprintable)
class UMW19BodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// Carpeta con los clips de tercera persona importados (cg_importWeaponAnims sobre el cuerpo).
	UPROPERTY(EditAnywhere, Category = "MW19|Body")
	FString ClipFolder = TEXT("/Game/_main/placeholder/anim/tp");

	// Pose local final (la copia el proxy para evaluar).
	const TArray<FTransform>& GetPose() const { return Pose; }
	// Pose antes de girar la columna con el pitch de la mira (la usa la malla de primera persona).
	const TArray<FTransform>& GetPoseWithoutPitch() const { return PoseNoPitch; }

	// Malla del cuerpo en primera persona: no anima por su cuenta, copia la pose de Source (misma malla) y le aplica el arco
	// hacia atrás de la columna, el cuello y los brazos (ApplyFPArch). Source tiene que actualizarse antes (prerequisito de tick).
	void SetPoseSource(UMW19BodyAnimInstance* Source);

	// Muerte: elige el clip (postura, zona, dirección del tiro, corriendo o en el aire) y lo reproduce sobre todo el cuerpo.
	// Devuelve el nombre del clip ("" si no hay ninguno: el dueño pasa directo a ragdoll).
	FString PlayDeath(const FMW19DeathInfo& Info);
	void StopDeath();
	bool IsPlayingDeath() const { return Death.Clip != nullptr; }
	float GetDeathClipLength() const { return Death.Clip ? Death.Clip->GetLength() : 0.f; }

	// Para el dummy: sin personaje, solo idle.
	void SetStaticIdle(bool b) { bStaticIdle = b; }
	// Para el dummy como maniquí de pruebas (cg_dummyStance / cg_dummyMove / cg_dummyAir): estado, velocidad (cm/s, en ejes del
	// actor) y caída forzados en vez de los del personaje.
	void SetDebugInputs(const FMW19TPAnimState& State, const FVector& LocalVelocity, bool bInAir)
	{
		DebugState = State; DebugVelocity = LocalVelocity; bDebugFalling = bInAir;
	}

	// Diagnóstico para el log ([TPANIM]).
	FString DescribeState() const;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FMW19BodyAnimInstanceProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }

private:
	struct FLayer
	{
		const FMW19BakedClip* Clip = nullptr;
		float Time = 0.f;
		float Weight = 0.f;
		float FadeIn = 0.12f;
		float FadeOut = 0.2f;
		bool bLoop = false;
		bool bFingersOnly = false;
		float Kill = -1.f; // >= 0: reemplazado por un disparo nuevo, se apaga (1 -> 0 en 0,1 s)
	};

	const FMW19BakedClip* FindClip(const TArray<FString>& Candidates, bool bAdditive = false);
	const FMW19BakedClip* FindAction(const FString& Suffix, const FString& WeaponKey);
	const FMW19BakedClip* BakeSequence(UAnimSequence* Seq, bool bAdditive);
	const TArray<int32>& GetBoneMap(const FMW19BakedClip* Clip);
	void ApplyClip(const FMW19BakedClip* Clip, float Time, float Weight, bool bFingersOnly = false, bool bUpperOnly = false);
	void ApplyAdditive(const FMW19BakedClip* Clip, float Weight, float Time = 0.f);
	void ApplyPitch(float PitchDeg);
	FQuat GetComponentRotation(int32 Bone) const;
	void StartAction(EMW19TPAction Action, const FString& WeaponKey);
	void StartFire(bool bADS, const FString& WeaponKey);
	FString GetWeaponKey() const;
	void InitClips();
	bool UpdateFromSource();
	// Arco de primera persona (truco de IW): dobla hacia atrás j_spineupper, j_spine4 (y sus ayudantes j_proc_*) y j_neck, y
	// lleva los brazos atrás y abajo, detrás de la cámara. cg_fpArch* lo calibra.
	void ApplyFPArch();
	FTransform GetComponentTransformCS(int32 Bone) const;
	void AimBone(int32 Bone, int32 Child, const FVector& DirCS);
	const FMW19BakedClip* PickDeathClip(const FMW19DeathInfo& Info, int32 HitNumpad, int32 RunNumpad);

	// Juego de locomoción de una postura: idle + hasta 3 andares x 8 direcciones (numpad de IW).
	struct FStanceSet
	{
		const FMW19BakedClip* Idle = nullptr;
		const FMW19BakedClip* Gaits[3][8] = {};
		float Speed[3][8] = {};
		int32 NumGaits = 0;
		float Phase = 0.f;
		float IdleTime = 0.f;
	};
	void LoadStance(FStanceSet& Set, const TArray<FString>& IdleNames, const TArray<FString>& GaitPrefixes, const float* FallbackSpeeds);
	// Arma en Pose la locomoción de una postura (idle + andares). SprintW solo la usa la postura de pie (andar 3).
	void ApplyStance(FStanceSet& Set, float Dt, float SprintW, bool bAdvancePhase);
	// Clip por dirección (numpad) con candidatos en orden de prioridad (iw9 -> iw8 -> sdr).
	const FMW19BakedClip* FindDirClip(const TArray<FString>& Prefixes, int32 Numpad);

	UPROPERTY(Transient)
	TObjectPtr<AMW19Character> Character;

	TArray<FTransform> Pose;
	TArray<FTransform> RefPose;
	TArray<int32> Parents;
	TMap<FString, TSharedPtr<FMW19BakedClip>> ClipCache;   // por nombre de asset ("" = no existe)
	TMap<const FMW19BakedClip*, TArray<int32>> BoneMaps;
	TSet<FName> FingerBones;

	// Locomoción por postura (de pie: walk/run/sprint; agachado: walk/jog; cuerpo a tierra: arrastrarse).
	FStanceSet Stances[3];
	float StanceW[3] = { 1.f, 0.f, 0.f };
	TArray<FTransform> StanceAcc;
	TArray<FTransform> PoseNoPitch;

	// Salto: despegue / aire (bucle) / aterrizaje, quieto (índice 8) o corriendo (0-7 = dirección).
	const FMW19BakedClip* JumpTakeoff[9] = {};
	const FMW19BakedClip* JumpAir[9] = {};
	const FMW19BakedClip* JumpLand[9] = {};
	bool bWasFalling = false;
	float AirTime = 0.f;
	bool bJumped = false;
	float AirW = 0.f;
	int32 AirDir = 8;      // 8 = quieto
	FLayer Land;

	// Copia de pose (malla de primera persona).
	TWeakObjectPtr<UMW19BodyAnimInstance> PoseSource;
	// Arco de primera persona: índices resueltos al inicializar.
	int32 ArchSpineUpper = INDEX_NONE;
	int32 ArchSpine4 = INDEX_NONE;
	int32 ArchNeck = INDEX_NONE;
	TArray<int32> ArchHelpers;               // j_proc_spineupperlift y compañía si no cuelgan de j_spine4
	int32 ClavBones[2] = { INDEX_NONE, INDEX_NONE };
	int32 ArmBones[2][3] = { { INDEX_NONE, INDEX_NONE, INDEX_NONE }, { INDEX_NONE, INDEX_NONE, INDEX_NONE } }; // hombro, codo, muñeca (le, ri)
	TArray<bool> UpperBody;   // hueso de la mitad de arriba (j_spineupper para arriba): ahí mandan las acciones
	float ADSAlpha = 0.f;
	float SprintAlpha = 0.f;
	float SmoothedSpeed = 0.f;
	float SmoothedPitch = 0.f;
	FVector SmoothedDir = FVector::ForwardVector;

	FLayer Action;
	FLayer Death;
	int32 DeathOriginTrack = INDEX_NONE;     // pista de tag_origin del clip de muerte (el cuerpo se desplaza al caer)
	TArray<FLayer, TInlineAllocator<4>> FireLayers; // disparos aditivos superpuestos (uno por tiro)
	EMW19TPAction CurrentAction = EMW19TPAction::None;
	uint8 LastActionSeq = 0;
	uint8 LastFireCount = 0;
	FString LastWeaponKey;
	bool bStaticIdle = false;
	FMW19TPAnimState DebugState;
	FVector DebugVelocity = FVector::ZeroVector;
	bool bDebugFalling = false;
	bool bInitialized = false;
	float LogTimer = 0.f;
};
