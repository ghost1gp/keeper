// MW19BodyAnimInstance.cpp — ver el header.
#include "MW19BodyAnimInstance.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19MovementComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "WeaponAnimSet.h"
#include "WeaponStats.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarTPAnimLog(TEXT("cg_tpAnimLog"), 0,
	TEXT("1 = escribe [TPANIM] una vez por segundo (velocidad, dirección, pesos de andar, ADS, acción) del cuerpo de tercera persona."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPPitchSign(TEXT("cg_tpPitchSign"), -1.f,
	TEXT("Signo del giro de la columna con el pitch de la mira en el cuerpo de tercera persona."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArchUpper(TEXT("cg_fpArchUpper"), 15.f,
	TEXT("Cuerpo en primera persona: arco hacia atrás en j_spineupper (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArchChest(TEXT("cg_fpArchChest"), 65.f,
	TEXT("Cuerpo en primera persona: arco hacia atrás en j_spine4 y sus ayudantes j_proc_* (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArchNeck(TEXT("cg_fpArchNeck"), 45.f,
	TEXT("Cuerpo en primera persona: arco hacia atrás en j_neck (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArmDown(TEXT("cg_fpArmDown"), 35.f,
	TEXT("Cuerpo en primera persona: los brazos van hacia atrás, inclinados hacia abajo estos grados (-1 = brazos sin tocar)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArmSpread(TEXT("cg_fpArmSpread"), 0.25f,
	TEXT("Cuerpo en primera persona: apertura lateral de los brazos hacia atrás (0 = pegados al eje del cuerpo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPClavBack(TEXT("cg_fpClavBack"), 0.8f,
	TEXT("Cuerpo en primera persona: cuánto se llevan las clavículas (los hombros) hacia atrás (0 = sin tocar, 1 = 45°)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarDeathDirFlip(TEXT("cg_deathDirFlip"), 0,
	TEXT("1 = invierte la convención de dirección de los clips de muerte (_8 = tiro desde adelante)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPPitchScale(TEXT("cg_tpPitchScale"), 1.f,
	TEXT("Escala del pitch de la mira repartido en columna/cuello del cuerpo de tercera persona (1 = todo el ángulo)."), ECVF_Default);

namespace
{
	// Numpad de IW: 8 adelante, 9 adelante-derecha, 6 derecha, 3 atrás-derecha, 2 atrás, 1 atrás-izquierda, 4 izquierda, 7 adelante-izquierda.
	const int32 GNumpad[8] = { 8, 9, 6, 3, 2, 1, 4, 7 };
	// Velocidad de cada andar (cm/s) si el clip no trae el avance de tag_origin (medido en los .seanim: walk 228, run 475, sprint 677).
	const float GStandFallbackSpeed[3] = { 228.6f, 475.f, 677.f };
	const float GCrouchFallbackSpeed[3] = { 120.f, 220.f, 0.f };
	const float GProneFallbackSpeed[3] = { 90.f, 0.f, 0.f };

	bool IsFingerBone(const FString& N)
	{
		return N.Contains(TEXT("index")) || N.Contains(TEXT("mid_")) || N.Contains(TEXT("ring")) || N.Contains(TEXT("pinky"))
			|| N.Contains(TEXT("thumb")) || N.Contains(TEXT("meta"));
	}
}

void FMW19BodyAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
}

bool FMW19BodyAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	if (Pose.Num() == 0)
	{
		Output.ResetToRefPose();
		return true;
	}
	const FBoneContainer& RB = Output.Pose.GetBoneContainer();
	for (FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex())
	{
		const int32 MeshIndex = RB.MakeMeshPoseIndex(I).GetInt();
		Output.Pose[I] = Pose.IsValidIndex(MeshIndex) ? Pose[MeshIndex] : RB.GetRefPoseTransform(I);
	}
	return true;
}

void UMW19BodyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	Character = Cast<AMW19Character>(GetOwningActor());
	bInitialized = false;
}

const FMW19BakedClip* UMW19BodyAnimInstance::BakeSequence(UAnimSequence* Seq, bool bAdditive)
{
	USkeleton* Sk = Seq ? Seq->GetSkeleton() : nullptr;
	if (!Sk) return nullptr;
	const FReferenceSkeleton& R = Sk->GetReferenceSkeleton();
	TArray<FName> Tracks;
	bool bRaw = false;
#if WITH_EDITOR
	if (const IAnimationDataModel* Model = Seq->GetDataModel())
	{
		Model->GetBoneTrackNames(Tracks);
		bRaw = true;
	}
#endif
	if (Tracks.Num() == 0)
	{
		for (const FTrackToSkeletonMap& M : Seq->GetCompressedTrackToSkeletonMapTable()) Tracks.Add(R.GetBoneName(M.BoneTreeIndex));
		bRaw = false;
	}
	TSharedPtr<FMW19BakedClip> Clip = MakeShared<FMW19BakedClip>();
	Clip->Name = Seq->GetName();
	Clip->bAdditive = bAdditive;
	Clip->FrameRate = FMath::Max(float(Seq->GetSamplingFrameRate().AsDecimal()), 1.f);
	Clip->NumFrames = FMath::Max(Seq->GetNumberOfSampledKeys(), 1);
	TArray<int32> SkelIndex;
	int32 OriginTrack = INDEX_NONE;
	for (const FName& T : Tracks)
	{
		const int32 SI = R.FindBoneIndex(T);
		if (SI == INDEX_NONE) continue;
		if (T == TEXT("tag_origin")) OriginTrack = SkelIndex.Num();
		Clip->Bones.Add(T);
		SkelIndex.Add(SI);
	}
	const int32 NB = Clip->Bones.Num();
	Clip->Frames.SetNum(Clip->NumFrames * NB);
	const float Len = Seq->GetPlayLength();
	for (int32 F = 0; F < Clip->NumFrames; ++F)
	{
		const double Time = FMath::Min(double(F) / Clip->FrameRate, double(Len));
		for (int32 B = 0; B < NB; ++B)
		{
			Seq->GetBoneTransform(Clip->Frames[F * NB + B], FSkeletonPoseBoneIndex(SkelIndex[B]), Time, bRaw);
		}
	}
	if (OriginTrack != INDEX_NONE && Clip->NumFrames > 1)
	{
		Clip->RootMotion = Clip->Frames[(Clip->NumFrames - 1) * NB + OriginTrack].GetLocation() - Clip->Frames[OriginTrack].GetLocation();
	}
	const FMW19BakedClip* Out = Clip.Get();
	ClipCache.Add(Seq->GetPathName(), Clip);
	return Out;
}

const FMW19BakedClip* UMW19BodyAnimInstance::FindClip(const TArray<FString>& Candidates, bool bAdditive)
{
	for (const FString& Name : Candidates)
	{
		const FString Path = ClipFolder / Name;
		if (const TSharedPtr<FMW19BakedClip>* Cached = ClipCache.Find(Path))
		{
			if (Cached->IsValid()) return Cached->Get();
			continue;
		}
		UAnimSequence* Seq = FPackageName::DoesPackageExist(Path) ? LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
		if (!Seq)
		{
			ClipCache.Add(Path, nullptr);
			continue;
		}
		const FMW19BakedClip* Clip = BakeSequence(Seq, bAdditive);
		ClipCache.Add(Path, ClipCache.FindRef(Seq->GetPathName()));
		if (Clip) return Clip;
	}
	return nullptr;
}

FString UMW19BodyAnimInstance::GetWeaponKey() const
{
	const UWeaponReceiverDataAsset* W = Character ? Character->GetActiveWeaponData() : nullptr;
	const FString N = W ? W->GetName() : FString();
	if (N.Contains(TEXT("Kastov")) || N.Contains(TEXT("AK"))) return TEXT("akilo");
	return TEXT("mike4");
}

// Prioridad: wm_ (world model) -> iw9_mp_ -> iw8 (sdr_mp_/mp_) -> genérico de rifle (M4). Si no hay ninguno, el vm_ del arma
// (solo dedos: el resto de los huesos del viewmodel está en el espacio de la cámara y no sirve para el cuerpo).
const FMW19BakedClip* UMW19BodyAnimInstance::FindAction(const FString& Suffix, const FString& K)
{
	const FString K8 = K == TEXT("akilo") ? TEXT("akilo47") : K; // nombre del arma en MW19
	TArray<FString> C;
	if (Suffix == TEXT("reload"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_reload"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_reload_stand"), *K),
			FString::Printf(TEXT("mp_stand_custom_reload_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_reload_stand") };
	}
	else if (Suffix == TEXT("reload_empty"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_reload_empty"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_reload_empty_stand"), *K),
			FString::Printf(TEXT("mp_stand_custom_reload_empty_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_reload_empty_stand") };
	}
	else if (Suffix == TEXT("inspect"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_inspect"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_inspect_stand"), *K),
			FString::Printf(TEXT("sdr_mp_inspect_stand_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_inspect_stand") };
	}
	else if (Suffix == TEXT("raise"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_raise"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_raise_first_stand"), *K),
			FString::Printf(TEXT("sdr_mp_raise_first_stand_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_raise_first_stand") };
	}
	else if (Suffix == TEXT("lower"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_drop"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_lower_stand"), *K),
			FString::Printf(TEXT("sdr_mp_lower_2_chest_ar_%s"), *K8), TEXT("sdr_mp_lower_2_chest_ar_mike4") };
	}
	else if (Suffix == TEXT("fire") || Suffix == TEXT("fire_ads"))
	{
		const TCHAR* Ads = Suffix == TEXT("fire_ads") ? TEXT("_ads") : TEXT("");
		C = { FString::Printf(TEXT("wm_ar_%s_fire%s"), *K, Ads), FString::Printf(TEXT("iw9_mp_stand_fire_ar_%s%s"), *K, Ads),
			FString::Printf(TEXT("mp_stand_custom_fire_ar_%s%s"), *K8, Ads), FString::Printf(TEXT("iw9_mp_stand_fire_ar_mike4%s"), Ads) };
	}
	if (const FMW19BakedClip* Clip = FindClip(C, Suffix.StartsWith(TEXT("fire"))))
	{
		return Clip;
	}
	// Último recurso: el clip vm_ del arma (dedos).
	const UWeaponReceiverDataAsset* W = Character ? Character->GetActiveWeaponData() : nullptr;
	const UWeaponAnimSet* Set = W ? W->ArmsAnimSet.Get() : nullptr;
	UAnimSequence* Vm = nullptr;
	if (Set)
	{
		if (Suffix == TEXT("reload")) Vm = Set->Reload.Base;
		else if (Suffix == TEXT("reload_empty")) Vm = Set->ReloadEmpty.Base;
		else if (Suffix == TEXT("inspect")) Vm = Set->Inspect.Base;
		else if (Suffix == TEXT("raise")) Vm = Set->Raise.Base;
		else if (Suffix == TEXT("lower")) Vm = Set->Drop.Base;
		else if (Suffix == TEXT("fire")) Vm = Set->Fire.Base;
		else if (Suffix == TEXT("fire_ads")) Vm = Set->ADSFire.Base;
	}
	if (!Vm) return nullptr;
	if (const TSharedPtr<FMW19BakedClip>* Cached = ClipCache.Find(Vm->GetPathName())) return Cached->Get();
	return BakeSequence(Vm, false);
}

const TArray<int32>& UMW19BodyAnimInstance::GetBoneMap(const FMW19BakedClip* Clip)
{
	if (const TArray<int32>* Found = BoneMaps.Find(Clip)) return *Found;
	TArray<int32>& Map = BoneMaps.Add(Clip);
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	for (const FName& B : Clip->Bones)
	{
		const int32 I = Mesh ? Mesh->GetBoneIndex(B) : INDEX_NONE;
		// La raíz y tag_origin quedan en la referencia (el avance lo hace la cápsula).
		Map.Add(I > 0 && B != TEXT("tag_origin") ? I : INDEX_NONE);
	}
	return Map;
}

void UMW19BodyAnimInstance::ApplyClip(const FMW19BakedClip* Clip, float Time, float Weight, bool bFingersOnly, bool bUpperOnly)
{
	if (!Clip || Weight <= 0.001f || Clip->NumFrames == 0) return;
	const TArray<int32>& Map = GetBoneMap(Clip);
	const int32 NB = Clip->Bones.Num();
	const float F = FMath::Clamp(Time * Clip->FrameRate, 0.f, float(Clip->NumFrames - 1));
	const int32 F0 = FMath::FloorToInt(F);
	const int32 F1 = FMath::Min(F0 + 1, Clip->NumFrames - 1);
	const float A = F - F0;
	for (int32 B = 0; B < NB; ++B)
	{
		const int32 M = Map[B];
		if (M < 0 || !Pose.IsValidIndex(M)) continue;
		if (bFingersOnly && !FingerBones.Contains(Clip->Bones[B])) continue;
		if (bUpperOnly && !(UpperBody.IsValidIndex(M) && UpperBody[M])) continue;
		FTransform T;
		T.Blend(Clip->Frames[F0 * NB + B], Clip->Frames[F1 * NB + B], A);
		if (Weight >= 0.999f) Pose[M] = T;
		else Pose[M].BlendWith(T, Weight);
	}
}

void UMW19BodyAnimInstance::ApplyAdditive(const FMW19BakedClip* Clip, float Weight, float Time)
{
	if (!Clip || Weight <= 0.001f || Clip->NumFrames == 0) return;
	const TArray<int32>& Map = GetBoneMap(Clip);
	const int32 NB = Clip->Bones.Num();
	const float F = FMath::Clamp(Time * Clip->FrameRate, 0.f, float(Clip->NumFrames - 1));
	const int32 F0 = FMath::FloorToInt(F);
	const int32 F1 = FMath::Min(F0 + 1, Clip->NumFrames - 1);
	for (int32 B = 0; B < NB; ++B)
	{
		const int32 M = Map[B];
		if (M < 0 || !Pose.IsValidIndex(M)) continue;
		FTransform Add;
		Add.Blend(Clip->Frames[F0 * NB + B], Clip->Frames[F1 * NB + B], F - F0);
		const FQuat Q = FQuat::Slerp(FQuat::Identity, Add.GetRotation(), Weight);
		Pose[M].SetRotation((Q * Pose[M].GetRotation()).GetNormalized());
		Pose[M].AddToTranslation(Add.GetLocation() * Weight);
	}
}

FQuat UMW19BodyAnimInstance::GetComponentRotation(int32 Bone) const
{
	FQuat Q = FQuat::Identity;
	for (int32 B = Bone; B >= 0 && Pose.IsValidIndex(B); B = Parents[B])
	{
		Q = Pose[B].GetRotation() * Q;
	}
	return Q;
}

void UMW19BodyAnimInstance::ApplyPitch(float PitchDeg)
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	if (!Mesh || !Owner || FMath::Abs(PitchDeg) < 0.01f) return;
	const FVector Axis = Mesh->GetComponentTransform().InverseTransformVectorNoScale(Owner->GetActorRightVector()).GetSafeNormal();
	static const TPair<const TCHAR*, float> Share[] = {
		{ TEXT("j_spinelower"), 0.2f }, { TEXT("j_spineupper"), 0.25f }, { TEXT("j_spine4"), 0.25f }, { TEXT("j_neck"), 0.15f }, { TEXT("j_head"), 0.15f } };
	const float Sign = CVarTPPitchSign.GetValueOnGameThread();
	for (const TPair<const TCHAR*, float>& S : Share)
	{
		const int32 I = Mesh->GetBoneIndex(S.Key);
		if (I <= 0) continue;
		const FQuat Parent = GetComponentRotation(Parents[I]);
		const FQuat R(Axis, Sign * FMath::DegreesToRadians(PitchDeg * S.Value));
		Pose[I].SetRotation((Parent.Inverse() * R * Parent * Pose[I].GetRotation()).GetNormalized());
	}
}

