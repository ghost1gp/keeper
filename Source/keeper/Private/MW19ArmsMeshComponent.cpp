#include "MW19ArmsMeshComponent.h"
#include "MW19WeaponAnimInstance.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarLeftHandGlue(TEXT("cg_leftHandGlue"), 1,
	TEXT("1 = al final de cada cuadro la mano izquierda se vuelve a pegar al agarre del arma (IK hombro-codo-muñeca después de todo el ABP). 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftHandGlueMinCm(TEXT("cg_leftHandGlueMinCm"), 0.05f,
	TEXT("Distancia mínima (cm) entre la muñeca y su agarre para corregir."), ECVF_Default);

void UMW19ArmsMeshComponent::FinalizeBoneTransform()
{
	if (CVarLeftHandGlue.GetValueOnGameThread() != 0)
	{
		GlueLeftHand();
	}
	Super::FinalizeBoneTransform();
}

void UMW19ArmsMeshComponent::GlueLeftHand()
{
	const USkeletalMesh* Mesh = GetSkeletalMeshAsset();
	UMW19WeaponAnimInstance* AI = Cast<UMW19WeaponAnimInstance>(GetAnimInstance());
	if (!Mesh || !AI || !AI->bLeftWristInGunValid) return;
	const float Weight = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(AI->LeftHandPinWeight, 0.f, 1.f));
	if (Weight <= 0.001f) return;

	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	if (CachedMesh != Mesh)
	{
		CachedMesh = Mesh;
		ShoulderIdx = Ref.FindBoneIndex(TEXT("j_shoulder_le"));
		ElbowIdx = Ref.FindBoneIndex(TEXT("j_elbow_le"));
		WristIdx = Ref.FindBoneIndex(TEXT("j_wrist_le"));
		GunIdx = Ref.FindBoneIndex(TEXT("j_gun"));
		ChainLevel.Init(0, Ref.GetNum());
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			for (int32 p = i; p != INDEX_NONE; p = Ref.GetParentIndex(p))
			{
				if (p == WristIdx) { ChainLevel[i] = 3; break; }
				if (p == ElbowIdx) { ChainLevel[i] = 2; break; }
				if (p == ShoulderIdx) { ChainLevel[i] = 1; break; }
			}
		}
	}
	if (ShoulderIdx == INDEX_NONE || ElbowIdx == INDEX_NONE || WristIdx == INDEX_NONE || GunIdx == INDEX_NONE) return;

	TArray<FTransform>& CS = GetEditableComponentSpaceTransforms();
	if (!CS.IsValidIndex(FMath::Max(FMath::Max(ShoulderIdx, ElbowIdx), FMath::Max(WristIdx, GunIdx))) || ChainLevel.Num() != CS.Num()) return;

	const FTransform Gun = CS[GunIdx];
	const FVector S = CS[ShoulderIdx].GetLocation();
	const FVector E = CS[ElbowIdx].GetLocation();
	const FVector W = CS[WristIdx].GetLocation();
	const FVector Goal = Gun.TransformPosition(AI->LeftWristInGun);
	const FVector T = FMath::Lerp(W, Goal, Weight);
	if (FVector::Dist(T, W) < CVarLeftHandGlueMinCm.GetValueOnGameThread()) return;

	// IK de dos huesos en el plano del codo actual.
	const float A = (E - S).Size(), B = (W - E).Size();
	if (A < 0.1f || B < 0.1f) return;
	FVector ST = T - S;
	float D = ST.Size();
	if (D < KINDA_SMALL_NUMBER) return;
	const FVector U = ST / D;
	D = FMath::Clamp(D, FMath::Abs(A - B) + 0.01f, A + B - 0.01f);
	const float CosA = FMath::Clamp((A * A + D * D - B * B) / (2.f * A * D), -1.f, 1.f);
	FVector Bend = (E - S) - U * FVector::DotProduct(E - S, U);
	if (!Bend.Normalize()) { Bend = FVector::CrossProduct(U, FVector::UpVector).GetSafeNormal(); }
	const FVector ENew = S + U * (A * CosA) + Bend * (A * FMath::Sqrt(FMath::Max(1.f - CosA * CosA, 0.f)));

	const FQuat DUpper = FQuat::FindBetweenVectors(E - S, ENew - S);
	const FVector WAfterUpper = ENew + DUpper.RotateVector(W - E);
	const FQuat DFore = FQuat::FindBetweenVectors(WAfterUpper - ENew, S + U * D - ENew);

	// Rotación de la muñeca: la del agarre respecto del arma (mezclada con el peso).
	const FQuat WristRotNow = DFore * DUpper * CS[WristIdx].GetRotation();
	const FQuat WristRotGoal = FQuat::Slerp(WristRotNow, Gun.GetRotation() * AI->LeftWristRotInGun, Weight);
	const FQuat DWrist = WristRotGoal * WristRotNow.Inverse();
	const FVector WFinal = S + U * D;

	for (int32 i = 0; i < CS.Num(); ++i)
	{
		const uint8 L = ChainLevel[i];
		if (L == 0 || i == ShoulderIdx) continue;
		FTransform X = CS[i];
		// Brazo: alrededor del hombro.
		X.SetLocation(S + DUpper.RotateVector(X.GetLocation() - S));
		X.SetRotation(DUpper * X.GetRotation());
		if (L >= 2)
		{
			// Antebrazo: alrededor del codo nuevo.
			X.SetLocation(ENew + DFore.RotateVector(X.GetLocation() - ENew));
			X.SetRotation(DFore * X.GetRotation());
		}
		if (L == 3)
		{
			// Mano: alrededor de la muñeca, con la rotación del agarre.
			X.SetLocation(WFinal + DWrist.RotateVector(X.GetLocation() - WFinal));
			X.SetRotation(DWrist * X.GetRotation());
		}
		CS[i] = X;
	}
	// El hombro mismo gira (su orientación lleva al brazo).
	CS[ShoulderIdx].SetRotation(DUpper * CS[ShoulderIdx].GetRotation());
}
