// MW19BodyAnimInstance.cpp — ver el header.
#include "MW19BodyAnimInstance.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19MovementComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "WeaponAnimSet.h"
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
static TAutoConsoleVariable<float> CVarTPPitchScale(TEXT("cg_tpPitchScale"), 1.f,
	TEXT("Escala del pitch de la mira repartido en columna/cuello del cuerpo de tercera persona (1 = todo el ángulo)."), ECVF_Default);

namespace
{
	// Numpad de IW: 8 adelante, 9 adelante-derecha, 6 derecha, 3 atrás-derecha, 2 atrás, 1 atrás-izquierda, 4 izquierda, 7 adelante-izquierda.
	const int32 GNumpad[8] = { 8, 9, 6, 3, 2, 1, 4, 7 };
	const TCHAR* GGaitFormat[3] = { TEXT("iw9_mp_strafe_walk"), TEXT("iw9_mp_strafe_run"), TEXT("iw9_mp_strafe_sprint_ar") };
	const TCHAR* GGaitName[3] = { TEXT("walk"), TEXT("run"), TEXT("sprint") };
	// Velocidad de cada andar (cm/s) si el clip no trae el avance de tag_origin (medido en los .seanim: walk 228, run 475, sprint 677).
	const float GGaitFallbackSpeed[3] = { 228.6f, 475.f, 677.f };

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

void UMW19BodyAnimInstance::ApplyClip(const FMW19BakedClip* Clip, float Time, float Weight, bool bFingersOnly)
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
		SmoothedSpeed, SmoothedDir.X, SmoothedDir.Y, ADSAlpha, SprintAlpha, LocoPhase, (int32)CurrentAction,
		Action.Clip ? *Action.Clip->Name : TEXT("-"), Action.Time, Action.Clip ? Action.Clip->GetLength() : 0.f, Action.Weight,
		FireLayers.Num() ? *FireLayers.Last().Clip->Name : TEXT("-"), (float)FireLayers.Num());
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
		for (int32 i = 0; i < R.GetNum(); ++i)
		{
			Parents[i] = R.GetParentIndex(i);
			if (IsFingerBone(R.GetBoneName(i).ToString())) FingerBones.Add(R.GetBoneName(i));
		}
		BoneMaps.Reset();
		Idle = FindClip({ TEXT("wm_stand_idle"), TEXT("iw9_mp_stand_idle_pose"), TEXT("sdr_mp_stand_idle01") });
		int32 Found = 0;
		for (int32 G = 0; G < 3; ++G)
		{
			for (int32 D = 0; D < 8; ++D)
			{
				Gaits[G][D] = FindClip({ FString::Printf(TEXT("%s_%d"), GGaitFormat[G], GNumpad[D]) });
				GaitSpeed[G][D] = GGaitFallbackSpeed[G];
				if (const FMW19BakedClip* C = Gaits[G][D])
				{
					++Found;
					const float Len = C->GetLength();
					const float Dist = FVector(C->RootMotion.X, C->RootMotion.Y, 0.f).Size();
					if (Len > 0.f && Dist > 10.f) GaitSpeed[G][D] = Dist / Len;
				}
			}
		}
		UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: idle=%s, %d clips de locomocion (walk %.0f, run %.0f, sprint %.0f cm/s adelante)"),
			*GetNameSafe(GetOwningActor()), Idle ? *Idle->Name : TEXT("(ninguno)"), Found, GaitSpeed[0][0], GaitSpeed[1][0], GaitSpeed[2][0]);
		bInitialized = true;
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
	SprintAlpha = FMath::FInterpConstantTo(SprintAlpha, S.bSprinting && Speed > 100.f ? 1.f : 0.f, Dt, 1.f / 0.2f);
	SmoothedPitch = FMath::FInterpTo(SmoothedPitch, FMath::Clamp(Pitch, -80.f, 80.f), Dt, 20.f);

	// --- Locomoción ---
	struct FW { const FMW19BakedClip* Clip; float W; float Speed; };
	TArray<FW, TInlineAllocator<8>> Moving;
	const float MoveAlpha = FMath::Clamp(SmoothedSpeed / 80.f, 0.f, 1.f);
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(SmoothedDir.Y, SmoothedDir.X)); // 0 adelante, +90 derecha
	const float Slot = FMath::Fmod(Angle + 360.f, 360.f) / 45.f;
	const int32 D0 = FMath::FloorToInt(Slot) % 8;
	const int32 D1 = (D0 + 1) % 8;
	const float DA = Slot - FMath::FloorToFloat(Slot);
	const float WalkW = FMath::Clamp((GGaitFallbackSpeed[1] - SmoothedSpeed) / (GGaitFallbackSpeed[1] - GGaitFallbackSpeed[0]), 0.f, 1.f);
	const float GaitW[3] = { WalkW * (1.f - SprintAlpha), (1.f - WalkW) * (1.f - SprintAlpha), SprintAlpha };
	for (int32 G = 0; G < 3; ++G)
	{
		if (GaitW[G] <= 0.001f) continue;
		int32 A = D0, B = D1;
		// El sprint solo tiene 7/8/9: las otras direcciones usan el de adelante.
		if (!Gaits[G][A]) A = 0;
		if (!Gaits[G][B]) B = 0;
		if (Gaits[G][A]) Moving.Add({ Gaits[G][A], GaitW[G] * (1.f - DA), GaitSpeed[G][A] });
		if (Gaits[G][B]) Moving.Add({ Gaits[G][B], GaitW[G] * DA, GaitSpeed[G][B] });
	}
	float SumW = 0.f, SumLen = 0.f, SumSpeed = 0.f;
	for (const FW& M : Moving) { SumW += M.W; SumLen += M.W * M.Clip->GetLength(); SumSpeed += M.W * M.Speed; }
	if (SumW > 0.f && !bFalling)
	{
		const float Len = FMath::Max(SumLen / SumW, 0.1f);
		const float Rate = FMath::Clamp(SmoothedSpeed / FMath::Max(SumSpeed / SumW, 1.f), 0.5f, 1.6f);
		LocoPhase = FMath::Fmod(LocoPhase + Dt * Rate / Len, 1.f);
	}
	ApplyClip(Idle, 0.f, 1.f);
	float Acc = 1.f - MoveAlpha;
	for (const FW& M : Moving)
	{
		const float W = M.W / FMath::Max(SumW, 0.001f) * MoveAlpha;
		if (W <= 0.001f) continue;
		Acc += W;
		ApplyClip(M.Clip, LocoPhase * M.Clip->GetLength(), W / Acc);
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
	ApplyClip(Action.Clip, Action.Time, Action.Weight * (1.f - SprintAlpha * 0.5f), Action.bFingersOnly);
	for (int32 i = FireLayers.Num() - 1; i >= 0; --i)
	{
		TickLayer(FireLayers[i]);
		if (!FireLayers[i].Clip) FireLayers.RemoveAt(i);
	}
	for (const FLayer& L : FireLayers)
	{
		if (L.Clip->bAdditive) ApplyAdditive(L.Clip, L.Weight * (1.f - Action.Weight), L.Time);
		else ApplyClip(L.Clip, L.Time, L.Weight * (1.f - Action.Weight), L.bFingersOnly);
	}

	// --- Pitch de la mira ---
	ApplyPitch(SmoothedPitch * CVarTPPitchScale.GetValueOnGameThread());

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
		UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: %s pitch %.1f j_gun cs (%.1f %.1f %.1f) adelanteCS (%.2f %.2f)"), *GetNameSafe(GetOwningActor()), *DescribeState(), SmoothedPitch,
			GunCS.X, GunCS.Y, GunCS.Z, FwdCS.X, FwdCS.Y);
	}
}