void UMW19BodyAnimInstance::StartAction(EMW19TPAction NewAction, const FString& K)
{
	const TCHAR* Suffix = nullptr;
	switch (NewAction)
	{
	case EMW19TPAction::Reload:			Suffix = TEXT("reload"); break;
	case EMW19TPAction::ReloadEmpty:	Suffix = TEXT("reload_empty"); break;
	case EMW19TPAction::Inspect:		Suffix = TEXT("inspect"); break;
	case EMW19TPAction::Raise:			Suffix = TEXT("raise"); break;
	case EMW19TPAction::Lower:			Suffix = TEXT("lower"); break;
	default: break;
	}
	const FMW19BakedClip* Clip = Suffix ? FindAction(Suffix, K) : nullptr;
	CurrentAction = Clip ? NewAction : EMW19TPAction::None;
	Action = FLayer();
	Action.Clip = Clip;
	Action.bFingersOnly = Clip && Clip->Name.StartsWith(TEXT("vm_"));
	Action.FadeIn = NewAction == EMW19TPAction::Lower ? 0.08f : 0.15f;
	if (Clip && CVarTPAnimLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: accion %s -> %s (%.2f s)"), *GetNameSafe(GetOwningActor()), Suffix, *Clip->Name, Clip->GetLength());
	}
}

