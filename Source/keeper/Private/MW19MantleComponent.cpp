// MW19MantleComponent.cpp
#include "MW19MantleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Animation/AnimSequence.h"
#include "Curves/CurveFloat.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Animation/Skeleton.h"
#include "HAL/IConsoleManager.h"
#include "Engine/StreamableManager.h"

static TAutoConsoleVariable<float> CVarMantleEntryCarry(TEXT("cg_mantleEntryCarry"), 0.1f,
	TEXT("Mantle: constante de tiempo (s) con que la cápsula conserva la velocidad de llegada hacia el muro al empezar (sin pasar la cara del muro). 0 = frena en seco (antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMantleExitCarry(TEXT("cg_mantleExitCarry"), 1,
	TEXT("Mantle: 1 = al terminar sale con la velocidad horizontal que traía la cápsula en el último tramo si es mayor que ExitForwardBoostSpeed (sin escalón de velocidad)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMantlePreload(TEXT("cg_mantlePreload"), 1,
	TEXT("1 = los clips de mantle de todos los tiers se cargan en segundo plano al aparecer el personaje (antes: carga síncrona en el cuadro del salto)."), ECVF_Default);

static FStreamableManager& MantleStreamer()
{
	static FStreamableManager Manager;
	return Manager;
}

UMW19MantleComponent::UMW19MantleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	InitDefaultTiers();
}

void UMW19MantleComponent::BeginPlay()
{
	Super::BeginPlay();

	OwnerCharacter = Cast<ACharacter>(GetOwner());
	OwnerMovement = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;

	if (MantleTiers.Num() == 0)
	{
		InitDefaultTiers();
	}
	PreloadClips();
}

void UMW19MantleComponent::PreloadClips()
{
	if (CVarMantlePreload.GetValueOnGameThread() == 0 || PreloadHandle.IsValid())
	{
		return;
	}
	TArray<FSoftObjectPath> Paths;
	for (const FMantleTierConfig& T : MantleTiers)
	{
		for (const TSoftObjectPtr<UAnimSequence>* S : { &T.VMClip, &T.VMRHandClip, &T.BodyClip, &T.VaultVMClip, &T.VaultVMRHandClip, &T.VaultBodyClip })
		{
			if (!S->IsNull()) Paths.AddUnique(S->ToSoftObjectPath());
		}
	}
	if (Paths.Num() == 0)
	{
		return;
	}
	PreloadHandle = MantleStreamer().RequestAsyncLoad(Paths, FStreamableDelegate::CreateUObject(this, &UMW19MantleComponent::OnClipsPreloaded),
		FStreamableManager::AsyncLoadHighPriority);
}

void UMW19MantleComponent::OnClipsPreloaded()
{
	PreloadedClips.Reset();
	PreloadedBodyClips.Reset();
	for (const FMantleTierConfig& T : MantleTiers)
	{
		for (const TSoftObjectPtr<UAnimSequence>* S : { &T.VMClip, &T.VMRHandClip, &T.BodyClip, &T.VaultVMClip, &T.VaultVMRHandClip, &T.VaultBodyClip })
		{
			if (UAnimSequence* Seq = S->Get())
			{
				PreloadedClips.AddUnique(Seq);
				if (S == &T.BodyClip || S == &T.VaultBodyClip) PreloadedBodyClips.AddUnique(Seq);
			}
		}
	}
	// Las curvas de la cápsula se sacan acá, no en el cuadro del salto.
	UAnimSequence* Saved = CurrentBodyClip;
	for (UAnimSequence* Body : PreloadedBodyClips)
	{
		CurrentBodyClip = Body;
		BuildClipCurves();
	}
	CurrentBodyClip = Saved;
	if (bIsMantling)
	{
		BuildClipCurves(); // terminó de cargar a mitad de un mantle: las curvas vuelven a ser las del clip actual
	}
	else
	{
		ClipVCurve.Reset();
		ClipHCurve.Reset();
	}
}

float UMW19MantleComponent::EntryCarry(float Time) const
{
	const float Tau = CVarMantleEntryCarry.GetValueOnGameThread();
	if (Tau <= 0.f || EntrySpeed <= 0.f || EntryGap <= 0.f) return 0.f;
	return FMath::Min(EntrySpeed * Tau * (1.f - FMath::Exp(-Time / Tau)), EntryGap);
}

void UMW19MantleComponent::InitDefaultTiers()
{
	MantleTiers.Reset();

	auto MakeSeq = [](const TCHAR* PackagePath) -> TSoftObjectPtr<UAnimSequence>
	{
		const FString Name = FPackageName::GetShortName(PackagePath);
		return TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(TEXT("%s.%s"), PackagePath, *Name)));
	};

	// Tier 1: 24 in (~60.96 cm) — obstáculo bajo (35..75 cm)
	{
		FMantleTierConfig T;
		T.Tier = EMW19MantleTier::Low_24;
		T.MinHeightCm = 35.f;
		T.MaxHeightCm = 75.f;
		T.NominalHeightCm = 60.96f;
		T.FallbackDuration = 0.57f;
		T.VMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw8_vm_mantle_24_on_rhand"));
		T.VMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw8_vm_mantle_24_on_rhand"));
		T.BodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/iw9_mp_mantle_on_weapon_up_close_low_a"));
		T.VaultVMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw8_vm_mantle_24_over_rhand"));
		T.VaultVMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw8_vm_mantle_24_over_rhand"));
		T.VaultBodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/sdr_mp_mantle_over_weapon_up_close_low_a"));
		T.VMHandLedgeOffset = FVector(2.0f, 0.f, 0.1f);
		T.TPHandLedgeOffset = FVector(1.5f, 0.f, 0.1f);
		T.TPFootTopOffsetZ = 0.1f;
		T.LedgeLandingInsetCm = 16.f;
		MantleTiers.Add(T);
	}

	// Tier 2: 32 in (~81.28 cm) — obstáculo medio-bajo (75..100 cm)
	{
		FMantleTierConfig T;
		T.Tier = EMW19MantleTier::LowMed_32;
		T.MinHeightCm = 75.f;
		T.MaxHeightCm = 100.f;
		T.NominalHeightCm = 81.28f;
		T.FallbackDuration = 0.87f;
		T.VMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/vm_movement_mantle_32_over"));
		T.VMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/vm_movement_mantle_32_over_rhand"));
		T.BodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/iw9_mp_mantle_on_weapon_up_close_low_a"));
		T.VaultVMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/vm_movement_mantle_32_over"));
		T.VaultVMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/vm_movement_mantle_32_over_rhand"));
		T.VaultBodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/sdr_mp_mantle_over_weapon_up_close_medium_high_a"));
		T.VMHandLedgeOffset = FVector(1.8f, 0.f, 0.1f);
		T.TPHandLedgeOffset = FVector(1.5f, 0.f, 0.1f);
		T.TPFootTopOffsetZ = 0.1f;
		T.LedgeLandingInsetCm = 18.f;
		MantleTiers.Add(T);
	}

	// Tier 3: 48 in (~121.92 cm) — obstáculo medio / pecho (100..145 cm)
	{
		FMantleTierConfig T;
		T.Tier = EMW19MantleTier::Medium_48;
		T.MinHeightCm = 100.f;
		T.MaxHeightCm = 145.f;
		T.NominalHeightCm = 121.92f;
		T.FallbackDuration = 0.87f;
		T.VMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw8_vm_mantle_48_on"));
		T.VMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw8_vm_mantle_48_on_rhand"));
		T.BodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/iw9_mp_mantle_on_weapon_up_close_high_a"));
		T.VaultVMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw9_vm_mantle_48_over_gunless"));
		T.VaultVMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw9_vm_mantle_48_over_gunless_rhand"));
		T.VaultBodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/sdr_mp_mantle_over_weapon_up_close_high_a"));
		T.VMHandLedgeOffset = FVector(1.2f, 0.f, 0.1f);
		T.TPHandLedgeOffset = FVector(1.0f, 0.f, 0.1f);
		T.TPFootTopOffsetZ = 0.1f;
		T.LedgeLandingInsetCm = 20.f;
		MantleTiers.Add(T);
	}

	// Tier 4: 64 in (~162.56 cm) — obstáculo alto / hombro (145..178 cm)
	{
		FMantleTierConfig T;
		T.Tier = EMW19MantleTier::High_64;
		T.MinHeightCm = 145.f;
		T.MaxHeightCm = 178.f;
		T.NominalHeightCm = 162.56f;
		T.FallbackDuration = 1.00f;
		T.VMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw9_vm_mantle_64_on_gunless"));
		T.VMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw9_vm_mantle_64_on_gunless_rhand"));
		T.BodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/iw9_mp_mantle_on_weapon_up_close_high_a"));
		T.VMHandLedgeOffset = FVector(0.8f, 0.f, 0.1f);
		T.TPHandLedgeOffset = FVector(0.8f, 0.f, 0.1f);
		T.TPFootTopOffsetZ = 0.1f;
		T.LedgeLandingInsetCm = 22.f;
		MantleTiers.Add(T);
	}

	// Tier 5: 72+ in (~182.88 - 203.20 cm) — obstáculo extremo (178..215 cm)
	{
		FMantleTierConfig T;
		T.Tier = EMW19MantleTier::Extreme_72;
		T.MinHeightCm = 178.f;
		T.MaxHeightCm = 215.f;
		T.NominalHeightCm = 182.88f;
		T.FallbackDuration = 1.07f;
		T.VMClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw9_vm_mantle_72_on_gunless"));
		T.VMRHandClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/VM/iw9_vm_mantle_72_on_gunless_rhand"));
		T.BodyClip = MakeSeq(TEXT("/Game/_main/Anims/Mantle/TP/iw9_mp_mantle_on_weapon_down_close_extreme_a"));
		T.VMHandLedgeOffset = FVector(0.5f, 0.f, 0.1f);
		T.TPHandLedgeOffset = FVector(0.5f, 0.f, 0.1f);
		T.TPFootTopOffsetZ = 0.1f;
		T.LedgeLandingInsetCm = 24.f;
		MantleTiers.Add(T);
	}
}

