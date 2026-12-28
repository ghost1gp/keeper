// MW19Grenade.cpp — ver el header y Docs/EQUIPMENT.md.
#include "MW19Grenade.h"
#include "keeper.h"
#include "MW19AudioComponent.h"
#include "MW19BurstFX.h"
#include "MW19Character.h"
#include "MW19Combat.h"
#include "MW19Effects.h"
#include "MW19Match.h"
#include "MW19TargetDummy.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"

static TAutoConsoleVariable<float> CVarBlinkLight(TEXT("cg_blinkLight"), 1.5f, TEXT("Luz roja que titila en la semtex (candelas); 0 = sin."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarGrenadeDebug(TEXT("cg_grenadeDebug"), 0, TEXT("1 = [GRENADE] de cada tiro, rebote, quietud y estallido; 2 = además dibuja la trayectoria."), ECVF_Default);

namespace
{
	constexpr float GrenadeStep = 1.f / 120.f;
	/** Al salir no choca con el que la tira (la cápsula del cuerpo está pegada a la mano). */
	constexpr float IgnoreThrowerTime = 0.25f;
	/** Por debajo de esta velocidad contra la superficie ya no rebota: se apoya y rueda. */
	constexpr float BounceMinSpeed = 90.f, RestSpeed = 25.f, RollFriction = 0.35f;
	/** Margen del servidor para creerle al que la tiró que le dio a alguien (cm). */
	constexpr float HitTolerance = 250.f;
	/** Cuánto queda en el piso un cuchillo que nadie junta, y desde qué distancia se junta. */
	constexpr float KnifeLife = 40.f, KnifePickupRadius = 110.f;
	/** Titilar de la semtex, medido a 60 cuadros por segundo en el video 2026-12-26 22-41-39 (146,13 s en adelante). */
	constexpr float BlinkPeriod = 0.15f, BlinkOn = 0.034f;

	const FCollisionObjectQueryParams OnlyMap(ECC_WorldStatic);

	bool IsPerson(const AActor* A) { return A && (A->IsA<AMW19Character>() || A->IsA<AMW19TargetDummy>()); }
	bool IsAlive(const AActor* A)
	{
		if (const AMW19Character* C = Cast<AMW19Character>(A)) return !C->IsDead();
		if (const AMW19TargetDummy* D = Cast<AMW19TargetDummy>(A)) return !D->IsDown();
		return false;
	}
	USkeletalMeshComponent* BodyOf(const AActor* A)
	{
		if (const ACharacter* C = Cast<ACharacter>(A)) return C->GetMesh();
		return A ? A->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	}
	/** Superficies que se comen el golpe: rebota menos y sirve para clavar un cuchillo de costado. */
	bool IsSoftSurface(EMW19Surface S)
	{
		return S == EMW19Surface::Dirt || S == EMW19Surface::Sand || S == EMW19Surface::Grass || S == EMW19Surface::Cloth || S == EMW19Surface::Flesh;
	}
	EMW19Burst BurstOf(EMW19EquipmentKind K)
	{
		switch (K)
		{
		case EMW19EquipmentKind::Semtex: return EMW19Burst::Semtex;
		case EMW19EquipmentKind::Flash: return EMW19Burst::Flash;
		case EMW19EquipmentKind::Stun: return EMW19Burst::Stun;
		case EMW19EquipmentKind::Smoke: return EMW19Burst::Smoke;
		default: return EMW19Burst::Frag;
		}
	}
}

AMW19Grenade::AMW19Grenade()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false); // cada máquina la hace volar igual; el servidor manda dónde quedó y dónde estalla
	SetNetUpdateFrequency(30.f);
	NetPriority = 2.5f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetReceivesDecals(false);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

void AMW19Grenade::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AMW19Grenade, Item, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AMW19Grenade, ThrowStart, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AMW19Grenade, ThrowVelocity, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AMW19Grenade, Seq, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AMW19Grenade, ThrowTime, COND_InitialOnly);
	DOREPLIFETIME(AMW19Grenade, Rest);
	DOREPLIFETIME(AMW19Grenade, Burst);
}

AMW19Grenade* AMW19Grenade::Throw(UWorld* World, const FMW19ThrowInfo& Info, bool bInPredicted)
{
	if (!World || !Info.Item) return nullptr;
	const FTransform At(Info.Start);
	AMW19Grenade* G = World->SpawnActorDeferred<AMW19Grenade>(StaticClass(), At, Info.Thrower, Info.Thrower, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!G) return nullptr;
	G->Item = Info.Item;
	G->ThrowStart = Info.Start;
	G->ThrowVelocity = Info.Velocity;
	G->FuseLeft = Info.Fuse;
	G->Seq = Info.Seq;
	G->VisualOffset = Info.VisualOffset;
	G->bPredicted = bInPredicted;
	G->ThrowerController = Info.Thrower ? Info.Thrower->GetController() : nullptr;
	G->ThrowTime = G->ServerNow() - Info.Advance;
	if (bInPredicted) G->SetReplicates(false);
	G->FinishSpawning(At);
	if (Info.Advance > 0.f) G->SkipAhead(Info.Advance);
	if (CVarGrenadeDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[GRENADE] %s tira %s (%d%s): %.0f cm/s, mecha %.2f s"), *GetNameSafe(Info.Thrower), *Info.Item->GetName(), Info.Seq,
			bInPredicted ? TEXT(", copia local") : TEXT(""), Info.Velocity.Size(), Info.Fuse);
	}
	return G;
}

