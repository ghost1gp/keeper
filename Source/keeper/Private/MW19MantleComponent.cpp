// MW19MantleComponent.cpp
#include "MW19MantleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Animation/AnimSequence.h"
#include "Curves/CurveFloat.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"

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
			bIsVault = true;
		}
	}

	OutResult.bValid = true;
	OutResult.bIsVault = bIsVault;
	OutResult.SelectedTier = TierCfg->Tier;
	OutResult.ObstacleHeightCm = ObstacleHeightCm;
	OutResult.WallImpactPoint = WallHit.ImpactPoint;
	OutResult.WallNormal = WallNormal2D;
	OutResult.LedgeTopPoint = SurfaceHit.ImpactPoint;
	OutResult.TargetCapsuleLocation = TargetLoc;
	return true;
}

bool UMW19MantleComponent::TryStartMantle()
{
	FMantleDetectionResult Detection;
	if (!CanMantle(Detection))
	{
		return false;
	}

	const FMantleTierConfig* TierCfg = SelectTierForHeight(Detection.ObstacleHeightCm);
	if (!TierCfg || !OwnerCharacter)
	{
		return false;
	}

	CurrentTier = Detection.SelectedTier;
	LastDetection = Detection;
	bIsMantling = true;
	MantleTimeElapsed = 0.f;

	// Cargar clips del tier seleccionado (Vault si corresponde y tiene variante, sino Climb-On).
	const TSoftObjectPtr<UAnimSequence>& VMSoft = (Detection.bIsVault && !TierCfg->VaultVMClip.IsNull()) ? TierCfg->VaultVMClip : TierCfg->VMClip;
	const TSoftObjectPtr<UAnimSequence>& VMRSoft = (Detection.bIsVault && !TierCfg->VaultVMRHandClip.IsNull()) ? TierCfg->VaultVMRHandClip : TierCfg->VMRHandClip;
	const TSoftObjectPtr<UAnimSequence>& BodySoft = (Detection.bIsVault && !TierCfg->VaultBodyClip.IsNull()) ? TierCfg->VaultBodyClip : TierCfg->BodyClip;

	CurrentVMClip = VMSoft.IsNull() ? nullptr : VMSoft.LoadSynchronous();
	CurrentVMRHandClip = VMRSoft.IsNull() ? nullptr : VMRSoft.LoadSynchronous();
	CurrentBodyClip = BodySoft.IsNull() ? nullptr : BodySoft.LoadSynchronous();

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

	if (OwnerMovement)
	{
		OwnerMovement->StopMovementImmediately();
		OwnerMovement->SetMovementMode(MOVE_Flying);
	}

	if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
	{
		SavedCollisionEnabled = Capsule->GetCollisionEnabled();
		bSavedCollisionCaptured = true;
		// Desactivamos colisión física durante el trayecto ya validado por clearance check para no trabarse contra el borde.
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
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
	UpdateCapsuleTransform(Alpha);

	if (Alpha >= 1.f)
	{
		FinishMantle();
	}
}

void UMW19MantleComponent::UpdateCapsuleTransform(float Alpha)
{
	if (!OwnerCharacter)
	{
		return;
	}

	// Curva vertical: sube rápido al principio (primer ~55 % del clip) para apoyar manos y superar el borde.
	float VAlpha = VerticalMotionCurve
		? FMath::Clamp(VerticalMotionCurve->GetFloatValue(Alpha), 0.f, 1.f)
		: FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Alpha / 0.65f, 0.f, 1.f), 2.5f);

	// Curva horizontal: arranca suave y acelera al empujarse encima del borde (30..100 % del clip).
	float HAlpha = HorizontalMotionCurve
		? FMath::Clamp(HorizontalMotionCurve->GetFloatValue(Alpha), 0.f, 1.f)
		: FMath::SmoothStep(0.15f, 1.f, Alpha);

	const float X = FMath::Lerp(MantleStartLocation.X, MantleTargetLocation.X, HAlpha);
	const float Y = FMath::Lerp(MantleStartLocation.Y, MantleTargetLocation.Y, HAlpha);
	const float Z = FMath::Lerp(MantleStartLocation.Z, MantleTargetLocation.Z, VAlpha);

	OwnerCharacter->SetActorLocation(FVector(X, Y, Z), false);
}

void UMW19MantleComponent::FinishMantle()
{
	if (OwnerCharacter)
	{
		OwnerCharacter->SetActorLocation(MantleTargetLocation, false);

		if (UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
		{
			if (bSavedCollisionCaptured)
			{
				Capsule->SetCollisionEnabled(SavedCollisionEnabled);
				bSavedCollisionCaptured = false;
			}
			else
			{
				Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			}
		}
	}

	if (OwnerMovement)
	{
		OwnerMovement->SetMovementMode(MOVE_Walking);
		if (ExitForwardBoostSpeed > 0.f)
		{
			OwnerMovement->Velocity = MantleForwardDir * ExitForwardBoostSpeed;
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
