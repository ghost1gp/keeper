// MW19CharacterHealth.cpp
// Vida de AMW19Character: daño, regeneración, caída, puertas de la muerte, muerte, cámaras de muerte y reaparición.
// Números de MW19 (scripts mp de 1.64.5: healthoverlay.gsc, globallogic.gsc) y del video 2026-12-26 21-04-33. Ver Docs/LIFE.md.
#include "MW19Character.h"
#include "MW19LoadingScreen.h"
#include "MW19FaceMeshComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "keeper.h"
#include "MW19Combat.h"
#include "MW19AudioComponent.h"
#include "MW19Bot.h"
#include "MW19BodyAnimInstance.h"
#include "MW19CameraComponent.h"
#include "MW19Grenade.h"
#include "MW19Look.h"
#include "MW19Match.h"
#include "MW19MovementComponent.h"
#include "MW19Ragdoll.h"
#include "MW19WeaponActor.h"
#include "WeaponReceiverDataAsset.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

static TAutoConsoleVariable<float> CVarRegenDelay(TEXT("cg_healthRegenDelay"), 5.f, TEXT("Vida: segundos sin recibir daño hasta que empieza a volver (MW19: 5). 0 o menos = no vuelve."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRegenRate(TEXT("cg_healthRegenRate"), 40.f, TEXT("Vida: puntos por segundo que vuelven (MW19: 1/50 del total cada 0,05 s = 40)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFallMin(TEXT("cg_fallDamageMin"), 508.f, TEXT("Caída: altura en cm desde la que lastima (MW19: 200 unidades = 508 cm). 0 = sin daño por caída."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFallMax(TEXT("cg_fallDamageMax"), 952.5f, TEXT("Caída: altura en cm que mata (MW19: 375 unidades = 952,5 cm)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarDeathCam(TEXT("cg_deathCam"), 1, TEXT("Muerte: 1 = como MW19 (primera persona en el piso mirando al que mató, después de atrás); 0 = siempre de atrás."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDeathViewTime(TEXT("cg_deathViewTime"), 2.4f, TEXT("Muerte: segundos de la vista en primera persona (MW19: 2,4 hasta la cámara de muerte)."), ECVF_Default);

namespace
{
	/** Fracción de vida con la que se entra y se sale de las puertas de la muerte (scr_br_deathsdoor_enter_pct / exit_pct). */
	constexpr float DeathsDoorEnter = 0.55f, DeathsDoorExit = 0.8f;
	/** La vista de muerte cae hasta acá sobre el piso (cm), en este tiempo (s). Medido en el video. */
	constexpr float DeathEyeHeight = 37.f, DeathFallTime = 0.2f;
	/** Lo que dura la vista fija de atrás al morir con la propia granada (s). Medido en el video 2026-12-26 22-41-39. */
	constexpr float DeathFarTime = 1.76f;
	/** Desde cuándo se puede pedir la reaparición (s después de morir). */
	constexpr float RespawnSkipTime = 1.f;
}

EMW19DamageKind UMW19DamageType::KindOf(const FDamageEvent& E)
{
	if (E.DamageTypeClass && E.DamageTypeClass->IsChildOf(StaticClass())) return GetDefault<UMW19DamageType>(E.DamageTypeClass)->Kind;
	return E.IsOfType(FRadialDamageEvent::ClassID) ? EMW19DamageKind::Explosive : E.IsOfType(FPointDamageEvent::ClassID) ? EMW19DamageKind::Bullet : EMW19DamageKind::World;
}

// ---------------- Daño ----------------
bool AMW19Character::IsMatchFrozen() const
{
	const AMW19GameState* G = AMW19GameState::Get(this);
	return (G && G->IsFrozen()) || (IsLocalHuman() && MW19Loading::IsHolding(GetWorld()));
}

bool AMW19Character::IsMatchOver() const
{
	const AMW19GameState* G = AMW19GameState::Get(this);
	return G && G->IsMatch() && G->Phase >= EMW19Phase::Ended;
}

bool AMW19Character::ShouldTakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) const
{
	if (!Super::ShouldTakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser)) return false;
	const AMW19GameState* G = AMW19GameState::Get(this);
	if (!G || !G->IsMatch()) return true;
	if (G->Phase != EMW19Phase::Playing) return false;
	return !EventInstigator || EventInstigator == GetController() || AMW19GameState::AreEnemies(EventInstigator->PlayerState, GetPlayerState());
}

float AMW19Character::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_TakeDamage);
	if (bDead) return 0.f;
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Applied <= 0.f || !HasAuthority()) return Applied; // la vida la lleva el servidor

	const EMW19DamageKind Kind = UMW19DamageType::KindOf(DamageEvent);
	APawn* Attacker = EventInstigator ? EventInstigator->GetPawn() : Cast<APawn>(DamageCauser);
	FName Bone;
	FVector Dir = -GetActorForwardVector(), Where = GetActorLocation();
	// De dónde vino, para el arco del HUD: el que disparó; en una explosión, el lugar de la explosión.
	FVector From = Attacker ? Attacker->GetPawnViewLocation() : DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation();
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
		Bone = P.HitInfo.BoneName;
		Dir = P.ShotDirection;
		Where = P.HitInfo.ImpactPoint;
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		From = static_cast<const FRadialDamageEvent&>(DamageEvent).Origin;
		Dir = (GetActorLocation() + FVector(0.f, 0.f, 20.f) - From).GetSafeNormal();
	}
	const AMW19Character* Shooter = Cast<AMW19Character>(Attacker);
	const EWeaponHitZone Zone = Shooter && Kind == EMW19DamageKind::Bullet ? Shooter->ResolveHitZone(Bone) : ResolveHitZone(Bone);
	const bool bHead = !Bone.IsNone() && (Zone == EWeaponHitZone::Head || Zone == EWeaponHitZone::Neck);

	Health = FMath::Max(Health - Applied, 0.f);
	LastDamageTime = GetWorld()->GetTimeSeconds();
	FMW19Attacker* Entry = nullptr;
	if (Attacker && Attacker != this)
	{
		Entry = Attackers.FindByPredicate([Attacker](const FMW19Attacker& A) { return A.Pawn == Attacker || (A.Player.IsValid() && A.Player == Attacker->GetPlayerState()); });
		if (!Entry)
		{
			Entry = &Attackers.AddDefaulted_GetRef();
			Entry->FirstTime = LastDamageTime;
		}
		Entry->Pawn = Attacker;
		Entry->Player = Attacker->GetPlayerState();
		Entry->Damage += Applied;
		++Entry->Hits;
		Entry->Time = LastDamageTime;
		if (AMW19PlayerState* P = Cast<AMW19PlayerState>(Attacker->GetPlayerState()); P && Kind == EMW19DamageKind::Bullet) ++P->BulletHits;
	}
	UE_LOG(LogKeeper, Display, TEXT("[LIFE] %s: -%.1f -> vida %.1f/%.0f (%s)"), *GetName(), Applied, Health, MaxHealth, *StaticEnum<EMW19DamageKind>()->GetNameStringByValue((int64)Kind));

	// Un cascotazo o un cuchillo tirado se sienten como una bala: el sacudón de la vista es solo del culatazo.
	const EMW19DamageKind Felt = Kind == EMW19DamageKind::Melee && Cast<AMW19Grenade>(DamageCauser) ? EMW19DamageKind::Bullet : Kind;
	if (IsLocalHuman()) OnLocalDamage(Applied, From, Felt, bHead);
	else if (AMW19BotController* Bot = Cast<AMW19BotController>(GetController())) Bot->NotifyDamaged(Attacker, From, Applied);
	else if (Cast<APlayerController>(GetController())) Client_DamageFeedback(Applied, From, Felt, bHead);

	// Con 0,01 de margen (dos tiros de 50 tienen que matar, ver el dummy).
	if (Health <= 0.01f)
	{
		FMW19KillInfo K;
		// Con la propia granada uno es su ejecutor (tarjeta y vista de atrás, como MW19); una caída no tiene ninguno.
		K.Killer = Attacker == this && Kind != EMW19DamageKind::Explosive ? nullptr : Attacker;
		K.Kind = Kind;
		K.bHeadshot = bHead && Kind == EMW19DamageKind::Bullet;
		K.Weapon = Shooter ? Shooter->GetDamageItem(Kind, DamageCauser) : nullptr;
		K.From = From;
		K.KillerPlayer = EventInstigator ? EventInstigator->PlayerState.Get() : Attacker ? Attacker->GetPlayerState() : nullptr;
		K.Attackers = static_cast<uint8>(FMath::Min(Attackers.Num(), 255));
		if (Entry)
		{
			K.Hits = static_cast<uint8>(FMath::Min(Entry->Hits, 255));
			K.Damage = static_cast<uint16>(FMath::RoundToInt(FMath::Min(Entry->Damage, 9999.f)));
		}
		Die(Zone, Bone, Dir, Where, K);
	}
	return Applied;
}

