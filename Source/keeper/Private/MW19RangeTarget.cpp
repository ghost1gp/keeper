// MW19RangeTarget.cpp — ver el header.
#include "MW19RangeTarget.h"
#include "keeper.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

namespace MW19RangeProps
{
	// Alto de la bisagra en el modelo (campo_convert.py guarda la figura con el origen ahí) y vuelco completo.
	constexpr float HingeZ = 72.f, HingeX = 12.f, FallAngle = 84.f;
	// Resorte de la figura: ~2 Hz y se apaga en menos de un segundo.
	constexpr float Stiff = 13.f, Damp = 0.20f;
	constexpr float RiseSeconds = 0.55f;
	constexpr float RailAccel = 130.f;

	USoundAttenuation* MakeAttenuation(UObject* Outer, float Inner, float Falloff)
	{
		USoundAttenuation* A = NewObject<USoundAttenuation>(Outer);
		A->Attenuation.bAttenuate = true;
		A->Attenuation.bSpatialize = true;
		A->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A->Attenuation.dBAttenuationAtMax = -42.f;
		A->Attenuation.AttenuationShapeExtents = FVector(Inner);
		A->Attenuation.FalloffDistance = Falloff;
		return A;
	}
	USoundBase* Load(const TCHAR* Name)
	{
		return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/_main/audio/campo/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	void Precache(std::initializer_list<const TCHAR*> Names) { for (const TCHAR* N : Names) if (USoundWave* W = Cast<USoundWave>(Load(N))) W->AddToRoot(); }
}

static TAutoConsoleVariable<int32> CVarRailMove(TEXT("cg_railMove"), 1, TEXT("1 = los blancos del campo de tiro van y vienen por su riel; 0 = quietos donde estén."), ECVF_Default);

// ---------------------------------------------------------------- Blanco

AMW19RailTarget::AMW19RailTarget()
{
	// Sin el maniquí de huesos: el cuerpo es rígido.
	Body->SetSkeletalMeshAsset(nullptr);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimInstanceClass(nullptr);
	Body->SetVisibility(false, true);
	Head->SetSkeletalMeshAsset(nullptr);
	bShowDamageText = false;
	DownTime = 2.4f;

	Cart = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cart"));
	Cart->SetupAttachment(Root);
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(Root);
	Hinge->SetRelativeLocation(FVector(MW19RangeProps::HingeX, 0.f, MW19RangeProps::HingeZ));
	Figure = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Figure"));
	Figure->SetupAttachment(Hinge);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CartMesh(TEXT("/Game/Maps/frontend/Meshes/rg_blanco_carro.rg_blanco_carro"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FigureMesh(TEXT("/Game/Maps/frontend/Meshes/rg_blanco_figura.rg_blanco_figura"));
	if (CartMesh.Succeeded()) Cart->SetStaticMesh(CartMesh.Object);
	if (FigureMesh.Succeeded()) Figure->SetStaticMesh(FigureMesh.Object);
	for (UStaticMeshComponent* C : { Cart.Get(), Figure.Get() })
	{
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionProfileName(TEXT("BlockAll"));
		C->SetReceivesDecals(false);
	}
	Figure->ComponentTags.Add(TEXT("surf_plaster"));
	Cart->ComponentTags.Add(TEXT("surf_metal"));

	Lamp = CreateDefaultSubobject<USpotLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(Root);
	Lamp->SetRelativeLocation(FVector(45.f, 0.f, 292.f));
	Lamp->SetRelativeRotation(FRotator(-84.f, 180.f, 0.f));
	Lamp->IntensityUnits = ELightUnits::Candelas;
	Lamp->SetIntensity(36.f);
	Lamp->SetInnerConeAngle(44.f);
	Lamp->SetOuterConeAngle(60.f);
	Lamp->SetAttenuationRadius(620.f);
	Lamp->SetSourceRadius(5.f);
	Lamp->SetLightColor(FLinearColor(0.93f, 0.97f, 1.f));
	Lamp->SetVolumetricScatteringIntensity(0.6f);
}

void AMW19RailTarget::BeginPlay()
{
	Home = GetActorLocation();
	Super::BeginPlay();
	Attenuation = MW19RangeProps::MakeAttenuation(this, 250.f, 6500.f);
	MW19RangeProps::Precache({ TEXT("trial_target_flipup_01"), TEXT("trial_target_flipup_02"), TEXT("trial_target_move_loop"), TEXT("trial_target_move_start"), TEXT("trial_target_move_stop"), TEXT("scrpt_door_metal_bash_01"), TEXT("scrpt_door_metal_bash_02") });
	RailPos = FMath::Clamp(RailStart, -1.f, 1.f) * RailHalf;
	RailDir = RailStart > 0.f ? -1.f : 1.f;
	RailWait = RailPause;
	SetActorLocation(Home + GetActorRightVector() * RailPos);
}

void AMW19RailTarget::PlayAt(const TCHAR* Name, float Volume, float Pitch01)
{
	if (USoundBase* S = MW19RangeProps::Load(Name)) UGameplayStatics::SpawnSoundAttached(S, Root, NAME_None, FVector(0.f, 0.f, 60.f), EAttachLocation::KeepRelativeOffset, false, Volume, Pitch01, 0.f, Attenuation);
}

void AMW19RailTarget::SetRolling(bool bOn)
{
	if (bOn == bRolling) return;
	bRolling = bOn;
	PlayAt(bOn ? TEXT("trial_target_move_start") : TEXT("trial_target_move_stop"), 0.5f);
	if (bOn)
	{
		if (!Roll)
		{
			USoundWave* W = Cast<USoundWave>(MW19RangeProps::Load(TEXT("trial_target_move_loop")));
			if (!W) return;
			W->bLooping = true;
			Roll = UGameplayStatics::SpawnSoundAttached(W, Root, NAME_None, FVector(0.f, 0.f, 20.f), EAttachLocation::KeepRelativeOffset, true, 0.4f, 1.f, 0.f, Attenuation, nullptr, false);
		}
		if (Roll) Roll->FadeIn(0.15f, 0.4f);
	}
	else if (Roll) Roll->FadeOut(0.2f, 0.f);
}

void AMW19RailTarget::Park(float Where)
{
	RailSpeed = 0.f;
	RailVel = 0.f;
	RailPos = FMath::Clamp(Where, -1.f, 1.f) * RailHalf;
	SetActorLocation(Home + GetActorRightVector() * RailPos);
	SetRolling(false);
}

void AMW19RailTarget::TickRail(float Dt)
{
	const bool bGo = RailSpeed > 0.f && RailHalf > 1.f && Tilt == ETilt::Up && CVarRailMove.GetValueOnGameThread() != 0;
	float Want = 0.f;
	if (bGo && (RailWait -= Dt) <= 0.f)
	{
		// Frena para llegar justo a la punta.
		const float Left = RailDir * (RailDir * RailHalf - RailPos);
		Want = RailDir * FMath::Min(RailSpeed, FMath::Sqrt(2.f * MW19RangeProps::RailAccel * FMath::Max(Left, 0.f)));
		if (Left < 0.6f) { RailDir = -RailDir; RailWait = RailPause * FMath::FRandRange(0.7f, 1.5f); Want = 0.f; }
	}
	const float Old = RailVel;
	RailVel = FMath::FInterpConstantTo(RailVel, Want, Dt, MW19RangeProps::RailAccel * (bGo ? 1.f : 2.f));
	SetRolling(FMath::Abs(RailVel) > 6.f);
	if (FMath::Abs(RailVel) < 0.01f) return;
	RailPos = FMath::Clamp(RailPos + RailVel * Dt, -RailHalf, RailHalf);
	// Al arrancar y frenar la figura cabecea de costado: el giro la acompaña.
	TwistVel += (RailVel - Old) * 0.10f;
	SetActorLocation(Home + GetActorRightVector() * RailPos);
}

void AMW19RailTarget::TickTilt(float Dt)
{
	using namespace MW19RangeProps;
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt / 0.008f), 1, 12);
	const float H = Dt / N;
	for (int32 i = 0; i < N; ++i)
	{
		TwistVel += (-Stiff * Stiff * Twist - 2.f * Damp * Stiff * TwistVel) * H;
		Twist += TwistVel * H;
		switch (Tilt)
		{
		case ETilt::Up:
			PitchVel += (-Stiff * Stiff * Pitch - 2.f * Damp * Stiff * PitchVel) * H;
			Pitch += PitchVel * H;
			break;
		case ETilt::Falling:
			PitchVel += 640.f * FMath::Sin(FMath::DegreesToRadians(FMath::Clamp(Pitch, 0.f, 90.f) + 9.f)) * H;
			Pitch += PitchVel * H;
			if (Pitch >= FallAngle)
			{
				if (Bounces == 0) PlayAt(FMath::RandBool() ? TEXT("scrpt_door_metal_bash_01") : TEXT("scrpt_door_metal_bash_02"), 0.55f, 1.12f);
				Pitch = FallAngle;
				PitchVel *= -0.28f;
				if (++Bounces >= 4 || FMath::Abs(PitchVel) < 12.f) { PitchVel = 0.f; Tilt = ETilt::Down; }
			}
			break;
		case ETilt::Rising:
			RiseTime += H;
			Pitch = FallAngle * (1.f - FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(RiseTime / RiseSeconds, 0.f, 1.f), 2.2f));
			if (RiseTime >= RiseSeconds) { Tilt = ETilt::Up; Pitch = 0.f; PitchVel = -58.f; }
			break;
		default: break;
		}
	}
	// Cabeceo positivo = la cabeza se va hacia atrás (se aleja del tirador).
	Hinge->SetRelativeRotation(FRotator(Pitch, Twist, 0.f));
}

