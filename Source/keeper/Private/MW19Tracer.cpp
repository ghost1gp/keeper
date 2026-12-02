// MW19Tracer.cpp
#include "MW19Tracer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AMW19Tracer::AMW19Tracer()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->bAffectDynamicIndirectLighting = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	// Cilindro de 100 cm de alto (eje Z) y 50 cm de radio.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/_main/fx/M_Tracer.M_Tracer"));
	if (Cyl.Succeeded()) Mesh->SetStaticMesh(Cyl.Object);
	if (Mat.Succeeded()) Mesh->SetMaterial(0, Mat.Object);
	InitialLifeSpan = 2.f;
}

void AMW19Tracer::Launch(const FVector& Start, const FVector& End, float Speed, float LengthCm)
{
	From = Start;
	const FVector D = End - Start;
	Total = D.Size();
	Dir = Total > KINDA_SMALL_NUMBER ? D / Total : FVector::ForwardVector;
	SpeedCm = FMath::Max(Speed, 1000.f);
	Length = FMath::Max(LengthCm, 1.f);
	Traveled = 0.f;
	UpdateSegment();
	UE_LOG(LogTemp, Verbose, TEXT("[TRACERDBG] mesh=%s mat=%s visible=%d hidden=%d loc=%s scale=%s"), Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetName() : TEXT("NULL"), Mesh->GetMaterial(0) ? *Mesh->GetMaterial(0)->GetName() : TEXT("NULL"), (int32)Mesh->IsVisible(), (int32)IsHidden(), *GetActorLocation().ToCompactString(), *GetActorScale3D().ToCompactString());
}

void AMW19Tracer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Traveled += SpeedCm * DeltaSeconds;
	if (Traveled - Length >= Total)
	{
		Destroy();
		return;
	}
	UpdateSegment();
}

void AMW19Tracer::UpdateSegment()
{
	// Segmento [cola, punta] recortado al tramo cañón-impacto.
	const float Head = FMath::Min(Traveled + Length, Total);
	const float Tail = FMath::Clamp(Traveled, 0.f, Head);
	const float Len = FMath::Max(Head - Tail, 0.5f);
	const FVector Mid = From + Dir * ((Head + Tail) * 0.5f);
	SetActorLocationAndRotation(Mid, FRotationMatrix::MakeFromZ(Dir).ToQuat());
	SetActorScale3D(FVector(Thickness, Thickness, Len / 100.f)); // cilindro de 100 cm de diámetro base
}