UObject* AMW19Character::GetDamageItem(EMW19DamageKind Kind, const AActor* Causer) const
{
	if (const AMW19Grenade* G = Cast<AMW19Grenade>(Causer)) return G->GetItem();
	return Kind == EMW19DamageKind::Bullet || Kind == EMW19DamageKind::Melee ? const_cast<UWeaponReceiverDataAsset*>(GetActiveWeaponData()) : nullptr;
}

void AMW19Character::Client_DamageFeedback_Implementation(float Damage, FVector_NetQuantize From, EMW19DamageKind Kind, bool bHead)
{
	OnLocalDamage(Damage, From, Kind, bHead);
}

void AMW19Character::OnLocalDamage(float Damage, const FVector& From, EMW19DamageKind Kind, bool bHead)
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	LastPainTime = Now;
	LastPainAmount = Damage;
	if (Kind == EMW19DamageKind::Bullet) ApplyFlinch(Damage);
	else if (Kind == EMW19DamageKind::Melee) ApplyMeleeStagger(From);
	else if (Kind == EMW19DamageKind::Explosive && Damage > 10.f) ShockView = { Now, 0.9f, FMath::Clamp(0.5f + Damage / 150.f, 0.f, 1.f) }; // los oídos tapados un momento
	// Arco de dirección: los que vienen del mismo lado (25°) son uno solo que se renueva.
	if (Kind != EMW19DamageKind::Fall && !From.Equals(GetActorLocation(), 5.f))
	{
		const FVector Eye = GetPawnViewLocation(), To = (From - Eye).GetSafeNormal2D();
		DamageMarks.RemoveAll([&](const FMW19DamageMark& M) { return Now - M.Time > 6.f || FVector::DotProduct((M.Source - Eye).GetSafeNormal2D(), To) > 0.906f; });
		if (DamageMarks.Num() >= 8) DamageMarks.RemoveAt(0);
		DamageMarks.Add({ From, Now, Damage });
	}
	if (AudioComponent) AudioComponent->PlayDamageTaken(Kind, Damage, bHead, bDeathsDoor);
	if (Kind != EMW19DamageKind::Fall) Rumble(FMath::GetMappedRangeValueClamped(FVector2f(10.f, 60.f), FVector2f(0.4f, 0.9f), Damage), 0.3f, 0.16f);
}