void UMW19BodyAnimInstance::StartFire(bool bADS, const FString& K)
{
	const FMW19BakedClip* Clip = FindAction(bADS ? TEXT("fire_ads") : TEXT("fire"), K);
	if (!Clip) return;
	// Los iw9_mp_stand_fire_* son aditivos (golpe de retroceso sobre la pose). Cada tiro arranca el suyo y el anterior se apaga
	// en 0,1 s: un solo kick a la vez (sumarlos enteros corría el arma 13 cm en ráfaga), sin cortes.
	if (FireLayers.Num() >= 4) FireLayers.RemoveAt(0);
	for (FLayer& Old : FireLayers) { if (Old.Kill < 0.f) Old.Kill = 1.f; }
	FLayer L;
	L.Clip = Clip;
	L.FadeIn = 0.f;
	L.FadeOut = 0.25f;
	L.Weight = 1.f;
	L.bFingersOnly = Clip->Name.StartsWith(TEXT("vm_"));
	FireLayers.Add(L);
}

FString UMW19BodyAnimInstance::DescribeState() const
{
	return FString::Printf(TEXT("vel %.0f dir (%.2f %.2f) ads %.2f sprint %.2f fase %.2f accion %d (%s %.2f/%.2f peso %.2f) disparo %s %.2f"),
		SmoothedSpeed, SmoothedDir.X, SmoothedDir.Y, ADSAlpha, SprintAlpha, Stances[0].Phase, (int32)CurrentAction,
		Action.Clip ? *Action.Clip->Name : TEXT("-"), Action.Time, Action.Clip ? Action.Clip->GetLength() : 0.f, Action.Weight,
		FireLayers.Num() ? *FireLayers.Last().Clip->Name : TEXT("-"), (float)FireLayers.Num());
}

void UMW19BodyAnimInstance::SetPoseSource(UMW19BodyAnimInstance* Source)
{
	PoseSource = Source;
	bInitialized = false;
}

FTransform UMW19BodyAnimInstance::GetComponentTransformCS(int32 Bone) const
{
	FTransform T = FTransform::Identity;
	for (int32 B = Bone; B >= 0 && Pose.IsValidIndex(B); B = Parents[B])
	{
		T = T * Pose[B];
	}
	return T;
}

// Gira el hueso (en espacio de componente, sobre su propio pivote) para que apunte hacia DirCS su hijo.
void UMW19BodyAnimInstance::AimBone(int32 Bone, int32 Child, const FVector& DirCS)
{
	if (Bone <= 0 || Child <= 0) return;
	const FVector From = GetComponentTransformCS(Bone).GetLocation();
	const FVector Cur = (GetComponentTransformCS(Child).GetLocation() - From).GetSafeNormal();
	if (Cur.IsNearlyZero()) return;
	const FQuat Delta = FQuat::FindBetweenNormals(Cur, DirCS.GetSafeNormal());
	const FQuat Parent = GetComponentRotation(Parents[Bone]);
	Pose[Bone].SetRotation((Parent.Inverse() * Delta * Parent * Pose[Bone].GetRotation()).GetNormalized());
}

// Truco de IW para ver el cuerpo propio: en vez de encoger el torso (dejaba un corte hueco al mirar abajo), la columna de
// arriba se arquea hacia atrás de forma progresiva (j_spineupper un poco, j_spine4 mucho, j_neck más) y los brazos se llevan
// hacia atrás y abajo. Mirando abajo queda el abdomen y el pecho continuos; el cuello y los hombros quedan detrás y por debajo
// de la cámara (fuera del cono de visión) y los brazos cuelgan detrás de la espalda. La cabeza es otra malla (oculta al dueño).
void UMW19BodyAnimInstance::ApplyFPArch()
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	if (!Mesh || !Owner) return;
	const FTransform& CT = Mesh->GetComponentTransform();
	const FVector Right = CT.InverseTransformVectorNoScale(Owner->GetActorRightVector()).GetSafeNormal();
	const FVector Fwd = CT.InverseTransformVectorNoScale(Owner->GetActorForwardVector()).GetSafeNormal();
	const FVector Up = CT.InverseTransformVectorNoScale(Owner->GetActorUpVector()).GetSafeNormal();
	// Signo para que un ángulo positivo lleve "arriba" hacia "atrás".
	const float Sign = FVector::DotProduct(FQuat(Right, 0.5f).RotateVector(Up), Fwd) < 0.f ? 1.f : -1.f;
	auto Bend = [&](int32 I, float Deg)
	{
		if (I <= 0 || FMath::Abs(Deg) < 0.01f) return;
		const FQuat Parent = GetComponentRotation(Parents[I]);
		const FQuat R(Right, Sign * FMath::DegreesToRadians(Deg));
		Pose[I].SetRotation((Parent.Inverse() * R * Parent * Pose[I].GetRotation()).GetNormalized());
	};
	const float Chest = CVarFPArchChest.GetValueOnGameThread();
	Bend(ArchSpineUpper, CVarFPArchUpper.GetValueOnGameThread());
	Bend(ArchSpine4, Chest);
	for (const int32 H : ArchHelpers) Bend(H, Chest);
	Bend(ArchNeck, CVarFPArchNeck.GetValueOnGameThread());

	// Clavículas hacia atrás: los hombros (y con ellos los brazos) salen del cono de la cámara al mirar abajo.
	const float Clav = CVarFPClavBack.GetValueOnGameThread();
	for (int32 Side = 0; Side < 2 && Clav > 0.f; ++Side)
	{
		const int32 C = ClavBones[Side], S = ArmBones[Side][0];
		if (C <= 0 || S <= 0) continue;
		const FVector Cur = (GetComponentTransformCS(S).GetLocation() - GetComponentTransformCS(C).GetLocation()).GetSafeNormal();
		AimBone(C, S, Cur - Fwd * Clav);
	}

	const float Down = CVarFPArmDown.GetValueOnGameThread();
	if (Down >= 0.f)
	{
		const float Rad = FMath::DegreesToRadians(Down);
		const float Spread = CVarFPArmSpread.GetValueOnGameThread();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector Dir = (-Fwd * FMath::Cos(Rad) - Up * FMath::Sin(Rad) + Right * (Side == 0 ? -Spread : Spread)).GetSafeNormal();
			AimBone(ArmBones[Side][0], ArmBones[Side][1], Dir); // hombro -> codo
			AimBone(ArmBones[Side][1], ArmBones[Side][2], Dir); // codo -> muñeca (brazo estirado)
		}
	}
}

