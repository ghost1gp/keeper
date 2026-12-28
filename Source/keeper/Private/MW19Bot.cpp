// MW19Bot.cpp
#include "MW19Bot.h"
#include "keeper.h"
#include "MW19CameraComponent.h"
#include "MW19Character.h"
#include "MW19Grenade.h"
#include "MW19Match.h"
#include "MW19MovementComponent.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"

static TAutoConsoleVariable<int32> CVarBots(TEXT("cg_bots"), 1, TEXT("1 = los bots juegan; 0 = se quedan quietos donde están (pruebas)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarBotFire(TEXT("cg_botFire"), 1, TEXT("0 = los bots hacen todo menos disparar, pegar y tirar granadas (pruebas)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarBotDebug(TEXT("cg_botDebug"), 0, TEXT("1 = dibuja el camino de cada bot, a quién persigue y en qué anda."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarBotLog(TEXT("cg_botLog"), 0, TEXT("1 = [BOT] cada cambio de idea."), ECVF_Default);

namespace
{
	struct FBotSkill
	{
		float React;		// s desde que un enemigo entra en la vista, de frente y cerca, hasta que se da cuenta
		float TurnMax;		// grados/s
		float Snap;			// rad/s del resorte que lleva la mira
		float Miss;			// grados de error al empezar a apuntarle a alguien
		float Settle;		// s en que ese error baja a un tercio
		float Shake;		// grados que se le va la mira a los costados, siempre (desvío típico parado)
		float Lag;			// s de atraso siguiendo a uno que se mueve
		float Lead;			// cuánto de ese atraso compensa
		float Pause;		// escala de las pausas entre ráfagas
		float HalfFov;		// grados a cada lado
		float Nade;			// probabilidad de tirar algo cuando conviene
		float Dodge;		// cuánto se mueve de costado al tirotearse
		float Hot;			// probabilidad de ir adonde se está peleando
		float Rest, Stay;	// probabilidad de parar a mirar al llegar a un punto, y cuánto (s, en promedio)
		float Run;			// escala de las ganas de esprintar
		float Push;			// cuánto tira para el lado de los otros al elegir adónde ir
	};
	/** Estimados: los números de los bots de MW19 están en el motor, no en los scripts. */
	FBotSkill GBotSkill[4] = {
		{ 0.78f, 240.f,  9.f, 4.6f, 0.85f, 2.10f, 0.19f, 0.35f, 1.7f, 48.f, 0.10f, 0.35f, 0.20f, 0.75f, 3.0f, 0.55f, 0.30f },
		{ 0.52f, 340.f, 12.f, 3.4f, 0.58f, 1.30f, 0.14f, 0.60f, 1.2f, 54.f, 0.22f, 0.60f, 0.25f, 0.65f, 2.8f, 0.70f, 0.42f },
		{ 0.34f, 470.f, 15.f, 2.3f, 0.38f, 0.80f, 0.10f, 0.80f, 0.9f, 60.f, 0.35f, 0.80f, 0.42f, 0.45f, 2.0f, 0.90f, 0.75f },
		{ 0.20f, 620.f, 19.f, 1.5f, 0.24f, 0.48f, 0.07f, 0.92f, 0.7f, 66.f, 0.45f, 1.00f, 0.50f, 0.35f, 1.6f, 1.00f, 1.00f } };
	struct FBotSkillField { const TCHAR* Name; float FBotSkill::* At; };
	const FBotSkillField GBotSkillFields[] = {
		{ TEXT("React"), &FBotSkill::React }, { TEXT("TurnMax"), &FBotSkill::TurnMax }, { TEXT("Snap"), &FBotSkill::Snap }, { TEXT("Miss"), &FBotSkill::Miss }, { TEXT("Settle"), &FBotSkill::Settle },
		{ TEXT("Shake"), &FBotSkill::Shake }, { TEXT("Lag"), &FBotSkill::Lag }, { TEXT("Lead"), &FBotSkill::Lead }, { TEXT("Pause"), &FBotSkill::Pause }, { TEXT("HalfFov"), &FBotSkill::HalfFov },
		{ TEXT("Nade"), &FBotSkill::Nade }, { TEXT("Dodge"), &FBotSkill::Dodge }, { TEXT("Hot"), &FBotSkill::Hot }, { TEXT("Rest"), &FBotSkill::Rest }, { TEXT("Stay"), &FBotSkill::Stay }, { TEXT("Run"), &FBotSkill::Run }, { TEXT("Push"), &FBotSkill::Push } };

	constexpr float BotSightCm = 12000.f, BotEyeCm = 150.f, BotStepHearCm = 1300.f;
	/** Cuánto se acuerda de dónde estaba uno que perdió de vista (s). */
	constexpr double BotMemory = 8.0;
	/** Desde qué distancia apunta con la mira (cm). */
	constexpr float BotAdsCm = 750.f;

	bool BotWall(const UWorld* W, const FVector& A, const FVector& B)
	{
		return W->LineTraceTestByObjectType(A, B, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(MW19Bot), false));
	}
	FVector BotBone(const AMW19Character& C, const TCHAR* Bone, float FallbackZ)
	{
		const USkeletalMeshComponent* M = C.GetMesh();
		return M && M->GetBoneIndex(Bone) != INDEX_NONE ? M->GetBoneLocation(Bone) : C.GetActorLocation() + FVector(0.f, 0.f, FallbackZ);
	}
	float BotDist(const FVector& A, const FVector& B) { return static_cast<float>(FVector::Dist(A, B)); }
	float BotTurn(double From, double To) { return static_cast<float>(FMath::FindDeltaAngleDegrees(From, To)); }
	double BotSecs(double A, double B) { return FMath::FRandRange(A, B); }
	bool BotOdds(float P) { return FMath::FRand() < P; }
}

// ---------------- Vida del controlador ----------------
AMW19BotController::AMW19BotController()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AMW19BotController::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (GetNetMode() != NM_Client && IsValid(this)) InitPlayerState();
	Seed = FMath::FRandRange(0.f, 1000.f);
}

void AMW19BotController::SetSkill(int32 InSkill)
{
	Skill = FMath::Clamp(InSkill, 0, 3);
	// Cada uno juega distinto dentro de la misma dificultad.
	Bold = FMath::FRandRange(0.2f, 1.f);
	Hurry = FMath::FRandRange(0.45f, 1.f);
	HeadLove = FMath::FRandRange(0.05f, 0.2f) + 0.12f * Skill;
	bCamper = BotOdds(0.2f); // bot.gsc: uno que se queda por cada cuatro que recorren
}

AMW19Character* AMW19BotController::Me() const { return Cast<AMW19Character>(GetPawn()); }
AMW19GameMode* AMW19BotController::Match() const { return AMW19GameMode::Get(this); }
double AMW19BotController::Now() const { return GetWorld()->GetTimeSeconds(); }
FVector AMW19BotController::Feet() const { const APawn* P = GetPawn(); return P ? P->GetNavAgentLocation() : FVector::ZeroVector; }

void AMW19BotController::Forget()
{
	Contacts.Reset();
	Target = nullptr;
	StopMoving();
	TurnVel = AimError = Tremor = FVector2D::ZeroVector;
	TrackVel = FVector::ZeroVector;
	AlertFrom = AlertUntil = -100.0;
	bTrigger = bAiming = bThrowing = bOnTarget = bMoving = bArrive = bLow = bSpotOpen = false;
	bStill = false;
	StuckSince = -1.0;
	StuckTries = 0;
	Strafe = 0.f;
}

void AMW19BotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Forget();
	AMW19Character* C = Cast<AMW19Character>(InPawn);
	if (!C) return;
	const double T = Now();
	Mode = EMode::Roam;
	ModeSince = LastSense = T;
	NextSense = T + BotSecs(0.0, 0.1);
	NextThink = T + BotSecs(0.05, 0.35);
	NextThrow = T + BotSecs(4.0, 14.0);
	NextGlance = T + BotSecs(1.0, 4.0);
	GlanceUntil = HoldUntil = NextPath = NextBurst = NextMelee = NextSwitch = NextSemi = StrafeUntil = DodgeUntil = 0.0;
	C->RespawnDelay = FMath::FRandRange(3.5f, 5.5f);
	// Sus brazos de primera persona no los ve nadie, pero su animación marca cuánto tardan la recarga y el cambio de arma.
	if (C->FirstPersonArmsMesh) C->FirstPersonArmsMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
}

void AMW19BotController::OnUnPossess()
{
	Super::OnUnPossess();
	Forget();
}

void AMW19BotController::SetMode(EMode M)
{
	if (Mode == M) return;
	Mode = M;
	ModeSince = Now();
	if (CVarBotLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[BOT] %s"), *Describe());
}

FString AMW19BotController::Describe() const
{
	static const TCHAR* Names[] = { TEXT("recorre"), TEXT("tirotea"), TEXT("busca"), TEXT("se cubre"), TEXT("espera") };
	const AMW19Character* C = Me();
	const APlayerState* Foe = Target.IsValid() ? Target->GetPlayerState() : nullptr;
	return FString::Printf(TEXT("%s %s%s%s (vida %.0f)"), PlayerState ? *PlayerState->GetPlayerName() : TEXT("?"), Names[(int32)Mode], Foe ? TEXT(" a ") : TEXT(""),
		Foe ? *Foe->GetPlayerName() : TEXT(""), C ? C->Health : 0.f);
}

void AMW19BotController::ReleaseAll()
{
	SetTrigger(false);
	SetAiming(false);
	AMW19Character* C = Me();
	if (bThrowing && C) { C->CancelEquipment(); C->ReleaseEquipment(ThrowSlot); }
	bThrowing = false;
	StopMoving();
	if (bMoving && C) C->Input_MoveReleased();
	bMoving = false;
}

void AMW19BotController::Tick(float Dt)
{
	Super::Tick(Dt);
	AMW19Character* C = Me();
	if (!C || C->IsDead()) return;
	if (CVarBots.GetValueOnGameThread() == 0 || C->IsMatchFrozen())
	{
		ReleaseAll();
		NextThink = Now() + BotSecs(0.05, 0.4); // al largar no arrancan todos en el mismo cuadro
		return;
	}
	if (Now() >= NextSense)
	{
		Sense();
		PickTarget();
		LastSense = Now();
		NextSense = Now() + 0.1;
	}
	if (Now() >= NextThink)
	{
		Think();
		NextThink = Now() + 0.2;
	}
	Look(Dt);
	Shoot(Dt);
	Move(Dt);

	if (CVarBotDebug.GetValueOnGameThread() != 0)
	{
		const UWorld* W = GetWorld();
		const FColor K = Mode == EMode::Fight ? FColor::Red : Mode == EMode::Hunt ? FColor::Orange : Mode == EMode::Cover ? FColor::Blue : FColor::Green;
		FVector A = Feet() + FVector(0.f, 0.f, 20.f);
		for (int32 i = PathIndex; i < Path.Num(); ++i)
		{
			const FVector B = Path[i] + FVector(0.f, 0.f, 20.f);
			DrawDebugLine(W, A, B, K, false, -1.f, 0, 3.f);
			A = B;
		}
		if (const FContact* T = TargetContact()) DrawDebugLine(W, C->GetPawnViewLocation(), T->At, T->bVisible ? FColor::Red : FColor::Yellow, false, -1.f, 0, 1.f);
		DrawDebugString(W, FVector(0.f, 0.f, 110.f), Describe(), C, K, 0.f, true);
	}
}

// ---------------- Ver y oír ----------------
AMW19BotController::FContact& AMW19BotController::ContactOf(AMW19Character* C)
{
	if (FContact* K = Contacts.FindByPredicate([C](const FContact& X) { return X.Who == C; })) return *K;
	FContact& K = Contacts.AddDefaulted_GetRef();
	K.Who = C;
	return K;
}

AMW19BotController::FContact* AMW19BotController::TargetContact()
{
	return Target.IsValid() ? Contacts.FindByPredicate([this](const FContact& X) { return X.Who == Target; }) : nullptr;
}

bool AMW19BotController::CanSee(const AMW19Character& O, const FVector& Eye, bool& bHeadOnly) const
{
	const UWorld* W = GetWorld();
	const FVector Head = BotBone(O, TEXT("j_head"), 65.f), Chest = BotBone(O, TEXT("j_spine4"), 30.f);
	const bool bHead = !BotWall(W, Eye, Head), bChest = !BotWall(W, Eye, Chest);
	if (!bHead && !bChest && BotWall(W, Eye, BotBone(O, TEXT("j_mainroot"), -5.f))) return false;
	bHeadOnly = bHead && !bChest;
	return AMW19Grenade::SmokeBetween(W, Eye, Chest) < 0.5f;
}

void AMW19BotController::Sense()
{
	AMW19Character* C = Me();
	const FBotSkill& S = GBotSkill[Skill];
	const float Dt = static_cast<float>(FMath::Clamp(Now() - LastSense, 0.0, 0.3));
	const FVector Eye = C->GetPawnViewLocation(), View = GetControlRotation().Vector();
	const bool bBlind = C->GetFlashView() > 0.25f || C->GetStunView() > 0.6f;
	const bool bAlert = Now() < AlertUntil || Target.IsValid();
	Contacts.RemoveAll([](const FContact& K) { return !K.Who.IsValid() || K.Who->IsDead(); });
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		AMW19Character* O = *It;
		if (O == C || O->IsDead() || !O->GetController() || !AMW19GameState::AreEnemies(C, O)) continue;
		const FVector To = O->GetActorLocation() - Eye;
		const float Dist = static_cast<float>(To.Size()), Speed = static_cast<float>(O->GetVelocity().Size2D());
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To.GetSafeNormal(), View)), -1.f, 1.f)));
		const float Half = S.HalfFov + (bAlert ? 20.f : 0.f);
		{
			FContact& K = ContactOf(O);
			bool bHeadOnly = false;
			K.bVisible = !bBlind && Dist < BotSightCm && (Angle < Half || Dist < 120.f) && CanSee(*O, Eye, bHeadOnly);
			K.bHeadOnly = bHeadOnly;
			if (K.bVisible)
			{
				// De frente, cerca y en movimiento se nota antes; de reojo, lejos o asomando la cabeza, después.
				const float Center = 1.f - 0.6f * FMath::SmoothStep(8.f, Half, Angle), Near = FMath::Clamp(1.15f - Dist / 9000.f, 0.3f, 1.f);
				const float Moves = Speed > 250.f ? 1.15f : 0.85f, Fresh = Now() - K.SeenAt < 3.0 ? 2.2f : bAlert ? 1.25f : 1.f;
				K.Notice = FMath::Min(K.Notice + Dt * Center * Near * Moves * Fresh * (bHeadOnly ? 0.6f : 1.f) / S.React, 1.f);
				if (K.Known()) { K.At = O->GetActorLocation(); K.Vel = O->GetVelocity(); K.SeenAt = Now(); }
				continue;
			}
			if (!K.Known()) K.Notice = FMath::Max(K.Notice - Dt * 0.5f, 0.f);
			else if (Now() - K.SeenAt > BotMemory) K.Notice = 0.f;
		}
		// Los pasos de uno que corre cerca.
		if (Dist < BotStepHearCm && Speed > 520.f && Now() > AlertUntil - 1.5 && O->GetCharacterMovement() && !O->GetCharacterMovement()->IsFalling()) HearNoise(O->GetActorLocation(), O, BotStepHearCm);
	}
}

