#include "MW19ArmsMeshComponent.h"
#include "MW19BodyAnimInstance.h"
#include "MW19WeaponAnimInstance.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarLeftHandGlue(TEXT("cg_leftHandGlue"), 1,
	TEXT("1 = al final de cada cuadro la mano izquierda se vuelve a pegar al agarre del arma (IK hombro-codo-muñeca después de todo el ABP). 0 = apagado."), ECVF_Default);
static TAutoConsoleVariable<float> CVarLeftHandGlueMinCm(TEXT("cg_leftHandGlueMinCm"), 0.05f,
	TEXT("Distancia mínima (cm) entre la muñeca y su agarre para corregir."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMantleHandPlant(TEXT("cg_mantleHandPlant"), 1,
	TEXT("Mantle FP: 1 = la palma izquierda se apoya boca abajo sobre el borde detectado (IK después del ABP); 0 = solo el clip."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMantleHandSkin(TEXT("cg_mantleHandSkin"), 2.2f,
	TEXT("Mantle FP: distancia (cm) del plano de los huesos de la palma (muñeca y nudillos) a la piel de la palma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMantleHandFovComp(TEXT("cg_mantleHandFovComp"), 1,
	TEXT("Mantle FP: 1 = el objetivo de la palma se corrige por el FOV del viewmodel para que en pantalla quede sobre el borde real; 0 = sobre el borde en el mundo."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarMantleHandDepth(TEXT("cg_mantleHandDepth"), TEXT("6 14"),
	TEXT("Mantle FP: profundidad mínima y máxima (cm) del centro de la palma desde la cara del muro hacia adentro del borde."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarMantleGunStow(TEXT("cg_mantleGunStow"), TEXT("-60 20 -25"),
	TEXT("Mantle alto (gunless, tiers 4-5): giro \"pitch yaw roll\" (grados, ejes de la malla de brazos) del brazo derecho con el arma alrededor de j_shoulder_ri para sacarla de cuadro."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarMantleGunStowMove(TEXT("cg_mantleGunStowMove"), TEXT("-6 4 -6"),
	TEXT("Mantle alto: corrimiento (cm, adelante derecha arriba) del brazo derecho con el arma, además del giro de cg_mantleGunStow."), ECVF_Default);
static FVector ParseArmsVec(const FString& S)
{
	TArray<FString> P; S.Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(P);
	return FVector(P.Num() > 0 ? FCString::Atof(*P[0]) : 0.f, P.Num() > 1 ? FCString::Atof(*P[1]) : 0.f, P.Num() > 2 ? FCString::Atof(*P[2]) : 0.f);
}

void UMW19ArmsMeshComponent::FinalizeBoneTransform()
{
	UMW19WeaponAnimInstance* AI = Cast<UMW19WeaponAnimInstance>(GetAnimInstance());
	if (AI && AI->GunStowWeight > 0.001f)
	{
		StowRightArm(AI->GunStowWeight);
	}
	if (AI && !AI->GunGesture.Equals(FTransform::Identity, 1e-4f))
	{
		MoveGunArm(AI->GunGesture);
	}
	if (AI && AI->LedgePlantWeight > 0.001f)
	{
		PlantLeftHandOnLedge();
	}
	else if (CVarLeftHandGlue.GetValueOnGameThread() != 0)
	{
		GlueLeftHand();
	}
	// Al final: en el clip las dos manos se mueven sobre el arma (la izquierda ya quedó en su agarre).
	if (FidgetClip && FidgetWeight > 0.001f) AddFidget();
	Super::FinalizeBoneTransform();
}

void UMW19ArmsMeshComponent::AddFidget()
{
	const USkeletalMesh* Mesh = GetSkeletalMeshAsset();
	if (!Mesh) return;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	TArray<FTransform>& CS = GetEditableComponentSpaceTransforms();
	if (CS.Num() != Ref.GetNum()) return;
	if (FidgetMapped != FidgetClip || FidgetTracks.Num() != CS.Num())
	{
		FidgetMapped = FidgetClip;
		FidgetTracks.Init(INDEX_NONE, CS.Num());
		for (int32 T = 0; T < FidgetClip->Bones.Num(); ++T)
		{
			const int32 B = Ref.FindBoneIndex(FidgetClip->Bones[T]);
			if (B != INDEX_NONE) FidgetTracks[B] = T;
		}
	}
	const float F = FMath::Clamp(FidgetTime * FidgetClip->FrameRate, 0.f, float(FidgetClip->NumFrames - 1));
	const int32 F0 = FMath::FloorToInt(F), F1 = FMath::Min(F0 + 1, FidgetClip->NumFrames - 1);
	const TArray<FTransform> Old = CS;
	TArray<bool, TInlineAllocator<256>> Moved;
	Moved.Init(false, CS.Num());
	for (int32 i = 1; i < CS.Num(); ++i)
	{
		const int32 P = Ref.GetParentIndex(i), T = FidgetTracks[i];
		FTransform Local;
		bool bOwn = false;
		if (T != INDEX_NONE)
		{
			FTransform Now;
			Now.Blend(FidgetClip->Key(F0, T), FidgetClip->Key(F1, T), F - F0);
			const FTransform Rest = FidgetClip->Key(0, T);
			const FQuat Q = FQuat::Slerp(FQuat::Identity, Rest.GetRotation().Inverse() * Now.GetRotation(), FidgetWeight);
			const FVector D = (Now.GetLocation() - Rest.GetLocation()) * FidgetWeight;
			bOwn = Q.GetAngle() > 1e-4f || D.SizeSquared() > 1e-6f;
			if (bOwn)
			{
				Local = Old[i].GetRelativeTransform(Old[P]);
				Local.SetRotation((Local.GetRotation() * Q).GetNormalized());
				Local.AddToTranslation(D);
			}
		}
		if (!bOwn && !Moved[P]) continue;
		if (!bOwn) Local = Old[i].GetRelativeTransform(Old[P]);
		CS[i] = Local * CS[P];
		Moved[i] = true;
	}
}

void UMW19ArmsMeshComponent::CacheBones()
{
	const USkeletalMesh* Mesh = GetSkeletalMeshAsset();
	if (!Mesh || CachedMesh == Mesh) return;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	CachedMesh = Mesh;
	ShoulderIdx = Ref.FindBoneIndex(TEXT("j_shoulder_le"));
	ElbowIdx = Ref.FindBoneIndex(TEXT("j_elbow_le"));
	WristIdx = Ref.FindBoneIndex(TEXT("j_wrist_le"));
	GunIdx = Ref.FindBoneIndex(TEXT("j_gun"));
	RShoulderIdx = Ref.FindBoneIndex(TEXT("j_shoulder_ri"));
	TagWeaponIdx = Ref.FindBoneIndex(TEXT("tag_weapon"));
	TagTorsoIdx = Ref.FindBoneIndex(TEXT("tag_torso"));
	RightArmBones.Reset();
	bool bGunInArm = false;
	for (int32 i = 0; i < Ref.GetNum(); ++i)
	{
		for (int32 p = i; p != INDEX_NONE; p = Ref.GetParentIndex(p))
		{
			if ((RShoulderIdx != INDEX_NONE && p == RShoulderIdx) || (GunIdx != INDEX_NONE && p == GunIdx))
			{
				RightArmBones.Add(i);
				if (i == GunIdx && p == RShoulderIdx) bGunInArm = true;
				break;
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[MANTLEHAND] brazo derecho: %d huesos, j_gun cuelga del hombro derecho: %d"), RightArmBones.Num(), (int32)bGunInArm);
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
	// Nudillos: el hueso más cercano a la muñeca de cada dedo (índice, medio, meñique) que cuelga de j_wrist_le.
	IndexIdx = MidIdx = PinkyIdx = INDEX_NONE;
	int32 Depth[3] = { 99, 99, 99 };
	for (int32 i = 0; i < Ref.GetNum() && WristIdx != INDEX_NONE; ++i)
	{
		int32 D = 0;
		int32 p = i;
		for (; p != INDEX_NONE && p != WristIdx; p = Ref.GetParentIndex(p)) ++D;
		if (p != WristIdx || D == 0) continue;
		const FString N = Ref.GetBoneName(i).ToString().ToLower();
		const int32 K = N.Contains(TEXT("index")) ? 0 : (N.Contains(TEXT("mid")) ? 1 : (N.Contains(TEXT("pinky")) ? 2 : -1));
		if (K < 0 || D >= Depth[K]) continue;
		Depth[K] = D;
		(K == 0 ? IndexIdx : (K == 1 ? MidIdx : PinkyIdx)) = i;
	}
	UE_LOG(LogTemp, Display, TEXT("[MANTLEHAND] nudillos: índice %s medio %s meñique %s"),
		IndexIdx != INDEX_NONE ? *Ref.GetBoneName(IndexIdx).ToString() : TEXT("-"),
		MidIdx != INDEX_NONE ? *Ref.GetBoneName(MidIdx).ToString() : TEXT("-"),
		PinkyIdx != INDEX_NONE ? *Ref.GetBoneName(PinkyIdx).ToString() : TEXT("-"));
}

bool UMW19ArmsMeshComponent::SolveLeftArm(TArray<FTransform>& CS, const FVector& T, TFunctionRef<FQuat(const FQuat&)> WristRot)
{
	const FVector S = CS[ShoulderIdx].GetLocation();
	const FVector E = CS[ElbowIdx].GetLocation();
	const FVector W = CS[WristIdx].GetLocation();

	// IK de dos huesos en el plano del codo actual.
	const float A = (E - S).Size(), B = (W - E).Size();
	if (A < 0.1f || B < 0.1f) return false;
	FVector ST = T - S;
	float D = ST.Size();
	if (D < KINDA_SMALL_NUMBER) return false;
	const FVector U = ST / D;
	D = FMath::Clamp(D, FMath::Abs(A - B) + 0.01f, A + B - 0.01f);
	const float CosA = FMath::Clamp((A * A + D * D - B * B) / (2.f * A * D), -1.f, 1.f);
	FVector Bend = (E - S) - U * FVector::DotProduct(E - S, U);
	if (!Bend.Normalize()) { Bend = FVector::CrossProduct(U, FVector::UpVector).GetSafeNormal(); }
	const FVector ENew = S + U * (A * CosA) + Bend * (A * FMath::Sqrt(FMath::Max(1.f - CosA * CosA, 0.f)));

	const FQuat DUpper = FQuat::FindBetweenVectors(E - S, ENew - S);
	const FVector WAfterUpper = ENew + DUpper.RotateVector(W - E);
	const FQuat DFore = FQuat::FindBetweenVectors(WAfterUpper - ENew, S + U * D - ENew);

	const FQuat WristRotNow = DFore * DUpper * CS[WristIdx].GetRotation();
	const FQuat DWrist = WristRot(WristRotNow) * WristRotNow.Inverse();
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
			// Mano: alrededor de la muñeca.
			X.SetLocation(WFinal + DWrist.RotateVector(X.GetLocation() - WFinal));
			X.SetRotation(DWrist * X.GetRotation());
		}
		CS[i] = X;
	}
	// El hombro mismo gira (su orientación lleva al brazo).
	CS[ShoulderIdx].SetRotation(DUpper * CS[ShoulderIdx].GetRotation());
	return true;
}

void UMW19ArmsMeshComponent::StowRightArm(float Weight)
{
	if (!GetSkeletalMeshAsset()) return;
	CacheBones();
	TArray<FTransform>& CS = GetEditableComponentSpaceTransforms();
	if (RShoulderIdx == INDEX_NONE || !CS.IsValidIndex(RShoulderIdx)) return;
	const float W = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(Weight, 0.f, 1.f));
	const FVector R = ParseArmsVec(CVarMantleGunStow.GetValueOnGameThread());
	const FQuat Q = FQuat::Slerp(FQuat::Identity, FRotator(R.X, R.Y, R.Z).Quaternion(), W);
	const FVector Move = ParseArmsVec(CVarMantleGunStowMove.GetValueOnGameThread()) * W;
	const FVector S = CS[RShoulderIdx].GetLocation();
	for (const int32 i : RightArmBones)
	{
		if (!CS.IsValidIndex(i)) continue;
		FTransform& X = CS[i];
		X.SetLocation(S + Q.RotateVector(X.GetLocation() - S) + Move);
		X.SetRotation(Q * X.GetRotation());
	}
}

void UMW19ArmsMeshComponent::MoveGunArm(const FTransform& Delta)
{
	if (!GetSkeletalMeshAsset()) return;
	CacheBones();
	TArray<FTransform>& CS = GetEditableComponentSpaceTransforms();
	if (!CS.IsValidIndex(TagWeaponIdx) || !CS.IsValidIndex(TagTorsoIdx)) return;
	// El delta del clip gira alrededor de tag_weapon y está en los ejes de tag_torso (igual que el del slide).
	const FVector P = CS[TagWeaponIdx].GetLocation();
	const FQuat Torso = CS[TagTorsoIdx].GetRotation(), Q = Torso * Delta.GetRotation() * Torso.Inverse();
	const FVector T = Torso.RotateVector(Delta.GetTranslation());
	for (const int32 i : RightArmBones)
	{
		if (!CS.IsValidIndex(i)) continue;
		FTransform& X = CS[i];
		X.SetLocation(P + Q.RotateVector(X.GetLocation() - P) + T);
		X.SetRotation((Q * X.GetRotation()).GetNormalized());
	}
}

void UMW19ArmsMeshComponent::GlueLeftHand()
{
	UMW19WeaponAnimInstance* AI = Cast<UMW19WeaponAnimInstance>(GetAnimInstance());
	if (!GetSkeletalMeshAsset() || !AI || !AI->bLeftWristInGunValid) return;
	const float Weight = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(AI->LeftHandPinWeight, 0.f, 1.f));
	if (Weight <= 0.001f) return;
	CacheBones();
	if (ShoulderIdx == INDEX_NONE || ElbowIdx == INDEX_NONE || WristIdx == INDEX_NONE || GunIdx == INDEX_NONE) return;

	TArray<FTransform>& CS = GetEditableComponentSpaceTransforms();
	if (!CS.IsValidIndex(FMath::Max(FMath::Max(ShoulderIdx, ElbowIdx), FMath::Max(WristIdx, GunIdx))) || ChainLevel.Num() != CS.Num()) return;

	const FTransform Gun = CS[GunIdx];
	const FVector W = CS[WristIdx].GetLocation();
	const FVector Goal = Gun.TransformPosition(AI->LeftWristInGun);
	const FVector T = FMath::Lerp(W, Goal, Weight);
	if (FVector::Dist(T, W) < CVarLeftHandGlueMinCm.GetValueOnGameThread()) return;
	// Rotación de la muñeca: la del agarre respecto del arma (mezclada con el peso).
	const FQuat GripRot = Gun.GetRotation() * AI->LeftWristRotInGun;
	SolveLeftArm(CS, T, [&](const FQuat& Now) { return FQuat::Slerp(Now, GripRot, Weight); });
}

// Mantle: la palma izquierda boca abajo, con los dedos hacia adentro del muro, apoyada al ras sobre la cara de arriba del
// obstáculo. La palma se arma con la muñeca y los nudillos (índice, medio, meñique): el centro está entre la muñeca y los
// nudillos y la piel, cg_mantleHandSkin cm debajo de ese plano. La posición lateral y la profundidad salen del clip (lo que la
// mano ya hace), con la profundidad acotada a cg_mantleHandDepth desde la cara del muro; la altura es la del borde + la calibración del tier.
void UMW19ArmsMeshComponent::PlantLeftHandOnLedge()
{
	UMW19WeaponAnimInstance* AI = Cast<UMW19WeaponAnimInstance>(GetAnimInstance());
	if (!GetSkeletalMeshAsset() || !AI) return;
	CacheBones();
	if (ShoulderIdx == INDEX_NONE || ElbowIdx == INDEX_NONE || WristIdx == INDEX_NONE || IndexIdx == INDEX_NONE || MidIdx == INDEX_NONE || PinkyIdx == INDEX_NONE) return;
	TArray<FTransform>& CS = GetEditableComponentSpaceTransforms();
	if (ChainLevel.Num() != CS.Num()) return;
	// cg_mantleHandPlant 0: solo mide (la palma del clip contra el borde), sin mover el brazo.
	const float Weight = CVarMantleHandPlant.GetValueOnGameThread() != 0 ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(AI->LedgePlantWeight, 0.f, 1.f)) : 0.f;
	const FTransform& CT = GetComponentTransform();

	auto Palm = [&](FVector& Center, FVector& Finger, FVector& Normal)
	{
		const FVector Wr = CS[WristIdx].GetLocation(), I = CS[IndexIdx].GetLocation(), M = CS[MidIdx].GetLocation(), P = CS[PinkyIdx].GetLocation();
		Finger = (M - Wr).GetSafeNormal();
		const FVector Across = (I - P).GetSafeNormal(); // del meñique al índice
		// Mano izquierda: dedos adelante e índice a la derecha => palma hacia abajo (-Z) = -(Finger x Across).
		Normal = -FVector::CrossProduct(Finger, Across).GetSafeNormal();
		Center = 0.5f * Wr + 0.5f * (I + M + P) / 3.f;
	};
	FVector C, F, N;
	Palm(C, F, N);
	const float Skin = CVarMantleHandSkin.GetValueOnGameThread();
	const FVector ContactCS = C + N * Skin;
	const FVector ContactWS = CT.TransformPosition(ContactCS);

	// Objetivo en el mundo: misma posición lateral, profundidad acotada, altura del borde + contacto.
	const FVector Into = FVector(AI->LedgeIntoWS.X, AI->LedgeIntoWS.Y, 0.f).GetSafeNormal();
	FVector DepthMinMax(6.f, 14.f, 0.f);
	{
		TArray<FString> P; CVarMantleHandDepth.GetValueOnGameThread().Replace(TEXT("_"), TEXT(" ")).ParseIntoArrayWS(P);
		if (P.Num() >= 2) { DepthMinMax.X = FCString::Atof(*P[0]); DepthMinMax.Y = FCString::Atof(*P[1]); }
	}
	const float DepthNow = FVector::DotProduct(ContactWS - AI->LedgeWallPointWS, Into);
	// Calibración del tier (GetCurrentVMHandOffset): X más adentro del muro, Y al costado (derecha), Z = altura de la piel sobre el
	// borde (0,1 cm).
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Into);
	const FVector& Cal = AI->LedgeHandOffset;
	FVector TargetWS = ContactWS + Into * (FMath::Clamp(DepthNow, DepthMinMax.X, DepthMinMax.Y) - DepthNow + Cal.X) + Side * Cal.Y;
	TargetWS.Z = AI->LedgeTopZ + Cal.Z;
	AI->LedgeTargetWS = TargetWS;
	// Compensación del FOV del viewmodel (ver LedgeFovK): mismo punto en pantalla que el borde real.
	FVector DrawWS = TargetWS;
	if (CVarMantleHandFovComp.GetValueOnGameThread() != 0 && FMath::Abs(AI->LedgeFovK - 1.f) > 1e-3f)
	{
		const FVector V = AI->LedgeCamRot.UnrotateVector(TargetWS - AI->LedgeCamLoc);
		DrawWS = AI->LedgeCamLoc + AI->LedgeCamRot.RotateVector(FVector(V.X, V.Y * AI->LedgeFovK, V.Z * AI->LedgeFovK));
	}
	const FVector TargetCS = CT.InverseTransformPosition(DrawWS);

	// Rotación de la mano: palma hacia abajo y dedos hacia adentro del muro (en el espacio del componente).
	const FVector DownCS = CT.InverseTransformVectorNoScale(FVector::DownVector).GetSafeNormal();
	FVector IntoCS = CT.InverseTransformVectorNoScale(Into);
	IntoCS = (IntoCS - DownCS * FVector::DotProduct(IntoCS, DownCS)).GetSafeNormal();
	const FQuat Cur = FRotationMatrix::MakeFromXZ(F, N).ToQuat();
	const FQuat Goal = FRotationMatrix::MakeFromXZ(IntoCS, DownCS).ToQuat();
	const FQuat DRot = FQuat::Slerp(FQuat::Identity, Goal * Cur.Inverse(), Weight);

	const FVector Wr = CS[WristIdx].GetLocation();
	const FVector Off = DRot.RotateVector(ContactCS - Wr); // de la muñeca a la piel de la palma, ya girado
	const FVector GoalContact = FMath::Lerp(ContactCS, TargetCS, Weight);
	AI->LedgePalmDistPre = FVector::Dist(ContactCS, TargetCS);
	const FQuat WristFinal = DRot * CS[WristIdx].GetRotation();
	if (Weight > 0.f) SolveLeftArm(CS, GoalContact - Off, [&](const FQuat&) { return WristFinal; });

	// Medición después del IK (con el brazo alcanzando o no).
	FVector C2, F2, N2;
	Palm(C2, F2, N2);
	const FVector Contact2WS = CT.TransformPosition(C2 + N2 * Skin);
	AI->LedgePalmDistPost = FVector::Dist(Contact2WS, DrawWS);
	AI->LedgePalmGapZ = Contact2WS.Z - DrawWS.Z + (TargetWS.Z - AI->LedgeTopZ);
	AI->LedgePalmWS = Contact2WS;
}