EMW19DeathZone FMW19DeathInfo::ZoneFromHit(uint8 WeaponHitZone, FName Bone)
{
	const FString B = Bone.ToString();
	const bool bLeft = B.EndsWith(TEXT("_le"));
	switch ((EWeaponHitZone)WeaponHitZone)
	{
	case EWeaponHitZone::Head:
	case EWeaponHitZone::Neck:		return EMW19DeathZone::Head;
	case EWeaponHitZone::UpperArms:
	case EWeaponHitZone::LowerArms:	return bLeft ? EMW19DeathZone::ArmLeft : EMW19DeathZone::ArmRight;
	case EWeaponHitZone::UpperLegs:
	case EWeaponHitZone::LowerLegs:	return bLeft ? EMW19DeathZone::LegLeft : EMW19DeathZone::LegRight;
	default:						return EMW19DeathZone::Torso;
	}
}

// Clips de muerte de la librería (no hay iw9_mp_ ni iw8 de cuerpo entero: los iw9 son de vehículos). Nombres:
//   de pie:    sdr_mp_exposed_stand_deathNN_{head_med_D | torso_med_D[_center] | lleg_med_D | rleg_med_D}
//   agachado:  sdr_mp_exposed_crouch_deathNN_{head_med_D | torso_med_D[_center] | leg_D | leg_left | leg_right}
//   tirado:    sdr_mp_exposed_prone_deathNN_{head_med_D | torso_med_D[_center] | leg_med}
//   corriendo: sdr_mp_strafe_jog_R_deathNN_{torso_med_D[_center] | lleg_med[_D] | rleg_med[_D]}  (R = dirección de la carrera)
//   en el aire: sdr_mp_death_inair_{head | torso}_D
// D = numpad de la dirección del tiro respecto del cuerpo. Si no hay de esa dirección se prueba la más cercana, después el torso.
const FMW19BakedClip* UMW19BodyAnimInstance::PickDeathClip(const FMW19DeathInfo& Info, int32 HitNumpad, int32 RunNumpad)
{
	auto DirOrder = [](int32 D) -> TArray<int32>
	{
		switch (D)
		{
		case 8: return { 8, 4, 6, 2 };
		case 2: return { 2, 4, 6, 8 };
		case 4: return { 4, 8, 2, 6 };
		default: return { 6, 8, 2, 4 };
		}
	};
	const bool bLegL = Info.Zone == EMW19DeathZone::LegLeft, bLegR = Info.Zone == EMW19DeathZone::LegRight;
	const bool bHead = Info.Zone == EMW19DeathZone::Head;
	// Nombres para una dirección (sin el prefijo de variante); la zona pedida, y si bTorso la de torso.
	auto Suffixes = [&](int32 D, bool bTorso, const TCHAR* Kind) -> TArray<FString>
	{
		TArray<FString> S;
		const FString K = Kind;
		if (!bTorso && bHead && K != TEXT("jog"))
		{
			S.Add(K == TEXT("air") ? FString::Printf(TEXT("head_%d"), D) : FString::Printf(TEXT("head_med_%d"), D));
		}
		else if (!bTorso && (bLegL || bLegR))
		{
			const TCHAR* L = bLegL ? TEXT("lleg") : TEXT("rleg");
			if (K == TEXT("stand") || K == TEXT("jog")) { S.Add(FString::Printf(TEXT("%s_med_%d"), L, D)); if (K == TEXT("jog")) S.Add(FString::Printf(TEXT("%s_med"), L)); }
			else if (K == TEXT("crouch")) { S.Add(bLegL ? TEXT("leg_left") : TEXT("leg_right")); S.Add(FString::Printf(TEXT("leg_%d"), D)); }
			else if (K == TEXT("prone")) S.Add(TEXT("leg_med"));
		}
		else
		{
			if (K == TEXT("air")) S.Add(FString::Printf(TEXT("torso_%d"), D));
			else { S.Add(FString::Printf(TEXT("torso_med_%d_center"), D)); S.Add(FString::Printf(TEXT("torso_med_%d"), D)); }
		}
		return S;
	};
	auto Try = [&](const TCHAR* Kind, const FString& Prefix, bool bVariants) -> const FMW19BakedClip*
	{
		for (int32 Pass = 0; Pass < 2; ++Pass) // 0 = la zona pedida, 1 = torso
		{
			if (Pass == 1 && Info.Zone == EMW19DeathZone::Torso) break;
			for (const int32 D : DirOrder(HitNumpad))
			{
				TArray<const FMW19BakedClip*> Found;
				for (const FString& Suf : Suffixes(D, Pass == 1 || Info.Zone == EMW19DeathZone::ArmLeft || Info.Zone == EMW19DeathZone::ArmRight, Kind))
				{
					for (int32 V = 1; V <= (bVariants ? 5 : 1); ++V)
					{
						const FString Name = bVariants ? FString::Printf(TEXT("%s_death%02d_%s"), *Prefix, V, *Suf) : FString::Printf(TEXT("%s_%s"), *Prefix, *Suf);
						if (const FMW19BakedClip* C = FindClip({ Name })) Found.AddUnique(C);
					}
				}
				if (Found.Num() > 0) return Found[Info.Variant % Found.Num()];
			}
		}
		return nullptr;
	};
	const FMW19BakedClip* Clip = nullptr;
	if (Info.bInAir) Clip = Try(TEXT("air"), TEXT("sdr_mp_death_inair"), false);
	if (!Clip && Info.Stance == EMW19TPStance::Prone) Clip = Try(TEXT("prone"), TEXT("sdr_mp_exposed_prone"), true);
	if (!Clip && Info.Stance == EMW19TPStance::Crouch) Clip = Try(TEXT("crouch"), TEXT("sdr_mp_exposed_crouch"), true);
	if (!Clip && RunNumpad > 0) Clip = Try(TEXT("jog"), FString::Printf(TEXT("sdr_mp_strafe_jog_%d"), RunNumpad), true);
	if (!Clip) Clip = Try(TEXT("stand"), TEXT("sdr_mp_exposed_stand"), true);
	return Clip;
}