void AMW19BotController::HearNoise(const FVector& Where, AActor* Maker, float ReachCm)
{
	const AMW19Character* C = Me();
	if (!C || C->IsDead() || Maker == C) return;
	AMW19Character* M = Cast<AMW19Character>(Maker);
	if (M && !AMW19GameState::AreEnemies(C, M)) return;
	const float D = BotDist(Where, C->GetActorLocation());
	if (D > ReachCm) return;
	FContact* K = M ? &ContactOf(M) : nullptr;
	if (K && K->bVisible) return;
	// De oído se sabe para qué lado, no el punto exacto.
	const float Off = D * (0.16f - 0.035f * Skill);
	const FVector Guess = Where + FVector(FMath::FRandRange(-Off, Off), FMath::FRandRange(-Off, Off), 0.f);
	if (Now() > AlertUntil - 2.0)
	{
		AlertAt = Guess;
		AlertFrom = FMath::Max(AlertFrom, Now() + GBotSkill[Skill].React * 0.6);
		AlertUntil = Now() + 3.0;
	}
	if (!K || D > 3500.f) return;
	K->At = Guess;
	K->Vel = FVector::ZeroVector;
	if (K->Known()) K->SeenAt = FMath::Max(K->SeenAt, Now() - 1.5);
	else
	{
		K->Notice = FMath::Max(K->Notice, 0.35f);
		// Uno que tira cerca: los más decididos lo van a buscar.
		if (D < 2400.f && BotOdds(Bold * 0.12f)) { K->Notice = 1.f; K->SeenAt = Now() - 1.0; }
	}
}

