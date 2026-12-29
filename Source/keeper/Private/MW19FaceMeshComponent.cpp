// MW19FaceMeshComponent.cpp — ver el header.
#include "MW19FaceMeshComponent.h"
#include "keeper.h"
#include "MW19BodyAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectIterator.h"

static TAutoConsoleVariable<int32> CVarFace(TEXT("cg_face"), 1,
	TEXT("Animación de la cara: 0 = quieta, 1 = estados de ánimo, pestañeo y la actuación de los clips del menú."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFaceDistance(TEXT("cg_faceDistance"), 3000.f,
	TEXT("Hasta qué distancia de la cámara (cm, con la vista sin zoom) se anima la cara de los demás."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFaceMood(TEXT("cg_faceMood"), -1,
	TEXT("Pruebas: fuerza un estado en todas las caras (0 quieto, 1 apuntar, 2 disparar, 3 recargar, 4 correr, 5 dolor, 6 furia, 7 muerto). -1 = el que toque."), ECVF_Default);

struct FMW19FaceClip
{
	FString Name;
	TSharedPtr<FMW19BakedClip> Data;
	TArray<FVector> Ref;		// lugar de cada hueso en reposo, en la cabeza con la que se importó
	bool bBlinks = false;
};

namespace MW19Face
{
	const TCHAR* Folder = TEXT("/Game/_main/placeholder/anim/face");
	TMap<FString, TSharedPtr<FMW19FaceClip>> Library;
	TArray<const FMW19FaceClip*> Moods[(int32)EMW19Mood::Num];

	// Pestañeo suelto: el tramo de iw9_mp_facial_idle_1 que cierra y abre los ojos, contra el cuadro anterior a que empiece.
	const FMW19FaceClip* BlinkClip = nullptr;
	constexpr int32 BlinkFrom = 22, BlinkTo = 35;

	bool IsLid(const FName Bone)
	{
		const FString N = Bone.ToString();
		return N.StartsWith(TEXT("j_eye_lid")) || N.StartsWith(TEXT("j_eyelash")) || N.StartsWith(TEXT("j_eyelidbulge"));
	}

	const FMW19FaceClip* Load(const FString& Name)
	{
		if (const TSharedPtr<FMW19FaceClip>* Found = Library.Find(Name)) return Found->Get();
		TSharedPtr<FMW19FaceClip>& Slot = Library.Add(Name);
		const FString Path = FString(Folder) / Name;
		UAnimSequence* Seq = FPackageName::DoesPackageExist(Path) ? LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
		TMap<FString, TSharedPtr<FMW19BakedClip>> Baked;
		if (!Seq || !UMW19BodyAnimInstance::BakeSequence(Baked, Seq, false)) return nullptr;
		Slot = MakeShared<FMW19FaceClip>();
		Slot->Name = Name;
		Slot->Data = Baked.CreateIterator().Value();
		const FReferenceSkeleton& R = Seq->GetSkeleton()->GetReferenceSkeleton();
		const FMW19BakedClip& D = *Slot->Data;
		for (const FName& B : D.Bones) Slot->Ref.Add(R.GetRefBonePose()[R.FindBoneIndex(B)].GetLocation());
		// ¿Pestañea? El párpado de arriba se aparta más de 18° de donde está casi siempre.
		const int32 Lid = D.Bones.Find(TEXT("j_eyelash_top_le"));
		if (Lid != INDEX_NONE && D.NumFrames > 10)
		{
			const FQuat First = D.Key(0, Lid).GetRotation();
			TArray<float> Turn;
			for (int32 F = 0; F < D.NumFrames; ++F) Turn.Add(FMath::RadiansToDegrees(First.AngularDistance(D.Key(F, Lid).GetRotation())));
			TArray<float> Sorted = Turn;
			Sorted.Sort();
			const float Usual = Sorted[Sorted.Num() / 2];
			Slot->bBlinks = Turn.ContainsByPredicate([Usual](float T) { return FMath::Abs(T - Usual) > 18.f; });
		}
		return Slot.Get();
	}
}

void UMW19FaceMeshComponent::LoadFaces()
{
	using namespace MW19Face;
	if (Moods[0].Num() > 0) return;	// una vez por sesión: las cabezas guardan punteros a los clips
	const double T0 = FPlatformTime::Seconds();
	const TCHAR* Stem[(int32)EMW19Mood::Num] = { TEXT("idle"), TEXT("aim"), TEXT("fire_ads"), TEXT("reload"), TEXT("run"), TEXT("pain"), TEXT("angry"), TEXT("death") };
	int32 Num = 0;
	for (int32 M = 0; M < (int32)EMW19Mood::Num; ++M)
	{
		for (int32 V = 1; V <= 3; ++V)
		{
			if (const FMW19FaceClip* C = Load(FString::Printf(TEXT("iw9_mp_facial_%s_%d"), Stem[M], V))) { Moods[M].Add(C); ++Num; }
		}
	}
	BlinkClip = Load(TEXT("iw9_mp_facial_idle_1"));
	UE_LOG(LogKeeper, Display, TEXT("[FACE] %d clips de la cara en %.0f ms"), Num, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void UMW19FaceMeshComponent::Follow(USkeletalMeshComponent* InBody)
{
	if (LeaderPoseComponent.IsValid()) SetLeaderPoseComponent(nullptr);
	if (Body.Get() != InBody || !BodyDone.IsValid())
	{
		if (Body.IsValid() && BodyDone.IsValid()) Body->UnregisterOnBoneTransformsFinalizedDelegate(BodyDone);
		Body = InBody;
		BodyDone = InBody ? InBody->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateWeakLambda(this, [this]() { RefreshBoneTransforms(); }))
			: FDelegateHandle();
	}
	bUseAttachParentBound = true;	// la cabeza se dibuja y proyecta sombra siempre que lo haga el cuerpo
	PrimaryComponentTick.bCanEverTick = false;
	SetComponentTickEnabled(false);	// la mueve el cuerpo, no su propio tick
	BlinkIn = FMath::FRandRange(0.5f, 4.f);
	RefreshBoneTransforms();
}

void UMW19FaceMeshComponent::OnUnregister()
{
	if (Body.IsValid() && BodyDone.IsValid()) Body->UnregisterOnBoneTransformsFinalizedDelegate(BodyDone);
	BodyDone.Reset();
	Super::OnUnregister();
}

void UMW19FaceMeshComponent::SetPerformance(const UAnimSequence* BodyClip)
{
	Performance = BodyClip ? MW19Face::Load(BodyClip->GetName()) : nullptr;
}

void UMW19FaceMeshComponent::BuildMap()
{
	const USkeletalMesh* M = GetSkeletalMeshAsset();
	const USkeletalMesh* B = Body.IsValid() ? Body->GetSkeletalMeshAsset() : nullptr;
	if (MapMesh.Get() == M && MapBody.Get() == B && Local.Num() == M->GetRefSkeleton().GetNum()) return;
	MapMesh = M;
	MapBody = B;
	const FReferenceSkeleton& R = M->GetRefSkeleton();
	Local = R.GetRefBonePose();
	From = Local;
	Tracks.Reset();
	Clip = nullptr;
	Playing = EMW19Mood::Num;
	BodyBone.SetNum(R.GetNum());
	for (int32 I = 0; I < R.GetNum(); ++I) BodyBone[I] = B ? B->GetRefSkeleton().FindBoneIndex(R.GetBoneName(I)) : INDEX_NONE;
}

const TArray<UMW19FaceMeshComponent::FTrack>& UMW19FaceMeshComponent::TracksOf(const FMW19FaceClip* C)
{
	if (const TArray<FTrack>* Found = Tracks.Find(C)) return *Found;
	TArray<FTrack>& Out = Tracks.Add(C);
	const FReferenceSkeleton& R = GetSkeletalMeshAsset()->GetRefSkeleton();
	for (int32 T = 0; T < C->Data->Bones.Num(); ++T)
	{
		const int32 I = R.FindBoneIndex(C->Data->Bones[T]);
		const bool bFace = I != INDEX_NONE && BodyBone[I] == INDEX_NONE;	// los compartidos los manda el cuerpo
		Out.Add({ bFace ? I : INDEX_NONE, bFace ? R.GetRefBonePose()[I].GetLocation() - C->Ref[T] : FVector::ZeroVector });
	}
	return Out;
}

void UMW19FaceMeshComponent::Play(const FMW19FaceClip* C, const float Start, const float Blend)
{
	Clip = C;
	Time = Start;
	From = Local;
	BlendTime = 0.f;
	BlendLen = Blend;
}

bool UMW19FaceMeshComponent::IsNear() const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!Cam) return true;
	// Con la mira puesta se ve más de cerca: cuenta el tamaño en pantalla.
	const float Zoom = 1.f / FMath::Max(FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Cam->GetFOVAngle(), 5.f, 150.f) * 0.5f)), 0.05f);
	return FVector::Dist(Cam->GetCameraLocation(), Body.IsValid() ? Body->Bounds.Origin : GetComponentLocation()) < CVarFaceDistance.GetValueOnGameThread() * FMath::Max(Zoom, 1.f);
}

