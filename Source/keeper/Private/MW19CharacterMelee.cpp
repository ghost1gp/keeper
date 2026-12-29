// MW19CharacterMelee.cpp
// Cuerpo a cuerpo de AMW19Character: culatazo con el arma, puños y cuchillo. El que pega decide el golpe en su máquina (elige a quién,
// qué clip, cuándo impacta) y el servidor valida distancia, línea y ritmo antes de sacar vida. Ver Docs/MELEE.md.
#include "MW19Character.h"
#include "keeper.h"
#include "MW19AudioComponent.h"
#include "MW19CameraComponent.h"
#include "MW19Combat.h"
#include "MW19Effects.h"
#include "MW19MovementComponent.h"
#include "MW19Ragdoll.h"
#include "MW19TargetDummy.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19WeaponComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ObjectKey.h"

static TAutoConsoleVariable<int32> CVarMeleeDebug(TEXT("cg_meleeDebug"), 0, TEXT("1 = [MELEE] de cada golpe (a quién, distancia, clip, tiempos) y dibuja el alcance."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMeleeCam(TEXT("cg_meleeCam"), 1.f, TEXT("Golpes: multiplica a cg_clipCam y al avance de la cámara del clip. 1 = como en IW, 0 = la vista no se mueve."), ECVF_Default);
static TAutoConsoleVariable<float> CVarClipCam(TEXT("cg_clipCam"), 0.62f,
	TEXT("Giro de cámara de los clips de las armas (tag_camera en recargar, inspeccionar, sacar, guardar, golpear): fracción que se ve. MW19: 0,62 (medido en mp5-all-basics.mp4, 79 s, recarga en vacío de la MP5: 0,61 / 0,62 / 0,62 en los tres ejes, error 0,15 grados). 0 = la vista no se mueve."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMeleeTurn(TEXT("cg_meleeTurn"), 1.f, TEXT("Cuánto gira la vista hacia el otro mientras sale el golpe: 1 = queda mirándolo cuando pega, 0 = no gira."), ECVF_Default);

namespace
{
	/** Medio grosor de un cuerpo y del barrido del golpe (cm). El barrido de IW es una caja de 10 x 10 pulgadas. */
	constexpr float MeleeBodyRadius = 20.f, MeleeSwingHalfWidth = 24.f;
	/** Hasta dónde acerca el envión: distancia del ojo al cuerpo con la que la hoja o el puño llegan en pantalla (cm). */
	constexpr float MeleeContactDistance = 58.f;
	/** Tolerancia del servidor por la distancia que se movieron los dos en lo que tardó el aviso (cm). */
	constexpr float MeleeNetTolerance = 150.f;

	/** Eje del cuerpo: vertical de pie y agachado, acostado hacia atrás cuerpo a tierra. */
	void BodySegment(const AActor* A, FVector& Low, FVector& High)
	{
		float Height = 180.f;
		FVector Feet = A->GetActorLocation();
		bool bProne = false;
		if (const AMW19Character* C = Cast<AMW19Character>(A))
		{
			const float Half = C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Feet.Z -= Half;
			Height = Half * 2.f;
			const UMW19MovementComponent* M = Cast<UMW19MovementComponent>(C->GetCharacterMovement());
			bProne = M && M->IsProne();
		}
		else if (const AMW19TargetDummy* D = Cast<AMW19TargetDummy>(A))
		{
			int32 Stance = 0;
			FVector V;
			bool bAir = false;
			D->GetPose(Stance, V, bAir);
			Height = Stance == 1 ? 125.f : 180.f;
			bProne = Stance == 2;
		}
		Low = Feet + FVector(0.f, 0.f, 15.f);
		High = bProne ? Low - A->GetActorForwardVector() * 110.f : Feet + FVector(0.f, 0.f, FMath::Max(Height - 12.f, 20.f));
	}

	FLinearColor DustColor(EMW19AudioSurface S)
	{
		switch (S)
		{
		case EMW19AudioSurface::Plaster: return FLinearColor(0.75f, 0.73f, 0.7f);
		case EMW19AudioSurface::Brick: return FLinearColor(0.6f, 0.5f, 0.42f);
		case EMW19AudioSurface::Wood: return FLinearColor(0.62f, 0.5f, 0.36f);
		case EMW19AudioSurface::Dirt: case EMW19AudioSurface::Sand: case EMW19AudioSurface::Grass: return FLinearColor(0.5f, 0.42f, 0.33f);
		default: return FLinearColor(0.6f, 0.58f, 0.55f);
		}
	}
}

// ---------------- Datos ----------------
bool AMW19Character::IsHoldingMelee() const
{
	const UWeaponReceiverDataAsset* D = CurrentWeapon ? CurrentWeapon->GetReceiverData() : GetActiveWeaponData();
	return D && D->IsMelee();
}

const FMW19MeleeStats& AMW19Character::GetMeleeStats() const
{
	static const FMW19MeleeStats Default;
	const UWeaponReceiverDataAsset* D = GetActiveWeaponData();
	return D ? D->Melee : Default;
}

FVector AMW19Character::GetMeleeEye() const
{
	return FirstPersonCamera && IsLocallyControlled() ? FirstPersonCamera->GetComponentLocation() : GetPawnViewLocation();
}

bool AMW19Character::IsMeleeTargetAlive(const AActor* A)
{
	if (const AMW19Character* C = Cast<AMW19Character>(A)) return !C->IsDead();
	if (const AMW19TargetDummy* D = Cast<AMW19TargetDummy>(A)) return !D->IsDown();
	return false;
}

float AMW19Character::GetTargetHealth(const AActor* A)
{
	if (const AMW19Character* C = Cast<AMW19Character>(A)) return C->Health;
	if (const AMW19TargetDummy* D = Cast<AMW19TargetDummy>(A)) return D->GetHealth();
	return 0.f;
}

float AMW19Character::MeleeDistance(const AActor* Target, const FVector& Eye, FVector* OutPoint)
{
	FVector Low, High;
	BodySegment(Target, Low, High);
	const FVector P = FMath::ClosestPointOnSegment(Eye, Low, High);
	const float D = FVector::Dist(P, Eye);
	if (OutPoint) *OutPoint = D > KINDA_SMALL_NUMBER ? FVector(P + (Eye - P) * (FMath::Min(MeleeBodyRadius, D) / D)) : P;
	return FMath::Max(D - MeleeBodyRadius, 0.f);
}

AActor* AMW19Character::FindMeleeTarget(float RangeCm, float& OutDistance) const
{
	const FVector Eye = GetMeleeEye(), Dir = GetControlRotation().Vector();
	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	auto Consider = [&](AActor* A)
	{
		if (!A || A == this || !IsMeleeTargetAlive(A)) return;
		FVector Near;
		const float D = MeleeDistance(A, Eye, &Near);
		if (D > RangeCm) return;
		// ¿El barrido (la línea de la mira con su ancho) pasa por el cuerpo?
		FVector Low, High, OnRay, OnBody;
		BodySegment(A, Low, High);
		FMath::SegmentDistToSegment(Eye, Eye + Dir * (RangeCm + MeleeBodyRadius), Low, High, OnRay, OnBody);
		const float Off = FVector::Dist(OnRay, OnBody);
		if (Off > MeleeBodyRadius + MeleeSwingHalfWidth || FVector::DotProduct(Dir, OnBody - Eye) <= 0.f) return;
		// Sin pared en el medio (al pecho o a lo que asome).
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19MeleeLOS), false, this);
		Q.AddIgnoredActor(A);
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByChannel(Wall, Eye, Near, ECC_Visibility, Q) && GetWorld()->LineTraceSingleByChannel(Wall, Eye, High, ECC_Visibility, Q)) return;
		const float Score = D + Off * 1.5f;
		if (Score < BestScore) { BestScore = Score; Best = A; OutDistance = D; }
	};
	for (FMW19Characters It(GetWorld()); It; ++It) Consider(*It);
	for (TActorIterator<AMW19TargetDummy> It(GetWorld()); It; ++It) Consider(*It);
	return Best;
}

// ---------------- El golpe ----------------
bool AMW19Character::CanMelee() const
{
	const UMW19WeaponAnimInstance* A = GetArmsAnimInstance();
	return !bDead && !bSwitchingWeapon && !IsUsingEquipment() && !IsMantling() && OwnsAmmoState() && CurrentWeapon && WeaponComponent && A && A->GetMeleeVariantCount(EMW19MeleeOutcome::Hit) > 0;
}

void AMW19Character::RequestMelee(bool bAlternate)
{
	if (IsMatchFrozen()) return;
	if (Melee.bActive)
	{
		// Apretado otra vez antes de terminar: sale el siguiente apenas se pueda (uno solo en espera).
		if (Melee.Time > 0.1f)
		{
			Melee.bQueued = true;
			Melee.bQueuedAlternate = bAlternate;
		}
		return;
	}
	if (CanMelee()) StartMelee(bAlternate);
}

void AMW19Character::StartMelee(bool bAlternate)
{
	// Corta la recarga y saca del ADS (vuelve solo si se sigue apretando apuntar).
	if (WeaponComponent->IsReloading())
	{
		WeaponComponent->CancelReload();
		CurrentWeapon->StopReloadMontage();
	}
	CommitAimState(false);

	const FMW19MeleeStats& S = GetMeleeStats();
	UMW19MovementComponent* Move = GetMW19Movement();
	Melee = FMW19MeleeState();
	Melee.bActive = true;
	Melee.bAlternate = bAlternate;
	Melee.Duration = S.GetAttackTime(bAlternate);
	if (Move)
	{
		// Con el cuchillo o los puños, esprintando el ataque espera lo que tarda en salir del sprint ("Sprint to Fire").
		if (IsHoldingMelee() && Move->GetMovementState() == EMW19MovementState::Sprinting)
		{
			const FWeaponHandlingStats& H = CurrentWeapon->GetAggregatedStats().Full.Handling;
			Melee.WindUp = (Move->IsSuperSprinting() && H.SuperSprintToFireMs > 0.f ? H.SuperSprintToFireMs : H.SprintToFireMs) / 1000.f;
		}
		Move->SetMeleeBlocksSprint(true);
	}
	Melee.Time = -Melee.WindUp;
	if (Melee.WindUp <= 0.f) BeginMeleeSwing();
}

void AMW19Character::BeginMeleeSwing()
{
	const FMW19MeleeStats& S = GetMeleeStats();
	UMW19WeaponAnimInstance* Anim = GetArmsAnimInstance();
	UMW19MovementComponent* Move = GetMW19Movement();
	if (!Anim || !Move) { EndMelee(); return; }
	++MeleeSwings;

	const bool bProne = Move->IsProne(), bCrouched = bIsCrouched && !bProne;
	const float Range = S.GetRangeCm(bCrouched, bProne, Melee.bAlternate);
	const bool bCanLunge = Move->IsMovingOnGround() && !bProne && Move->GetMovementState() != EMW19MovementState::Sliding && S.LungeRange > 0.f;
	float Dist = 0.f;
	AActor* Target = FindMeleeTarget(bCanLunge ? FMath::Max(Range, S.LungeRange * 100.f) : Range, Dist);
	Melee.Target = Target;
	Melee.Outcome = !Target ? EMW19MeleeOutcome::Miss : GetTargetHealth(Target) <= S.Damage + 0.01f ? EMW19MeleeOutcome::Fatal : EMW19MeleeOutcome::Hit;

	// Clip: el alterno del cuchillo es siempre la puñalada, aunque no haya nadie.
	const EMW19MeleeOutcome Clips = Melee.bAlternate && S.Kind == EMW19MeleeKind::Knife && !Target ? EMW19MeleeOutcome::Hit : Melee.Outcome;
	const int32 N = FMath::Max(Anim->GetMeleeVariantCount(Clips), 1);
	int32& Last = LastMeleeVariant[(int32)Clips];
	int32 Variant = 0;
	if (S.Kind == EMW19MeleeKind::Fists)
	{
		// Los puños alternan: en los clips de IW los impares son la izquierda y los pares la derecha.
		if (GetWorld()->GetTimeSeconds() - LastMeleeEndTime > 1.f) bNextFistRight = false;
		const int32 Hand = bNextFistRight ? 1 : 0, Pairs = FMath::Max(N / 2, 1);
		Variant = FMath::RandRange(0, Pairs - 1) * 2 + Hand;
		if (Variant == Last && Pairs > 1) Variant = (Variant + 2) % (Pairs * 2);
		bNextFistRight = !bNextFistRight;
	}
	else
	{
		Variant = FMath::RandRange(0, N - 1);
		if (Variant == Last && N > 1) Variant = (Variant + 1) % N;
	}
	Last = Variant = FMath::Max(Anim->PlayMelee(Clips, Variant), 0);

	// Cuerpo de tercera persona: el mismo golpe para los demás (encadenados: hay que contar cada uno).
	TPAnimState.Action = EMW19TPAction::Melee;
	TPAnimState.ActionVariant = (uint8)((Variant & 15) | ((int32)Clips << 4));
	++TPAnimState.ActionSeq;

	// Envión: cierra el hueco hasta que la hoja o el puño lleguen, justo cuando pega.
	if (Target && bCanLunge)
	{
		FVector Near;
		MeleeDistance(Target, GetMeleeEye(), &Near);
		const float Travel = Dist - MeleeContactDistance;
		if (Travel > 6.f) Move->StartMeleeLunge((Near - GetMeleeEye()).GetSafeNormal2D(), Travel / S.HitTime, S.HitTime);
	}
	if (CVarMeleeDebug.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[MELEE] %s golpe %s variante %d%s a %s (%.0f cm, alcance %.0f), pega a los %.3f s, sigue a los %.2f s"), *GetName(),
			*StaticEnum<EMW19MeleeOutcome>()->GetNameStringByValue((int64)Melee.Outcome), Variant, Melee.bAlternate ? TEXT(" alterno") : TEXT(""),
			*GetNameSafe(Target), Dist, Range, S.HitTime, Melee.Duration);
	}
}