void AMW19BotController::NotifyDamaged(APawn* From, const FVector& Where, float Damage)
{
	const AMW19Character* C = Me();
	if (!C || C->IsDead()) return;
	const float Off = 60.f + BotDist(Where, C->GetActorLocation()) * 0.05f;
	AlertAt = Where + FVector(FMath::FRandRange(-Off, Off), FMath::FRandRange(-Off, Off), 0.f);
	AlertFrom = Now() + GBotSkill[Skill].React * 0.5;
	AlertUntil = Now() + 3.0;
	if (AMW19Character* M = Cast<AMW19Character>(From); M && M != C && AMW19GameState::AreEnemies(C, M))
	{
		FContact& K = ContactOf(M);
		K.Notice = FMath::Max(K.Notice, 0.7f);
		if (!K.bVisible) { K.At = AlertAt; K.Vel = FVector::ZeroVector; }
	}
	// El golpe le mueve la mira.
	const float Kick = FMath::Clamp(Damage / 40.f, 0.2f, 1.f) * GBotSkill[Skill].Miss * 0.35f;
	AimError += FVector2D(FMath::FRandRange(-Kick, Kick), FMath::FRandRange(-Kick, Kick));
}

void AMW19BotController::PickTarget()
{
	const AMW19Character* C = Me();
	const FContact* Pick = nullptr;
	float Best = 1e9f;
	for (const FContact& K : Contacts)
	{
		if (!K.Known()) continue;
		float Score = BotDist(K.At, C->GetActorLocation());
		if (!K.bVisible) Score += 1500.f + 900.f * static_cast<float>(Now() - K.SeenAt);
		if (K.Who == Target) Score -= 700.f;
		if (Score < Best) { Best = Score; Pick = &K; }
	}
	AMW19Character* New = Pick ? Pick->Who.Get() : nullptr;
	if (New == Target.Get()) return;
	Target = New;
	TargetSince = Now();
	bOnTarget = bSpotOpen = false;
	if (!New) return;
	// Cuanto más lejos tiene que llevar la mira, más se pasa.
	const FBotSkill& S = GBotSkill[Skill];
	const float Far = FMath::Clamp(FMath::Abs(BotTurn(GetControlRotation().Yaw, (Pick->At - C->GetPawnViewLocation()).Rotation().Yaw)) / 60.f, 0.35f, 1.6f);
	const float Dir = FMath::FRandRange(0.f, UE_TWO_PI), Size = S.Miss * Far * FMath::FRandRange(0.6f, 1.3f);
	AimError = FVector2D(FMath::Cos(Dir) * Size, FMath::Sin(Dir) * Size * 0.6f);
	TrackVel = Pick->Vel;
	bAimHead = BotOdds(HeadLove);
	NextBurst = Now();
	if (CVarBotLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[BOT] %s: a %.1f m, %s"), *Describe(), BotDist(Pick->At, C->GetActorLocation()) / 100.f, Pick->bVisible ? TEXT("lo ve") : TEXT("lo recuerda"));
}

// ---------------- Decidir ----------------
void AMW19BotController::Think()
{
	AMW19Character* C = Me();
	const FContact* T = TargetContact();
	if (bThrowing) return;
	bSpotOpen = T && !T->bVisible && !BotWall(GetWorld(), C->GetPawnViewLocation(), T->At + FVector(0.f, 0.f, 40.f));
	if (FleeGrenade()) return;
	ThinkWeapon(T);
	const UMW19WeaponComponent* W = C->WeaponComponent;
	const bool bMelee = C->IsHoldingMelee();
	const bool bHurt = C->Health < 45.f + 15.f * (1.f - Bold), bHealed = C->Health > 85.f;
	const bool bDry = W && !bMelee && (W->IsReloading() || W->IsMagazineEmpty());

	if (Mode == EMode::Cover)
	{
		// A resguardo hasta curarse o terminar de recargar, con un tope.
		const bool bDone = (bHealed && !bDry) || Now() - ModeSince > 7.0 || (T && T->bVisible && !HasPath() && !bDry);
		if (!bDone) return;
		StopMoving();
		SetMode(T ? EMode::Hold : EMode::Roam);
		HoldUntil = Now();
	}
	if (T && (T->bVisible || Now() - T->SeenAt < 0.7))
	{
		const float Dist = BotDist(T->At, C->GetActorLocation());
		FVector Spot;
		// Mal parado y con dónde meterse, se va. Los más decididos se quedan.
		if ((bDry ? Dist > 500.f : bHurt) && BotOdds((bDry ? 0.5f : 0.22f) * (1.3f - Bold)) && FindCover(T->At + FVector(0.f, 0.f, 60.f), Spot) && GoTo(Spot, true))
		{
			SetMode(EMode::Cover);
			return;
		}
		if (Mode != EMode::Fight) { StopMoving(); StrafeUntil = 0.0; bLow = false; }
		SetMode(EMode::Fight);
		if (!T->bVisible) return;
		if (TryKnife(*T)) return;
		// Fuera del alcance cómodo de su arma, se acerca mientras pelea.
		const UWeaponReceiverDataAsset* Gun = C->GetActiveWeaponData();
		const float Close = bMelee ? 60.f : Gun && Gun->WeaponClass == EMW19WeaponClass::SMG ? 1400.f : 2800.f;
		if (Dist > Close && (!HasPath() || Now() > NextPath)) { GoTo(T->At, bMelee); NextPath = Now() + (bMelee ? 0.4 : 1.2); }
		else if (Dist < Close * 0.8f) StopMoving();
		return;
	}
	if (T)
	{
		if (TryThrow(*T)) return;
		// Lo perdió de vista: va a donde lo vio. El que se queda y el cauteloso esperan un poco a que asome.
		const float Wait = bCamper ? 4.f : (1.f - Bold) * 1.6f;
		if (Now() - T->SeenAt < Wait && Mode != EMode::Hunt && !bMelee) { StopMoving(); SetMode(EMode::Hold); HoldUntil = Now() + 0.4; return; }
		const float Dist = static_cast<float>(FVector::Dist2D(T->At, Feet()));
		if (Mode == EMode::Hunt && Dist < 250.f)
		{
			// Ya está ahí y no lo encontró.
			if (FContact* K = TargetContact()) K->Notice = 0.f;
			Target = nullptr;
			StopMoving();
			bArrive = true;
			SetMode(EMode::Roam);
			return;
		}
		const bool bMoved = HasPath() && FVector::Dist2D(Path.Last(), T->At) > 700.f;
		if (Mode != EMode::Hunt || ((!HasPath() || bMoved) && Now() > NextPath))
		{
			SetMode(EMode::Hunt);
			GoTo(T->At + T->Vel.GetClampedToMaxSize2D(450.f), Dist > 1300.f && BotOdds(Hurry));
			NextPath = Now() + 1.0;
		}
		return;
	}
	ThinkRoam();
}

void AMW19BotController::ThinkWeapon(const FContact* T)
{
	AMW19Character* C = Me();
	UMW19WeaponComponent* W = C->WeaponComponent;
	if (!W || C->IsSwitchingWeapon() || C->IsUsingEquipment() || C->IsMeleeing()) return;
	const bool bSees = T && T->bVisible;
	const float Dist = T ? BotDist(T->At, C->GetActorLocation()) : 1e9f;
	auto SlotAmmo = [C](int32 i)
	{
		const FMW19WeaponSlot S = C->GetWeaponSlot(i);
		return !S.HasWeapon() ? 0 : S.AmmoInMagazine < 0 ? 30 : S.AmmoInMagazine + FMath::Max(S.ReserveAmmo, 0);
	};
	if (C->IsHoldingMelee())
	{
		// Vuelve al arma de fuego si tiene con qué.
		const int32 Back = SlotAmmo(0) > 0 ? 0 : SlotAmmo(1) > 0 ? 1 : INDEX_NONE;
		if (Now() > NextSwitch && Back != INDEX_NONE) { C->RequestSwitchWeapon(Back); NextSwitch = Now() + 2.0; }
		return;
	}
	const int32 Other = C->GetActiveWeaponSlot() == 0 ? 1 : 0;
	const float Full = W->GetMagazineCapacity() > 0 ? static_cast<float>(W->GetAmmoInMagazine()) / W->GetMagazineCapacity() : 1.f;
	if (W->IsMagazineEmpty() && Now() > NextSwitch)
	{
		// Sin balas con uno encima saca la otra; sin reserva, la otra o el cuchillo.
		const bool bNone = !W->CanReload() && !W->IsReloading();
		if ((bNone || (bSees && Dist < 1500.f && Skill > 0 && BotOdds(0.35f))) && SlotAmmo(Other) > 0) { C->RequestSwitchWeapon(Other); NextSwitch = Now() + 3.0; return; }
		if (bNone) { C->RequestSwitchWeapon(AMW19Character::MeleeWeaponSlot); NextSwitch = Now() + 3.0; return; }
	}
	if (W->IsReloading() || !W->CanReload() || bTrigger) return;
	const double Quiet = T ? Now() - T->SeenAt : 10.0;
	const bool bCalm = !bSees && ((Full < 0.35f && Quiet > 0.6) || (Full < 0.7f && Quiet > 2.5) || (Full < 0.95f && Quiet > 5.0 && Now() > AlertUntil));
	if (W->IsMagazineEmpty() || bCalm) C->RequestReload();
}

void AMW19BotController::ThinkRoam()
{
	const AMW19GameMode* G = Match();
	const FBotSkill& S = GBotSkill[Skill];
	if (Mode == EMode::Hold)
	{
		if (Now() < HoldUntil) return;
		SetMode(EMode::Roam);
	}
	if (Mode != EMode::Roam) { StopMoving(); SetMode(EMode::Roam); }
	if (HasPath() || Now() < NextPath || !G) return;
	bLow = false;
	if (bArrive)
	{
		// Llegó: mira un poco antes de seguir. El que se queda, un buen rato y a veces agachado.
		bArrive = false;
		SetMode(EMode::Hold);
		HoldUntil = Now() + (bCamper ? BotSecs(7.0, 18.0) : BotOdds(S.Rest) ? S.Stay * BotSecs(0.4, 1.6) : 0.15);
		bLow = bCamper && FMath::RandBool();
		NextGlance = Now();
		return;
	}
	const FVector Here = Feet();
	const TArray<FVector>& All = G->GetRoamPoints();
	if (All.Num() == 0) return;
	FVector Goal = All[FMath::RandHelper(All.Num())];
	const TArray<AMW19GameMode::FHotSpot>& Hot = G->GetHotSpots();
	bool bHot = false;
	if (BotOdds(S.Hot))
	{
		// Donde se está peleando.
		TArray<int32> Ok;
		for (int32 i = 0; i < Hot.Num(); ++i) if (Now() - Hot[i].Time < 12.0 && FVector::Dist(Hot[i].Where, Here) > 1200.f) Ok.Add(i);
		if (Ok.Num()) { Goal = Hot[Ok[FMath::RandHelper(Ok.Num())]].Where; bHot = true; }
	}
	if (!bHot)
	{
		// Para el lado de los otros, pero cada uno por su lugar: de unos cuantos puntos, el que deja más cerca de donde andan y adonde no va ya un compañero.
		FVector Foes = FVector::ZeroVector;
		TArray<FVector, TInlineAllocator<16>> Mates;
		int32 N = 0;
		for (FMW19Characters It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || !It->GetController() || *It == GetPawn()) continue;
			if (AMW19GameState::AreEnemies(GetPawn(), *It)) { Foes += It->GetActorLocation(); ++N; }
			else
			{
				const AMW19BotController* B = Cast<AMW19BotController>(It->GetController());
				Mates.Add(B && B->HasPath() ? B->Path.Last() : It->GetActorLocation());
			}
		}
		if (N) Foes /= N;
		float Best = 1e9f;
		for (int32 i = 0; i < 10; ++i)
		{
			const FVector& P = All[FMath::RandHelper(All.Num())];
			const float D = BotDist(P, Here);
			if (D < 1500.f) continue;
			float Score = (N ? BotDist(P, Foes) * S.Push : 0.f) + FMath::FRandRange(0.f, 3000.f) + FMath::Max(D - 6000.f, 0.f);
			for (const FVector& M : Mates) Score += 2500.f * FMath::Max(1.f - BotDist(P, M) / 2500.f, 0.f);
			if (Score < Best) { Best = Score; Goal = P; }
		}
	}
	bArrive = GoTo(Goal, BotOdds(Hurry * S.Run));
	if (!bArrive) NextPath = Now() + 0.3;
}