void AMW19RailTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickRail(DeltaSeconds);
	if (Tilt != ETilt::Up || FMath::Abs(Pitch) + FMath::Abs(Twist) > 0.01f || FMath::Abs(PitchVel) + FMath::Abs(TwistVel) > 0.05f) TickTilt(DeltaSeconds);
}

FName AMW19RailTarget::BoneAt(const FHitResult& Hit) const
{
	if (Hit.GetComponent() != Figure) return NAME_None;
	const FVector P = Figure->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
	const float Z = P.Z + MW19RangeProps::HingeZ;
	const bool bLeft = P.Y < 0.f;
	if (Z > 166.f) return TEXT("j_head");
	if (Z > 160.f && FMath::Abs(P.Y) < 9.f) return TEXT("j_neck");
	if (FMath::Abs(P.Y) > 19.f && Z > 97.f) return Z > 128.f ? (bLeft ? TEXT("j_shoulder_le") : TEXT("j_shoulder_ri")) : (bLeft ? TEXT("j_elbow_le") : TEXT("j_elbow_ri"));
	if (Z > 122.f) return TEXT("j_spine4");
	if (Z > 97.f) return TEXT("j_spinelower");
	return bLeft ? TEXT("j_hip_le") : TEXT("j_hip_ri");
}