void AMW19Character::TickMelee(float DeltaTime)
{
	TickMeleeStagger(DeltaTime);
	if (!Melee.bActive) return;
	const float Prev = Melee.Time;
	Melee.Time += DeltaTime;
	if (Melee.Time < 0.f) return;
	if (Prev < 0.f) BeginMeleeSwing();
	if (!Melee.bActive) return;

	const FMW19MeleeStats& S = GetMeleeStats();
	// La vista acompaña al otro hasta que pega.
	const AActor* T = Melee.Target.Get();
	if (T && !Melee.bHit && Controller && IsLocalHuman() && CVarMeleeTurn.GetValueOnGameThread() > 0.f)
	{
		FVector Low, High, OnRay, OnBody;
		BodySegment(T, Low, High);
		const FVector Eye = GetMeleeEye();
		const FRotator Now = GetControlRotation();
		FMath::SegmentDistToSegment(Eye, Eye + Now.Vector() * 300.f, Low, High, OnRay, OnBody);
		const FRotator D = ((OnBody - Eye).Rotation() - Now).GetNormalized();
		const float A = FMath::Clamp(DeltaTime / FMath::Max(S.HitTime - Melee.Time + DeltaTime, DeltaTime), 0.f, 1.f) * FMath::Min(CVarMeleeTurn.GetValueOnGameThread(), 1.f);
		FRotator R = Now;
		R.Yaw += D.Yaw * A;
		R.Pitch += FMath::Abs(D.Pitch) > 12.f ? D.Pitch * A * 0.5f : 0.f; // de altura solo si se iba a ir por arriba o por abajo
		Controller->SetControlRotation(R);
	}
	if (!Melee.bSwung && Melee.Time >= S.SwingTime)
	{
		Melee.bSwung = true;
		if (AudioComponent) AudioComponent->PlayMeleeSwing(S, IsLocalHuman());
	}
	if (!Melee.bHit && Melee.Time >= S.HitTime) DoMeleeHit();
	if (Melee.Time < Melee.Duration) return;
	const bool bAgain = Melee.bQueued, bAlt = Melee.bQueuedAlternate;
	EndMelee();
	if (bAgain && CanMelee()) StartMelee(bAlt);
}