void AMW19Character::ApplyFallDamage(float FallSpeed)
{
	const float Min = CVarFallMin.GetValueOnGameThread(), Max = FMath::Max(CVarFallMax.GetValueOnGameThread(), Min + 1.f);
	if (!HasAuthority() || bDead || Min <= 0.f || !GetCharacterMovement()) return;
	// La altura sale de la velocidad con que toca el piso: vale igual para una caída, un salto o un salto desde el slide.
	const float Height = FMath::Square(FallSpeed) / (2.f * FMath::Max(FMath::Abs(GetCharacterMovement()->GetGravityZ()), 1.f));
	const float Damage = (Height - Min) / (Max - Min) * MaxHealth;
	if (Damage < 1.f) return;
	UE_LOG(LogKeeper, Display, TEXT("[LIFE] %s cae de %.0f cm (%.0f cm/s): %.0f de daño"), *GetName(), Height, FallSpeed, Damage);
	TakeDamage(Damage, FDamageEvent(UMW19DamageFall::StaticClass()), nullptr, this);
}

static TAutoConsoleVariable<float> CVarVoidFall(TEXT("cg_voidFallSec"), 4.f,
	TEXT("Segundos seguidos en el aire después de los que se da por caído al vacío (4 s son unos 130 m). 0 = nunca."), ECVF_Default);

// Se cayó del mapa: muere y reaparece como siempre. Sin esto seguía cayendo hasta el límite del motor, que borra al personaje sin
// pasar por la muerte y con él se iba el aviso de reaparición.
bool AMW19Character::TickVoidFall(float DeltaTime)
{
	const UCharacterMovementComponent* M = GetCharacterMovement();
	const float Max = CVarVoidFall.GetValueOnGameThread();
	VoidFallTime = M && M->IsFalling() && GetVelocity().Z < -100.f ? VoidFallTime + DeltaTime : 0.f;
	if (bDead || Max <= 0.f || VoidFallTime < Max) return false;
	UE_LOG(LogKeeper, Display, TEXT("[LIFE] %s se cayó del mapa en %s"), *GetName(), *GetActorLocation().ToCompactString());
	VoidFallTime = 0.f;
	TakeDamage(MaxHealth * 10.f, FDamageEvent(UMW19DamageFall::StaticClass()), nullptr, this);
	return bDead;
}

void AMW19Character::FellOutOfWorld(const UDamageType& DmgType)
{
	// El motor lo destruiría en el acto. Vivo, muere bien; muerto, el cuerpo se esconde y espera a que le toque reaparecer.
	if (!HasAuthority()) return;
	if (!bDead) TakeDamage(MaxHealth * 10.f, FDamageEvent(UMW19DamageFall::StaticClass()), nullptr, this);
	if (bDead) GetMesh()->SetVisibility(false, true);
}