bool AMW19BotController::FleeGrenade()
{
	const AMW19Character* C = Me();
	for (TActorIterator<AMW19Grenade> It(GetWorld()); It; ++It)
	{
		const UMW19EquipmentDataAsset* D = It->IsDanger() ? It->GetItem() : nullptr;
		if (!D || FVector::Dist(It->GetSimLocation(), C->GetActorLocation()) > D->DamageRadius * 0.8f) continue;
		if (Skill == 0 && BotOdds(0.7f)) continue; // a veces ni la ve
		if (Mode == EMode::Cover && HasPath()) return true;
		if (BotWall(GetWorld(), It->GetSimLocation() + FVector(0.f, 0.f, 20.f), C->GetPawnViewLocation())) continue;
		FVector Spot;
		if (!FindCover(It->GetSimLocation() + FVector(0.f, 0.f, 30.f), Spot)) Spot = Feet() + (Feet() - It->GetSimLocation()).GetSafeNormal2D() * 700.f;
		if (!GoTo(Spot, true)) continue;
		SetMode(EMode::Cover);
		return true;
	}
	return false;
}

bool AMW19BotController::FindCover(const FVector& Threat, FVector& Out) const
{
	const AMW19GameMode* G = Match();
	const int32 N = G ? G->GetRoamPoints().Num() : 0;
	const FVector Here = Feet();
	float Best = 1e9f;
	int32 Traces = 0;
	const int32 From = N ? FMath::RandHelper(N) : 0;
	for (int32 i = 0; i < N && Traces < 16; ++i)
	{
		const FVector& P = G->GetRoamPoints()[(From + i) % N];
		const float D = BotDist(P, Here);
		if (D < 250.f || D > 1700.f || D >= Best || FMath::Abs(P.Z - Here.Z) > 250.f || FVector::Dist(P, Threat) < 500.f) continue;
		if (FVector::DotProduct((P - Here).GetSafeNormal2D(), (Threat - Here).GetSafeNormal2D()) > 0.6f) continue; // no para el lado del que tira
		++Traces;
		if (BotWall(GetWorld(), Threat, P + FVector(0.f, 0.f, 120.f))) { Best = D; Out = P; }
	}
	return Best < 1e9f;
}