const FMantleTierConfig* UMW19MantleComponent::SelectTierForHeight(float HeightCm) const
{
	const FMantleTierConfig* Best = nullptr;
	float BestDelta = TNumericLimits<float>::Max();

	for (const FMantleTierConfig& T : MantleTiers)
	{
		if (HeightCm >= T.MinHeightCm && HeightCm <= T.MaxHeightCm)
		{
			return &T;
		}
		const float Delta = FMath::Abs(HeightCm - T.NominalHeightCm);
		if (Delta < BestDelta)
		{
			BestDelta = Delta;
			Best = &T;
		}
	}
	return Best;
}

bool UMW19MantleComponent::CanMantle(FMantleDetectionResult& OutResult) const
{
	OutResult = FMantleDetectionResult();

	ACharacter* Char = OwnerCharacter ? OwnerCharacter.Get() : Cast<ACharacter>(GetOwner());
	if (!Char || bIsMantling)
	{
		return false;
	}

	UCapsuleComponent* Capsule = Char->GetCapsuleComponent();
	UWorld* World = GetWorld();
	if (!Capsule || !World)
	{
		return false;
	}

	const float CapsuleRadius = Capsule->GetScaledCapsuleRadius();
	const float CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector ActorLoc = Char->GetActorLocation();
	const float CurrentFloorZ = ActorLoc.Z - CapsuleHalfHeight;

	FVector Forward = Char->GetActorForwardVector();
	Forward.Z = 0.f;
	if (!Forward.Normalize())
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MW19MantleTrace), false, Char);
	QueryParams.bReturnPhysicalMaterial = false;

	// 1) Forward Sweep para detectar la cara frontal del obstáculo (cubre suelo y aire).
	const float SweepHalfHeight = FMath::Max(CapsuleHalfHeight * 0.65f, ForwardSweepRadius + 2.f);
	const FVector SweepStart = FVector(ActorLoc.X, ActorLoc.Y, CurrentFloorZ + MinMantleHeightCm + SweepHalfHeight * 0.5f);
	const FVector SweepEnd = SweepStart + Forward * MaxDetectionDistance;
	const FCollisionShape ForwardShape = FCollisionShape::MakeCapsule(ForwardSweepRadius, SweepHalfHeight);

	FHitResult WallHit;
	const bool bHitWall = World->SweepSingleByChannel(
		WallHit,
		SweepStart,
		SweepEnd,
		FQuat::Identity,
		TraceChannel,
		ForwardShape,
		QueryParams);

	if (bDrawDebug)
	{
		DrawDebugLine(World, SweepStart, SweepEnd, bHitWall ? FColor::Green : FColor::Red, false, 1.5f, 0, 1.5f);
	}

	if (!bHitWall || !WallHit.bBlockingHit)
	{
		return false;
	}

	// Verificar que sea una pared/borde enfrentable (normal casi horizontal y opuesta al avance).
	if (FMath::Abs(WallHit.ImpactNormal.Z) > 0.4f)
	{
		return false;
	}

	FVector WallNormal2D = WallHit.ImpactNormal;
	WallNormal2D.Z = 0.f;
	if (!WallNormal2D.Normalize())
	{
		return false;
	}

	const float CosAngle = FVector::DotProduct(Forward, -WallNormal2D);
	if (CosAngle < FMath::Cos(FMath::DegreesToRadians(MaxApproachAngleDeg)))
	{
		return false;
	}

	// 2) Downward Ledge Trace desde arriba hacia el borde superior del obstáculo.
	const FVector IntoWallDir = -WallNormal2D;
	const FVector LedgeXY = FVector(WallHit.ImpactPoint.X, WallHit.ImpactPoint.Y, 0.f) + IntoWallDir * 14.f;
	const FVector DownStart(LedgeXY.X, LedgeXY.Y, CurrentFloorZ + MaxMantleHeightCm + 25.f);
	const FVector DownEnd(LedgeXY.X, LedgeXY.Y, CurrentFloorZ + MinMantleHeightCm - 10.f);

	FHitResult SurfaceHit;
	const FCollisionShape DownShape = FCollisionShape::MakeSphere(10.f);
	const bool bHitSurface = World->SweepSingleByChannel(
		SurfaceHit,
		DownStart,
		DownEnd,
		FQuat::Identity,
		TraceChannel,
		DownShape,
		QueryParams);

	if (bDrawDebug)
	{
		DrawDebugLine(World, DownStart, DownEnd, bHitSurface ? FColor::Cyan : FColor::Orange, false, 1.5f, 0, 1.5f);
	}

	if (!bHitSurface || !SurfaceHit.bBlockingHit || SurfaceHit.bStartPenetrating)
	{
		return false;
	}

	if (SurfaceHit.ImpactNormal.Z < MinWalkableNormalZ)
	{
		return false;
	}

	const float ObstacleHeightCm = SurfaceHit.ImpactPoint.Z - CurrentFloorZ;
	if (ObstacleHeightCm < MinMantleHeightCm || ObstacleHeightCm > MaxMantleHeightCm)
	{
		return false;
	}

	const FMantleTierConfig* TierCfg = SelectTierForHeight(ObstacleHeightCm);
	if (!TierCfg)
	{
		return false;
	}

	// 3) Clearance check arriba del borde para la cápsula completa del jugador (con margen exacto de 0,1 cm).
	const float StandingHalfHeight = CapsuleHalfHeight;
	const float TopMarginZ = SurfaceContactMarginCm + TierCfg->TPFootTopOffsetZ - SurfaceContactMarginCm; // = 0.1 cm por defecto
	const float LedgeInset = FMath::Max(TierCfg->LedgeLandingInsetCm, CapsuleRadius + 2.f);

	const FVector TargetLoc(
		WallHit.ImpactPoint.X + IntoWallDir.X * LedgeInset,
		WallHit.ImpactPoint.Y + IntoWallDir.Y * LedgeInset,
		SurfaceHit.ImpactPoint.Z + StandingHalfHeight + TopMarginZ);

	const FCollisionShape ClearanceCapsule = FCollisionShape::MakeCapsule(
		FMath::Max(CapsuleRadius - 1.f, 5.f),
		FMath::Max(StandingHalfHeight - 1.f, 10.f));

	const bool bBlockedTop = World->OverlapBlockingTestByChannel(
		TargetLoc,
		FQuat::Identity,
		TraceChannel,
		ClearanceCapsule,
		QueryParams);

	// También chequeamos el punto intermedio sobre el labio del borde para no chocar contra un dintel bajo.
	const FVector ApexCheckLoc(
		WallHit.ImpactPoint.X - IntoWallDir.X * (CapsuleRadius * 0.25f),
		WallHit.ImpactPoint.Y - IntoWallDir.Y * (CapsuleRadius * 0.25f),
		SurfaceHit.ImpactPoint.Z + StandingHalfHeight + 4.f);

	const bool bBlockedApex = World->OverlapBlockingTestByChannel(
		ApexCheckLoc,
		FQuat::Identity,
		TraceChannel,
		ClearanceCapsule,
		QueryParams);

	if (bDrawDebug)
	{
		DrawDebugCapsule(World, TargetLoc, StandingHalfHeight, CapsuleRadius, FQuat::Identity,
			(bBlockedTop || bBlockedApex) ? FColor::Red : FColor::Emerald, false, 1.5f);
	}

	if (bBlockedTop || bBlockedApex)
	{
		return false;
	}

	// 4) Detectar si el obstáculo es angosto (Vault over vs Climb on).
	bool bIsVault = false;
	FVector VaultLanding = FVector::ZeroVector;
	float VaultThickness = 0.f;
	if (!TierCfg->VaultBodyClip.IsNull() || !TierCfg->VaultVMClip.IsNull())
	{
		const FVector FarProbeStart(
			WallHit.ImpactPoint.X + IntoWallDir.X * (MaxVaultThicknessCm + 12.f),
			WallHit.ImpactPoint.Y + IntoWallDir.Y * (MaxVaultThicknessCm + 12.f),
			SurfaceHit.ImpactPoint.Z + 10.f);
		const FVector FarProbeEnd = FarProbeStart - FVector(0.f, 0.f, 45.f);
		FHitResult FarHit;
		const bool bHasFloorBeyond = World->LineTraceSingleByChannel(FarHit, FarProbeStart, FarProbeEnd, TraceChannel, QueryParams);
		if (!bHasFloorBeyond)
		{
			// Cara de atrás: traza desde más allá del grosor máximo hacia el muro, 5 cm debajo del borde.
			const FVector BackFrom = FVector(FarProbeStart.X, FarProbeStart.Y, SurfaceHit.ImpactPoint.Z - 5.f);
			const FVector BackTo = FVector(WallHit.ImpactPoint.X, WallHit.ImpactPoint.Y, SurfaceHit.ImpactPoint.Z - 5.f);
			FHitResult BackHit;
			if (World->LineTraceSingleByChannel(BackHit, BackFrom, BackTo, TraceChannel, QueryParams) && !BackHit.bStartPenetrating)
			{
				VaultThickness = FVector::DotProduct(BackHit.ImpactPoint - WallHit.ImpactPoint, IntoWallDir);
				// Piso del otro lado: la cápsula de pie bajando desde arriba del borde, detrás de la cara de atrás.
				const FVector LandXY = FVector(WallHit.ImpactPoint.X, WallHit.ImpactPoint.Y, 0.f) + IntoWallDir * (VaultThickness + CapsuleRadius + VaultLandingClearanceCm);
				const FVector From(LandXY.X, LandXY.Y, SurfaceHit.ImpactPoint.Z + StandingHalfHeight + 5.f);
				const FVector To(LandXY.X, LandXY.Y, CurrentFloorZ - MaxVaultDropCm + StandingHalfHeight);
				FHitResult LandHit;
				const bool bLand = World->SweepSingleByChannel(LandHit, From, To, FQuat::Identity, TraceChannel, ClearanceCapsule, QueryParams);
				// Arriba del muro, a mitad del grosor, la cápsula tiene que pasar sin techo.
				const FVector Over = FVector(WallHit.ImpactPoint.X, WallHit.ImpactPoint.Y, 0.f) + IntoWallDir * (VaultThickness * 0.5f)
					+ FVector(0.f, 0.f, SurfaceHit.ImpactPoint.Z + StandingHalfHeight + VaultArcClearanceCm + 1.f);
				const bool bOverFree = !World->OverlapBlockingTestByChannel(Over, FQuat::Identity, TraceChannel, ClearanceCapsule, QueryParams);
				if (bLand && LandHit.bBlockingHit && !LandHit.bStartPenetrating && LandHit.ImpactNormal.Z >= MinWalkableNormalZ && bOverFree
					&& VaultThickness > 1.f && VaultThickness <= MaxVaultThicknessCm + 12.f)
				{
					bIsVault = true;
					// El barrido usa la cápsula 1 cm más chica: el centro de la de pie queda 1 cm más arriba + el margen de contacto.
					VaultLanding = LandHit.Location + FVector(0.f, 0.f, 1.f + SurfaceContactMarginCm);
				}
				if (bDrawDebug)
				{
					DrawDebugLine(World, From, To, bIsVault ? FColor::Blue : FColor::Red, false, 1.5f, 0, 1.5f);
				}
			}
		}
	}

	OutResult.bValid = true;
	OutResult.bIsVault = bIsVault;
	OutResult.SelectedTier = TierCfg->Tier;
	OutResult.ObstacleHeightCm = ObstacleHeightCm;
	OutResult.WallImpactPoint = WallHit.ImpactPoint;
	OutResult.WallNormal = WallNormal2D;
	OutResult.LedgeTopPoint = SurfaceHit.ImpactPoint;
	OutResult.TargetCapsuleLocation = bIsVault ? VaultLanding : TargetLoc;
	OutResult.VaultThicknessCm = VaultThickness;
	return true;
}

