// MW19Tracer.cpp
#include "MW19Tracer.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

// Medido en MW19 (video 2026-12-26 22-41-39, M4 contra el cielo, 52,5-54 s): el punto de cada bala mide ~8 px al nacer,
// ~6 px a los 0,25 s, ~4 px a los 0,5 s y ~2 px desde 1 s (1080p), y se apaga hacia 1,4 s.
static TAutoConsoleVariable<float> CVarTracerPx(TEXT("cg_tracerPx"), 8.f, TEXT("Diámetro en pantalla de la trazadora al nacer (px de una pantalla de 1080 de alto)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerPxMin(TEXT("cg_tracerPxMin"), 1.8f, TEXT("Diámetro mínimo en pantalla de la trazadora lejos (px a 1080p)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerPxTau(TEXT("cg_tracerPxTau"), 0.7f, TEXT("Constante de tiempo (s) con que se achica la trazadora."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerLife(TEXT("cg_tracerLife"), 1.4f, TEXT("Segundos que se ve la trazadora si no choca antes."), ECVF_Default);

// Los tiros de otros: 2,2 cm de grosor real, con un mínimo en pantalla para que la línea no se corte de lejos (estimación: en las capturas no hay
// ninguno de costado; el largo viene de cg_tracerlength de CoD, 160 pulgadas).
static TAutoConsoleVariable<float> CVarTracerOtherCm(TEXT("cg_tracerOtherCm"), 2.2f, TEXT("Grosor de la trazadora de otro jugador (cm)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTracerOtherPx(TEXT("cg_tracerOtherPx"), 1.7f, TEXT("Grosor mínimo en pantalla de la trazadora de otro jugador (px a 1080p)."), ECVF_Default);

AMW19Tracer::AMW19Tracer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // con la cámara de este cuadro ya puesta: el tamaño depende de ella
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bAffectDynamicIndirectLighting = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	// Cilindro de 100 cm de alto (eje Z) y 50 cm de radio.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/_main/fx/M_Tracer.M_Tracer"));
	if (Cyl.Succeeded()) Mesh->SetStaticMesh(Cyl.Object);
	if (Mat.Succeeded()) Mesh->SetMaterial(0, Mat.Object);
	InitialLifeSpan = 3.f;
}

void AMW19Tracer::Launch(const FVector& Start, const FVector& End, float Speed, float LengthCm, bool bOther)
{
	bRemote = bOther;
	From = Start;
	const FVector D = End - Start;
	Total = D.Size();
	Dir = Total > KINDA_SMALL_NUMBER ? D / Total : FVector::ForwardVector;
	SpeedCm = FMath::Max(Speed, 1000.f);
	Length = FMath::Max(LengthCm, 1.f);
	Traveled = 0.f;
	Age = 0.f;
	UpdateSegment();
}

void AMW19Tracer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Traveled += SpeedCm * DeltaSeconds;
	Age += DeltaSeconds;
	if (Traveled >= Total || Age >= CVarTracerLife.GetValueOnGameThread())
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
	// Grosor en píxeles de pantalla, no en cm: se mide en la cola (el extremo más cercano al ojo).
	float Diameter = 6.f;
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector Eye = Cam->GetCameraLocation();
		const float PerPx = 2.f * FMath::Tan(FMath::DegreesToRadians(Cam->GetFOVAngle() * 0.5f)) / 1920.f;
		if (bRemote)
		{
			const float Near = FMath::Max(FMath::PointDistToSegment(Eye, From + Dir * Tail, From + Dir * Head), 30.f);
			SetActorLocationAndRotation(Mid, FRotationMatrix::MakeFromZ(Dir).ToQuat());
			const float D = FMath::Max(CVarTracerOtherCm.GetValueOnGameThread(), CVarTracerOtherPx.GetValueOnGameThread() * PerPx * Near);
			SetActorScale3D(FVector(D / 100.f, D / 100.f, Len / 100.f));
			return;
		}
		const float Dist = FMath::Max(FVector::Dist(Eye, From + Dir * Tail), 10.f);
		const float Px = FMath::Max(CVarTracerPx.GetValueOnGameThread() * FMath::Exp(-Age / FMath::Max(CVarTracerPxTau.GetValueOnGameThread(), 0.01f)), CVarTracerPxMin.GetValueOnGameThread());
		// FOV horizontal de 16:9: 1920 px de ancho a 1080p.
		Diameter = Px * PerPx * Dist;
	}
	SetActorLocationAndRotation(Mid, FRotationMatrix::MakeFromZ(Dir).ToQuat());
	SetActorScale3D(FVector(Diameter / 100.f, Diameter / 100.f, Len / 100.f)); // cilindro de 100 cm de diámetro base
}