float AMW19RailTarget::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	FVector At = Hinge->GetComponentLocation() + FVector(0.f, 0.f, 60.f), Dir = -GetActorForwardVector();
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
		if (P.HitInfo.GetComponent() == Cart) return 0.f; // el carro es chapa: chispa y nada más
		if (P.HitInfo.GetComponent() == Figure) At = P.HitInfo.ImpactPoint;
		Dir = P.ShotDirection;
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID)) Dir = (GetActorLocation() - FVector(static_cast<const FRadialDamageEvent&>(DamageEvent).Origin)).GetSafeNormal2D();
	const float Done = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Done > 0.f && Tilt == ETilt::Up)
	{
		const FTransform T = GetActorTransform();
		const FVector L = T.InverseTransformPosition(At), D = T.InverseTransformVectorNoScale(Dir);
		const float Arm = FMath::Clamp((L.Z - MW19RangeProps::HingeZ) / 100.f, 0.1f, 1.3f), Kick = FMath::Clamp(Done, 8.f, 90.f);
		PitchVel += -D.X * Arm * Kick * 2.6f;
		TwistVel += D.X * FMath::Clamp(L.Y / 40.f, -1.f, 1.f) * Kick * 3.4f;
	}
	return Done;
}

void AMW19RailTarget::GoDown(const FVector& HitDir, const FVector& HitPoint, FName HitBone, EMW19DeathZone Zone, const FVector* Blast)
{
	Tilt = ETilt::Falling;
	Bounces = 0;
	PitchVel = FMath::Max(PitchVel, 0.f) + 150.f;
	UE_LOG(LogKeeper, Display, TEXT("[BLANCO] %s: volcado (%s)"), *GetName(), *HitBone.ToString());
}

void AMW19RailTarget::ResetDummy()
{
	const bool bWasDown = bDown;
	Health = MaxHealth;
	Shots = 0;
	DamageTotal = 0.f;
	bDown = false;
	TimeSinceHit = 0.f;
	if (!bWasDown) return;
	Tilt = ETilt::Rising;
	RiseTime = 0.f;
	RailWait = RailPause;
	PlayAt(FMath::RandBool() ? TEXT("trial_target_flipup_01") : TEXT("trial_target_flipup_02"), 0.7f);
}