static TAutoConsoleVariable<int32> CVarMantleClipCurve(TEXT("cg_mantleClipCurve"), 1,
	TEXT("Mantle: 1 = la cápsula sube y avanza con la curva del tag_origin del clip de cuerpo (si sube al menos 30 cm); 0 = curvas por defecto del componente."), ECVF_Default);

void UMW19MantleComponent::BuildClipCurves()
{
	const int32 Mode = CVarMantleClipCurve.GetValueOnGameThread();
	if (CurrentBodyClip)
	{
		if (const FClipCurveCache* C = CurveCache.Find(FObjectKey(CurrentBodyClip)))
		{
			if (C->Mode == Mode)
			{
				ClipVCurve = C->V; ClipHCurve = C->H; ClipRootTravel = C->Travel; VaultA1 = C->A1; VaultA2 = C->A2;
				return;
			}
		}
	}
	BuildClipCurvesUncached();
	if (CurrentBodyClip)
	{
		FClipCurveCache& C = CurveCache.FindOrAdd(FObjectKey(CurrentBodyClip));
		C.V = ClipVCurve; C.H = ClipHCurve; C.Travel = ClipRootTravel; C.A1 = VaultA1; C.A2 = VaultA2; C.Mode = Mode;
	}
}

void UMW19MantleComponent::BuildClipCurvesUncached()
{
	ClipVCurve.Reset();
	ClipHCurve.Reset();
	ClipRootTravel = FVector::ZeroVector;
	USkeleton* Sk = CurrentBodyClip ? CurrentBodyClip->GetSkeleton() : nullptr;
	const int32 Bone = Sk ? Sk->GetReferenceSkeleton().FindBoneIndex(TEXT("tag_origin")) : INDEX_NONE;
	if (Bone == INDEX_NONE) return;
	const int32 N = 32;
	const float Len = CurrentBodyClip->GetPlayLength();
	TArray<FVector> P;
	for (int32 i = 0; i <= N; ++i)
	{
		FTransform T;
		// En el editor, los datos crudos: recién cargado, el clip comprimido todavía devolvía la pose de referencia (recorrido 0).
#if WITH_EDITOR
		CurrentBodyClip->GetBoneTransform(T, FSkeletonPoseBoneIndex(Bone), Len * i / N, CurrentBodyClip->GetDataModel() != nullptr);
#else
		CurrentBodyClip->GetBoneTransform(T, FSkeletonPoseBoneIndex(Bone), Len * i / N, false);
#endif
		P.Add(T.GetLocation());
	}
	const FVector Travel = P.Last() - P[0];
	ClipRootTravel = Travel;
	// Altura máxima del recorrido (en un vault el final puede quedar más bajo que el pico).
	float MaxZ = 0.f;
	for (const FVector& V : P) MaxZ = FMath::Max(MaxZ, V.Z - P[0].Z);
	const float H2 = Travel.Size2D();
	// Vault: tramo en que el clip está arriba (>= 85 % de su altura máxima).
	VaultA1 = 0.35f; VaultA2 = 0.65f;
	if (MaxZ >= 20.f)
	{
		int32 First = -1, Last = -1;
		for (int32 i = 0; i <= N; ++i)
		{
			if (P[i].Z - P[0].Z >= 0.85f * MaxZ) { if (First < 0) First = i; Last = i; }
		}
		if (First >= 0)
		{
			VaultA1 = FMath::Clamp(float(First) / N, 0.2f, 0.5f);
			VaultA2 = FMath::Clamp(float(Last) / N, VaultA1 + 0.15f, 0.85f);
		}
	}
	if (CVarMantleClipCurve.GetValueOnGameThread() == 0 || MaxZ < 30.f) return;
	float Peak = 0.f;
	for (int32 i = 0; i <= N; ++i)
	{
		// Monótonas: la cápsula no baja (el target ya está arriba) ni retrocede.
		Peak = FMath::Max(Peak, FMath::Clamp((P[i].Z - P[0].Z) / FMath::Max(Travel.Z > 30.f ? Travel.Z : MaxZ, 1.f), 0.f, 1.f));
		ClipVCurve.Add(Peak);
		const float H = H2 > 5.f ? FMath::Clamp(FVector::Dist2D(P[i], P[0]) / H2, 0.f, 1.f) : float(i) / N;
		ClipHCurve.Add(ClipHCurve.Num() ? FMath::Max(ClipHCurve.Last(), H) : H);
	}
	ClipVCurve.Last() = 1.f;
	ClipHCurve.Last() = 1.f;
}