FString UMW19BodyAnimInstance::PlayDeath(const FMW19DeathInfo& Info)
{
	const AActor* Owner = GetOwningActor();
	if (!Owner) return FString();
	// Numpad desde donde vino el tiro (8 = de adelante del cuerpo, 6 = de su derecha).
	const FVector From = -FVector(Info.ShotDir);
	const float Fx = FVector::DotProduct(From, Owner->GetActorForwardVector()), Fy = FVector::DotProduct(From, Owner->GetActorRightVector());
	auto Quant = [](float X, float Y) { return FMath::Abs(X) >= FMath::Abs(Y) ? (X >= 0.f ? 8 : 2) : (Y >= 0.f ? 6 : 4); };
	int32 HitNumpad = Quant(Fx, Fy);
	if (CVarDeathDirFlip.GetValueOnGameThread() != 0) HitNumpad = 10 - HitNumpad;
	const FVector V = Info.Velocity;
	const float Speed = V.Size2D();
	const int32 RunNumpad = Speed > 250.f && Info.Stance == EMW19TPStance::Stand
		? Quant(FVector::DotProduct(V, Owner->GetActorForwardVector()), FVector::DotProduct(V, Owner->GetActorRightVector())) : 0;
	Death = FLayer();
	Death.Clip = PickDeathClip(Info, HitNumpad, RunNumpad);
	Death.FadeIn = 0.1f;
	DeathOriginTrack = Death.Clip ? Death.Clip->Bones.IndexOfByKey(FName(TEXT("tag_origin"))) : INDEX_NONE;
	Action = FLayer();
	CurrentAction = EMW19TPAction::None;
	FireLayers.Reset();
	Land = FLayer();
	UE_LOG(LogKeeper, Display, TEXT("[DEATH] %s: postura %d zona %d tiro desde %d corriendo %d aire %d -> %s (%.2f s)"), *GetNameSafe(Owner), (int32)Info.Stance,
		(int32)Info.Zone, HitNumpad, RunNumpad, Info.bInAir, Death.Clip ? *Death.Clip->Name : TEXT("(sin clip)"), Death.Clip ? Death.Clip->GetLength() : 0.f);
	return Death.Clip ? Death.Clip->Name : FString();
}

void UMW19BodyAnimInstance::StopDeath()
{
	Death = FLayer();
	DeathOriginTrack = INDEX_NONE;
}

const FMW19BakedClip* UMW19BodyAnimInstance::FindDirClip(const TArray<FString>& Prefixes, int32 Numpad)
{
	TArray<FString> C;
	for (const FString& P : Prefixes)
	{
		C.Add(FString::Printf(TEXT("%s_%d"), *P, Numpad));
		// iw9 no trae algunos despegues "limpios" (iw9_mp_strafe_jog_jump_takeoff_6 solo existe como _6_l, pie izquierdo).
		C.Add(FString::Printf(TEXT("%s_%d_l"), *P, Numpad));
	}
	return FindClip(C);
}

void UMW19BodyAnimInstance::LoadStance(FStanceSet& Set, const TArray<FString>& IdleNames, const TArray<FString>& GaitPrefixes, const float* FallbackSpeeds)
{
	Set = FStanceSet();
	Set.Idle = FindClip(IdleNames);
	// GaitPrefixes: un andar por entrada, con sus prefijos alternativos separados por '|' en orden de prioridad (iw9|iw8|sdr).
	Set.NumGaits = FMath::Min(GaitPrefixes.Num(), 3);
	for (int32 G = 0; G < Set.NumGaits; ++G)
	{
		TArray<FString> Prefixes;
		GaitPrefixes[G].ParseIntoArray(Prefixes, TEXT("|"), true);
		for (int32 D = 0; D < 8; ++D)
		{
			Set.Gaits[G][D] = FindDirClip(Prefixes, GNumpad[D]);
			Set.Speed[G][D] = FallbackSpeeds[G];
			if (const FMW19BakedClip* C = Set.Gaits[G][D])
			{
				const float Len = C->GetLength();
				const float Dist = FVector(C->RootMotion.X, C->RootMotion.Y, 0.f).Size();
				if (Len > 0.f && Dist > 10.f) Set.Speed[G][D] = Dist / Len;
			}
		}
	}
}

void UMW19BodyAnimInstance::InitClips()
{
	// Prioridad estricta por prefijo: wm_ -> iw9_ -> iw8_ -> sdr_ (MWIII trae casi todo lo de pie en iw9; agachado y cuerpo a
	// tierra solo existen como sdr_mp_ en la librería).
	LoadStance(Stances[0], { TEXT("wm_stand_idle"), TEXT("iw9_mp_stand_idle_pose"), TEXT("iw8_mp_stand_idle"), TEXT("sdr_mp_stand_idle01") },
		{ TEXT("iw9_mp_strafe_walk|iw8_mp_strafe_walk|sdr_mp_strafe_walk"), TEXT("iw9_mp_strafe_run|iw8_mp_strafe_run|sdr_mp_strafe_jog"),
		  TEXT("iw9_mp_strafe_sprint_ar|iw8_mp_strafe_sprint_ar|sdr_mp_strafe_sprint_ar") }, GStandFallbackSpeed);
	LoadStance(Stances[1], { TEXT("wm_crouch_idle"), TEXT("iw9_mp_crouch_idle"), TEXT("iw8_mp_crouch_idle"), TEXT("sdr_mp_crouch_idle") },
		{ TEXT("iw9_mp_strafe_crouch_walk|iw8_mp_strafe_crouch_walk|sdr_mp_strafe_crouch_walk"),
		  TEXT("iw9_mp_strafe_crouch_jog|iw8_mp_strafe_crouch_jog|sdr_mp_strafe_crouch_jog") }, GCrouchFallbackSpeed);
	LoadStance(Stances[2], { TEXT("wm_prone_idle"), TEXT("iw9_mp_prone_idle"), TEXT("iw8_mp_prone_idle"), TEXT("sdr_mp_prone_idle_1") },
		{ TEXT("iw9_mp_prone_strafe_fast|iw8_mp_prone_strafe_fast|sdr_mp_prone_strafe_fast") }, GProneFallbackSpeed);

	for (int32 D = 0; D < 8; ++D)
	{
		JumpTakeoff[D] = FindDirClip({ TEXT("iw9_mp_strafe_jog_jump_takeoff"), TEXT("iw8_mp_strafe_jog_jump_takeoff"), TEXT("sdr_mp_strafe_jog_jump_takeoff") }, GNumpad[D]);
		JumpAir[D] = FindDirClip({ TEXT("iw9_mp_strafe_jog_jump_air"), TEXT("iw8_mp_strafe_jog_jump_air"), TEXT("sdr_mp_strafe_jog_jump_air") }, GNumpad[D]);
		JumpLand[D] = FindDirClip({ TEXT("iw9_mp_strafe_jog_jump_land"), TEXT("iw8_mp_strafe_jog_jump_land"), TEXT("sdr_mp_strafe_jog_jump_land") }, GNumpad[D]);
	}
	JumpTakeoff[8] = FindClip({ TEXT("iw9_mp_stand_jump_takeoff"), TEXT("iw8_mp_stand_jump_takeoff"), TEXT("sdr_mp_stand_jump_takeoff") });
	JumpAir[8] = FindClip({ TEXT("iw9_mp_stand_jump_air"), TEXT("iw8_mp_stand_jump_air"), TEXT("sdr_mp_stand_jump_air") });
	JumpLand[8] = FindClip({ TEXT("iw9_mp_stand_jump_land"), TEXT("iw8_mp_stand_jump_land"), TEXT("sdr_mp_stand_jump_land") });

	auto Count = [](const FStanceSet& Set)
	{
		int32 N = 0;
		for (int32 G = 0; G < Set.NumGaits; ++G) for (int32 D = 0; D < 8; ++D) N += Set.Gaits[G][D] ? 1 : 0;
		return N;
	};
	int32 Jumps = 0;
	for (int32 D = 0; D < 9; ++D) Jumps += (JumpTakeoff[D] ? 1 : 0) + (JumpAir[D] ? 1 : 0) + (JumpLand[D] ? 1 : 0);
	UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: de pie idle=%s %d clips (walk %.0f, run %.0f, sprint %.0f cm/s) | agachado idle=%s %d clips (walk %.0f, jog %.0f) | cuerpo a tierra idle=%s %d clips (%.0f) | salto %d/27 (%s, %s, %s)"),
		*GetNameSafe(GetOwningActor()),
		Stances[0].Idle ? *Stances[0].Idle->Name : TEXT("-"), Count(Stances[0]), Stances[0].Speed[0][0], Stances[0].Speed[1][0], Stances[0].Speed[2][0],
		Stances[1].Idle ? *Stances[1].Idle->Name : TEXT("-"), Count(Stances[1]), Stances[1].Speed[0][0], Stances[1].Speed[1][0],
		Stances[2].Idle ? *Stances[2].Idle->Name : TEXT("-"), Count(Stances[2]), Stances[2].Speed[0][0], Jumps,
		JumpTakeoff[8] ? *JumpTakeoff[8]->Name : TEXT("-"), JumpAir[8] ? *JumpAir[8]->Name : TEXT("-"), JumpLand[8] ? *JumpLand[8]->Name : TEXT("-"));
}