void AMW19Character::TickHealth(float DeltaTime)
{
	const float Now = GetWorld()->GetTimeSeconds(), Delay = CVarRegenDelay.GetValueOnGameThread();
	if (HasAuthority() && Health < MaxHealth && Delay > 0.f && Now - LastDamageTime >= Delay)
	{
		Health = FMath::Min(Health + CVarRegenRate.GetValueOnGameThread() * (MaxHealth / 100.f) * DeltaTime, MaxHealth);
		if (Health >= MaxHealth) Attackers.Reset(); // curado del todo: los que le habían pegado ya no suman asistencia
	}
	const float Frac = Health / FMath::Max(MaxHealth, 1.f);
	bDeathsDoor = bDeathsDoor ? Frac <= DeathsDoorExit : Frac < DeathsDoorEnter;
	if (IsLocalHuman()) UpdatePainView(DeltaTime, 1.f - Frac);
}

void AMW19Character::UpdatePainView(float DeltaTime, float Target)
{
	// Lo que se ve sigue a la vida: entra casi de golpe y se va con la regeneración, sin escalones.
	PainView = FMath::FInterpTo(PainView, Target, DeltaTime, Target > PainView ? 16.f : 6.f);
	const float Door = FMath::Clamp((PainView - (1.f - DeathsDoorExit)) / 0.55f, 0.f, 1.f);
	if (UMW19LookSubsystem* Look = GetWorld()->GetSubsystem<UMW19LookSubsystem>()) Look->SetPain(Door);
}

// ---------------- Muerte ----------------
void AMW19Character::Die(EWeaponHitZone Zone, FName HitBone, const FVector& ShotDir, const FVector& HitPoint, const FMW19KillInfo& Kill)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	FMW19DeathInfo I;
	I.Stance = TPAnimState.Stance;
	I.bInAir = GetCharacterMovement() && GetCharacterMovement()->IsFalling();
	I.Context = IsMantling() ? EMW19DeathContext::Mantle : TPAnimState.bSliding && !I.bInAir ? EMW19DeathContext::Slide : EMW19DeathContext::Normal;
	I.Zone = FMW19DeathInfo::ZoneFromHit((uint8)Zone, HitBone);
	I.ShotDir = ShotDir.GetSafeNormal();
	I.HitPoint = HitPoint;
	I.HitBone = HitBone;
	I.Velocity = GetVelocity();
	I.Variant = (uint8)FMath::RandRange(0, 255);
	I.Kill = Kill;
	if (Kill.Kind == EMW19DamageKind::Explosive) FMW19DeathInfo::ApplyBlast(I, Kill.From, GetActorLocation());
	Health = 0.f;
	if (AMW19GameMode* Match = AMW19GameMode::Get(this)) Match->NotifyDeath(this, Kill, Cast<AMW19PlayerState>(Kill.KillerPlayer.Get()));
	DropLiveEquipment();
	DropWeaponOnDeath(I.ShotDir, !Kill.KillerPlayer.Get() || Kill.KillerPlayer.Get() != GetPlayerState());
	SetReplicateMovement(false); // desde acá cada máquina mueve el cuerpo con la misma información (FMW19DeathMotion)
	Multicast_Die(I);
	GetWorldTimerManager().SetTimer(RespawnTimer, this, &AMW19Character::Respawn, FMath::Max(RespawnDelay, 0.5f), false);
}

void AMW19Character::Multicast_Die_Implementation(const FMW19DeathInfo& Info)
{
	HandleDeath(Info);
}