float UMW19MantleComponent::SampleCurve(const TArray<float>& Curve, float Alpha) const
{
	const float F = FMath::Clamp(Alpha, 0.f, 1.f) * (Curve.Num() - 1);
	const int32 I0 = FMath::FloorToInt(F), I1 = FMath::Min(I0 + 1, Curve.Num() - 1);
	return FMath::Lerp(Curve[I0], Curve[I1], F - I0);
}

const FMantleTierConfig* UMW19MantleComponent::FindTierConfig(EMW19MantleTier Tier) const
{
	for (const FMantleTierConfig& T : MantleTiers)
	{
		if (T.Tier == Tier) return &T;
	}
	return nullptr;
}

bool UMW19MantleComponent::TryStartMantle()
{
	FMantleDetectionResult Detection;
	if (!CanMantle(Detection))
	{
		return false;
	}
	return StartMantle(Detection, EMW19MantleDrive::Full);
}

bool UMW19MantleComponent::StartMantleVisual(EMW19MantleTier Tier, bool bVault)
{
	FMantleDetectionResult D;
	D.bValid = true;
	D.bIsVault = bVault;
	D.SelectedTier = Tier;
	return StartMantle(D, EMW19MantleDrive::Visual);
}

bool UMW19MantleComponent::StartMantle(const FMantleDetectionResult& Detection, EMW19MantleDrive InDrive)
{
	if (!OwnerCharacter) OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerMovement && OwnerCharacter) OwnerMovement = OwnerCharacter->GetCharacterMovement();
	const FMantleTierConfig* TierCfg = FindTierConfig(Detection.SelectedTier);
	if (!TierCfg || !OwnerCharacter || !Detection.bValid)
	{
		return false;
	}
	if (bIsMantling) FinishMantle();
	Drive = InDrive;
	bCurrentVault = Detection.bIsVault;

	CurrentTier = Detection.SelectedTier;
	LastDetection = Detection;
	bIsMantling = true;
	MantleTimeElapsed = 0.f;

	// Cargar clips del tier seleccionado (Vault si corresponde y tiene variante, sino Climb-On).
	const TSoftObjectPtr<UAnimSequence>& VMSoft = (Detection.bIsVault && !TierCfg->VaultVMClip.IsNull()) ? TierCfg->VaultVMClip : TierCfg->VMClip;
	const TSoftObjectPtr<UAnimSequence>& VMRSoft = (Detection.bIsVault && !TierCfg->VaultVMRHandClip.IsNull()) ? TierCfg->VaultVMRHandClip : TierCfg->VMRHandClip;
	const TSoftObjectPtr<UAnimSequence>& BodySoft = (Detection.bIsVault && !TierCfg->VaultBodyClip.IsNull()) ? TierCfg->VaultBodyClip : TierCfg->BodyClip;

	// Ya cargados por la precarga (PreloadClips); la carga síncrona queda solo si se salta antes de que termine.
	auto Resolve = [](const TSoftObjectPtr<UAnimSequence>& S) -> UAnimSequence* { return S.IsNull() ? nullptr : (S.Get() ? S.Get() : S.LoadSynchronous()); };
	CurrentVMClip = Resolve(VMSoft);
	CurrentVMRHandClip = Resolve(VMRSoft);
	CurrentBodyClip = Resolve(BodySoft);

	// Sincronizar duración con el clip real (prioridad VM -> Body -> Fallback).
	float Duration = TierCfg->FallbackDuration;
	if (CurrentVMClip && CurrentVMClip->GetPlayLength() > 0.05f)
	{
		Duration = CurrentVMClip->GetPlayLength();
	}
	else if (CurrentBodyClip && CurrentBodyClip->GetPlayLength() > 0.05f)
	{
		Duration = CurrentBodyClip->GetPlayLength();
	}
	ActiveMantleDuration = FMath::Max(Duration, 0.15f);

	ActiveVMHandOffset = TierCfg->VMHandLedgeOffset;
	ActiveTPHandOffset = TierCfg->TPHandLedgeOffset;
	ActiveTPFootOffsetZ = TierCfg->TPFootTopOffsetZ;

	MantleStartLocation = OwnerCharacter->GetActorLocation();
	MantleTargetLocation = Detection.TargetCapsuleLocation;
	MantleForwardDir = -Detection.WallNormal;

	// Punto intermedio (apex): eleva la cápsula por encima del labio antes de deslizarla adentro,
	// evitando que la esquina del obstáculo trabe la cápsula.
	const float CapsuleHalfHeight = OwnerCharacter->GetCapsuleComponent() ? OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	MantleLedgeApexLocation = FVector(
		FMath::Lerp(MantleStartLocation.X, MantleTargetLocation.X, 0.25f),
		FMath::Lerp(MantleStartLocation.Y, MantleTargetLocation.Y, 0.25f),
		FMath::Max(MantleStartLocation.Z, Detection.LedgeTopPoint.Z + CapsuleHalfHeight + SurfaceContactMarginCm + 4.f));

	BuildClipCurves();
	if (bCurrentVault)
	{
		// Arco: sube hasta pasar la base de la cápsula sobre el borde, cruza por arriba del muro y baja al aterrizaje.
		const float R = OwnerCharacter->GetCapsuleComponent() ? OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius() : 35.f;
		const FVector Into = MantleForwardDir.GetSafeNormal2D();
		FVector Path = MantleTargetLocation - MantleStartLocation;
		Path.Z = 0.f;
		const float PathLen = FMath::Max(FVector::DotProduct(Path, Into), 1.f);
		const float Front = FVector::DotProduct(Detection.WallImpactPoint - MantleStartLocation, Into);
		VaultHL = PathLen;
		VaultH1 = FMath::Clamp(Front - R - 1.f, 0.f, PathLen);
		VaultH2 = FMath::Clamp(Front + Detection.VaultThicknessCm + R + 1.f, VaultH1, PathLen);
		VaultApexZ = FMath::Max(MantleStartLocation.Z, Detection.LedgeTopPoint.Z + CapsuleHalfHeight + VaultArcClearanceCm);
	}
	// Inercia de llegada: la velocidad hacia el muro y el lugar libre hasta tocarlo con la cápsula.
	EntrySpeed = 0.f;
	EntryGap = 0.f;
	if (OwnerMovement && Drive == EMW19MantleDrive::Full && OwnerCharacter->GetCapsuleComponent())
	{
		const FVector Into = MantleForwardDir.GetSafeNormal2D();
		const float R = OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius();
		EntrySpeed = FMath::Max(FVector::DotProduct(OwnerMovement->Velocity, Into), 0.f);
		EntryGap = FMath::Max(FVector::DotProduct(Detection.WallImpactPoint - MantleStartLocation, Into) - R - 1.f, 0.f);
		if (bCurrentVault) EntryGap = FMath::Min(EntryGap, VaultH1);
	}
	LastCapsulePos = MantleStartLocation;
	LastCapsuleVel = FVector::ZeroVector;
	if (OwnerMovement && Drive != EMW19MantleDrive::Visual)
	{
		OwnerMovement->StopMovementImmediately();
		OwnerMovement->SetMovementMode(MOVE_Flying);
		// En vuelo el input de caminar seguiría moviendo la cápsula encima del recorrido del mantle.
		SavedMaxFlySpeed = OwnerMovement->MaxFlySpeed;
		OwnerMovement->MaxFlySpeed = 0.f;
	}

	UCapsuleComponent* Capsule = Drive != EMW19MantleDrive::Visual ? OwnerCharacter->GetCapsuleComponent() : nullptr;
	if (Capsule)
	{
		SavedCollisionEnabled = Capsule->GetCollisionEnabled();
		bSavedCollisionCaptured = true;
		// Desactivamos colisión física durante el trayecto ya validado por clearance check para no trabarse contra el borde.
		if (SavedCollisionEnabled != ECollisionEnabled::QueryOnly) Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}

	SetComponentTickEnabled(true);
	OnMantleStarted.Broadcast(CurrentTier, Detection.bIsVault);
	return true;
}