// ---------------- Granadas ----------------
bool AMW19BotController::SolveThrow(const UMW19EquipmentDataAsset& Item, const FVector& From, const FVector& To, FRotator& Out) const
{
	// Las mismas cuentas que MW19Grenade.cpp: prueba alturas de tiro y se queda con la que cae más cerca sin chocar antes.
	const float Yaw = static_cast<float>((To - From).Rotation().Yaw);
	const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
	const FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19BotThrow), false);
	float Best = 350.f;
	for (float Pitch = -10.f; Pitch <= 45.f; Pitch += 3.f)
	{
		constexpr float H = 0.06f;
		const FRotator R(Pitch, Yaw, 0.f);
		FVector P = From, V = R.Vector() * Item.ThrowSpeed + FRotationMatrix(R).GetUnitAxis(EAxis::Z) * Item.ThrowUp;
		for (int32 i = 0; i < 28; ++i)
		{
			const FVector N = P + V * H - FVector(0.f, 0.f, 0.5f * Item.Gravity * H * H);
			V.Z -= Item.Gravity * H;
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByObjectType(Hit, P, N, Walls, Q))
			{
				const float Miss = BotDist(Hit.ImpactPoint, To);
				if (Miss < Best) { Best = Miss; Out = R; }
				break;
			}
			P = N;
		}
	}
	return Best < 350.f;
}

bool AMW19BotController::StartThrow(EMW19EquipmentSlot Slot, const FRotator& Aim, float Hold)
{
	AMW19Character* C = Me();
	ThrowAim = Aim;
	ThrowSlot = Slot;
	ThrowSince = Now();
	ThrowHold = Hold;
	bThrowing = true;
	bThrowReady = false;
	SetTrigger(false);
	SetAiming(false);
	StopMoving();
	C->RequestEquipment(Slot);
	NextThrow = Now() + BotSecs(9.0, 20.0);
	if (CVarBotLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[BOT] %s: tira %s"), *Describe(), *GetNameSafe(C->GetEquipment(Slot)));
	return true;
}

bool AMW19BotController::TryThrow(const FContact& T)
{
	AMW19Character* C = Me();
	if (Now() < NextThrow || CVarBotFire.GetValueOnGameThread() == 0 || C->IsUsingEquipment() || C->IsMeleeing() || C->IsSwitchingWeapon()) return false;
	const float Dist = BotDist(T.At, C->GetActorLocation());
	const double Ago = Now() - T.SeenAt;
	if (Ago < 0.5 || Ago > 5.0 || Dist < 900.f || Dist > 2800.f) return false; // solo a uno que se escondió hace poco
	NextThrow = Now() + BotSecs(2.0, 4.0);
	const FBotSkill& S = GBotSkill[Skill];
	if (!BotOdds(S.Nade)) return false;
	// Ningún compañero cerca de donde va a caer.
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		if (*It != C && !It->IsDead() && !AMW19GameState::AreEnemies(C, *It) && FVector::Dist(It->GetActorLocation(), T.At) < 900.f) return false;
	}
	EMW19EquipmentSlot Slots[2] = { EMW19EquipmentSlot::Lethal, EMW19EquipmentSlot::Tactical };
	if (BotOdds(0.35f)) Swap(Slots[0], Slots[1]);
	for (const EMW19EquipmentSlot Slot : Slots)
	{
		const UMW19EquipmentDataAsset* D = C->GetEquipmentCount(Slot) > 0 ? C->GetEquipment(Slot) : nullptr;
		if (!D || D->Kind == EMW19EquipmentKind::ThrowingKnife || D->Kind == EMW19EquipmentKind::Smoke) continue;
		FRotator Aim;
		if (!SolveThrow(*D, C->GetPawnViewLocation(), T.At - FVector(0.f, 0.f, 80.f), Aim)) continue;
		Aim.Yaw += FMath::FRandRange(-0.5f, 0.5f) * S.Miss;
		Aim.Pitch += FMath::FRandRange(-0.5f, 0.5f) * S.Miss;
		// La de fragmentación se cocina un poco, más cuanto más sabe.
		return StartThrow(Slot, Aim, D->bCookable ? FMath::FRandRange(0.f, 0.35f) * Skill : 0.f);
	}
	return false;
}

bool AMW19BotController::TryKnife(const FContact& T)
{
	AMW19Character* C = Me();
	if (Now() < NextThrow || CVarBotFire.GetValueOnGameThread() == 0 || C->IsUsingEquipment() || C->IsMeleeing() || C->IsSwitchingWeapon()) return false;
	const UMW19EquipmentDataAsset* D = C->GetEquipmentCount(EMW19EquipmentSlot::Lethal) > 0 ? C->GetEquipment(EMW19EquipmentSlot::Lethal) : nullptr;
	const float Dist = BotDist(T.At, C->GetActorLocation());
	if (!D || D->Kind != EMW19EquipmentKind::ThrowingKnife || Dist < 400.f || Dist > 1500.f) return false;
	NextThrow = Now() + 1.0;
	const bool bDry = C->WeaponComponent && (C->WeaponComponent->IsMagazineEmpty() || C->WeaponComponent->IsReloading());
	return BotOdds(bDry ? 0.5f : 0.12f) && StartThrow(EMW19EquipmentSlot::Lethal, GetControlRotation(), 0.f);
}

// ---------------- Moverse ----------------
bool AMW19BotController::GoTo(const FVector& Where, bool bSprint)
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* Data = Nav ? Nav->GetDefaultNavDataInstance() : nullptr;
	FNavLocation End;
	if (!Data || !Data->ProjectPoint(Where, End, FVector(150.f, 150.f, 250.f))) return false;
	FPathFindingQuery Q(this, *Data, Feet(), End.Location);
	Q.SetAllowPartialPaths(true);
	const FPathFindingResult R = Nav->FindPathSync(Q);
	if (!R.IsSuccessful() || !R.Path.IsValid() || R.Path->GetPathPoints().Num() < 2) return false;
	Path.Reset();
	for (const FNavPathPoint& P : R.Path->GetPathPoints()) Path.Add(P.Location);
	PathIndex = 1;
	bSprintGoal = bSprint;
	StuckSince = -1.0;
	return true;
}