void AMW19Character::HandleDeath(const FMW19DeathInfo& Info)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_HandleDeath);
	if (bDead)
	{
		return;
	}
	bDead = true;
	if (Melee.bActive) EndMelee();
	AbortEquipment();
	ShowBodyEquipment(nullptr, false);
	ClearStun();
	MeleeStaggerLeft = FVector2D::ZeroVector;
	if (FirstPersonCamera) FirstPersonCamera->ActionCamLocal = FTransform::Identity;
	bDeathsDoor = false;
	bRagdolled = false;
	DeathInfo = Info;
	DeathTimer = 0.f;
	DeathTracker.Reset();
	float DeathGravityZ = GetWorld()->GetGravityZ();
	if (UCharacterMovementComponent* M = GetCharacterMovement())
	{
		DeathGravityZ = M->GetGravityZ();
		M->StopMovementImmediately();
		M->DisableMovement();
	}
	// Los demás pasan por encima; el cuerpo (ragdoll) sigue pegando con el mundo y con el canal Bullet. La cápsula no puede
	// bloquear cuerpos físicos: el ragdoll arranca dentro de ella y la depenetración lo lanzaba por el aire.
	// Sin colisión desde el primer cuadro (ni consultas ni física): ni bloquea a los vivos ni sostiene al cuerpo en el aire.
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Primera persona fuera; el dueño ve su cuerpo entero desde la cámara de muerte.
	const FVector Eye = FirstPersonCamera ? FirstPersonCamera->GetComponentLocation() : GetActorLocation();
	if (FirstPersonArmsMesh) FirstPersonArmsMesh->SetVisibility(false, true);
	if (CurrentWeapon) CurrentWeapon->SetActorHiddenInGame(true);
	if (FPBodyMesh) FPBodyMesh->SetVisibility(false);
	GetMesh()->SetOwnerNoSee(false);
	if (HeadMesh)
	{
		HeadMesh->SetOwnerNoSee(false);
		HeadMesh->SetMood(EMW19Mood::Dead);
	}
	UpdateOwnShadow();		// el cuerpo se ve: recupera sus materiales
	// El arma de la mano ya cayó al piso (DropWeaponOnDeath en el servidor, replicada como pickup): la de tercera persona se va.
	if (ThirdPersonWeapon)
	{
		ThirdPersonWeapon->Destroy();
		ThirdPersonWeapon = nullptr;
	}

	UMW19BodyAnimInstance* A = Cast<UMW19BodyAnimInstance>(GetMesh()->GetAnimInstance());
	const FString Clip = A ? A->PlayDeath(Info) : FString();
	DeathMotion.Begin(this, GetMesh(), Info, A ? A->GetDeathClipLength() : 0.f, A ? A->GetDeathClipVelocity() : FVector::ZeroVector, DeathGravityZ);
	DeathAnimTime = DeathMotion.AnimTime;

	if (IsLocalHuman()) StartDeathCamera(Eye);
	UE_LOG(LogKeeper, Display, TEXT("[DEATH] %s muere: zona %d hueso %s, clip %s, ragdoll a los %.2f s%s | mató %s"), *GetName(), (int32)Info.Zone, *Info.HitBone.ToString(),
		Clip.IsEmpty() ? TEXT("(ninguno)") : *Clip, DeathAnimTime, IsLocalHuman() ? TEXT(" (cámara de muerte)") : TEXT(""), *GetNameSafe(Info.Kill.Killer));
}

// ---------------- Cámaras de muerte ----------------
void AMW19Character::StartDeathCamera(const FVector& Eye)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	if (AudioComponent) AudioComponent->PlayOwnDeath();
	if (UMW19LookSubsystem* Look = GetWorld()->GetSubsystem<UMW19LookSubsystem>()) Look->SetPain(0.f);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	DeathCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, GetControlRotation(), SP);
	if (!DeathCamera) return;
	DeathCamera->GetCameraComponent()->bConstrainAspectRatio = false;
	DeathCamera->SetLifeSpan(RespawnDelay + 3.f);
	bDeathFar = DeathInfo.Kill.Killer == this && DeathInfo.Kill.Kind == EMW19DamageKind::Explosive;
	bDeathFirstPerson = CVarDeathCam.GetValueOnGameThread() != 0 && DeathInfo.Kill.Killer && (DeathInfo.Kill.Killer != this || bDeathFar);
	if (!bDeathFirstPerson)
	{
		DeathCamera->GetCameraComponent()->SetFieldOfView(80.f);
		PC->SetViewTargetWithBlend(DeathCamera, 0.4f, VTBlend_EaseInOut, 2.f);
		return;
	}
	// Como MW19: corte a los ojos del que murió ya mirando al que lo mató, y la vista cae al piso.
	DeathEye = Eye;
	FHitResult Floor;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19DeathEye), false, this);
	DeathFloorZ = GetWorld()->LineTraceSingleByChannel(Floor, Eye, Eye - FVector(0.f, 0.f, 2000.f), ECC_Visibility, Q) ? Floor.ImpactPoint.Z : Eye.Z - 160.f;
	const AActor* Killer = DeathInfo.Kill.Killer;
	DeathLookAt = (Killer && Killer != this ? Killer->GetActorLocation() : FVector(DeathInfo.Kill.From)) + FVector(0.f, 0.f, 20.f);
	DeathCamera->GetCameraComponent()->SetFieldOfView(FirstPersonCamera ? FirstPersonCamera->ToCurrentAspect(UMW19CameraComponent::GetCgFovEffective()) : 80.f);
	if (bDeathFar)
	{
		// Video 2026-12-26 22-41-39, 147,9 s: 7 m atrás de donde estaba, a la altura de las rodillas, mirando para el mismo lado y sin moverse.
		const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
		const FVector Mid(Eye.X, Eye.Y, FMath::Min(DeathFloorZ + 75.f, Eye.Z));
		FHitResult Wall;
		const FVector Want = Mid - Yaw.Vector() * (700.f + 250.f * FMath::Max(-float(FVector::DotProduct(FVector(DeathInfo.ShotDir), Yaw.Vector())), 0.f)); // si el cuerpo sale para acá, más atrás
		const FVector Loc = GetWorld()->SweepSingleByChannel(Wall, Mid, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f), Q) && !Wall.bStartPenetrating ? FVector(Wall.Location) : Want;
		if (FVector::Dist(Loc, Mid) > 250.f)
		{
			DeathCamera->SetActorLocationAndRotation(Loc, FRotator(4.f, Yaw.Yaw, 0.f));
			PC->SetViewTarget(DeathCamera);
			return;
		}
		bDeathFar = false; // sin lugar atrás: desde los ojos, como siempre
	}
	for (UPrimitiveComponent* C : TArray<UPrimitiveComponent*>{ GetMesh(), HeadMesh }) if (C) PC->HiddenPrimitiveComponents.AddUnique(C);
	PC->SetViewTarget(DeathCamera);
	TickDeathCamera(0.f);
}