void AMW19Character::EndMelee()
{
	Melee.bActive = false;
	LastMeleeEndTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (UMW19MovementComponent* Move = GetMW19Movement())
	{
		Move->SetMeleeBlocksSprint(false);
		Move->StopMeleeLunge();
	}
}

bool AMW19Character::TryCutMelee()
{
	if (!Melee.bActive) return true;
	if (!Melee.bHit) return false;
	EndMelee();
	return true;
}

void AMW19Character::DoMeleeHit()
{
	Melee.bHit = true;
	const FMW19MeleeStats& S = GetMeleeStats();
	const UMW19MovementComponent* Move = GetMW19Movement();
	const bool bProne = Move && Move->IsProne();
	const float Range = S.GetRangeCm(bIsCrouched && !bProne, bProne, Melee.bAlternate);
	const FVector Eye = GetMeleeEye(), Dir = GetControlRotation().Vector();

	AActor* Victim = nullptr;
	FVector Near = FVector::ZeroVector;
	float Dist = 0.f;
	if (AActor* T = Melee.Target.Get())
	{
		// El elegido al empezar, si sigue a tiro (15 cm de margen: los dos se siguen moviendo).
		Dist = MeleeDistance(T, Eye, &Near);
		if (IsMeleeTargetAlive(T) && Dist <= Range + 15.f && FVector::DotProduct(Dir, (Near - Eye).GetSafeNormal()) > 0.5f) Victim = T;
	}
	if (!Victim) Victim = FindMeleeTarget(Range, Dist); // o alguien que se metió en el golpe
	if (CVarMeleeDebug.GetValueOnGameThread() != 0)
	{
		DrawDebugLine(GetWorld(), Eye - FVector(0.f, 0.f, 6.f), Eye + Dir * Range, Victim ? FColor::Red : FColor::Yellow, false, 2.f, 0, 0.6f);
	}

	FHitResult Hit;
	if (Victim)
	{
		// Los golpes entran al torso ("torso_upper" para MOD_MELEE en IW): donde apunta la mira, entre la cintura y el pecho.
		FVector Low, High, OnRay, OnBody;
		BodySegment(Victim, Low, High);
		FMath::SegmentDistToSegment(Eye, Eye + Dir * (Range + MeleeBodyRadius), Low, High, OnRay, OnBody);
		const bool bLying = FMath::Abs(High.Z - Low.Z) < 30.f;
		const float Along = FMath::Clamp(FVector::Dist(Low, OnBody) / FMath::Max(FVector::Dist(Low, High), 1.f), bLying ? 0.f : 0.55f, bLying ? 1.f : 0.78f);
		Near = FMath::Lerp(Low, High, Along);
		const FVector To = (Near - Eye).GetSafeNormal();
		// Punto y hueso de verdad con el canal de las balas; si la línea pasa entre dos huesos vale el punto del cuerpo más cercano.
		if (!TraceBulletSegment(Eye, Eye + To * (Range + 60.f), Hit) || Hit.GetActor() != Victim)
		{
			Hit = FHitResult(Victim, nullptr, Near, -To);
			Hit.BoneName = TEXT("j_spine4");
			Hit.TraceStart = Eye;
			Hit.TraceEnd = Near;
		}
		++MeleeHits;
		const bool bFatal = GetTargetHealth(Victim) <= S.Damage + 0.01f;
		if (IsLocalHuman())
		{
			PlayMeleeImpact(Hit.ImpactPoint, Hit.ImpactNormal, (uint8)EMW19AudioSurface::Flesh, true, bFatal, true);
			if (FirstPersonCamera) FirstPersonCamera->AddRecoilShake(0.5f, FMath::FRandRange(-0.35f, 0.35f), 0.5f, 0.f);
		}
		// El daño lo aplica el servidor; lo que no se replica (dummy de prueba), esta máquina.
		if (!HasAuthority() && Victim->GetIsReplicated()) Server_MeleeHit(Victim, Hit.ImpactPoint, Hit.BoneName, Melee.bAlternate);
		else Auth_MeleeHit(Victim, Hit, Melee.bAlternate);
		return;
	}
	// Pared, piso, objetos o un cuerpo tirado: primero la línea justa y después el ancho del golpe.
	bool bWorld = TraceBulletSegment(Eye, Eye + Dir * Range, Hit);
	if (!bWorld)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19MeleeSweep), true, this);
		if (CurrentWeapon) Q.AddIgnoredActor(CurrentWeapon);
		Q.bReturnPhysicalMaterial = true;
		bWorld = GetWorld()->SweepSingleByChannel(Hit, Eye + Dir * 25.f, Eye + Dir * (Range - 10.f), FQuat::Identity, FireTraceChannel, FCollisionShape::MakeSphere(9.f), Q) && !Hit.bStartPenetrating;
	}
	if (!bWorld) return;
	MW19Ragdoll::HitCorpse(Hit, Dir);
	const bool bFlesh = Cast<APawn>(Hit.GetActor()) != nullptr;
	const uint8 Surface = AudioComponent ? (uint8)AudioComponent->DetectSurfaceFromHit(Hit) : 0;
	if (Hit.GetActor() && HasAuthority())
	{
		Hit.GetActor()->TakeDamage(S.Damage, FPointDamageEvent(S.Damage, Hit, Dir, UMW19DamageMelee::StaticClass()), GetController(), this);
	}
	if (IsLocalHuman()) PlayMeleeImpact(Hit.ImpactPoint, Hit.ImpactNormal, Surface, bFlesh, false, true);
	if (HasAuthority()) Multicast_MeleeImpact(Hit.ImpactPoint, Hit.ImpactNormal, Surface, bFlesh, false);
	else Server_MeleeWorldHit(Hit.ImpactPoint, Hit.ImpactNormal, Surface);
	if (FirstPersonCamera && IsLocalHuman()) FirstPersonCamera->AddRecoilShake(0.7f, FMath::FRandRange(-0.4f, 0.4f), 0.7f, 0.f);
	Rumble(0.6f, 0.4f, 0.14f);
}