void UMW19MantleComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bIsMantling || !OwnerCharacter)
	{
		SetComponentTickEnabled(false);
		return;
	}

	MantleTimeElapsed += DeltaTime;
	const float Alpha = GetMantleAlpha();
	if (Drive == EMW19MantleDrive::Full)
	{
		UpdateCapsuleTransform(Alpha);
		const FVector Pos = OwnerCharacter->GetActorLocation();
		if (DeltaTime > KINDA_SMALL_NUMBER) LastCapsuleVel = (Pos - LastCapsulePos) / DeltaTime;
		LastCapsulePos = Pos;
	}

	// Servidor de un cliente remoto: la posición la manda el cliente; si sus movimientos vienen atrasados (un tirón del cliente),
	// se espera a que llegue arriba o avise que terminó (hasta 4 s) antes de volver a caminar, o el servidor lo dejaría caer del borde.
	const bool bWaitClient = Drive == EMW19MantleDrive::FollowClient && MantleTimeElapsed < ActiveMantleDuration + 4.f
		&& FVector::Dist(OwnerCharacter->GetActorLocation(), MantleTargetLocation) > 15.f;
	if (Alpha >= 1.f && !bWaitClient)
	{
		FinishMantle();
	}
}

// Vault: posición del arco en el alfa. Horizontal por tramos (hasta el borde del muro mientras sube, por arriba del muro en el
// pico, hasta el aterrizaje al bajar); vertical: sube frenando, cruza arriba con una loma de 3 cm y cae acelerando.
FVector UMW19MantleComponent::VaultPos(float Alpha) const
{
	const float A1 = VaultA1, A2 = VaultA2;
	float H, Z;
	if (Alpha < A1)
	{
		const float U = Alpha / A1;
		H = FMath::Lerp(0.f, VaultH1, U * U);
		Z = FMath::Lerp(MantleStartLocation.Z, VaultApexZ, 1.f - FMath::Square(1.f - U));
	}
	else if (Alpha < A2)
	{
		const float U = (Alpha - A1) / (A2 - A1);
		H = FMath::Lerp(VaultH1, VaultH2, U);
		Z = VaultApexZ + 3.f * FMath::Sin(PI * U);
	}
	else
	{
		const float U = FMath::Clamp((Alpha - A2) / (1.f - A2), 0.f, 1.f);
		H = FMath::Lerp(VaultH2, VaultHL, 1.f - FMath::Square(1.f - U) * 0.5f - 0.5f * (1.f - U));
		Z = FMath::Lerp(VaultApexZ, MantleTargetLocation.Z, U * U);
	}
	H = FMath::Max(H, FMath::Min(EntryCarry(MantleTimeElapsed), VaultHL));
	const FVector Flat = FVector(MantleTargetLocation.X - MantleStartLocation.X, MantleTargetLocation.Y - MantleStartLocation.Y, 0.f) * (H / FMath::Max(VaultHL, 1.f));
	return FVector(MantleStartLocation.X + Flat.X, MantleStartLocation.Y + Flat.Y, Z);
}