void AMW19Character::TickDeathCamera(float DeltaTime)
{
	if (!DeathCamera) return;
	if (bDeathFirstPerson)
	{
		if (DeathTimer < (bDeathFar ? DeathFarTime : CVarDeathViewTime.GetValueOnGameThread()))
		{
			if (bDeathFar) return;
			const float A = FMath::Square(FMath::Clamp(DeathTimer / DeathFallTime, 0.f, 1.f));
			FVector Loc = DeathEye;
			Loc.Z = FMath::Lerp(DeathEye.Z, FMath::Min(DeathFloorZ + DeathEyeHeight, DeathEye.Z), A);
			DeathCamera->SetActorLocationAndRotation(Loc, (DeathLookAt - Loc).Rotation());
			return;
		}
		EndDeathFirstPerson();
	}
	// Atrás y arriba del cuerpo (según hacia dónde miraba), siguiendo la cadera, sin meterse en paredes.
	const FVector Hip = GetMesh()->GetBoneLocation(TEXT("j_mainroot"));
	FVector Pos;
	if (!FindDeathCameraSpot(Hip, Pos)) Pos = DeathCamera->GetActorLocation();		// sin lugar: se queda donde está, nunca adentro del cuerpo
	const float A = 1.f - FMath::Exp(-DeltaTime * 6.f);
	const FVector Loc = !bDeathCamPlaced ? Pos : FMath::Lerp(DeathCamera->GetActorLocation(), Pos, A);
	bDeathCamPlaced = true;
	DeathCamera->SetActorLocationAndRotation(Loc, (Hip - Loc).Rotation());
}

void AMW19Character::EndDeathFirstPerson()
{
	bDeathFirstPerson = false;
	if (DeathCamera) DeathCamera->GetCameraComponent()->SetFieldOfView(80.f);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->HiddenPrimitiveComponents.RemoveAll([this](const TWeakObjectPtr<UPrimitiveComponent>& C) { return !C.IsValid() || C->GetOwner() == this; });
	}
}

bool AMW19Character::FindDeathCameraSpot(const FVector& Hip, FVector& Out)
{
	const FVector Back = -GetActorForwardVector().GetSafeNormal2D();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19DeathCam), false, this);
	auto Reach = [&](float Yaw, FVector& Loc)
	{
		const FVector Want = Hip + Back.RotateAngleAxis(Yaw, FVector::UpVector) * 230.f + FVector(0.f, 0.f, 160.f);
		// El cuerpo puede haber quedado contra un mueble o encima: si el punto de salida cae adentro de algo, se prueba más arriba.
		for (const float Z : { 40.f, 85.f, 130.f })
		{
			FHitResult H;
			const bool bHit = GetWorld()->SweepSingleByChannel(H, Hip + FVector(0.f, 0.f, Z), Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.f), Q);
			if (bHit && H.bStartPenetrating) continue;
			Loc = bHit ? H.Location : Want;
			return static_cast<float>(FVector::Dist(Loc, Hip));
		}
		return 0.f;
	};
	float Best = Reach(DeathCamYaw, Out);
	if (Best < 170.f)
	{
		float Score = Best + 60.f;		// no saltar de lado por poca diferencia
		for (const float Yaw : { 0.f, 40.f, -40.f, 80.f, -80.f, 125.f, -125.f, 180.f })
		{
			FVector Loc;
			const float D = Reach(Yaw, Loc);
			if (D - FMath::Abs(Yaw) * 0.15f > Score) { Score = D - FMath::Abs(Yaw) * 0.15f; Best = D; Out = Loc; DeathCamYaw = Yaw; }
		}
	}
	return Best > 100.f;
}

