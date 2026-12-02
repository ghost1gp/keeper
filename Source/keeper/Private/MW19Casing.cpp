// MW19Casing.cpp
#include "MW19Casing.h"
#include "MW19Effects.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

AMW19Casing::AMW19Casing()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetMobility(EComponentMobility::Movable);
	// Casquillo real de IW (recortado de las pilas shell_casings_ar del mapa, escala real: 3,9 cm de largo).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Shell(TEXT("/Game/_main/fx/SM_ShellCasing_AR.SM_ShellCasing_AR"));
	if (Shell.Succeeded()) Mesh->SetStaticMesh(Shell.Object);
	InitialLifeSpan = 4.f;
}

void AMW19Casing::SetCasing(UStaticMesh* InMesh, const FString& InSoundPrefix)
{
	if (InMesh) Mesh->SetStaticMesh(InMesh);
	if (!InSoundPrefix.IsEmpty()) SoundPrefix = InSoundPrefix;
}

void AMW19Casing::Launch(const FVector& Velocity, const FVector& AngularDegPerSec, AActor* IgnoreA, AActor* IgnoreB)
{
	Vel = Velocity;
	AngVel = AngularDegPerSec;
	Ignore1 = IgnoreA;
	Ignore2 = IgnoreB;
}

void AMW19Casing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bResting || !GetWorld())
	{
		return;
	}
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	Vel.Z += GetWorld()->GetGravityZ() * Dt;
	const FVector From = GetActorLocation();
	const FVector To = From + Vel * Dt;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19Casing), false, this);
	if (Ignore1.IsValid()) Q.AddIgnoredActor(Ignore1.Get());
	if (Ignore2.IsValid()) Q.AddIgnoredActor(Ignore2.Get());
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Q))
	{
		// Rebote: pierde casi toda la velocidad normal y parte de la tangencial.
		const FVector N = Hit.ImpactNormal;
		const FVector Vn = N * FVector::DotProduct(Vel, N);
		Vel = (Vel - Vn) * 0.45f - Vn * 0.3f;
		AngVel *= 0.5f;
		SetActorLocation(Hit.ImpactPoint + N * 0.6f);
		if (Bounces == 0 || Vn.Size() > 150.f)
		{
			if (USoundBase* S = PickBounceSound(Hit, SoundPrefix))
			{
				UGameplayStatics::PlaySoundAtLocation(this, S, Hit.ImpactPoint, Bounces == 0 ? 0.8f : 0.4f, FMath::FRandRange(0.95f, 1.05f));
			}
		}
		++Bounces;
		if (Vel.Size() < 40.f || Bounces >= 4)
		{
			bResting = true;
			// Acostada sobre la superficie.
			SetActorRotation(FRotationMatrix::MakeFromZ(FVector::CrossProduct(N, FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f)).GetSafeNormal()).Rotator());
			SetLifeSpan(2.5f);
		}
		return;
	}
	SetActorLocation(To);
	AddActorWorldRotation(FRotator(AngVel.Y * Dt, AngVel.Z * Dt, AngVel.X * Dt));
}

USoundBase* AMW19Casing::PickBounceSound(const FHitResult& Hit, const FString& Prefix)
{
	const EMW19Surface S = MW19Effects::GetSurface(Hit);
	const TCHAR* Suffix = TEXT("_cement_close_lrg");
	switch (S)
	{
	case EMW19Surface::Dirt:
	case EMW19Surface::Gravel: Suffix = TEXT("_dirt_close_lrg"); break;
	case EMW19Surface::Metal:
	case EMW19Surface::MetalThin: Suffix = TEXT("_metal_close_lrg"); break;
	case EMW19Surface::Wood:   Suffix = TEXT("_wood_hard_close_lrg"); break;
	case EMW19Surface::Grass:  Suffix = TEXT("_grass"); break;
	case EMW19Surface::Sand:   Suffix = TEXT("_sand_close_lrg"); break;
	default: break;
	}
	const FString Group = Prefix + Suffix;
	return MW19Effects::RandomSound(TEXT("/Game/_main/audio/casings/"), *Group, 8);
}
