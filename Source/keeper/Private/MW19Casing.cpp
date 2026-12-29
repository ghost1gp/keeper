// MW19Casing.cpp
#include "MW19Casing.h"
#include "MW19Effects.h"
#include "keeper.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

static TAutoConsoleVariable<float> CVarCasingLife(TEXT("cg_casingLife"), 60.f, TEXT("Segundos que dura un casquillo en el piso."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCasingMaxSounds(TEXT("cg_casingMaxSounds"), 3, TEXT("Rebotes con sonido por casquillo."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCasingSoundRef(TEXT("cg_casingSoundRefSpeed"), 260.f,
	TEXT("Velocidad de impacto (cm/s, normal a la superficie) que suena a volumen pleno; debajo baja lineal."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCasingLog(TEXT("cg_casingLog"), 0, TEXT("1 = log [CASING] de rebotes y congelado."), ECVF_Default);

int32 AMW19Casing::NumAlive = 0;
int32 AMW19Casing::NumSimulating = 0;

namespace
{
	// Latón rebotando: poco rebote y bastante fricción (un casquillo real rebota 2-3 veces y rueda un poco).
	UPhysicalMaterial* CasingPhysMat()
	{
		static TWeakObjectPtr<UPhysicalMaterial> Cached;
		if (!Cached.IsValid())
		{
			UPhysicalMaterial* M = NewObject<UPhysicalMaterial>(GetTransientPackage(), TEXT("PM_MW19Casing"));
			M->Restitution = 0.35f;
			M->Friction = 0.55f;
			M->RestitutionCombineMode = EFrictionCombineMode::Max;
			M->bOverrideRestitutionCombineMode = true;
			M->AddToRoot();
			Cached = M;
		}
		return Cached.Get();
	}
}

AMW19Casing::AMW19Casing()
{
	PrimaryActorTick.bCanEverTick = true;
	// Cuerpo físico: cápsula del tamaño de un casquillo (radio 0,55 cm, 3,9 cm de largo) sobre Z, el eje largo de la malla.
	Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
	Body->InitCapsuleSize(0.55f, 1.95f);
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Solo el mundo: ni el jugador (Pawn), ni las balas (Bullet = GameTraceChannel1), ni otros casquillos, ni la cámara.
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	Body->SetGenerateOverlapEvents(false);
	Body->SetNotifyRigidBodyCollision(true);
	Body->BodyInstance.bUseCCD = true;
	Body->BodyInstance.SetMassOverride(0.012f); // ~12 g
	Body->SetLinearDamping(0.05f);
	Body->SetAngularDamping(0.6f);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Body);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetReceivesDecals(false);
	// Casquillo real de IW (recortado de las pilas shell_casings_ar del mapa, escala real: 3,9 cm de largo).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Shell(TEXT("/Game/_main/fx/SM_ShellCasing_AR.SM_ShellCasing_AR"));
	if (Shell.Succeeded()) Mesh->SetStaticMesh(Shell.Object);
	InitialLifeSpan = 60.f;
}

void AMW19Casing::FitBodyToMesh()
{
	// La cápsula envuelve la malla: eje largo de la malla sobre el Z de la cápsula y centrada (el pivote de la malla puede estar en
	// la base del casquillo). Si no, el casquillo quieto flota o se entierra hasta 2 cm.
	const UStaticMesh* SM = Mesh->GetStaticMesh();
	if (!SM) return;
	const FBoxSphereBounds B = SM->GetBounds();
	const FVector S = Mesh->GetRelativeScale3D();
	const FVector E = B.BoxExtent * S;
	FRotator R = FRotator::ZeroRotator;
	float Half = E.Z, Rad = FMath::Min(E.X, E.Y);
	if (E.X >= E.Y && E.X > E.Z) { R = FRotator(-90.f, 0.f, 0.f); Half = E.X; Rad = FMath::Min(E.Y, E.Z); } // X de la malla -> Z
	else if (E.Y > E.X && E.Y > E.Z) { R = FRotator(0.f, 0.f, 90.f); Half = E.Y; Rad = FMath::Min(E.X, E.Z); } // Y -> Z
	Rad = FMath::Clamp(Rad, 0.3f, 1.5f);
	Body->SetCapsuleSize(Rad, FMath::Max(Half, Rad + 0.05f));
	Mesh->SetRelativeRotation(R);
	Mesh->SetRelativeLocation(-R.RotateVector(B.Origin * S));
}

void AMW19Casing::BeginPlay()
{
	Super::BeginPlay();
	FitBodyToMesh();
	SetLifeSpan(FMath::Max(CVarCasingLife.GetValueOnGameThread(), 0.1f));
	++NumAlive;
	++NumSimulating;
	Body->SetPhysMaterialOverride(CasingPhysMat());
	Body->OnComponentHit.AddDynamic(this, &AMW19Casing::OnCasingHit);
	Body->SetSimulatePhysics(true);
}

void AMW19Casing::EndPlay(const EEndPlayReason::Type Reason)
{
	--NumAlive;
	if (!bFrozen) --NumSimulating;
	Super::EndPlay(Reason);
}

void AMW19Casing::SetCasing(UStaticMesh* InMesh, const FString& InSoundPrefix, const FVector& InScale)
{
	if (InMesh) { Mesh->SetStaticMesh(InMesh); Mesh->SetRelativeScale3D(InScale); FitBodyToMesh(); }
	if (!InSoundPrefix.IsEmpty()) SoundPrefix = InSoundPrefix;
}

void AMW19Casing::Launch(const FVector& Velocity, const FVector& AngularDegPerSec, AActor* /*IgnoreA*/, AActor* /*IgnoreB*/)
{
	Body->SetPhysicsLinearVelocity(Velocity);
	Body->SetPhysicsAngularVelocityInDegrees(AngularDegPerSec);
	LastVel = Velocity;
}

void AMW19Casing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFrozen) return;
	SimTime += DeltaSeconds;
	const FVector V = Body->GetPhysicsLinearVelocity();
	const float W = Body->GetPhysicsAngularVelocityInDegrees().Size();
	LastVel = V;
	// Quieto = ya tocó algo y casi no se mueve ni gira durante 0,2 s. Seguro: a los 4 s se congela igual (rodando en una pendiente).
	if (Contacts > 0 && V.SizeSquared() < FMath::Square(6.f) && W < 90.f)
	{
		StillTime += DeltaSeconds;
		if (StillTime > 0.2f) Freeze(TEXT("quieto"));
	}
	else
	{
		StillTime = 0.f;
	}
	if (!bFrozen && SimTime > 4.f) Freeze(TEXT("tiempo"));
}

void AMW19Casing::OnCasingHit(UPrimitiveComponent* /*HitComp*/, AActor* /*OtherActor*/, UPrimitiveComponent* /*OtherComp*/, FVector /*NormalImpulse*/, const FHitResult& Hit)
{
	++Contacts;
	if (bFrozen || !GetWorld()) return;
	if (Contacts == 1)
	{
		// Una cápsula ideal rueda para siempre en el piso; el casquillo real (cuello angosto, extractor) frena enseguida y gira en
		// abanico. Resistencia a rodar desde el primer toque: rueda 10-30 cm y se queda.
		Body->SetAngularDamping(4.f);
		Body->SetLinearDamping(1.2f);
	}
	// Velocidad contra la superficie justo antes del choque (la del cuadro anterior: la de ahora ya salió del rebote).
	const float Vn = FMath::Abs(FVector::DotProduct(LastVel, Hit.ImpactNormal));
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bSound = SoundBounces < CVarCasingMaxSounds.GetValueOnGameThread() && Vn > 35.f && (Now - LastSoundTime) > 0.06f;
	if (bSound)
	{
		if (USoundBase* S = PickBounceSound(Hit, SoundPrefix))
		{
			// El primer golpe es el más fuerte; cada rebote pierde velocidad y con eso volumen.
			const float Vol = FMath::Clamp(Vn / FMath::Max(CVarCasingSoundRef.GetValueOnGameThread(), 1.f), 0.12f, 1.f) * 0.85f;
			UGameplayStatics::PlaySoundAtLocation(this, S, Hit.ImpactPoint, Vol, FMath::FRandRange(0.95f, 1.06f));
			if (CVarCasingLog.GetValueOnGameThread() != 0)
			{
				UE_LOG(LogKeeper, Display, TEXT("[CASING] rebote %d con sonido %s: v normal %.0f cm/s, volumen %.2f, t %.2f s"), SoundBounces + 1, *S->GetName(), Vn, Vol, SimTime);
			}
		}
		++SoundBounces;
		LastSoundTime = Now;
	}
	// Choque fuerte contra la cámara/cara no aplica (ignora Pawn); los rebotes siguen hasta que se quede quieto.
}

void AMW19Casing::Freeze(const TCHAR* Why)
{
	if (bFrozen) return;
	bFrozen = true;
	--NumSimulating;
	Body->SetSimulatePhysics(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetNotifyRigidBodyCollision(false);
	SetActorTickEnabled(false);
	if (CVarCasingLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[CASING] congelado (%s) a %.2f s en %s, %d contactos, %d con sonido | vivos %d, simulando %d"),
			Why, SimTime, *GetActorLocation().ToCompactString(), Contacts, SoundBounces, NumAlive, NumSimulating);
	}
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