// ---------------- Servidor ----------------
bool AMW19Character::Auth_MeleeHit(AActor* Victim, const FHitResult& Hit, bool bAlternate)
{
	const FMW19MeleeStats& S = GetMeleeStats();
	const FVector Dir = (Hit.ImpactPoint - GetMeleeEye()).GetSafeNormal();
	LastDamageDistanceCm = FVector::Dist(Hit.ImpactPoint, GetMeleeEye());
	const float Applied = Victim->TakeDamage(S.Damage, FPointDamageEvent(S.Damage, Hit, Dir, UMW19DamageMelee::StaticClass()), GetController(), this);
	const EMW19HitMarker Marker = ComputeHitMarker(Victim, NAME_None, Applied);
	NotifyHitConfirmed(Marker, Hit.ImpactPoint);
	if (HasAuthority()) Multicast_MeleeImpact(Hit.ImpactPoint, Hit.ImpactNormal, (uint8)EMW19AudioSurface::Flesh, true, Marker == EMW19HitMarker::Kill);
	UE_LOG(LogKeeper, Display, TEXT("[MELEE] %s -> %s: %.0f de daño (%.0f cm)"), *GetName(), *GetNameSafe(Victim), Applied, LastDamageDistanceCm);
	return Applied > 0.f;
}

