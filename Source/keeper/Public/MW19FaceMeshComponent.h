// MW19FaceMeshComponent.h
// Cabeza de un personaje. Los huesos que comparte con el cuerpo (cuello, cabeza) salen de la pose del cuerpo en el momento en que el cuerpo la
// termina, también en ragdoll; los de la cara los mueven los clips de IW (iw9_mp_facial_*), que el Leader Pose dejaba quietos.
//   - En partida: un estado de ánimo por personaje (EMW19Mood), con las variantes de IW y fundido entre unos y otros.
//   - En el menú: el mismo clip que mueve el cuerpo trae la actuación de la cara (mirada, párpados, mandíbula) y va en la misma hora.
//   - Los clips que no pestañean llevan el pestañeo encima (IW hace lo mismo con facial_gesture_blink_1).
#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "MW19FaceMeshComponent.generated.h"

class UAnimSequence;
struct FMW19FaceClip;

UENUM()
enum class EMW19Mood : uint8 { Idle, Aim, Fire, Reload, Run, Pain, Angry, Dead, Num };

UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent))
class UMW19FaceMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	/** Carga los estados de ánimo una sola vez para todos (antes de jugar: vienen del disco). */
	static void LoadFaces();

	/** El cuerpo al que va pegada esta cabeza. */
	void Follow(USkeletalMeshComponent* InBody);
	const USkeletalMeshComponent* GetBody() const { return Body.Get(); }

	void SetMood(EMW19Mood InMood) { Mood = InMood; }
	EMW19Mood GetMood() const { return Mood; }
	/** Menú: la cara del clip del cuerpo (mismo nombre en la carpeta de caras), a la misma hora que el cuerpo. */
	void SetPerformance(const UAnimSequence* BodyClip);
	FString Describe() const;

	virtual void RefreshBoneTransforms(FActorComponentTickFunction* TickFunction = nullptr) override;
	virtual void OnUnregister() override;

private:
	struct FTrack { int32 Bone; FVector Offset; };	// hueso de esta cabeza y la diferencia de proporciones con la cabeza de los clips
	const TArray<FTrack>& TracksOf(const FMW19FaceClip* Clip);
	void BuildMap();
	void Play(const FMW19FaceClip* Clip, float Start, float Blend);
	void Animate(float Dt);
	void Blink(float Dt);
	bool IsNear() const;

	TWeakObjectPtr<USkeletalMeshComponent> Body;
	FDelegateHandle BodyDone;
	TWeakObjectPtr<const USkeletalMesh> MapMesh, MapBody;
	TArray<int32> BodyBone;		// hueso del cuerpo con el mismo nombre
	TMap<const FMW19FaceClip*, TArray<FTrack>> Tracks;
	TArray<FTransform> Local, From;	// pose local de la cara y la que se está fundiendo
	const FMW19FaceClip* Clip = nullptr;
	const FMW19FaceClip* Performance = nullptr;
	float Time = 0.f, BlendTime = 0.f, BlendLen = 0.f, BlinkIn = 2.f, BlinkTime = -1.f;
	EMW19Mood Mood = EMW19Mood::Idle, Playing = EMW19Mood::Num;
	uint64 LastFrame = 0;
};