void AMW19Character::TickDeath(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_TickDeath);
	DeathTimer += DeltaTime;
	static IConsoleVariable* HeadLogVar = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_headLog"));
	if (HeadLogVar && HeadLogVar->GetInt() != 0 && (HeadLogTimer += DeltaTime) >= 0.5f)
	{
		HeadLogTimer = 0.f;
		CheckHeadAnchor(bRagdolled ? TEXT("ragdoll") : TEXT("muerte"), false);
	}
	if (!bRagdolled)
	{
		DeathTracker.Sample(GetMesh(), DeltaTime);
		if (DeathMotion.Tick(this, GetMesh(), DeltaTime))
		{
			UE_LOG(LogKeeper, Display, TEXT("[DEATH] %s: ragdoll a los %.2f s (%s), contexto %d aire %d, inercia %.0f cm/s"), *GetName(), DeathMotion.Time, DeathMotion.Reason,
				(int32)DeathInfo.Context, DeathMotion.bAir, DeathMotion.Velocity.Size());
			MW19Ragdoll::Start(GetMesh(), &DeathTracker, DeathInfo.ShotDir, DeathInfo.HitPoint, DeathInfo.HitBone, DeathMotion.Velocity);
			bRagdolled = true;
			CheckHeadAnchor(TEXT("inicio del ragdoll"), true);
			RagdollTime = 0.f;
			RagdollLogTimer = 0.f;
		}
	}
	else
	{
		RagdollTime += DeltaTime;
		static IConsoleVariable* LogVar = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_ragdollLog"));
		if (LogVar && LogVar->GetInt() != 0 && RagdollTime <= 4.01f && (RagdollLogTimer += DeltaTime) >= 0.25f)
		{
			RagdollLogTimer = 0.f;
			MW19Ragdoll::LogSettle(GetMesh(), RagdollTime, *GetName());
		}
	}
	TickDeathCamera(DeltaTime);
	if (DeathCamera && DeathCamera->GetLifeSpan() < 5.f && IsMatchOver()) DeathCamera->SetLifeSpan(30.f);
}

bool AMW19Character::CanSkipRespawn() const
{
	return bDead && DeathTimer >= RespawnSkipTime && DeathTimer < RespawnDelay - 0.05f;
}

void AMW19Character::Server_RequestRespawn_Implementation()
{
	if (!bDead || DeathTimer < RespawnSkipTime - 0.2f || !GetWorldTimerManager().IsTimerActive(RespawnTimer)) return;
	GetWorldTimerManager().ClearTimer(RespawnTimer);
	Respawn();
}

void AMW19Character::Respawn()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_Respawn);
	// La partida terminó: el cuerpo se queda donde está hasta la próxima.
	if (const AMW19GameMode* Match = AMW19GameMode::Get(this); Match && !Match->CanRespawn()) return;
	AController* C = GetController();
	AGameModeBase* GM = GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr;
	UE_LOG(LogKeeper, Display, TEXT("[DEATH] %s: reaparece (%s)"), *GetName(), C && GM ? TEXT("RestartPlayer") : TEXT("sin controlador o GameMode"));
	if (C && GM)
	{
		C->UnPossess();
		GM->RestartPlayer(C);
		// Lo que falta de la prueba automática sigue en el personaje nuevo.
		if (AMW19Character* N = Cast<AMW19Character>(C->GetPawn()); N && N != this && AutoTestQueue.Num() > 1)
		{
			AutoTestQueue.RemoveAt(0);
			N->AutoTestQueue = MoveTemp(AutoTestQueue);
			AutoTestQueue.Reset();
		}
	}
	SetLifeSpan(10.f);
}

// ---------------- Pruebas ----------------
static EWeaponHitZone ZoneByName(const FString& Z, FName& Bone)
{
	if (Z == TEXT("head")) { Bone = TEXT("j_head"); return EWeaponHitZone::Head; }
	if (Z == TEXT("legl")) { Bone = TEXT("j_knee_le"); return EWeaponHitZone::UpperLegs; }
	if (Z == TEXT("legr")) { Bone = TEXT("j_knee_ri"); return EWeaponHitZone::UpperLegs; }
	if (Z == TEXT("arml")) { Bone = TEXT("j_elbow_le"); return EWeaponHitZone::UpperArms; }
	if (Z == TEXT("armr")) { Bone = TEXT("j_elbow_ri"); return EWeaponHitZone::UpperArms; }
	Bone = TEXT("j_spine4");
	return EWeaponHitZone::UpperTorso;
}