// ---------------- Arranque ----------------
void AMW19Grenade::BeginPlay()
{
	Super::BeginPlay();
	EnsureInit();
}

void AMW19Grenade::EnsureInit()
{
	if (bInit || !Item) return;
	bInit = true;
	Pos = ThrowStart;
	Vel = ThrowVelocity;
	const FVector Fwd = Vel.GetSafeNormal(), Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
	const bool bKnife = Item->Kind == EMW19EquipmentKind::ThrowingKnife;
	Rot = bKnife ? FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).ToQuat() : FRotationMatrix::MakeFromXZ(Fwd, FVector(0.35f, 0.2f, 0.9f)).ToQuat();
	// Da vueltas hacia adelante, con un poco de torsión distinta en cada tiro para que no salgan todas iguales.
	const float Turn = Item->SpinRate * 2.f * PI;
	Spin = Right * Turn + (bKnife ? FVector::ZeroVector : Fwd * Turn * (0.25f + 0.1f * (Seq % 5)));

	if (Item->ProjectileMesh)
	{
		Mesh->SetSkeletalMesh(Item->ProjectileMesh);
		const FBoxSphereBounds B = Item->ProjectileMesh->GetImportedBounds();
		MeshCenter = B.Origin;
		const FVector E = B.BoxExtent;
		const int32 L = E.X >= E.Y && E.X >= E.Z ? 0 : E.Y >= E.Z ? 1 : 2;
		const double Mid = FMath::Max(E[(L + 1) % 3], E[(L + 2) % 3]), Min = FMath::Min(E[(L + 1) % 3], E[(L + 2) % 3]);
		if (E[L] > Mid * 1.15) LongAxis[L] = 1.0;
		HalfThickness = float(Min);
		Mesh->SetRelativeLocation(-MeshCenter);
	}
	if (GetNetMode() != NM_DedicatedServer && !Burst.bDone)
	{
		if (UMW19AudioComponent* A = UMW19AudioComponent::Local(GetWorld())) LoopSound = A->StartGrenadeLoop(Item->Kind, Root);
		if (Item->Kind == EMW19EquipmentKind::Semtex && CVarBlinkLight.GetValueOnGameThread() > 0.f)
		{
			Blink = NewObject<UPointLightComponent>(this);
			Blink->SetLightingChannels(true, true, false);
			Blink->SetupAttachment(Root);
			Blink->SetMobility(EComponentMobility::Movable);
			Blink->SetIntensityUnits(ELightUnits::Candelas);
			Blink->SetIntensity(CVarBlinkLight.GetValueOnGameThread());
			Blink->SetLightColor(FLinearColor(1.f, 0.02f, 0.015f));
			Blink->SetAttenuationRadius(75.f);
			Blink->SetSourceRadius(1.5f);
			Blink->SetCastShadows(false);
			Blink->SetIndirectLightingIntensity(0.f);
			Blink->SetVolumetricScatteringIntensity(0.f);
			Blink->SetSpecularScale(0.3f);
			Blink->SetVisibility(false);
			Blink->RegisterComponent();
		}
	}
	PlaceMesh(0.f);
}

void AMW19Grenade::SkipAhead(float Seconds)
{
	const FVector Was = Pos;
	for (float T = 0.f; T < Seconds && Rest.State == FMW19GrenadeRest::Flying; T += GrenadeStep) Step(GrenadeStep);
	VisualOffset += Was - Pos;
	OffsetAge = 0.f;
	PlaceMesh(0.f);
}

void AMW19Grenade::PostNetInit()
{
	Super::PostNetInit(); // acá corre BeginPlay, ya con las propiedades
	EnsureInit();
	bool bAdopted = false;
	if (IsLocalThrower())
	{
		// La copia que esta máquina hizo volar al tirar le pasa todo lo que ya recorrió.
		for (TActorIterator<AMW19Grenade> It(GetWorld()); It; ++It)
		{
			AMW19Grenade* P = *It;
			if (!P->bPredicted || P->Seq != Seq || P->Item != Item) continue;
			Pos = P->Pos; Vel = P->Vel; Rot = P->Rot; Spin = P->Spin;
			SimTime = P->SimTime; Accum = P->Accum; Age = P->Age;
			VisualOffset = P->VisualOffset; OffsetAge = P->OffsetAge; OffsetTime = P->OffsetTime;
			Bounces = P->Bounces; LastBounceTime = P->LastBounceTime; bHitSent = P->bHitSent;
			if (Rest.State == FMW19GrenadeRest::Flying && P->Rest.State != FMW19GrenadeRest::Flying)
			{
				Rest = P->Rest;
				RestNormal = P->RestNormal; RestRot = P->RestRot; RestAge = P->RestAge; bRestOnActor = P->bRestOnActor; FloorDrop = P->FloorDrop;
			}
			P->Destroy();
			bAdopted = true;
			break;
		}
	}
	if (!bAdopted && Rest.State == FMW19GrenadeRest::Flying && !Burst.bDone)
	{
		// La de otro: sale de su mano y alcanza a la del servidor.
		const USkeletalMeshComponent* Body = BodyOf(GetInstigator());
		const FName Wrist = Item && !Item->bTwoHanded ? TEXT("j_wrist_le") : TEXT("j_wrist_ri"); // las tácticas se tiran con la izquierda
		const FVector Hand = Body && Body->DoesSocketExist(Wrist) ? Body->GetSocketLocation(Wrist) : Pos;
		if (FVector::Dist(Hand, Pos) < 150.f) VisualOffset = Hand - Pos;
		SkipAhead(FMath::Clamp(ServerNow() - ThrowTime, 0.f, 0.35f));
	}
	if (Rest.State != FMW19GrenadeRest::Flying) FollowRest();
	if (Burst.bDone) ShowBurst();
	PlaceMesh(0.f);
}