void AMW19Character::Server_MeleeHit_Implementation(AActor* Victim, FVector_NetQuantize Point, FName Bone, bool bAlternate)
{
	if (bDead || !Victim || Victim == this || !IsMeleeTargetAlive(Victim)) return;
	const FMW19MeleeStats& S = GetMeleeStats();
	const float Now = GetWorld()->GetTimeSeconds();
	const UMW19MovementComponent* Move = GetMW19Movement();
	const float Range = S.GetRangeCm(bIsCrouched, Move && Move->IsProne(), bAlternate);
	const float Dist = MeleeDistance(Victim, GetPawnViewLocation());
	// Ni más seguido de lo que pega el arma, ni más lejos de lo que llega, ni a través de una pared.
	FHitResult Wall;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19MeleeServer), false, this);
	Q.AddIgnoredActor(Victim);
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Wall, GetPawnViewLocation(), Victim->GetActorLocation() + FVector(0.f, 0.f, 40.f), ECC_Visibility, Q)
		&& GetWorld()->LineTraceSingleByChannel(Wall, GetPawnViewLocation(), Point, ECC_Visibility, Q);
	if (Now - LastServerMeleeTime < S.GetAttackTime(bAlternate) * 0.6f || Dist > Range + MeleeNetTolerance || bBlocked)
	{
		UE_LOG(LogKeeper, Display, TEXT("[MELEE] %s: golpe rechazado (%.2f s desde el anterior, %.0f cm%s)"), *GetName(), Now - LastServerMeleeTime, Dist, bBlocked ? TEXT(", pared") : TEXT(""));
		return;
	}
	LastServerMeleeTime = Now;
	FHitResult Hit(Victim, nullptr, Point, (GetPawnViewLocation() - Point).GetSafeNormal());
	Hit.BoneName = Bone;
	Hit.TraceStart = GetPawnViewLocation();
	Hit.TraceEnd = Point;
	Auth_MeleeHit(Victim, Hit, bAlternate);
}

