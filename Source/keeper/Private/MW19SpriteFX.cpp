// MW19SpriteFX.cpp
#include "MW19SpriteFX.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AMW19SpriteFX::AMW19SpriteFX()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // después de la cámara: el sprite mira a donde está la cámara este cuadro
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false); // registrar un efecto no debe tocar la malla de los bots (10 ms por disparo)
	Mesh->SetCastShadow(false);
	Mesh->bAffectDynamicIndirectLighting = false;
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	// Plano de 100x100 cm con la normal en +Z.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane.Succeeded()) Mesh->SetStaticMesh(Plane.Object);
	InitialLifeSpan = 5.f;
}

AMW19SpriteFX* AMW19SpriteFX::Spawn(UWorld* World, const FVector& Location, const FMW19SpriteParams& Params)
{
	if (!World || !Params.Material)
	{
		return nullptr;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMW19SpriteFX* FX = World->SpawnActor<AMW19SpriteFX>(AMW19SpriteFX::StaticClass(), Location, FRotator::ZeroRotator, SP);
	if (FX)
	{
		FX->Init(Params);
	}
	return FX;
}

void AMW19SpriteFX::Init(const FMW19SpriteParams& InParams)
{
	P = InParams;
	Age = 0.f;
	MID = UMaterialInstanceDynamic::Create(P.Material, this);
	if (MID)
	{
		if (P.Texture) MID->SetTextureParameterValue(TEXT("Tex"), P.Texture);
		MID->SetScalarParameterValue(TEXT("Cols"), (float)FMath::Max(P.Cols, 1));
		MID->SetScalarParameterValue(TEXT("Rows"), (float)FMath::Max(P.Rows, 1));
		MID->SetVectorParameterValue(TEXT("Color"), P.Color);
		MID->SetScalarParameterValue(TEXT("Intensity"), P.Intensity);
		MID->SetScalarParameterValue(TEXT("Gain"), P.Gain);
		if (P.bInvert) MID->SetScalarParameterValue(TEXT("Invert"), 1.f);
		Mesh->SetMaterial(0, MID);
	}
	SetLifeSpan(P.Life + 0.1f);
	UE_LOG(LogTemp, Verbose, TEXT("[SPRITEFX] %s tex=%s mid=%d size=%.0f life=%.2f"), P.Material ? *P.Material->GetName() : TEXT("null"), P.Texture ? *P.Texture->GetName() : TEXT("null"), MID ? 1 : 0, P.SizeStart, P.Life);
	Apply();
}

void AMW19SpriteFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age >= P.Life)
	{
		Destroy();
		return;
	}
	P.Velocity *= FMath::Exp(-P.Drag * DeltaSeconds);
	SetActorLocation(GetActorLocation() + P.Velocity * DeltaSeconds);
	Apply();
}

void AMW19SpriteFX::Apply()
{
	const float T = P.Life > 0.f ? FMath::Clamp(Age / P.Life, 0.f, 1.f) : 1.f;
	const float Size = FMath::Lerp(P.SizeStart, P.SizeEnd, T);
	if (MID)
	{
		const int32 Frame = P.FirstFrame + (P.NumFrames > 1 ? FMath::Min(FMath::FloorToInt(T * P.NumFrames), P.NumFrames - 1) : 0);
		MID->SetScalarParameterValue(TEXT("Frame"), (float)Frame);
		MID->SetScalarParameterValue(TEXT("Opacity"), FMath::Lerp(P.OpacityStart, P.OpacityEnd, T));
	}
	FVector Normal, Up;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector CamLoc = (PC && PC->PlayerCameraManager) ? PC->PlayerCameraManager->GetCameraLocation() : GetActorLocation() - FVector::ForwardVector * 100.f;
	if (P.bFaceCamera)
	{
		Normal = (CamLoc - GetActorLocation()).GetSafeNormal();
		const FRotator CamRot = (PC && PC->PlayerCameraManager) ? PC->PlayerCameraManager->GetCameraRotation() : FRotator::ZeroRotator;
		Up = FQuat(Normal, FMath::DegreesToRadians(P.Roll)).RotateVector(CamRot.Quaternion().GetUpVector());
	}
	else
	{
		// Plano que contiene FixedForward y mira a la cámara lo más posible (fogonazo lateral a lo largo del cañón).
		const FVector F = P.FixedForward.GetSafeNormal();
		const FVector ToCam = (CamLoc - GetActorLocation()).GetSafeNormal();
		Normal = (ToCam - F * FVector::DotProduct(ToCam, F)).GetSafeNormal();
		if (Normal.IsNearlyZero()) Normal = FVector::UpVector;
		Up = F;
	}
	// El plano básico: normal +Z, ancho X, alto Y.
	const FMatrix M = FRotationMatrix::MakeFromZY(Normal, Up);
	SetActorRotation(M.Rotator());
	SetActorScale3D(FVector(Size / 100.f, Size * P.Aspect / 100.f, 1.f));
}