void AMW19Grenade::EndPlay(const EEndPlayReason::Type Reason)
{
	if (LoopSound) LoopSound->FadeOut(0.1f, 0.f);
	Super::EndPlay(Reason);
}

AMW19Character* AMW19Grenade::GetThrower() const { return Cast<AMW19Character>(GetInstigator()); }

bool AMW19Grenade::IsLocalThrower() const
{
	const APawn* P = GetInstigator();
	return P && P->IsLocallyControlled();
}

bool AMW19Grenade::PassesPeople() const
{
	return Item && (Item->bSticks || Item->Kind == EMW19EquipmentKind::ThrowingKnife) && !IsLocalThrower();
}

float AMW19Grenade::ServerNow() const
{
	const UWorld* W = GetWorld();
	const AGameStateBase* GS = W ? W->GetGameState() : nullptr;
	return GS ? float(GS->GetServerWorldTimeSeconds()) : W ? W->GetTimeSeconds() : 0.f;
}

// ---------------- Vuelo ----------------
void AMW19Grenade::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	EnsureInit();
	if (!Item) return;
	Age += DeltaSeconds;
	OffsetAge += DeltaSeconds;
	// Copia local que el servidor no confirmó (tiro rechazado): se va.
	if (bPredicted && Age > 2.5f) { Destroy(); return; }
	if (Blink)
	{
		Blink->SetVisibility(!Burst.bDone && Age >= BlinkPeriod && FMath::Fmod(Age, BlinkPeriod) < BlinkOn);
		Blink->SetWorldLocation(Root->GetComponentLocation() + (Rest.State == FMW19GrenadeRest::Flying ? FVector::UpVector : RestNormal) * 7.f);
	}
	if (Burst.bDone) return;

	if (Rest.State == FMW19GrenadeRest::Flying)
	{
		Accum += FMath::Min(DeltaSeconds, 0.1f);
		while (Accum >= GrenadeStep && Rest.State == FMW19GrenadeRest::Flying)
		{
			Accum -= GrenadeStep;
			Step(GrenadeStep);
		}
		if (Pos.Z < -50000.f || SimTime > 15.f) { if (HasAuthority()) Destroy(); return; }
	}
	else
	{
		SimTime += DeltaSeconds;
		RestAge += DeltaSeconds;
		if (bRestOnActor && !IsValid(Rest.Actor))
		{
			// Aquello a lo que estaba pegada ya no existe (un cuerpo que se fue): cae.
			bRestOnActor = false;
			Rest = FMW19GrenadeRest();
			Vel = FVector::ZeroVector;
		}
		else FollowRest();
	}
	if (Rest.State == FMW19GrenadeRest::Resting) Rot = FQuat::Slerp(Rot, RestRot, 1.f - FMath::Exp(-DeltaSeconds * 18.f));
	PlaceMesh(DeltaSeconds);
	if (!IsServer()) return;

	if (Item->Kind == EMW19EquipmentKind::ThrowingKnife)
	{
		if (Rest.State != FMW19GrenadeRest::Flying) TryPickUp();
		return;
	}
	// El humo espera a tocar algo: abrirse en el aire dejaba la nube flotando.
	const bool bWaitFloor = Item->Kind == EMW19EquipmentKind::Smoke && Rest.State == FMW19GrenadeRest::Flying && Bounces == 0 && SimTime < FuseLeft + 2.5f;
	if (SimTime >= FuseLeft && !bWaitFloor) Explode();
}

bool AMW19Grenade::Sweep(const FVector& A, const FVector& B, FHitResult& Hit) const
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19Grenade), true, this);
	Q.bReturnPhysicalMaterial = true;
	Q.bReturnFaceIndex = true;
	if (SimTime < IgnoreThrowerTime && GetInstigator()) Q.AddIgnoredActor(GetInstigator());
	const bool bThrough = PassesPeople();
	for (int32 i = 0; i < 6; ++i)
	{
		if (!GetWorld()->SweepSingleByChannel(Hit, A, B, FQuat::Identity, ECC_GameTraceChannel1, FCollisionShape::MakeSphere(FMath::Max(Item->Radius, 1.f)), Q)) return false;
		AActor* H = Hit.GetActor();
		// Los muertos no la frenan; a los vivos, según quién decide el golpe.
		if (!IsPerson(H) || (IsAlive(H) && !bThrough)) return true;
		Q.AddIgnoredActor(H);
	}
	return false;
}