void AMW19Character::Server_MeleeWorldHit_Implementation(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, uint8 Surface)
{
	if (!bDead && FVector::Dist(Point, GetPawnViewLocation()) < 400.f) Multicast_MeleeImpact(Point, Normal, Surface, false, false);
}

void AMW19Character::Multicast_MeleeImpact_Implementation(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, uint8 Surface, bool bFlesh, bool bFatal)
{
	if (IsLocalHuman() || GetNetMode() == NM_DedicatedServer) return; // el que pegó ya lo oyó y lo vio
	PlayMeleeImpact(Point, Normal, Surface, bFlesh, bFatal, false);
}

void AMW19Character::PlayMeleeImpact(const FVector& Point, const FVector& Normal, uint8 Surface, bool bFlesh, bool bFatal, bool bFirstPerson)
{
	const FMW19MeleeStats& S = GetMeleeStats();
	const EMW19AudioSurface Surf = (EMW19AudioSurface)Surface;
	if (AudioComponent) AudioComponent->PlayMeleeImpact(S, Point, Surf, bFlesh, bFatal, bFirstPerson);
	if (bFlesh) return;
	const bool bMetal = Surf == EMW19AudioSurface::Metal, bDust = !bMetal && Surf != EMW19AudioSurface::Water && Surf != EMW19AudioSurface::Glass && Surf != EMW19AudioSurface::Carpet;
	MW19Effects::SpawnMeleeFX(GetWorld(), Point, Normal, bMetal && S.Kind != EMW19MeleeKind::Fists, bDust, DustColor(Surf));
}