// cg_killSelf [zona=torso] [desde=0]: mata al jugador local (servidor) como si le pegaran en esa zona (head, torso, legl, legr,
// arml, armr) desde esa dirección (grados respecto de donde mira: 0 = de frente, 90 = de su derecha, 180 = por la espalda).
static FAutoConsoleCommandWithWorldAndArgs GKillSelfCommand(TEXT("cg_killSelf"),
	TEXT("Mata al jugador local para probar la muerte: cg_killSelf [head|torso|legl|legr|arml|armr] [grados desde donde viene el tiro, 0 = de frente]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AMW19Character* C = World ? Cast<AMW19Character>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
		if (!C || !C->HasAuthority()) { UE_LOG(LogKeeper, Warning, TEXT("[DEATH] cg_killSelf: solo el jugador del servidor.")); return; }
		FName Bone;
		const EWeaponHitZone Zone = ZoneByName(Args.Num() > 0 ? Args[0].ToLower() : TEXT("torso"), Bone);
		const FVector FromDir = FRotator(0.f, C->GetActorRotation().Yaw + (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f), 0.f).Vector();
		C->Die(Zone, Bone, -FromDir, C->GetMesh()->GetBoneLocation(Bone));
	}));

// cg_hurt <daño> [desde=0] [zona=torso] [distancia=1000] [otro]: daño de bala al jugador local desde ese lado. Con "otro", el tiro es del
// otro personaje (para probar la muerte en primera persona y los avisos). cg_hurtOther: al revés, el jugador local le pega al otro.
static void HurtCommand(const TArray<FString>& Args, UWorld* World, bool bOtherIsVictim)
{
	AMW19Character* Me = World ? Cast<AMW19Character>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	if (!Me || !Me->HasAuthority() || Args.Num() < 1) return;
	AMW19Character* Other = nullptr;
	if (bOtherIsVictim || Args.Num() > 4)
	{
		for (TActorIterator<AMW19Character> It(World); It; ++It) if (AMW19GameState::AreEnemies(Me, *It) && !It->IsDead()) { Other = *It; break; }
		if (!Other) { UE_LOG(LogKeeper, Warning, TEXT("[LIFE] cg_hurt: no hay otro personaje vivo.")); return; }
	}
	AMW19Character* Victim = bOtherIsVictim ? Other : Me;
	AMW19Character* Shooter = bOtherIsVictim ? Me : Other;
	const float Damage = FCString::Atof(*Args[0]);
	FHitResult H;
	ZoneByName(Args.Num() > 2 ? Args[2].ToLower() : TEXT("torso"), H.BoneName);
	H.ImpactPoint = Victim->GetMesh()->GetBoneLocation(H.BoneName);
	FVector FromDir = FRotator(0.f, Victim->GetControlRotation().Yaw + (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f), 0.f).Vector();
	AActor* Causer = Shooter;
	if (Shooter)
	{
		FromDir = (Shooter->GetPawnViewLocation() - H.ImpactPoint).GetSafeNormal();
	}
	else
	{
		// Sin otro personaje: un punto vacío en esa dirección hace de tirador.
		Causer = World->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Causer);
		Causer->SetRootComponent(Root);
		Root->RegisterComponent();
		Causer->SetActorLocation(H.ImpactPoint + FromDir * (Args.Num() > 3 ? FCString::Atof(*Args[3]) : 1000.f));
		Causer->SetLifeSpan(8.f);
	}
	Victim->TakeDamage(Damage, FPointDamageEvent(Damage, H, -FromDir, nullptr), Shooter ? Shooter->GetController() : nullptr, Causer);
}
static FAutoConsoleCommandWithWorldAndArgs GHurtCommand(TEXT("cg_hurt"),
	TEXT("Prueba: daño de bala al jugador local: cg_hurt <daño> [grados desde donde viene, 0 = de frente] [zona] [distancia en cm] [otro = lo dispara el otro personaje]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { HurtCommand(Args, World, false); }));
static FAutoConsoleCommandWithWorldAndArgs GHurtOtherCommand(TEXT("cg_hurtOther"),
	TEXT("Prueba (servidor): el jugador local le hace daño de bala al otro personaje: cg_hurtOther <daño> [-] [zona]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { HurtCommand(Args, World, true); }));

// cg_drop <cm>: levanta al jugador local esa altura y lo suelta (daño por caída, aterrizaje).
static FAutoConsoleCommandWithWorldAndArgs GDropCommand(TEXT("cg_drop"), TEXT("Prueba: suelta al jugador local desde esa altura en cm: cg_drop <cm>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ACharacter* C = World ? UGameplayStatics::GetPlayerCharacter(World, 0) : nullptr;
		if (!C || !C->HasAuthority() || Args.Num() < 1) return;
		C->SetActorLocation(C->GetActorLocation() + FVector(0.f, 0.f, FCString::Atof(*Args[0])), false, nullptr, ETeleportType::TeleportPhysics);
		C->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}));