void UMW19MantleComponent::UpdateCapsuleTransform(float Alpha)
{
	if (!OwnerCharacter)
	{
		return;
	}
	if (bCurrentVault)
	{
		OwnerCharacter->SetActorLocation(VaultPos(Alpha), false);
		return;
	}

	// Curva vertical: la del clip de cuerpo si tiene subida en tag_origin; si no, sube rápido al principio (primer ~55 % del
	// clip) para apoyar manos y superar el borde.
	float VAlpha = ClipVCurve.Num() > 1 ? SampleCurve(ClipVCurve, Alpha) : VerticalMotionCurve
		? FMath::Clamp(VerticalMotionCurve->GetFloatValue(Alpha), 0.f, 1.f)
		: FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Alpha / 0.65f, 0.f, 1.f), 2.5f);

	// Curva horizontal: arranca suave y acelera al empujarse encima del borde (30..100 % del clip).
	float HAlpha = ClipHCurve.Num() > 1 ? SampleCurve(ClipHCurve, Alpha) : HorizontalMotionCurve
		? FMath::Clamp(HorizontalMotionCurve->GetFloatValue(Alpha), 0.f, 1.f)
		: FMath::SmoothStep(0.15f, 1.f, Alpha);
	// Inercia de llegada (sin pasar la cara del muro): no frena en seco al empezar.
	{
		const float PathLen = FVector::Dist2D(MantleStartLocation, MantleTargetLocation);
		if (PathLen > 1.f) HAlpha = FMath::Max(HAlpha, EntryCarry(MantleTimeElapsed) / PathLen);
	}

	const float X = FMath::Lerp(MantleStartLocation.X, MantleTargetLocation.X, HAlpha);
	const float Y = FMath::Lerp(MantleStartLocation.Y, MantleTargetLocation.Y, HAlpha);
	const float Z = FMath::Lerp(MantleStartLocation.Z, MantleTargetLocation.Z, VAlpha);

	OwnerCharacter->SetActorLocation(FVector(X, Y, Z), false);
}