// cg_railPark <índice|todos> <-1..1>: deja un blanco quieto en ese punto del riel (fotos y pruebas).
static FAutoConsoleCommandWithWorldAndArgs GRailParkCommand(TEXT("cg_railPark"), TEXT("cg_railPark <índice|todos> <-1..1>: deja quieto un blanco del campo de tiro en ese punto de su riel."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (!World || A.Num() < 2) return;
		TArray<AMW19RailTarget*> List;
		for (TActorIterator<AMW19RailTarget> It(World); It; ++It) List.Add(*It);
		List.Sort([](const AMW19RailTarget& X, const AMW19RailTarget& Y) { return X.GetActorLocation().Y < Y.GetActorLocation().Y; });
		for (int32 i = 0; i < List.Num(); ++i) if (!A[0].IsNumeric() || FCString::Atoi(*A[0]) == i) List[i]->Park(FCString::Atof(*A[1]));
	}));

// ---------------------------------------------------------------- Portón

AMW19SwingGate::AMW19SwingGate()
{
	PrimaryActorTick.bCanEverTick = true;
	Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
	SetRootComponent(Leaf);
	Leaf->SetMobility(EComponentMobility::Movable);
	Leaf->SetCollisionProfileName(TEXT("BlockAll"));
	// A la gente la empuja por cálculo (abajo), no por choque: si no, la cápsula se traba con los tubos.
	Leaf->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Leaf->SetCanEverAffectNavigation(false);
	Leaf->ComponentTags.Add(TEXT("surf_metal"));
}

void AMW19SwingGate::BeginPlay()
{
	Super::BeginPlay();
	if (const UStaticMesh* M = Leaf->GetStaticMesh())
	{
		const FBox B = M->GetBoundingBox();
		Side = B.GetCenter().X >= 0.f ? 1.f : -1.f;
		Length = Side > 0.f ? B.Max.X : -B.Min.X;
		Top = B.Max.Z;
	}
	Attenuation = MW19RangeProps::MakeAttenuation(this, 150.f, 2500.f);
	Angle = 0.f;
	Tags.AddUnique(TEXT("MW19.Porton"));
	InitialYaw = GetActorRotation().Yaw;
}

void AMW19SwingGate::PlayAt(const TCHAR* Name, float Volume)
{
	if (USoundBase* S = MW19RangeProps::Load(Name)) UGameplayStatics::PlaySoundAtLocation(this, S, GetActorLocation() + FVector(0.f, 0.f, 95.f), Volume, FMath::FRandRange(1.15f, 1.3f), 0.f, Attenuation);
}

void AMW19SwingGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (DeltaSeconds <= 0.f) return;
	const FVector Pivot = GetActorLocation();
	const float Old = Angle;
	bool bTouch = false;
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const UCapsuleComponent* Cap = It->GetCapsuleComponent();
		if (!Cap || Cap->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		const FVector P = FRotator(0.f, -InitialYaw, 0.f).RotateVector(It->GetActorLocation() - Pivot);
		const float R = Cap->GetScaledCapsuleRadius() + 3.f, Dist = P.Size2D();
		if (Dist > Length + R || P.Z - Cap->GetScaledCapsuleHalfHeight() > Top || Dist < 1.f) continue;
		const float Phi = FMath::RadiansToDegrees(FMath::Atan2(P.Y * Side, P.X * Side));
		const float Clear = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(R / Dist, 1.f)));
		const float Delta = FMath::FindDeltaAngleDegrees(Angle, Phi);
		if (FMath::Abs(Delta) >= Clear) continue;
		bTouch = true;
		Angle = FMath::Clamp(Angle + (Delta >= 0.f ? Delta - Clear : Delta + Clear), -105.f, 105.f);
	}
	if (bTouch)
	{
		if (!bPushed && FMath::Abs(Old) < 6.f) PlayAt(TEXT("scrpt_door_metal_start_peek_01"), 0.35f);
		Velocity = FMath::Clamp((Angle - Old) / DeltaSeconds, -260.f, 260.f);
	}
	else if (FMath::Abs(Angle) > 0.02f || FMath::Abs(Velocity) > 0.1f)
	{
		// Cierre hidráulico: vuelve solo, con un par de vaivenes cortos.
		Velocity += (-14.f * Angle - 3.4f * Velocity) * DeltaSeconds;
		Angle += Velocity * DeltaSeconds;
		if (Old * Angle < 0.f && FMath::Abs(Velocity) > 25.f) { PlayAt(TEXT("scrpt_door_metal_start_peek_02"), FMath::Clamp(FMath::Abs(Velocity) / 260.f, 0.08f, 0.3f)); Velocity *= 0.45f; }
	}
	bPushed = bTouch;
	if (Angle != Old) SetActorRotation(FRotator(0.f, InitialYaw + Angle, 0.f));
}