void UMW19FaceMeshComponent::Animate(const float Dt)
{
	using namespace MW19Face;
	const int32 Forced = CVarFaceMood.GetValueOnGameThread();
	const EMW19Mood Want = Forced >= 0 ? (EMW19Mood)FMath::Min(Forced, (int32)EMW19Mood::Num - 1) : Mood;
	if (Performance && Forced < 0)
	{
		if (Clip != Performance) Play(Performance, 0.f, Clip ? 0.25f : 0.f);
		Time = Body.IsValid() ? Body->GetPosition() : Time + Dt;
	}
	else
	{
		const TArray<const FMW19FaceClip*>& List = Moods[(int32)Want];
		if (List.Num() == 0) return;
		Time += Dt;
		const bool bEnd = Clip && Time >= Clip->Data->GetLength() && Want != EMW19Mood::Dead;
		if (Playing != Want || !Clip)
		{
			// Dos caras quietas nunca arrancan en el mismo cuadro.
			const FMW19FaceClip* C = List[FMath::RandHelper(List.Num())];
			const bool bLoop = Want != EMW19Mood::Pain && Want != EMW19Mood::Dead && Want != EMW19Mood::Reload;
			const float Blend = Want == EMW19Mood::Pain ? 0.05f : Want == EMW19Mood::Fire ? 0.08f : Want == EMW19Mood::Dead ? 0.2f : 0.25f;
			Play(C, bLoop ? FMath::FRand() * C->Data->GetLength() : 0.f, Clip ? Blend : 0.f);
			Playing = Want;
		}
		else if (bEnd)
		{
			const FMW19FaceClip* C = List[FMath::RandHelper(List.Num())];
			if (C == Clip) Time = FMath::Fmod(Time, FMath::Max(Clip->Data->GetLength(), 0.01f));
			else Play(C, 0.f, 0.2f);
		}
	}

	const FMW19BakedClip& D = *Clip->Data;
	const TArray<FTrack>& Map = TracksOf(Clip);
	const float F = FMath::Clamp(Time * D.FrameRate, 0.f, float(D.NumFrames - 1));
	const int32 F0 = FMath::FloorToInt(F), F1 = FMath::Min(F0 + 1, D.NumFrames - 1);
	BlendTime += Dt;
	const float W = BlendLen > 0.f ? FMath::SmoothStep(0.f, 1.f, FMath::Min(BlendTime / BlendLen, 1.f)) : 1.f;
	// Lo que este clip no toca vuelve a su lugar de reposo.
	const TArray<FTransform>& Rest = GetSkeletalMeshAsset()->GetRefSkeleton().GetRefBonePose();
	Local = Rest;
	for (int32 T = 0; T < Map.Num(); ++T)
	{
		if (Map[T].Bone == INDEX_NONE) continue;
		FTransform& L = Local[Map[T].Bone];
		L.Blend(D.Key(F0, T), D.Key(F1, T), F - F0);
		L.AddToTranslation(Map[T].Offset);
	}
	if (!Clip->bBlinks && Playing != EMW19Mood::Dead) Blink(Dt);
	if (W < 1.f) for (int32 I = 0; I < Local.Num(); ++I) { const FTransform To = Local[I]; Local[I].Blend(From[I], To, W); }
}