void AMW19Grenade::Step(float Dt)
{
	SimTime += Dt;
	Vel.Z -= Item->Gravity * Dt;
	if (!Spin.IsNearlyZero()) Rot = (FQuat(Spin.GetSafeNormal(), float(Spin.Size()) * Dt) * Rot).GetNormalized();
	float Left = Dt;
	for (int32 i = 0; i < 3 && Left > 1e-5f; ++i)
	{
		const FVector From = Pos;
		FHitResult Hit;
		if (!Sweep(Pos, Pos + Vel * Left, Hit))
		{
			Pos += Vel * Left;
			if (CVarGrenadeDebug.GetValueOnGameThread() > 1) DrawDebugLine(GetWorld(), From, Pos, bPredicted ? FColor::Cyan : IsServer() ? FColor::Green : FColor::Yellow, false, 6.f, 0, 0.8f);
			return;
		}
		const FVector N = Hit.Normal.IsNearlyZero() ? FVector::UpVector : FVector(Hit.Normal);
		if (Hit.bStartPenetrating)
		{
			Pos += N * (Hit.PenetrationDepth + 0.3f);
			Vel -= N * FMath::Min(FVector::DotProduct(Vel, N), 0.);
			continue;
		}
		Pos = Hit.Location + N * 0.05f;
		Left *= 1.f - Hit.Time;

		const float Speed = float(Vel.Size()), Into = -float(FVector::DotProduct(Vel, N));
		const bool bPerson = IsPerson(Hit.GetActor()), bKnife = Item->Kind == EMW19EquipmentKind::ThrowingKnife;
		const bool bSoft = bPerson || IsSoftSurface(MW19Effects::GetSurface(Hit));
		RestNormal = Hit.ImpactNormal;
		if (bPerson && (bKnife || Item->bSticks))
		{
			// El cuchillo tirado contra el piso y ya frenado no lastima: solo si viene con fuerza.
			if (!bKnife || Speed > 900.f) { HitPerson(Hit); return; }
		}
		else if (Item->bSticks)
		{
			Touch(Hit, Speed, false);
			AActor* On = Hit.GetComponent() && Hit.GetComponent()->Mobility == EComponentMobility::Movable ? Hit.GetActor() : nullptr;
			Settle(FMW19GrenadeRest::Stuck, On, Hit.BoneName);
			return;
		}
		else if (bKnife && Speed > 900.f && Into / FMath::Max(Speed, 1.f) > (bSoft ? 0.35f : 0.7f))
		{
			// Clavado: la punta entra unos centímetros en la dirección en que venía.
			const FVector Dir = Vel.GetSafeNormal();
			Rot = FRotationMatrix::MakeFromXZ(Dir, FVector::UpVector).ToQuat();
			Pos = Hit.ImpactPoint - Dir * (Item->ProjectileMesh ? float(Item->ProjectileMesh->GetImportedBounds().BoxExtent.X) - (bSoft ? 5.f : 3.f) : 8.f);
			Touch(Hit, Speed, true);
			AActor* On = Hit.GetComponent() && Hit.GetComponent()->Mobility == EComponentMobility::Movable ? Hit.GetActor() : nullptr;
			Settle(FMW19GrenadeRest::Stuck, On, Hit.BoneName);
			return;
		}
		else if (bPerson && IsServer() && !bHitSent && Item->ImpactDamage > 0.f && Speed > 700.f)
		{
			// Un cascotazo: lastima poco, una sola vez.
			bHitSent = true;
			const float Applied = Hit.GetActor()->TakeDamage(Item->ImpactDamage, FPointDamageEvent(Item->ImpactDamage, Hit, Vel.GetSafeNormal(), UMW19DamageMelee::StaticClass()), ThrowerController.Get(), this);
			if (AMW19Character* T = GetThrower()) T->NotifyHitConfirmed(T->ComputeHitMarker(Hit.GetActor(), NAME_None, Applied), Hit.ImpactPoint);
		}

		const FVector Tan = Vel + N * Into;
		if (Into > BounceMinSpeed)
		{
			Touch(Hit, Into, false);
			++Bounces;
			const float Keep = Item->Slide * (bPerson ? 0.35f : bSoft ? 0.7f : 1.f), Up = Item->Bounce * (bPerson ? 0.4f : bSoft ? 0.5f : 1.f);
			Vel = Tan * Keep + N * (Into * Up);
			// Al tocar agarra giro de rodar, más lo que traía.
			Spin = FVector::CrossProduct(N, Tan) / FMath::Max(Item->Radius, 1.f) * 0.55f + Spin * 0.25f;
		}
		else
		{
			// Apoyada: el roce la frena y rueda.
			const float S = float(Tan.Size()), Drop = RollFriction * (bSoft ? 2.f : 1.f) * Item->Gravity * float(FMath::Max(N.Z, 0.)) * Dt;
			Vel = S > KINDA_SMALL_NUMBER ? Tan * (FMath::Max(S - Drop, 0.f) / S) : FVector::ZeroVector;
			Spin = FVector::CrossProduct(N, Vel) / FMath::Max(Item->Radius, 1.f);
			if (N.Z > 0.6f && Vel.Size() < RestSpeed)
			{
				Touch(Hit, 0.f, true);
				Settle(FMW19GrenadeRest::Resting, nullptr, NAME_None);
				return;
			}
		}
	}
}