void UMW19BodyAnimInstance::ApplyStance(FStanceSet& Set, float Dt, float SprintW, bool bAdvancePhase)
{
	const bool bStand = SprintW >= 0.f;
	struct FW { const FMW19BakedClip* Clip; float W; float Speed; };
	TArray<FW, TInlineAllocator<8>> Moving;
	const float MoveAlpha = FMath::Clamp(SmoothedSpeed / (&Set == &Stances[2] ? 30.f : 80.f), 0.f, 1.f);
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(SmoothedDir.Y, SmoothedDir.X)); // 0 adelante, +90 derecha
	const float Slot = FMath::Fmod(Angle + 360.f, 360.f) / 45.f;
	const int32 D0 = FMath::FloorToInt(Slot) % 8;
	const int32 D1 = (D0 + 1) % 8;
	const float DA = Slot - FMath::FloorToFloat(Slot);
	// Andares por velocidad (los dos primeros; de pie el tercero es el sprint y lo pesa SprintW).
	const int32 NS = FMath::Min(Set.NumGaits, bStand ? 2 : 3);
	float GaitW[3] = { 0.f, 0.f, 0.f };
	if (NS == 1)
	{
		GaitW[0] = 1.f;
	}
	else if (NS >= 2)
	{
		const float S0 = Set.Speed[0][0], S1 = FMath::Max(Set.Speed[1][0], S0 + 1.f);
		const float T = FMath::Clamp((SmoothedSpeed - S0) / (S1 - S0), 0.f, 1.f);
		GaitW[0] = 1.f - T;
		GaitW[1] = T;
	}
	if (bStand && Set.NumGaits >= 3)
	{
		GaitW[0] *= 1.f - SprintW;
		GaitW[1] *= 1.f - SprintW;
		GaitW[2] = SprintW;
	}
	for (int32 G = 0; G < Set.NumGaits; ++G)
	{
		if (GaitW[G] <= 0.001f) continue;
		int32 A = D0, B = D1;
		// El sprint solo tiene 7/8/9: las otras direcciones usan el de adelante.
		if (!Set.Gaits[G][A]) A = 0;
		if (!Set.Gaits[G][B]) B = 0;
		if (Set.Gaits[G][A]) Moving.Add({ Set.Gaits[G][A], GaitW[G] * (1.f - DA), Set.Speed[G][A] });
		if (Set.Gaits[G][B]) Moving.Add({ Set.Gaits[G][B], GaitW[G] * DA, Set.Speed[G][B] });
	}
	float SumW = 0.f, SumLen = 0.f, SumSpeed = 0.f;
	for (const FW& M : Moving) { SumW += M.W; SumLen += M.W * M.Clip->GetLength(); SumSpeed += M.W * M.Speed; }
	if (SumW > 0.f && bAdvancePhase)
	{
		const float Len = FMath::Max(SumLen / SumW, 0.1f);
		const float Rate = FMath::Clamp(SmoothedSpeed / FMath::Max(SumSpeed / SumW, 1.f), 0.5f, 1.6f);
		Set.Phase = FMath::Fmod(Set.Phase + Dt * Rate / Len, 1.f);
	}
	// Idle en bucle (el de cuerpo a tierra dura 19 s: respira y se acomoda).
	if (Set.Idle)
	{
		Set.IdleTime = Set.Idle->GetLength() > 0.f ? FMath::Fmod(Set.IdleTime + Dt, Set.Idle->GetLength()) : 0.f;
	}
	ApplyClip(Set.Idle, Set.Idle && Set.Idle->Name.Contains(TEXT("pose")) ? 0.f : Set.IdleTime, 1.f);
	float Acc = 1.f - MoveAlpha;
	for (const FW& M : Moving)
	{
		const float W = M.W / FMath::Max(SumW, 0.001f) * MoveAlpha;
		if (W <= 0.001f) continue;
		Acc += W;
		ApplyClip(M.Clip, Set.Phase * M.Clip->GetLength(), W / Acc);
	}
}

bool UMW19BodyAnimInstance::UpdateFromSource()
{
	const UMW19BodyAnimInstance* Src = PoseSource.Get();
	if (!Src)
	{
		return false;
	}
	const TArray<FTransform>& SP = Src->GetPoseWithoutPitch();
	Pose = SP.Num() == RefPose.Num() ? SP : RefPose;
	// Truco de IW: columna de arriba, cuello y brazos arqueados hacia atrás (la sombra y los reflejos los da la otra malla, entera).
	ApplyFPArch();
	GetProxyOnGameThread<FMW19BodyAnimInstanceProxy>().Pose = Pose;
	return true;
}