void UMW19MantleComponent::FinishMantle()
{
	if (OwnerCharacter && Drive != EMW19MantleDrive::Visual)
	{
		if (Drive == EMW19MantleDrive::Full) OwnerCharacter->SetActorLocation(MantleTargetLocation, false);

		if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
		{
			if (bSavedCollisionCaptured)
			{
				if (Capsule->GetCollisionEnabled() != SavedCollisionEnabled) Capsule->SetCollisionEnabled(SavedCollisionEnabled);
				bSavedCollisionCaptured = false;
			}
			else
			{
				Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			}
		}
	}

	if (OwnerMovement && Drive != EMW19MantleDrive::Visual)
	{
		if (SavedMaxFlySpeed >= 0.f) OwnerMovement->MaxFlySpeed = SavedMaxFlySpeed;
		SavedMaxFlySpeed = -1.f;
		OwnerMovement->SetMovementMode(MOVE_Walking);
		if (ExitForwardBoostSpeed > 0.f)
		{
			// Sin escalón: si la cápsula ya venía más rápido hacia adelante en el último tramo, sigue con esa velocidad.
			float Speed = ExitForwardBoostSpeed;
			if (CVarMantleExitCarry.GetValueOnGameThread() != 0 && Drive == EMW19MantleDrive::Full)
			{
				Speed = FMath::Clamp(FVector::DotProduct(LastCapsuleVel, MantleForwardDir.GetSafeNormal2D()), ExitForwardBoostSpeed, 600.f);
			}
			OwnerMovement->Velocity = MantleForwardDir.GetSafeNormal2D() * Speed;
		}
	}

	const EMW19MantleTier FinishedTier = CurrentTier;
	bIsMantling = false;
	CurrentTier = EMW19MantleTier::None;
	CurrentVMClip = nullptr;
	CurrentVMRHandClip = nullptr;
	CurrentBodyClip = nullptr;
	SetComponentTickEnabled(false);

	OnMantleEnded.Broadcast(FinishedTier);
}

// ---------------- Prueba: cg_spawnMantleBox alto_cm [distancia_cm=120] [grosor_cm=200] [ancho_cm=300] ----------------
// Caja apoyada en el piso delante del jugador local, para probar cada tier de altura (grosor < MaxVaultThicknessCm = vault).
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"