void AMW19Grenade::Touch(const FHitResult& Hit, float Speed, bool bRest)
{
	if (CVarGrenadeDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[GRENADE] %s%s t=%.2f %s en %s a %.0f cm/s (%s)"), *Item->GetName(), bPredicted ? TEXT("*") : TEXT(""), SimTime, bRest ? TEXT("queda") : TEXT("pica"),
			*GetNameSafe(Hit.GetActor()), Speed, *Pos.ToCompactString());
	}
	if (GetNetMode() == NM_DedicatedServer || SimTime - LastBounceTime < 0.07f) return;
	LastBounceTime = SimTime;
	if (UMW19AudioComponent* A = UMW19AudioComponent::Local(GetWorld())) A->PlayGrenadeTouch(Item->Kind, Hit.ImpactPoint, A->DetectSurfaceFromHit(Hit), Speed, bRest);
}

// ---------------- Contra una persona ----------------
void AMW19Grenade::HitPerson(const FHitResult& Hit)
{
	AActor* Victim = Hit.GetActor();
	if (bHitSent || !Victim) return;
	bHitSent = true;
	const FVector Point = Hit.ImpactPoint;
	if (IsServer() || !Victim->GetIsReplicated()) { Auth_ThrowerHit(Victim, Point, Hit.BoneName); return; }
	// En un cliente: se ve pegada ya, y el servidor decide el daño.
	Pos = Point;
	Settle(FMW19GrenadeRest::Stuck, Victim, Hit.BoneName);
	if (UMW19AudioComponent* A = UMW19AudioComponent::Local(GetWorld())) A->PlayGrenadeTouch(Item->Kind, Point, EMW19AudioSurface::Flesh, float(ThrowVelocity.Size()), true);
	if (AMW19Character* T = GetThrower()) T->Server_EquipmentHit(Victim, Point, Hit.BoneName, Seq);
}

void AMW19Grenade::Auth_ThrowerHit(AActor* Victim, const FVector& Point, FName Bone)
{
	if (!Item || Burst.bDone || !IsAlive(Victim) || (!IsServer() && Victim->GetIsReplicated())) return;
	if (Rest.State == FMW19GrenadeRest::Stuck && Rest.Actor == Victim) return;
	if (!IsLocalThrower())
	{
		// Que el punto esté cerca del cuerpo en el servidor y del camino que hizo la granada.
		const float ToBody = AMW19Character::MeleeDistance(Victim, Point);
		const FVector Dir = ThrowVelocity.GetSafeNormal();
		const float Off = float(FMath::PointDistToLine(FVector(Point.X, Point.Y, ThrowStart.Z), FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal(), ThrowStart));
		if (ToBody > HitTolerance || (Off > HitTolerance && Bounces == 0))
		{
			UE_LOG(LogKeeper, Display, TEXT("[GRENADE] %s: impacto rechazado (%.0f cm del cuerpo, %.0f cm del camino)"), *GetNameSafe(GetInstigator()), ToBody, Off);
			return;
		}
	}
	bHitSent = true;
	const FVector Dir = Vel.IsNearlyZero() ? ThrowVelocity.GetSafeNormal() : Vel.GetSafeNormal();
	const bool bKnife = Item->Kind == EMW19EquipmentKind::ThrowingKnife;
	if (bKnife) Rot = FRotationMatrix::MakeFromXZ(Dir, FVector::UpVector).ToQuat();
	Pos = bKnife ? Point - Dir * (HalfThickness + 5.f) : Point;
	Settle(FMW19GrenadeRest::Stuck, Victim, Bone);
	if (UMW19AudioComponent* A = UMW19AudioComponent::Local(GetWorld())) A->PlayGrenadeTouch(Item->Kind, Point, EMW19AudioSurface::Flesh, float(ThrowVelocity.Size()), true);
	AMW19Character* T = GetThrower();
	EMW19HitMarker Marker = EMW19HitMarker::Normal;
	if (bKnife)
	{
		FHitResult Hit(Victim, nullptr, Point, -Dir);
		Hit.BoneName = Bone;
		Hit.TraceStart = ThrowStart;
		Hit.TraceEnd = Point;
		const float Applied = Victim->TakeDamage(Item->ImpactDamage, FPointDamageEvent(Item->ImpactDamage, Hit, Dir, UMW19DamageMelee::StaticClass()), ThrowerController.Get(), this);
		Marker = T ? T->ComputeHitMarker(Victim, NAME_None, Applied) : EMW19HitMarker::None;
	}
	if (T && AMW19GameState::AreEnemies(T, Victim)) T->NotifyHitConfirmed(Marker, Point);
	UE_LOG(LogKeeper, Display, TEXT("[GRENADE] %s: %s a %s en %s"), *GetNameSafe(GetInstigator()), *Item->GetName(), *GetNameSafe(Victim), *Bone.ToString());
}