bool AMW19BotController::Walkable(const FVector& From, const FVector& To) const
{
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* Data = Nav ? Nav->GetDefaultNavDataInstance() : nullptr;
	FVector Hit;
	return Data && !Data->Raycast(From, To, Hit, Data->GetDefaultQueryFilter());
}

FVector AMW19BotController::LookAhead(float Cm) const
{
	FVector A = Feet();
	for (int32 i = PathIndex; i < Path.Num(); ++i)
	{
		const float L = BotDist(A, Path[i]);
		if (L >= Cm) return A + (Path[i] - A) * (Cm / FMath::Max(L, 1.f));
		Cm -= L;
		A = Path[i];
	}
	return A;
}

void AMW19BotController::Move(float Dt)
{
	AMW19Character* C = Me();
	UMW19MovementComponent* M = C->GetMW19Movement();
	if (!M) return;
	const FVector Here = Feet();
	const FContact* T = TargetContact();
	const bool bFight = Mode == EMode::Fight && !C->IsHoldingMelee();
	const bool bRunning = M->GetMovementState() == EMW19MovementState::Sprinting;
	FVector Dir = FVector::ZeroVector;

	while (HasPath())
	{
		const FVector To = Path[PathIndex] - Here;
		const bool bLast = PathIndex == Path.Num() - 1;
		const bool bPassed = PathIndex > 0 && To.Size2D() < 120.f && FVector::DotProduct(To.GetSafeNormal2D(), (Path[PathIndex] - Path[PathIndex - 1]).GetSafeNormal2D()) < -0.2f;
		if (To.Size2D() > (bLast ? 60.f : 42.f) && !bPassed) { Dir = To.GetSafeNormal2D(); break; }
		++PathIndex;
	}
	if (bFight && T)
	{
		// Se mueve de costado mientras tira y cambia de lado a destiempo; a lo lejos, más quieto y a veces agachado.
		const float Dist = BotDist(T->At, C->GetActorLocation());
		const FVector To = (T->At - Here).GetSafeNormal2D(), Side(-To.Y, To.X, 0.f);
		if (Now() > StrafeUntil)
		{
			const float Dodge = GBotSkill[Skill].Dodge * FMath::Clamp(1.4f - Dist / 4000.f, 0.25f, 1.f), Last = Strafe;
			Strafe = !BotOdds(Dodge) ? 0.f : Last != 0.f && BotOdds(0.75f) ? -Last : FMath::RandBool() ? 1.f : -1.f;
			if (Strafe != 0.f && !Walkable(Here, Here + Side * Strafe * 170.f)) Strafe = Walkable(Here, Here - Side * Strafe * 170.f) ? -Strafe : 0.f;
			StrafeUntil = Now() + BotSecs(0.35, 1.05);
			bLow = Strafe == 0.f && Dist > 1500.f && (bLow || BotOdds(0.15f));
		}
		else if (Strafe != 0.f && !Walkable(Here, Here + Side * Strafe * 60.f)) { Strafe = 0.f; StrafeUntil = FMath::Min(StrafeUntil, Now() + 0.15); }
		Dir = (Dir * 0.7f + Side * Strafe).GetClampedToMaxSize(1.f);
	}
	if (bThrowing) Dir = FVector::ZeroVector;
	if (Now() < DodgeUntil) Dir = DodgeDir;
	if (!Dir.IsNearlyZero() && !bFight) bLow = false;
	if (bLow != static_cast<bool>(C->bIsCrouched) && !M->IsProne() && M->GetMovementState() == EMW19MovementState::None) { if (bLow) C->Crouch(); else C->UnCrouch(); }

	// No se encima con otros.
	if (!Dir.IsNearlyZero())
	{
		for (FMW19Characters It(GetWorld()); It; ++It)
		{
			if (*It == C || It->IsDead()) continue;
			const FVector To = It->GetActorLocation() - C->GetActorLocation();
			if (To.SizeSquared2D() > 120.f * 120.f || FMath::Abs(To.Z) > 150.f || FVector::DotProduct(To.GetSafeNormal2D(), Dir) < 0.2f) continue;
			const FVector Side(-Dir.Y, Dir.X, 0.f);
			Dir = (Dir + Side * (FVector::DotProduct(Side, To) > 0.f ? -0.8f : 0.8f)).GetSafeNormal2D();
			break;
		}
	}
	auto StopRun = [&]
	{
		M->StopSprint();
		if (C->WeaponComponent) C->WeaponComponent->NotifySprintEnded();
	};
	if (Dir.IsNearlyZero())
	{
		if (bMoving) C->Input_MoveReleased();
		bMoving = false;
		StuckSince = -1.0;
		if (bRunning) StopRun();
		return;
	}
	bMoving = true;
	const FVector L = FRotator(0.f, GetControlRotation().Yaw, 0.f).UnrotateVector(Dir);
	C->Input_Move(FInputActionValue(FVector2D(L.Y, L.X)));

	// Esprinta en los tramos largos, mirando para donde va y sin nadie a la vista.
	const float Left = HasPath() ? static_cast<float>(FVector::Dist2D(Path.Last(), Here)) : 0.f;
	const bool bWant = bSprintGoal && !bFight && !bAiming && !bTrigger && !bThrowing && !C->IsUsingEquipment();
	if (!bRunning && bWant && L.X > 0.6f && Left > (Mode == EMode::Hunt ? 900.f : 250.f))
	{
		if (C->bIsCrouched) C->UnCrouch();
		M->StartSprint();
	}
	else if (bRunning && (!bWant || L.X < 0.3f || (Mode == EMode::Hunt && Left < 700.f))) StopRun();

	// Trabado: salta o trepa, después se corre a un costado, después busca otro camino.
	if (StuckSince < 0.0 || FVector::Dist2D(Here, StuckAt) > 45.f)
	{
		StuckSince = Now();
		StuckAt = Here;
		if (Now() > DodgeUntil + 1.0) StuckTries = 0;
	}
	else if (Now() - StuckSince > 0.55 && HasPath() && !C->IsMantling())
	{
		StuckSince = Now();
		++StuckTries;
		if (StuckTries == 1) C->Input_JumpOrMantle();
		else if (StuckTries <= 3)
		{
			const FVector Side(-Dir.Y, Dir.X, 0.f);
			DodgeDir = (Side * (StuckTries == 2 ? 1.f : -1.f) - Dir * 0.35f).GetSafeNormal2D();
			DodgeUntil = Now() + 0.45;
		}
		else
		{
			StopMoving();
			bArrive = false;
			StuckTries = 0;
			NextPath = 0.0;
			if (Mode == EMode::Hunt || Mode == EMode::Cover) SetMode(EMode::Roam);
		}
		if (CVarBotLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[BOT] %s: trabado en %s, intento %d"), *Describe(), *Here.ToCompactString(), StuckTries);
	}
}

// ---------------- Mirar ----------------
void AMW19BotController::Look(float Dt)
{
	AMW19Character* C = Me();
	const FBotSkill& S = GBotSkill[Skill];
	// Adonde quiere apuntar es lo que lleva el resorte; el temblor va encima y no lo corrige.
	const FRotator Cur = GetControlRotation() - FRotator(Tremor.Y, Tremor.X, 0.0);
	Tremor = FVector2D::ZeroVector;
	const FVector Eye = C->FirstPersonCamera ? C->FirstPersonCamera->GetComponentLocation() : C->GetPawnViewLocation();
	const FContact* T = TargetContact();
	const float Time = static_cast<float>(Now());
	FRotator Want(0.f, Cur.Yaw, 0.f);
	FVector2D Feed = FVector2D::ZeroVector; // grados/s a los que se corre lo que mira
	float Snap = 5.5f, Max = 220.f;
	bOnTarget = false;
	const bool bWasStill = bStill;
	bStill = false;

	if (bThrowing)
	{
		if (T && T->bVisible && ThrowSlot == EMW19EquipmentSlot::Lethal)
		{
			// El cuchillo va derecho al que ve: compensa la caída y lo que el otro camina mientras vuela.
			if (const UMW19EquipmentDataAsset* D = C->GetEquipment(ThrowSlot); D && D->Kind == EMW19EquipmentKind::ThrowingKnife)
			{
				const float Fly = BotDist(T->At, Eye) / FMath::Max(D->ThrowSpeed, 100.f);
				const FVector At = BotBone(*Target, TEXT("j_spine4"), 30.f) + Target->GetVelocity() * (Fly * S.Lead) + FVector(0.f, 0.f, 0.5f * D->Gravity * Fly * Fly - D->ThrowUp * Fly);
				ThrowAim = (At - Eye).Rotation();
			}
		}
		Want = ThrowAim;
		Snap = S.Snap;
		Max = S.TurnMax;
	}
	else if (T && (T->bVisible || (Mode == EMode::Fight && Now() - T->SeenAt < 0.7)))
	{
		const AMW19Character& O = *Target;
		const bool bHead = T->bHeadOnly || bAimHead;
		// Sigue al cuerpo con atraso y compensa una parte; cuando el otro cambia de dirección, se pasa.
		const FVector Vel = O.GetVelocity();
		TrackVel += (Vel - TrackVel) * (1.f - FMath::Exp(-Dt / FMath::Max(S.Lag * 1.6f, 0.01f)));
		FVector At = T->bVisible ? BotBone(O, bHead ? TEXT("j_head") : TEXT("j_spine4"), bHead ? 65.f : 30.f) : T->At + FVector(0.f, 0.f, 30.f);
		const float Dist = BotDist(At, Eye);
		if (T->bVisible)
		{
			const float Bullet = C->CurrentWeapon ? FMath::Max(C->CurrentWeapon->GetAggregatedStats().Full.BulletVelocity, 300.f) * 100.f : 70000.f;
			At += TrackVel * (S.Lag * S.Lead + Dist / Bullet) - Vel * S.Lag;
			const FVector Rel = TrackVel - C->GetVelocity(), Fwd = (At - Eye).GetSafeNormal(), Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
			Feed = FVector2D(FVector::DotProduct(Rel, Right), FVector::DotProduct(Rel, FVector::CrossProduct(Fwd, Right))) * FMath::RadiansToDegrees(1.f / FMath::Max(Dist, 150.f));
		}
		AimError *= FMath::Exp(-1.1f * Dt / S.Settle);
		// La mira nunca queda clavada: se va más al moverse, al aturdirse y con la ráfaga larga, que además la levanta.
		const float Held = bTrigger ? FMath::Min(static_cast<float>(Now() - BurstSince) / 0.45f, 1.6f) : 0.f;
		const float Loose = S.Shake * (1.f + 0.45f * FMath::Clamp(static_cast<float>(C->GetVelocity().Size2D()) / 450.f, 0.f, 1.3f) + 0.3f * Held + 3.f * C->GetStunView() + 4.f * C->GetFlashView());
		// PerlinNoise1D se aparta 0,3 en promedio: por 3,3 da un desvío típico de 1.
		auto Wander = [Time](float From, float Hz) { return 3.3f * FMath::PerlinNoise1D(From + Time * Hz); };
		Tremor.X = Loose * (0.9f * Wander(Seed, 2.3f) + 0.45f * Wander(Seed + 300.f, 6.1f));
		Tremor.Y = Loose * (0.6f * Wander(Seed + 50.f, 2.1f) + 0.35f * Wander(Seed + 350.f, 5.7f) + 0.55f * Held);
		Want = (At - Eye).Rotation();
		Want.Yaw += AimError.X;
		Want.Pitch += AimError.Y;
		Snap = S.Snap;
		Max = S.TurnMax;
		// ¿La mira está sobre el cuerpo? (18 cm a cada lado del pecho; la cabeza, 11)
		const FRotator Real = (BotBone(O, bHead ? TEXT("j_head") : TEXT("j_spine4"), 30.f) - Eye).Rotation();
		const float Tol = FMath::RadiansToDegrees(FMath::Atan2(bHead ? 11.f : 18.f, FMath::Max(Dist, 60.f)));
		bOnTarget = T->bVisible && FMath::Abs(BotTurn(Cur.Yaw, Real.Yaw)) < Tol * 1.5f + 0.3f + 0.4f * S.Shake && FMath::Abs(BotTurn(Cur.Pitch, Real.Pitch)) < Tol * 1.8f + 0.4f + 0.4f * S.Shake;
	}
	else if (Now() >= AlertFrom && Now() < AlertUntil && !(Mode == EMode::Cover && HasPath()))
	{
		Want = (AlertAt + FVector(0.f, 0.f, 20.f) - Eye).Rotation();
		Want.Pitch = FMath::Clamp(Want.Pitch, -25.0, 25.0);
		Snap = S.Snap * 0.7f;
		Max = S.TurnMax * 0.8f;
	}
	else if (T && (bSpotOpen || !HasPath()) && !(Mode == EMode::Cover && HasPath()))
	{
		Want = (T->At + FVector(0.f, 0.f, 40.f) - Eye).Rotation(); // espera a que asome por donde se fue
	}
	else if (HasPath())
	{
		const FVector To = LookAhead(750.f) + FVector(0.f, 0.f, BotEyeCm) - Eye;
		if (To.Size2D() > 60.f) { Want = To.Rotation(); Want.Pitch = FMath::Clamp(Want.Pitch * 0.7, -25.0, 25.0); }
		// Una mirada al costado cada tanto.
		if (Now() > NextGlance)
		{
			GlanceYaw = FMath::FRandRange(18.f, 42.f) * (FMath::RandBool() ? 1.f : -1.f);
			if (BotWall(GetWorld(), Eye, Eye + FRotator(0.f, Want.Yaw + GlanceYaw, 0.f).Vector() * 350.f)) GlanceYaw = -GlanceYaw;
			GlanceUntil = Now() + BotSecs(0.3, 0.7);
			NextGlance = GlanceUntil + BotSecs(1.5, 5.0);
		}
		if (Now() < GlanceUntil) Want.Yaw += GlanceYaw;
	}
	else
	{
		// Parado: recorre con la vista lo que tiene alrededor, sin quedarse mirando una pared.
		bStill = true;
		if (!bWasStill) { RestYaw = static_cast<float>(Cur.Yaw); NextGlance = FMath::Min(NextGlance, Now() + 0.5); }
		if (Now() > NextGlance)
		{
			float Turn = FMath::FRandRange(25.f, 100.f) * (FMath::RandBool() ? 1.f : -1.f);
			for (int32 i = 0; i < 4 && BotWall(GetWorld(), Eye, Eye + FRotator(0.f, RestYaw + Turn, 0.f).Vector() * 350.f); ++i) Turn += 80.f;
			RestYaw += Turn;
			NextGlance = Now() + BotSecs(0.9, 2.8);
		}
		Want = FRotator(FMath::PerlinNoise1D(Seed + Time * 0.4f) * 4.f, RestYaw, 0.f);
		Snap = 4.f;
		Max = 160.f;
	}

	// Resorte críticamente amortiguado: arranca y frena suave, con un tope de velocidad.
	const float Stun = 1.f - 0.6f * C->GetStunView();
	Snap *= Stun;
	Max *= Stun;
	FVector2D Left(BotTurn(Cur.Yaw, Want.Yaw), BotTurn(Cur.Pitch, Want.Pitch)), Moved = FVector2D::ZeroVector;
	const float Step = FMath::Min(Dt, 0.05f);
	const int32 Sub = FMath::Max(1, FMath::CeilToInt(Step * Snap / 0.25f));
	for (int32 i = 0; i < Sub; ++i)
	{
		const float H = Step / Sub;
		TurnVel += (Left * Snap * Snap + (Feed - TurnVel) * 2.f * Snap) * H;
		if (TurnVel.SizeSquared() > Max * Max) TurnVel = TurnVel.GetSafeNormal() * Max;
		Left -= TurnVel * H;
		Moved += TurnVel * H;
	}
	SetControlRotation(FRotator(FMath::Clamp(FRotator::NormalizeAxis(Cur.Pitch) + Moved.Y + Tremor.Y, -85.0, 85.0), Cur.Yaw + Moved.X + Tremor.X, 0.0));
	C->FaceRotation(GetControlRotation(), Dt);

	if (bThrowing)
	{
		// Suelta cuando ya está mirando a donde va (o a los dos segundos y medio, pase lo que pase).
		const double Held = Now() - ThrowSince;
		if (!bThrowReady && ((Left.Size() < 2.5 && Held > 0.35 + ThrowHold) || Held > 2.5)) { C->ReleaseEquipment(ThrowSlot); bThrowReady = true; }
		if (Held > 0.3 && !C->IsUsingEquipment()) bThrowing = false;
	}
}

// ---------------- Disparar ----------------
void AMW19BotController::SetTrigger(bool bDown)
{
	AMW19Character* C = Me();
	if (!C) { bTrigger = false; return; }
	if (bDown && !bTrigger) C->Input_FireStarted();
	if (!bDown && bTrigger) C->Input_FireReleased();
	bTrigger = bDown;
	if (bDown) C->Input_Fire();
}

void AMW19BotController::SetAiming(bool bDown)
{
	AMW19Character* C = Me();
	if (!C) { bAiming = false; return; }
	if (bDown == bAiming) return;
	bAiming = bDown;
	if (bDown) C->Input_AimStart();
	else C->Input_AimStop();
}

void AMW19BotController::Shoot(float Dt)
{
	AMW19Character* C = Me();
	const FContact* T = TargetContact();
	UMW19WeaponComponent* W = C->WeaponComponent;
	const bool bBusy = bThrowing || C->IsUsingEquipment() || C->IsMeleeing() || C->IsSwitchingWeapon() || C->IsMantling();
	if (!T || !W || bBusy || CVarBotFire.GetValueOnGameThread() == 0) { SetTrigger(false); SetAiming(false); return; }
	const float Dist = BotDist(T->At, C->GetActorLocation());

	// Cuerpo a cuerpo: con el cuchillo, siempre; con el arma, si lo tiene encima y no puede tirar (o le sale).
	const bool bMelee = C->IsHoldingMelee();
	if (T->bVisible && Dist < (bMelee ? 190.f : 165.f) && Now() > NextMelee)
	{
		NextMelee = Now() + BotSecs(0.7, 1.3);
		if (bMelee || W->IsMagazineEmpty() || W->IsReloading() || BotOdds(0.3f))
		{
			SetTrigger(false);
			SetAiming(false);
			C->RequestMelee(false);
			return;
		}
	}
	if (bMelee) { SetTrigger(false); SetAiming(false); return; }

	const bool bRecent = T->bVisible || Now() - T->SeenAt < 0.35;
	SetAiming(Mode == EMode::Fight && bRecent && Dist > BotAdsCm && !W->IsReloading() && Now() - TargetSince > 0.05);
	if (!bRecent || W->IsReloading() || W->IsMagazineEmpty()) { SetTrigger(false); return; }

	const double Shot = 60.0 / FMath::Max(W->RoundsPerMinute, 60.f);
	const float Pause = GBotSkill[Skill].Pause;
	if (bTrigger && !W->IsSemiAuto())
	{
		// Mantiene la ráfaga hasta que se termina, aunque el otro se corra un poco.
		if (Now() < BurstEnd) { SetTrigger(true); return; }
		SetTrigger(false);
		NextBurst = Now() + (Dist < 1000.f ? BotSecs(0.0, 0.08) : Dist < 2500.f ? BotSecs(0.1, 0.26) : BotSecs(0.2, 0.5)) * Pause;
		return;
	}
	SetTrigger(false);
	if (!T->bVisible || !bOnTarget || Now() < NextBurst || Now() < NextSemi) return;
	// Lejos espera a tener la mira en el ojo.
	if (bAiming && Dist > 1500.f && C->FirstPersonCamera && C->FirstPersonCamera->GetADSAlpha() < 0.7f) return;
	// Un compañero en el medio: no tira.
	const FVector Eye = C->GetPawnViewLocation(), Fwd = GetControlRotation().Vector();
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		if (*It == C || It->IsDead() || AMW19GameState::AreEnemies(C, *It)) continue;
		const FVector To = It->GetActorLocation() - Eye;
		const float Along = static_cast<float>(FVector::DotProduct(To, Fwd));
		if (Along > 0.f && Along < Dist && (To - Fwd * Along).Size() < 55.f) return;
	}
	const int32 Shots = Dist < 1000.f ? FMath::RandRange(8, 30) : Dist < 2500.f ? FMath::RandRange(4, 9) : Dist < 4500.f ? FMath::RandRange(3, 5) : FMath::RandRange(1, 3);
	BurstSince = Now();
	BurstEnd = Now() + Shot * (Shots - 0.5);
	if (W->IsSemiAuto()) NextSemi = Now() + FMath::Max(Shot, 0.12) + BotSecs(0.03, 0.14) * Pause;
	SetTrigger(true);
}