static void SpawnMantleBoxCommand(const TArray<FString>& Args, UWorld* World)
{
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	// 5º argumento "remote" (en el servidor): delante del pawn de un cliente remoto.
	if (World && Args.Num() > 4 && Args[4] == TEXT("remote"))
	{
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			if (It->IsPlayerControlled() && !It->IsLocallyControlled()) { Pawn = *It; break; }
		}
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Pawn || !Cube) return;
	const float H = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 100.f;
	const float Dist = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 120.f;
	const float Thick = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 200.f;
	const float Width = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 300.f;
	const FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D();
	FVector Base = Pawn->GetActorLocation() + Fwd * (Dist + Thick * 0.5f);
	FHitResult Floor;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19MantleBoxFloor), false, Pawn);
	if (World->LineTraceSingleByChannel(Floor, Base + FVector(0, 0, 50.f), Base - FVector(0, 0, 1000.f), ECC_Visibility, Q)) Base = Floor.ImpactPoint;
	// Mismo nombre en servidor y cliente (se crean en el mismo orden) + direccionable por red: el cliente parado encima manda
	// la caja como base del movimiento; con una caja que el servidor no conoce, la posición relativa se tomaba como absoluta.
	static int32 BoxCount = 0;
	FActorSpawnParameters SP;
	SP.Name = *FString::Printf(TEXT("MantleTestBox_%d"), BoxCount++);
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Box = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Base + FVector(0, 0, H * 0.5f), Fwd.Rotation(), SP);
	if (!Box) return;
	Box->SetNetAddressable();
	Box->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Box->GetStaticMeshComponent()->SetStaticMesh(Cube);
	Box->SetActorScale3D(FVector(Thick / 100.f, Width / 100.f, H / 100.f));
	Box->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
	// No se replica (un StaticMeshActor creado en juego no manda la malla): en red se corre en el servidor con "remote" y en el
	// cliente sin él, con el pawn quieto, y cada uno tiene su copia en el mismo lugar.
	UE_LOG(LogTemp, Display, TEXT("[MANTLE] caja de %.0f cm de alto a %.0f cm (grosor %.0f, ancho %.0f)"), H, Dist, Thick, Width);
}
static FAutoConsoleCommandWithWorldAndArgs GSpawnMantleBoxCommand(TEXT("cg_spawnMantleBox"),
	TEXT("Caja de prueba para el mantle delante del jugador: cg_spawnMantleBox alto_cm [distancia_cm=120] [grosor_cm=200] [ancho_cm=300]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SpawnMantleBoxCommand));

// cg_dumpClipBones /ruta/al/clip [t]: transform local de los huesos del brazo izquierdo y tag_weapon (para comparar formatos).
static void DumpClipBonesCommand(const TArray<FString>& Args, UWorld*)
{
	if (Args.Num() < 1) return;
	const FString Name = FPackageName::GetShortName(Args[0]);
	UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s.%s"), *Args[0], *Name));
	USkeleton* Sk = Seq ? Seq->GetSkeleton() : nullptr;
	if (!Sk) { UE_LOG(LogTemp, Display, TEXT("[CLIPDUMP] no se encontró %s"), *Args[0]); return; }
	// "serie [n]": tabla en el tiempo de tag_camera/tag_view/tag_weapon (local y en espacio del componente) relativos a la pose de referencia.
	if (Args.Num() > 1 && Args[1] == TEXT("serie"))
	{
		const FReferenceSkeleton& RS = Sk->GetReferenceSkeleton();
		const int32 N = Args.Num() > 2 ? FMath::Max(FCString::Atoi(*Args[2]), 2) : 16;
		auto CS = [&](int32 I, float Tm, bool bRef) { FTransform Acc = FTransform::Identity; while (I != INDEX_NONE) { FTransform X; if (bRef) X = RS.GetRefBonePose()[I]; else Seq->GetBoneTransform(X, FSkeletonPoseBoneIndex(I), Tm, true); Acc = Acc * X; I = RS.GetParentIndex(I); } return Acc; };
		UE_LOG(LogTemp, Display, TEXT("[CLIPDUMP] %s serie largo %.2f"), *Name, Seq->GetPlayLength());
		for (const TCHAR* B : { TEXT("tag_camera"), TEXT("tag_view"), TEXT("tag_weapon"), TEXT("tag_torso"), TEXT("j_gun") })
		{
			const int32 I = RS.FindBoneIndex(B);
			if (I == INDEX_NONE) continue;
			const int32 P = RS.GetParentIndex(I);
			const FTransform R0 = CS(I, 0.f, true);
			UE_LOG(LogTemp, Display, TEXT("[CLIPDUMP]  %s (padre %s) ref CS T=%s R=%s"), B, P != INDEX_NONE ? *RS.GetBoneName(P).ToString() : TEXT("-"), *R0.GetTranslation().ToCompactString(), *R0.Rotator().ToCompactString());
			for (int32 k = 0; k < N; ++k)
			{
				const float Tm = Seq->GetPlayLength() * k / (N - 1);
				FTransform L; Seq->GetBoneTransform(L, FSkeletonPoseBoneIndex(I), Tm, true);
				const FTransform C = CS(I, Tm, false);
				UE_LOG(LogTemp, Display, TEXT("[CLIPDUMP]   %s a=%.2f local T=%s R=%s | CS T=%s R=%s"), B, Tm / FMath::Max(Seq->GetPlayLength(), 1e-3f), *L.GetTranslation().ToCompactString(), *L.Rotator().ToCompactString(), *C.GetTranslation().ToCompactString(), *C.Rotator().ToCompactString());
			}
		}
		return;
	}
	const float T = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
	UE_LOG(LogTemp, Display, TEXT("[CLIPDUMP] %s esqueleto %s largo %.2f t %.2f"), *Name, *Sk->GetName(), Seq->GetPlayLength(), T);
	for (const TCHAR* B : { TEXT("tag_camera"), TEXT("j_camera"), TEXT("tag_view"), TEXT("tag_torso"), TEXT("j_clavicle_le"), TEXT("j_shoulder_le"), TEXT("j_elbow_le"), TEXT("j_wrist_le"), TEXT("tag_weapon"), TEXT("j_wrist_ri") })
	{
		const int32 I = Sk->GetReferenceSkeleton().FindBoneIndex(B);
		if (I == INDEX_NONE) continue;
		FTransform X;
		Seq->GetBoneTransform(X, FSkeletonPoseBoneIndex(I), T, true);
		const FTransform& Ref = Sk->GetReferenceSkeleton().GetRefBonePose()[I];
		UE_LOG(LogTemp, Display, TEXT("[CLIPDUMP]   %s T=%s R=%s | ref T=%s R=%s"), B, *X.GetTranslation().ToCompactString(), *X.Rotator().ToCompactString(), *Ref.GetTranslation().ToCompactString(), *Ref.Rotator().ToCompactString());
	}
}
static FAutoConsoleCommandWithWorldAndArgs GDumpClipBonesCommand(TEXT("cg_dumpClipBones"),
	TEXT("cg_dumpClipBones /Game/ruta/clip [t]: transform local del brazo izquierdo y tag_weapon del clip."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DumpClipBonesCommand));