// ---------------- Quieta ----------------
FTransform AMW19Grenade::RestBase() const
{
	const AActor* A = Rest.Actor;
	if (!IsValid(A)) return FTransform::Identity;
	const USkeletalMeshComponent* Body = Rest.Bone.IsNone() ? nullptr : BodyOf(A);
	FTransform T = Body && Body->DoesSocketExist(Rest.Bone) ? Body->GetSocketTransform(Rest.Bone) : A->GetActorTransform();
	T.SetScale3D(FVector::OneVector);
	return T;
}

void AMW19Grenade::Settle(uint8 State, AActor* To, FName Bone)
{
	Rest.State = State;
	Rest.Actor = To;
	Rest.Bone = To ? Bone : NAME_None;
	bRestOnActor = To != nullptr;
	RestAge = 0.f;
	RestRot = Rot;
	if (State == FMW19GrenadeRest::Resting && !LongAxis.IsNearlyZero())
	{
		// Acostada: el eje largo queda paralelo al piso.
		const FVector L = Rot.RotateVector(LongAxis), Flat = (L - RestNormal * FVector::DotProduct(L, RestNormal)).GetSafeNormal();
		if (!Flat.IsNearlyZero()) RestRot = (FQuat::FindBetweenNormals(L, Flat) * Rot).GetNormalized();
	}
	const FTransform Base = RestBase();
	Rest.Location = Base.InverseTransformPosition(Pos);
	Rest.Rotation = (Base.GetRotation().Inverse() * RestRot).Rotator();
	Vel = Spin = FVector::ZeroVector;
	if (LoopSound && Item->Kind == EMW19EquipmentKind::ThrowingKnife) { LoopSound->FadeOut(0.05f, 0.f); LoopSound = nullptr; }
	if (IsServer()) ForceNetUpdate();
}

void AMW19Grenade::FollowRest()
{
	if (Rest.State == FMW19GrenadeRest::Flying) return;
	if (Rest.State == FMW19GrenadeRest::Resting) { Pos = Rest.Location; RestRot = Rest.Rotation.Quaternion(); return; }
	const FTransform B = RestBase();
	Pos = B.TransformPosition(Rest.Location);
	Rot = RestRot = (B.GetRotation() * Rest.Rotation.Quaternion()).GetNormalized();
}

void AMW19Grenade::OnRep_Rest()
{
	if (!HasActorBegunPlay() || !bInit) return; // recién llega: lo acomoda PostNetInit
	const FVector Was = GetActorLocation();
	bRestOnActor = Rest.Actor != nullptr;
	RestAge = 0.f;
	Vel = Spin = FVector::ZeroVector;
	FollowRest();
	// Un desfase chico se cierra solo, sin salto.
	VisualOffset = (Was - Pos).GetClampedToMaxSize(300.f);
	OffsetAge = 0.f;
	OffsetTime = 0.15f;
	if (CVarGrenadeDebug.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[GRENADE] %s: el servidor la deja a %.1f cm de donde estaba acá"), *GetNameSafe(Item), FVector::Dist(Was, Pos));
	if (LoopSound && Item && Item->Kind == EMW19EquipmentKind::ThrowingKnife) { LoopSound->FadeOut(0.05f, 0.f); LoopSound = nullptr; }
	if (IsPerson(Rest.Actor) && !bHitSent)
	{
		if (UMW19AudioComponent* A = UMW19AudioComponent::Local(GetWorld())) A->PlayGrenadeTouch(GetKind(), Pos, EMW19AudioSurface::Flesh, 2000.f, true);
	}
}

void AMW19Grenade::PlaceMesh(float DeltaSeconds)
{
	const float K = FMath::Square(FMath::Max(1.f - OffsetAge / FMath::Max(OffsetTime, 0.01f), 0.f));
	const bool bLying = Rest.State == FMW19GrenadeRest::Resting;
	FloorDrop = FMath::FInterpTo(FloorDrop, bLying && Item ? FMath::Max(Item->Radius - HalfThickness, 0.f) : 0.f, DeltaSeconds, 14.f);
	SetActorLocationAndRotation(Pos + VisualOffset * K - (bLying ? RestNormal * FloorDrop : FVector::ZeroVector), Rot, false, nullptr, ETeleportType::TeleportPhysics);
}

void AMW19Grenade::TryPickUp()
{
	if (RestAge > KnifeLife) { Destroy(); return; }
	if (RestAge < 0.35f) return;
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || AMW19Character::MeleeDistance(*It, Pos) > KnifePickupRadius - 20.f) continue;
		if (!It->Auth_GiveEquipment(Item)) continue; // ya lleva uno
		Destroy();
		return;
	}
}