void UMW19FaceMeshComponent::Blink(const float Dt)
{
	using namespace MW19Face;
	if (!BlinkClip) return;
	if (BlinkTime < 0.f)
	{
		if ((BlinkIn -= Dt) > 0.f) return;
		BlinkTime = 0.f;
		BlinkIn = FMath::FRand() < 0.15f ? 0.12f : FMath::FRandRange(2.2f, 5.5f);	// a veces dos seguidos
	}
	BlinkTime += Dt;
	const FMW19BakedClip& D = *BlinkClip->Data;
	const float F = BlinkFrom + BlinkTime * D.FrameRate;
	if (F >= BlinkTo) { BlinkTime = -1.f; return; }
	const int32 F0 = FMath::FloorToInt(F);
	const TArray<FTrack>& Map = TracksOf(BlinkClip);
	for (int32 T = 0; T < Map.Num(); ++T)
	{
		if (Map[T].Bone == INDEX_NONE || !IsLid(D.Bones[T])) continue;
		FTransform K;
		K.Blend(D.Key(F0, T), D.Key(F0 + 1, T), F - F0);
		const FTransform Open = D.Key(BlinkFrom, T);
		FTransform& L = Local[Map[T].Bone];
		L.AddToTranslation(K.GetLocation() - Open.GetLocation());
		L.SetRotation(L.GetRotation() * Open.GetRotation().Inverse() * K.GetRotation());
	}
}

