// MW19BodyAnimInstance.h
// Animación del cuerpo de tercera persona (lo que ven los demás jugadores, y la sombra/reflejo propios).
//
// Evaluación nativa (sin AnimGraph): cada cuadro arma la pose por nombre de hueso, así sirve para cualquier agente de IW
// (white_dummy, red_dummy...) aunque cada uno tenga su propio esqueleto.
//   1. Locomoción: idle / walk / run / sprint en 8 direcciones (iw9_mp_strafe_*), mezcladas por velocidad y dirección, con
//      la fase sincronizada y la velocidad de reproducción sacada del avance real de cada clip (tag_origin).
//   2. ADS: aditivo del arma (iw9_mp_addoff_ar_<arma>_ads) pesado con la entrada/salida de ADS.
//   3. Acciones de torso (disparo, recarga normal/vacía, inspect, subir arma): reemplazan los huesos que trae el clip, con
//      fundido de entrada/salida.
//   4. Pitch de la mira repartido en la columna y el cuello.
// Búsqueda de clips por prioridad: wm_ (world model) -> iw9_mp_ -> iw8 (sdr_mp_ / mp_) -> vm_ del arma (solo dedos).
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

	bool operator==(const FMW19TPAnimState& O) const
	{
		return Action == O.Action && ActionSeq == O.ActionSeq && FireCount == O.FireCount && bAiming == O.bAiming && bSprinting == O.bSprinting;
	}
	bool operator!=(const FMW19TPAnimState& O) const { return !(*this == O); }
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

	// Para el dummy: sin personaje, solo idle.
	void SetStaticIdle(bool b) { bStaticIdle = b; }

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
	void ApplyClip(const FMW19BakedClip* Clip, float Time, float Weight, bool bFingersOnly = false);
	void ApplyAdditive(const FMW19BakedClip* Clip, float Weight, float Time = 0.f);
	void ApplyPitch(float PitchDeg);
	FQuat GetComponentRotation(int32 Bone) const;
	void StartAction(EMW19TPAction Action, const FString& WeaponKey);
	void StartFire(bool bADS, const FString& WeaponKey);
	FString GetWeaponKey() const;

	UPROPERTY(Transient)
	TObjectPtr<AMW19Character> Character;

	TArray<FTransform> Pose;
	TArray<FTransform> RefPose;
	TArray<int32> Parents;
	TMap<FString, TSharedPtr<FMW19BakedClip>> ClipCache;   // por nombre de asset ("" = no existe)
	TMap<const FMW19BakedClip*, TArray<int32>> BoneMaps;
	TSet<FName> FingerBones;

	// Locomoción: 4 andares x 8 direcciones (numpad de IW: 8 adelante, 6 derecha, 2 atrás, 4 izquierda...).
	const FMW19BakedClip* Idle = nullptr;
	const FMW19BakedClip* Gaits[3][8] = {};
	float GaitSpeed[3][8] = {};
	float LocoPhase = 0.f;
	float ADSAlpha = 0.f;
	float SprintAlpha = 0.f;
	float SmoothedSpeed = 0.f;
	float SmoothedPitch = 0.f;
	FVector SmoothedDir = FVector::ForwardVector;

	FLayer Action;
	TArray<FLayer, TInlineAllocator<4>> FireLayers; // disparos aditivos superpuestos (uno por tiro)
	EMW19TPAction CurrentAction = EMW19TPAction::None;
	uint8 LastActionSeq = 0;
	uint8 LastFireCount = 0;
	FString LastWeaponKey;
	bool bStaticIdle = false;
	bool bInitialized = false;
	float LogTimer = 0.f;
};