// ---------------- Estallido ----------------
void AMW19Grenade::Explode()
{
	if (!IsServer() || Burst.bDone) return;
	// Contra qué: el piso cercano o la pared donde está pegada. En el aire no hay superficie (sin marca ni escombros).
	const FVector Wall = Rest.State == FMW19GrenadeRest::Stuck && !IsPerson(Rest.Actor) ? RestNormal : FVector::UpVector;
	FHitResult H;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19GrenadeBurst), true, this);
	Q.bReturnFaceIndex = true;
	const bool bGround = GetWorld()->LineTraceSingleByObjectType(H, Pos + Wall * 6.f, Pos - Wall * 45.f, OnlyMap, Q) && !H.bStartPenetrating;
	FMW19GrenadeBurst B;
	B.bDone = true;
	B.Location = Pos;
	B.Normal = bGround ? FVector(H.ImpactNormal) : FVector::UpVector;
	B.Surface = bGround ? (uint8)MW19Effects::GetSurface(H) : 255;
	B.ServerTime = ServerNow();
	Burst = B;
	if (CVarGrenadeDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[GRENADE] %s estalla a los %.2f s, a %.1f m de donde salió, %d piques, superficie %d"), *Item->GetName(), SimTime,
			FVector::Dist(Pos, ThrowStart) / 100.f, Bounces, Burst.Surface);
	}
	DealDamage();
	if (AMW19GameMode* G = AMW19GameMode::Get(this)) G->NotifyNoise(Pos, nullptr, Item->Kind == EMW19EquipmentKind::Smoke ? 1500.f : 7000.f);
	ShowBurst();
	SetLifeSpan(Item->Kind == EMW19EquipmentKind::Smoke ? AMW19BurstFX::SmokeLife + 0.5f : 2.f);
	ForceNetUpdate();
}