void UMW19FaceMeshComponent::RefreshBoneTransforms(FActorComponentTickFunction* TickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_Face);
	const USkeletalMesh* M = GetSkeletalMeshAsset();
	if (!M || !Body.IsValid()) { Super::RefreshBoneTransforms(TickFunction); return; }
	if (!IsRegistered() || !GetWorld()) return;
	const FReferenceSkeleton& R = M->GetRefSkeleton();
	if (GetNumComponentSpaceTransforms() != R.GetNum() && !AllocateTransformData()) return;
	BuildMap();
	const float Dt = LastFrame == GFrameCounter ? 0.f : FMath::Min(GetWorld()->GetDeltaSeconds(), 0.1f);
	LastFrame = GFrameCounter;
	if (CVarFace.GetValueOnGameThread() != 0 && IsNear()) Animate(Dt);

	const TArray<FTransform>& In = Body->GetComponentSpaceTransforms();
	TArray<FTransform>& Out = GetEditableComponentSpaceTransforms();
	for (int32 I = 0; I < R.GetNum(); ++I)
	{
		const int32 B = BodyBone[I], Parent = R.GetParentIndex(I);
		if (In.IsValidIndex(B)) Out[I] = In[B];
		else if (Parent == INDEX_NONE) Out[I] = Local[I];
		else FTransform::Multiply(&Out[I], &Local[I], &Out[Parent]);
	}
	bNeedToFlipSpaceBaseBuffers = true;
	FinalizeBoneTransform();
	UpdateBounds();
	MarkRenderDynamicDataDirty();
}

FString UMW19FaceMeshComponent::Describe() const
{
	const UEnum* E = StaticEnum<EMW19Mood>();
	return FString::Printf(TEXT("%s, clip %s %.2f s, pestañea solo %d, mezcla %.2f/%.2f"), *E->GetNameStringByValue((int64)Mood), Clip ? *Clip->Name : TEXT("-"), Time, Clip && Clip->bBlinks, BlendTime, BlendLen);
}