void AMW19Character::PlayRemoteMeleeSwing()
{
	// El golpe de otro jugador: suena cuando su clip larga el brazo.
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { if (AudioComponent && !bDead) AudioComponent->PlayMeleeSwing(GetMeleeStats(), false); }),
		FMath::Max(GetMeleeStats().SwingTime, 0.02f), false);
}

// ---------------- El que lo recibe ----------------
void AMW19Character::ApplyMeleeStagger(const FVector& From)
{
	// meleestagger (damage.gsc de MW19): la vista salta 14° para arriba y 10° al costado, con un temblor corto de 0,2 s.
	const float Side = FRotator::NormalizeAxis((From - GetActorLocation()).Rotation().Yaw - GetControlRotation().Yaw);
	MeleeStaggerLeft = FVector2D(Side < -15.f ? 10.f : -10.f, 14.f);
	if (FirstPersonCamera) FirstPersonCamera->AddRecoilShake(1.6f, Side < 0.f ? 1.2f : -1.2f, 1.6f, 0.f);
}

void AMW19Character::TickMeleeStagger(float DeltaTime)
{
	if (MeleeStaggerLeft.IsNearlyZero(0.02f) || !Controller) return;
	const FVector2D Step = MeleeStaggerLeft * (1.f - FMath::Exp(-DeltaTime / 0.03f)); // en un cuadro se veía como un corte
	MeleeStaggerLeft -= Step;
	FRotator R = GetControlRotation();
	R.Yaw += Step.X;
	R.Pitch = FMath::Clamp(FRotator::NormalizeAxis(R.Pitch) + Step.Y, -85.f, 85.f);
	Controller->SetControlRotation(R);
}