void AMW19Grenade::DealDamage()
{
	const FVector Origin = FVector(Burst.Location) + FVector(Burst.Normal) * 10.f;
	AMW19Character* T = GetThrower();
	AController* Killer = ThrowerController.Get();
	// El que la tiró puede haber muerto y reaparecido: el aviso le llega a su personaje de ahora.
	if (AMW19Character* Now = Killer ? Cast<AMW19Character>(Killer->GetPawn()) : nullptr) T = Now;
	auto Visible = [&](const FVector& P)
	{
		FHitResult H;
		return !GetWorld()->LineTraceSingleByObjectType(H, Origin, P, OnlyMap, FCollisionQueryParams(SCENE_QUERY_STAT(MW19BlastLOS), true, this));
	};
	TArray<AActor*> Targets;
	for (FMW19Characters It(GetWorld()); It; ++It) if (!It->IsDead()) Targets.Add(*It);
	for (TActorIterator<AMW19TargetDummy> It(GetWorld()); It; ++It) if (!It->IsDown()) Targets.Add(*It);
	for (AActor* A : Targets)
	{
		const AMW19Character* C = Cast<AMW19Character>(A);
		if (Item->StunRadius > 0.f)
		{
			// Cegadora y aturdidora: cada máquina se ciega sola (ShowBurst); acá, el aviso para el que la tiró. A los compañeros no les hace nada.
			if (T && C && A != T && !AMW19GameState::AreEnemies(T, C)) continue;
			const float Seconds = C ? AMW19Character::StunSecondsFor(Item->Kind, Origin, C, A == T) : FVector::Dist(A->GetActorLocation(), Origin) < Item->StunRadius && Visible(A->GetActorLocation() + FVector(0, 0, 60)) ? 1.f : 0.f;
			if (Seconds > 0.f && T && A != T) T->NotifyHitConfirmed(EMW19HitMarker::Normal, A->GetActorLocation());
			if (Seconds > 0.f && CVarGrenadeDebug.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[GRENADE]   %s: %.2f s"), *GetNameSafe(A), Seconds);
			continue;
		}
		if (Item->DamageRadius <= 0.f) continue;
		FVector Near;
		const float D = AMW19Character::MeleeDistance(A, Origin, &Near);
		if (D > Item->DamageRadius) continue;
		// Alcanza con que se vea una parte: lo más cercano, la cabeza, el pecho o los pies.
		const FVector At = A->GetActorLocation();
		const float Half = C ? C->GetSimpleCollisionHalfHeight() : 90.f;
		const FVector Mid = C ? At : At + FVector(0, 0, 90.f);
		if (!Visible(Near) && !Visible(Mid + FVector(0, 0, Half - 12.f)) && !Visible(Mid + FVector(0, 0, 30.f)) && !Visible(Mid - FVector(0, 0, Half - 12.f))) continue;
		const float Damage = FMath::Lerp(Item->InnerDamage, Item->OuterDamage, D / Item->DamageRadius);
		FRadialDamageEvent E;
		E.DamageTypeClass = UMW19DamageExplosive::StaticClass();
		E.Origin = Origin;
		E.Params = FRadialDamageParams(Damage, Damage, Item->DamageRadius, Item->DamageRadius, 1.f); // la caída ya está calculada
		FHitResult H(A, nullptr, Near, (Origin - Near).GetSafeNormal());
		E.ComponentHits.Add(H);
		const float Applied = A->TakeDamage(Damage, E, Killer, this);
		UE_LOG(LogKeeper, Display, TEXT("[GRENADE] %s de %s -> %s: %.0f de daño a %.1f m"), *Item->GetName(), *GetNameSafe(GetInstigator()), *GetNameSafe(A), Applied, D / 100.f);
		if (T && A != T) T->NotifyHitConfirmed(T->ComputeHitMarker(A, NAME_None, Applied), Near);
	}
}

void AMW19Grenade::OnRep_Burst()
{
	if (HasActorBegunPlay() && bInit && Burst.bDone) ShowBurst();
}

void AMW19Grenade::ShowBurst()
{
	if (bBurstShown || !Item) return;
	bBurstShown = true;
	const bool bSmoke = Item->Kind == EMW19EquipmentKind::Smoke;
	Pos = Burst.Location;
	if (LoopSound) { LoopSound->FadeOut(0.03f, 0.f); LoopSound = nullptr; }
	Mesh->SetVisibility(bSmoke); // la lata de humo queda en el piso
	const float Late = IsServer() ? 0.f : FMath::Max(ServerNow() - Burst.ServerTime, 0.f);
	UWorld* W = GetWorld();
	if (Late > (bSmoke ? AMW19BurstFX::SmokeLife - 1.f : 1.5f)) return; // entró después: ya pasó
	const bool bAir = Burst.Surface == 255;
	const EMW19Surface Surf = bAir ? EMW19Surface::Concrete : (EMW19Surface)Burst.Surface;
	const FVector N = Burst.Normal, At = Burst.Location;
	if (GetNetMode() != NM_DedicatedServer)
	{
		AMW19BurstFX::Spawn(W, At, BurstOf(Item->Kind), N, Surf, bSmoke && Late > 0.4f ? Late : 0.f);
		if (UMW19AudioComponent* A = UMW19AudioComponent::Local(W)) A->PlayExplosion(Item->Kind, At, bAir ? EMW19Surface::Cloth : Surf, bSmoke ? Late : 0.f);
		if (Item->InnerDamage > 0.f && !bAir) MW19Effects::SpawnScorch(W, At, N, Surf);
		if (Item->InnerDamage > 0.f) PushBodies(At);
	}
	// Temblor, ceguera y aturdimiento: cada uno en su máquina (y los bots en el servidor).
	if (Late < 1.f)
	{
		AMW19Character* T = GetThrower();
		for (FMW19Characters It(W); It; ++It)
		{
			if (!It->IsLocallyControlled() || It->IsDead()) continue;
			if (Item->StunRadius > 0.f && T && *It != T && !AMW19GameState::AreEnemies(T, *It)) continue;
			It->OnBurstNearby(Item->Kind, At + N * 10.f, *It == T);
		}
	}
}

void AMW19Grenade::PushBodies(const FVector& Where) const
{
	// Los cuerpos y las armas sueltas saltan. El origen va un poco por debajo: así salen para arriba y no solo patinando.
	const FVector From = Where - FVector(0, 0, 40.f);
	const float Reach = 600.f;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!IsPerson(*It)) continue;
		USkeletalMeshComponent* M = BodyOf(*It);
		if (M && M->IsSimulatingPhysics() && FVector::Dist(M->GetBoneLocation(TEXT("j_mainroot")), Where) < Reach) M->AddRadialImpulse(From, Reach, 520.f, ERadialImpulseFalloff::RIF_Linear, true);
	}
	if (!IsServer()) return; // las armas del piso las mueve el servidor
	TArray<FOverlapResult> Near;
	GetWorld()->OverlapMultiByObjectType(Near, Where, FQuat::Identity, FCollisionObjectQueryParams(ECC_PhysicsBody), FCollisionShape::MakeSphere(Reach * 0.7f), FCollisionQueryParams(SCENE_QUERY_STAT(MW19BlastPush), false, this));
	for (const FOverlapResult& O : Near)
	{
		UPrimitiveComponent* P = O.GetComponent();
		if (P && P->IsSimulatingPhysics() && !P->IsA<USkeletalMeshComponent>()) P->AddRadialImpulse(From, Reach * 0.7f, 450.f, ERadialImpulseFalloff::RIF_Linear, true);
	}
}

float AMW19Grenade::SmokeBetween(const UWorld* World, const FVector& A, const FVector& B)
{
	float Clear = 1.f;
	for (TActorIterator<AMW19Grenade> It(World); It; ++It)
	{
		if (!It->Burst.bDone || It->GetKind() != EMW19EquipmentKind::Smoke) continue;
		const float T = It->ServerNow() - It->Burst.ServerTime;
		if (T < 0.f || T > AMW19BurstFX::SmokeLife) continue;
		// La misma nube que dibuja MW19BurstFX.
		const float Fade = 1.f - FMath::SmoothStep(AMW19BurstFX::SmokeFadeStart, AMW19BurstFX::SmokeLife, T);
		FMW19BatchFog F;
		F.Radius = AMW19BurstFX::SmokeRadius * 0.8f * (1.f - FMath::Exp(-T * 13.f));
		F.Density = 0.0085f * (0.25f + 0.75f * Fade);
		F.Flatten = 1.55f;
		F.Alpha = Fade;
		const FVector C = FVector(It->Burst.Location) + FVector(0, 0, 90.f);
		Clear *= F.Transmittance(FVector3f(A - C), FVector3f(B - C));
	}
	return 1.f - Clear;
}