// ---------------- Pruebas ----------------
static FAutoConsoleCommandWithWorldAndArgs GWatchBotCommand(TEXT("cg_watchBot"), TEXT("Prueba (servidor): mira por los ojos de un bot, con sus brazos: cg_watchBot <n>; sin número, volver a tu cuerpo."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (!PC) return;
		int32 N = Args.Num() ? FCString::Atoi(*Args[0]) : -1;
		APawn* See = PC->GetPawn();
		for (TActorIterator<AMW19BotController> It(W); It && N >= 0; ++It, --N) if (N == 0 && It->GetPawn()) See = It->GetPawn();
		if (See) PC->SetViewTarget(See);
	}));

static FAutoConsoleCommand GBotTuneCommand(TEXT("cg_botTune"), TEXT("Prueba: los números de una dificultad: cg_botTune <0-3> [<campo> <valor>]..."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() == 0) return;
		FBotSkill& S = GBotSkill[FMath::Clamp(FCString::Atoi(*Args[0]), 0, 3)];
		for (int32 i = 1; i + 1 < Args.Num(); i += 2)
			for (const FBotSkillField& X : GBotSkillFields) if (Args[i].Equals(X.Name, ESearchCase::IgnoreCase)) S.*X.At = FCString::Atof(*Args[i + 1]);
		FString All;
		for (const FBotSkillField& X : GBotSkillFields) All += FString::Printf(TEXT(" %s %.2f"), X.Name, S.*X.At);
		UE_LOG(LogKeeper, Display, TEXT("[BOT] dificultad %s:%s"), *Args[0], *All);
	}));

static FAutoConsoleCommandWithWorldAndArgs GBotLevelCommand(TEXT("cg_botLevel"), TEXT("Prueba (servidor): cambia la dificultad de todos los bots: cg_botLevel <0-3>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (!W || Args.Num() == 0) return;
		for (TActorIterator<AMW19BotController> It(W); It; ++It) It->SetSkill(FCString::Atoi(*Args[0]));
	}));