void UMW19BodyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Asset) return;
	const FReferenceSkeleton& R = Asset->GetRefSkeleton();
	if (!bInitialized || RefPose.Num() != R.GetNum())
	{
		if (!Character) Character = Cast<AMW19Character>(GetOwningActor());
		RefPose = R.GetRefBonePose();
		Parents.SetNum(R.GetNum());
		FingerBones.Reset();
		UpperBody.Init(false, R.GetNum());
		const int32 UpperRoot = R.FindBoneIndex(TEXT("j_spineupper"));
		for (int32 i = 0; i < R.GetNum(); ++i)
		{
			Parents[i] = R.GetParentIndex(i);
			if (IsFingerBone(R.GetBoneName(i).ToString())) FingerBones.Add(R.GetBoneName(i));
			// Los padres van antes que los hijos en la referencia: alcanza con mirar al padre.
			UpperBody[i] = i == UpperRoot || (Parents[i] >= 0 && UpperBody[Parents[i]]);
		}
		ArchSpineUpper = R.FindBoneIndex(TEXT("j_spineupper"));
		ArchSpine4 = R.FindBoneIndex(TEXT("j_spine4"));
		ArchNeck = R.FindBoneIndex(TEXT("j_neck"));
		ArchHelpers.Reset();
		auto IsUnder = [this](int32 I, int32 Anc) { for (int32 B = I; B >= 0; B = Parents[B]) { if (B == Anc) return true; } return false; };
		for (const TCHAR* H : { TEXT("j_proc_spineupperlift"), TEXT("j_proc_dummy_spinelift"), TEXT("j_sling_clavicle") })
		{
			const int32 I = R.FindBoneIndex(H);
			if (I > 0 && ArchSpine4 > 0 && !IsUnder(I, ArchSpine4)) ArchHelpers.Add(I);
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* Sfx = Side == 0 ? TEXT("le") : TEXT("ri");
			ArmBones[Side][0] = R.FindBoneIndex(*FString::Printf(TEXT("j_shoulder_%s"), Sfx));
			ArmBones[Side][1] = R.FindBoneIndex(*FString::Printf(TEXT("j_elbow_%s"), Sfx));
			ArmBones[Side][2] = R.FindBoneIndex(*FString::Printf(TEXT("j_wrist_%s"), Sfx));
			ClavBones[Side] = R.FindBoneIndex(*FString::Printf(TEXT("j_clavicle_%s"), Sfx));
		}
		if (PoseSource.IsValid())
		{
			UE_LOG(LogKeeper, Display, TEXT("[FPBODY] arco: spineupper %d spine4 %d neck %d, %d ayudantes, brazos (%d %d %d) (%d %d %d)"), ArchSpineUpper, ArchSpine4, ArchNeck,
				ArchHelpers.Num(), ArmBones[0][0], ArmBones[0][1], ArmBones[0][2], ArmBones[1][0], ArmBones[1][1], ArmBones[1][2]);
		}
		BoneMaps.Reset();
		if (!PoseSource.IsValid())
		{
			InitClips();
		}
		bInitialized = true;
	}
	if (UpdateFromSource())
	{
		return;
	}
	Pose = RefPose;
	const float Dt = FMath::Max(DeltaSeconds, 0.f);

	// --- Entradas ---
	FMW19TPAnimState S;
	FVector Vel = FVector::ZeroVector;
	bool bFalling = false;
	float Pitch = 0.f;
	if (Character && !bStaticIdle)
	{
		S = Character->GetTPAnimState();
		Vel = Character->GetVelocity();
		bFalling = Character->GetMovementComponent() && Character->GetMovementComponent()->IsFalling();
		Pitch = FRotator::NormalizeAxis(Character->GetBaseAimRotation().Pitch);
	}
	else if (bStaticIdle && GetOwningActor())
	{
		S = DebugState;
		Vel = GetOwningActor()->GetActorTransform().TransformVectorNoScale(DebugVelocity);
		bFalling = bDebugFalling;
	}
	const FTransform& CT = Mesh->GetComponentTransform();
	FVector VelCS = CT.InverseTransformVectorNoScale(Vel);
	VelCS.Z = 0.f;
	const FVector FwdCS = CT.InverseTransformVectorNoScale(GetOwningActor() ? GetOwningActor()->GetActorForwardVector() : FVector::ForwardVector).GetSafeNormal2D();
	const float Speed = VelCS.Size();
	SmoothedSpeed = FMath::FInterpTo(SmoothedSpeed, bFalling ? SmoothedSpeed : Speed, Dt, 10.f);
	if (Speed > 20.f)
	{
		// Dirección relativa a donde mira el cuerpo: X adelante, Y derecha.
		const FVector V = VelCS / Speed;
		const FVector Rel(FVector::DotProduct(FwdCS, V), FVector::CrossProduct(FwdCS, V).Z, 0.f);
		SmoothedDir = FMath::Lerp(SmoothedDir, Rel, 1.f - FMath::Exp(-Dt * 12.f)).GetSafeNormal2D();
		if (SmoothedDir.IsNearlyZero()) SmoothedDir = Rel;
	}
	ADSAlpha = FMath::FInterpConstantTo(ADSAlpha, S.bAiming ? 1.f : 0.f, Dt, 1.f / 0.2f);
	SprintAlpha = FMath::FInterpConstantTo(SprintAlpha, S.bSprinting && Speed > 100.f && S.Stance == EMW19TPStance::Stand ? 1.f : 0.f, Dt, 1.f / 0.2f);
	SmoothedPitch = FMath::FInterpTo(SmoothedPitch, FMath::Clamp(Pitch, -80.f, 80.f), Dt, 20.f);

	// --- Postura: de pie / agachado / cuerpo a tierra, fundidas (tirarse o levantarse del piso tarda más) ---
	const int32 TargetStance = FMath::Clamp((int32)S.Stance, 0, 2);
	const float StanceRate = 1.f / ((TargetStance == 2 || StanceW[2] > 0.01f) ? 0.45f : 0.22f);
	float SumStance = 0.f;
	for (int32 i = 0; i < 3; ++i)
	{
		StanceW[i] = FMath::FInterpConstantTo(StanceW[i], i == TargetStance ? 1.f : 0.f, Dt, StanceRate);
		SumStance += StanceW[i];
	}
	for (int32 i = 0; i < 3; ++i) StanceW[i] = SumStance > 0.f ? StanceW[i] / SumStance : (i == 0 ? 1.f : 0.f);

	// --- Locomoción de cada postura con peso, mezclada ---
	float AccW = 0.f;
	for (int32 i = 0; i < 3; ++i)
	{
		const float W = StanceW[i];
		if (W <= 0.001f) continue;
		// Si una postura no tiene clips, usa la de pie (mejor eso que la pose en T).
		FStanceSet& Set = (Stances[i].Idle || Stances[i].NumGaits > 0) ? Stances[i] : Stances[0];
		Pose = RefPose;
		ApplyStance(Set, Dt, &Set == &Stances[0] ? SprintAlpha : -1.f, !bFalling);
		if (AccW <= 0.f)
		{
			StanceAcc = Pose;
		}
		else
		{
			const float A = W / (AccW + W);
			for (int32 b = 0; b < Pose.Num(); ++b) StanceAcc[b].BlendWith(Pose[b], A);
		}
		AccW += W;
	}
	if (AccW > 0.f) Pose = StanceAcc;

	// --- Salto: despegue -> aire (bucle) -> aterrizaje ---
	if (bFalling && !bWasFalling)
	{
		AirTime = 0.f;
		bJumped = Vel.Z > 50.f || bStaticIdle; // el maniquí (cg_dummyAir) siempre despega
		// Dirección del salto: la del movimiento si venía corriendo, si no el salto quieto.
		if (SmoothedSpeed > 150.f)
		{
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(SmoothedDir.Y, SmoothedDir.X));
			AirDir = FMath::RoundToInt(FMath::Fmod(Angle + 360.f, 360.f) / 45.f) % 8;
		}
		else
		{
			AirDir = 8;
		}
		Land = FLayer();
	}
	if (!bFalling && bWasFalling && AirTime > 0.12f)
	{
		Land = FLayer();
		Land.Clip = JumpLand[AirDir] ? JumpLand[AirDir] : JumpLand[8];
		Land.FadeIn = 0.04f;
		Land.FadeOut = 0.25f;
		if (Land.Clip && CVarTPAnimLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: aterriza (%s) tras %.2f s en el aire"), *GetNameSafe(GetOwningActor()), *Land.Clip->Name, AirTime);
		}
	}
	bWasFalling = bFalling;
	if (bFalling) AirTime += Dt;
	AirW = FMath::FInterpConstantTo(AirW, bFalling && StanceW[2] < 0.5f ? 1.f : 0.f, Dt, bFalling ? 1.f / 0.1f : 1.f / 0.06f);
	if (AirW > 0.001f)
	{
		const FMW19BakedClip* Takeoff = bJumped ? (JumpTakeoff[AirDir] ? JumpTakeoff[AirDir] : JumpTakeoff[8]) : nullptr;
		const FMW19BakedClip* Air = JumpAir[AirDir] ? JumpAir[AirDir] : JumpAir[8];
		const float TakeoffLen = Takeoff ? Takeoff->GetLength() : 0.f;
		if (Takeoff && AirTime < TakeoffLen)
		{
			ApplyClip(Takeoff, AirTime, AirW);
		}
		else if (Air)
		{
			const float L = FMath::Max(Air->GetLength(), 0.1f);
			ApplyClip(Air, FMath::Fmod(AirTime - TakeoffLen, L), AirW);
		}
	}
	if (Land.Clip)
	{
		Land.Time += Dt;
		const float Len = Land.Clip->GetLength();
		// Corriendo, el aterrizaje del jog trae pasos de salida (1,4 s): se corta a los 0,35 s y vuelve la locomoción.
		const float End = SmoothedSpeed > 100.f ? FMath::Min(Len, 0.35f + Land.FadeOut) : Len;
		if (Land.Time >= End)
		{
			Land = FLayer();
		}
		else
		{
			const float In = FMath::Clamp(Land.Time / Land.FadeIn, 0.f, 1.f);
			const float Out = FMath::Clamp((End - Land.Time) / Land.FadeOut, 0.f, 1.f);
			ApplyClip(Land.Clip, Land.Time, FMath::Min(In, Out) * (1.f - StanceW[2]) * (1.f - AirW));
		}
	}

	// --- ADS (aditivo del arma) ---
	const FString Key = GetWeaponKey();
	if (Key != LastWeaponKey)
	{
		LastWeaponKey = Key;
	}
	const FMW19BakedClip* AdsAdd = FindClip({ FString::Printf(TEXT("iw9_mp_addoff_ar_%s_ads"), *Key), TEXT("iw9_mp_addoff_ar_mike4_ads") }, true);
	ApplyAdditive(AdsAdd, ADSAlpha * (1.f - SprintAlpha));

	// --- Acciones replicadas ---
	if (S.ActionSeq != LastActionSeq)
	{
		LastActionSeq = S.ActionSeq;
		StartAction(S.Action, Key);
	}
	const bool bNewShot = S.FireCount != LastFireCount;
	LastFireCount = S.FireCount;
	// Disparar o apuntar corta el inspect (igual que en los brazos): salta al final del clip y sale con su fundido.
	if (CurrentAction == EMW19TPAction::Inspect && Action.Clip && (bNewShot || S.bAiming))
	{
		Action.Time = FMath::Max(Action.Time, Action.Clip->GetLength() - Action.FadeOut);
		CurrentAction = EMW19TPAction::None;
	}
	if (bNewShot && (!Action.Clip || CurrentAction == EMW19TPAction::None))
	{
		StartFire(S.bAiming, Key);
	}
	auto TickLayer = [Dt](FLayer& L)
	{
		if (!L.Clip) return;
		L.Time += Dt;
		const float Len = L.Clip->GetLength();
		if (L.Time >= Len) { L = FLayer(); return; }
		const float In = L.FadeIn > 0.f ? FMath::Clamp(L.Time / L.FadeIn, 0.f, 1.f) : 1.f;
		const float Out = L.FadeOut > 0.f ? FMath::Clamp((Len - L.Time) / L.FadeOut, 0.f, 1.f) : 1.f;
		L.Weight = FMath::Min(In, Out);
		if (L.Kill >= 0.f)
		{
			L.Kill -= Dt / 0.1f;
			if (L.Kill <= 0.f) { L = FLayer(); return; }
			L.Weight *= L.Kill;
		}
	};
	TickLayer(Action);
	if (!Action.Clip) CurrentAction = EMW19TPAction::None;
	// Las acciones son de pie: solo mandan de j_spineupper para arriba (piernas y cadera siguen la postura y el andar). Cuerpo a
	// tierra no se aplican (los brazos de una recarga de pie sobre un torso acostado quedan en el aire).
	ApplyClip(Action.Clip, Action.Time, Action.Weight * (1.f - SprintAlpha * 0.5f) * (1.f - StanceW[2]), Action.bFingersOnly, true);
	for (int32 i = FireLayers.Num() - 1; i >= 0; --i)
	{
		TickLayer(FireLayers[i]);
		if (!FireLayers[i].Clip) FireLayers.RemoveAt(i);
	}
	for (const FLayer& L : FireLayers)
	{
		if (L.Clip->bAdditive) ApplyAdditive(L.Clip, L.Weight * (1.f - Action.Weight), L.Time);
		else ApplyClip(L.Clip, L.Time, L.Weight * (1.f - Action.Weight), L.bFingersOnly, true);
	}

	// --- Muerte: el clip manda sobre todo el cuerpo (con el desplazamiento de tag_origin) y se queda en su último cuadro ---
	float DeathW = 0.f;
	if (Death.Clip)
	{
		Death.Time += Dt;
		const float T = FMath::Min(Death.Time, Death.Clip->GetLength());
		DeathW = FMath::Clamp(Death.Time / FMath::Max(Death.FadeIn, 0.01f), 0.f, 1.f);
		ApplyClip(Death.Clip, T, DeathW);
		const int32 Origin = Mesh->GetBoneIndex(TEXT("tag_origin"));
		if (DeathOriginTrack != INDEX_NONE && Pose.IsValidIndex(Origin) && Death.Clip->NumFrames > 1)
		{
			const int32 NB = Death.Clip->Bones.Num();
			const float F = FMath::Clamp(T * Death.Clip->FrameRate, 0.f, float(Death.Clip->NumFrames - 1));
			const int32 F0 = FMath::FloorToInt(F), F1 = FMath::Min(F0 + 1, Death.Clip->NumFrames - 1);
			FTransform Cur;
			Cur.Blend(Death.Clip->Frames[F0 * NB + DeathOriginTrack], Death.Clip->Frames[F1 * NB + DeathOriginTrack], F - F0);
			const FTransform& First = Death.Clip->Frames[DeathOriginTrack];
			FTransform O = RefPose[Origin];
			O.SetRotation((First.GetRotation().Inverse() * Cur.GetRotation() * O.GetRotation()).GetNormalized());
			O.AddToTranslation((Cur.GetLocation() - First.GetLocation()) * DeathW);
			Pose[Origin] = O;
		}
	}

	// --- Pitch de la mira (la malla de primera persona copia la pose de antes de este paso) ---
	PoseNoPitch = Pose;
	ApplyPitch(SmoothedPitch * CVarTPPitchScale.GetValueOnGameThread() * (1.f - 0.6f * StanceW[2]) * (1.f - DeathW));

	GetProxyOnGameThread<FMW19BodyAnimInstanceProxy>().Pose = Pose;

	if (CVarTPAnimLog.GetValueOnGameThread() != 0 && (LogTimer += Dt) >= 1.f)
	{
		LogTimer = 0.f;
		const int32 Gun = Mesh->GetBoneIndex(TEXT("j_gun"));
		FVector GunCS = FVector::ZeroVector;
		if (Gun > 0)
		{
			FTransform T = Pose[Gun];
			for (int32 P = Parents[Gun]; P >= 0; P = Parents[P]) T = T * Pose[P];
			GunCS = T.GetLocation();
		}
		UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: %s postura (%.2f %.2f %.2f) aire %.2f pitch %.1f j_gun cs (%.1f %.1f %.1f) adelanteCS (%.2f %.2f)"), *GetNameSafe(GetOwningActor()),
			*DescribeState(), StanceW[0], StanceW[1], StanceW[2], AirW, SmoothedPitch, GunCS.X, GunCS.Y, GunCS.Z, FwdCS.X, FwdCS.Y);
	}
}