// ---------------- Cámara de los clips ----------------
void AMW19Character::UpdateActionCamera()
{
	if (!FirstPersonCamera) return;
	FTransform Want = FTransform::Identity;
	const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
	const bool bMelee = AI && UMW19WeaponAnimInstance::IsMeleeAction(AI->CurrentAction);
	const float K = bMelee ? CVarMeleeCam.GetValueOnGameThread() : 1.f;
	bool bHasCam = bMelee;
	if (AI && !bMelee)
	{
		switch (AI->CurrentAction)
		{
		case EMW19WeaponAction::Reload: case EMW19WeaponAction::ReloadEmpty: case EMW19WeaponAction::Inspect:
		case EMW19WeaponAction::Raise: case EMW19WeaponAction::RaiseFirst: case EMW19WeaponAction::RaiseQuick:
		case EMW19WeaponAction::Drop: case EMW19WeaponAction::DropQuick:
		case EMW19WeaponAction::SelectSemiOn: case EMW19WeaponAction::SelectSemiOff: case EMW19WeaponAction::SelectSemiOnADS: case EMW19WeaponAction::SelectSemiOffADS:
			bHasCam = CVarClipCam.GetValueOnGameThread() > 0.f;
			break;
		default: break;
		}
	}
	const UAnimSequence* Clip = bHasCam && K > 0.f && AI->IsActionRunningPublic() ? AI->GetCurrentActionTriplet().Base.Get() : nullptr;
	const USkeleton* Skel = Clip ? Clip->GetSkeleton() : nullptr;
	const FReferenceSkeleton* RS = Skel ? &Skel->GetReferenceSkeleton() : nullptr;
	const int32 Cam = RS ? RS->FindBoneIndex(TEXT("tag_camera")) : INDEX_NONE, View = RS ? RS->FindBoneIndex(TEXT("tag_view")) : INDEX_NONE;
	if (Cam != INDEX_NONE && View != INDEX_NONE)
	{
		// tag_camera respecto de tag_view, contra la recta entre el primer y el último cuadro (empieza y termina en cero), como en el mantle.
		auto Chain = [&](float T)
		{
			FTransform Acc = FTransform::Identity;
			for (int32 i = Cam; i != INDEX_NONE && i != View; i = RS->GetParentIndex(i))
			{
				FTransform X;
				Clip->GetBoneTransform(X, FSkeletonPoseBoneIndex(i), T, true);
				Acc = Acc * X;
			}
			return Acc;
		};
		const float Len = Clip->GetPlayLength();
		static TMap<FObjectKey, TPair<FTransform, FTransform>> Ends;
		TPair<FTransform, FTransform>* E = Ends.Find(FObjectKey(Clip));
		if (!E) E = &Ends.Add(FObjectKey(Clip), TPair<FTransform, FTransform>(Chain(0.f), Chain(Len)));
		const float T = FMath::Clamp(AI->ActionTimeElapsed, 0.f, Len), A = Len > 0.f ? T / Len : 1.f;
		const FTransform C = Chain(T);
		const FQuat Line = FQuat::Slerp(E->Key.GetRotation(), E->Value.GetRotation(), A);
		const float W = K * (1.f - FMath::SmoothStep(FMath::Max(Len - 0.25f, 0.f), Len, T));
		Want = FTransform(FQuat::Slerp(FQuat::Identity, (C.GetRotation() * Line.Inverse()).GetNormalized(), FMath::Clamp(W * CVarClipCam.GetValueOnGameThread(), 0.f, 2.f)),
			(C.GetLocation() - FMath::Lerp(E->Key.GetLocation(), E->Value.GetLocation(), A)) * W);
	}
	// Con la acción en curso va pegada al clip; al cortarlo (otra acción encima) vuelve en unos cuadros en vez de saltar.
	FTransform& Cur = FirstPersonCamera->ActionCamLocal;
	if (Clip && ActionCamClip == Clip) Cur = Want;
	else
	{
		const float A = 1.f - FMath::Exp(-GetWorld()->GetDeltaSeconds() * 28.f);
		Cur.BlendWith(Want, A);
		if (Cur.GetLocation().SizeSquared() < 0.0004f && Cur.GetRotation().AngularDistance(FQuat::Identity) < 0.0005f && !Clip) Cur = FTransform::Identity;
		if (Clip && Cur.GetLocation().Equals(Want.GetLocation(), 0.2f) && Cur.GetRotation().AngularDistance(Want.GetRotation()) < 0.006f) ActionCamClip = Clip;
	}
	if (!Clip) ActionCamClip = nullptr;
}

// ---------------- Consola ----------------
static FAutoConsoleCommandWithWorldAndArgs GMeleeCommand(TEXT("cg_melee"), TEXT("Pega un golpe con lo que hay en la mano: cg_melee [alt]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr) C->RequestMelee(Args.Num() > 0 && Args[0] == TEXT("alt"));
	}));
