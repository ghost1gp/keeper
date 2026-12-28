// MW19TargetDummy.cpp — ver el header.
#include "MW19TargetDummy.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19BodyAnimInstance.h"
#include "MW19Ragdoll.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "DrawDebugHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Containers/Ticker.h"
#include "GameFramework/PlayerState.h"

AMW19TargetDummy::AMW19TargetDummy()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMesh(TEXT("/Game/_main/placeholder/agents/red_dummy/body_c_jup_mp_alpha_15_LOD0/body_c_red_dummy.body_c_red_dummy"));
	if (BodyMesh.Succeeded()) Body->SetSkeletalMeshAsset(BodyMesh.Object);
	SetBodyQueryCollision();
	Body->SetGenerateOverlapEvents(false);
	Body->SetAnimInstanceClass(UMW19BodyAnimInstance::StaticClass());
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	Head = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Body);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> HeadMesh(TEXT("/Game/_main/placeholder/agents/red_dummy/head_c_jup_mp_alpha_15_LOD0/head_c_red_dummy.head_c_red_dummy"));
	if (HeadMesh.Succeeded()) Head->SetSkeletalMeshAsset(HeadMesh.Object);
	// Sin colisión propia: la cabeza tiene su cuerpo de impacto (j_head) en el Physics Asset del cuerpo.
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

static TAutoConsoleVariable<int32> CVarDummyRagdoll(TEXT("cg_dummyRagdoll"), 1,
	TEXT("1 = el dummy cae en ragdoll al morir; 0 = se oculta entero (cuerpo y cabeza) hasta reiniciarse."), ECVF_Default);

// Solo consultas: el canal Bullet (y Visibility) pegan en los cuerpos del Physics Asset; nada lo empuja ni lo atraviesa.
void AMW19TargetDummy::SetBodyQueryCollision()
{
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void AMW19TargetDummy::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	BodyRelative = Body->GetRelativeTransform();
	HomeTransform = GetActorTransform();
	if (Head && Body)
	{
		Head->SetLeaderPoseComponent(Body);
	}
	if (UMW19BodyAnimInstance* A = Body ? Cast<UMW19BodyAnimInstance>(Body->GetAnimInstance()) : nullptr)
	{
		A->SetStaticIdle(true);
	}
	const UPhysicsAsset* PA = Body ? Body->GetPhysicsAsset() : nullptr;
	UE_LOG(LogKeeper, Display, TEXT("[DUMMY] %s listo en %s: vida %.0f, %d cuerpos de impacto y %d restricciones (%s), fisica creada %d, cuerpos instanciados %d, Bullet=%d"),
		*GetName(), *GetActorLocation().ToCompactString(), MaxHealth, PA ? PA->SkeletalBodySetups.Num() : 0, PA ? PA->ConstraintSetup.Num() : 0, PA ? *PA->GetName() : TEXT("sin Physics Asset"),
		Body ? Body->IsPhysicsStateCreated() : 0, Body ? Body->Bodies.Num() : 0, Body ? (int32)Body->GetCollisionResponseToChannel(ECC_GameTraceChannel1) : -1);
	// Autoprueba: una traza Bullet de frente al pecho tiene que pegar en un hueso.
	if (UWorld* W = GetWorld())
	{
		const FVector Chest = GetActorLocation() + FVector(0, 0, 130.f);
		const FVector Fwd = GetActorForwardVector();
		FHitResult H;
		const bool bHit = W->LineTraceSingleByChannel(H, Chest + Fwd * 200.f, Chest - Fwd * 50.f, ECC_GameTraceChannel1, FCollisionQueryParams(SCENE_QUERY_STAT(MW19DummySelfTest), true));
		UE_LOG(LogKeeper, Display, TEXT("[DUMMY] autoprueba Bullet al pecho: %s %s hueso %s"), bHit ? TEXT("pega en") : TEXT("NO pega"),
			bHit ? *GetNameSafe(H.GetComponent()) : TEXT(""), bHit ? *H.BoneName.ToString() : TEXT("-"));
	}
}

static TAutoConsoleVariable<int32> CVarDummyStance(TEXT("cg_dummyStance"), 0,
	TEXT("Maniquí de pruebas del cuerpo TP: postura del dummy (0 de pie, 1 agachado, 2 cuerpo a tierra)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDummyMove(TEXT("cg_dummyMove"), 0.f,
	TEXT("Maniquí de pruebas: velocidad (cm/s) con la que el dummy anima su andar (en el lugar)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDummyMoveYaw(TEXT("cg_dummyMoveYaw"), 0.f,
	TEXT("Maniquí de pruebas: dirección del andar respecto de donde mira el dummy (grados, 90 = a su derecha)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarDummyAir(TEXT("cg_dummyAir"), 0,
	TEXT("Maniquí de pruebas: 1 = el dummy anima como en el aire (al volver a 0, aterriza)."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarRagdollLog(TEXT("cg_ragdollLog"), 0,
	TEXT("1 = el dummy escribe [RAGDOLL] la altura de cadera y cabeza cada 0,1 s mientras cae."), ECVF_Default);

void AMW19TargetDummy::GetPose(int32& Stance, FVector& LocalVelocity, bool& bAir) const
{
	const bool bOwn = PoseStance >= 0;
	Stance = FMath::Clamp(bOwn ? PoseStance : CVarDummyStance.GetValueOnGameThread(), 0, 2);
	const float Yaw = FMath::DegreesToRadians(bOwn ? PoseYaw : CVarDummyMoveYaw.GetValueOnGameThread());
	LocalVelocity = FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f) * (bOwn ? PoseSpeed : CVarDummyMove.GetValueOnGameThread());
	bAir = bOwn ? bPoseAir : CVarDummyAir.GetValueOnGameThread() != 0;
}

void AMW19TargetDummy::KillFrom(FName Bone, float FromYawDeg)
{
	if (bDown || !Body) return;
	const FVector Dir = -FRotator(0.f, GetActorRotation().Yaw + FromYawDeg, 0.f).Vector();
	Health = 0.f;
	bDown = true;
	TimeSinceHit = 0.f;
	const EMW19DeathZone Zone = Bone == TEXT("j_head") ? EMW19DeathZone::Head : Bone == TEXT("j_knee_le") ? EMW19DeathZone::LegLeft : Bone == TEXT("j_knee_ri") ? EMW19DeathZone::LegRight : EMW19DeathZone::Torso;
	GoDown(Dir, Body->GetBoneLocation(Bone), Bone, Zone);
}

void AMW19TargetDummy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UMW19BodyAnimInstance* A = Body && !bRagdolling ? Cast<UMW19BodyAnimInstance>(Body->GetAnimInstance()) : nullptr)
	{
		FMW19TPAnimState S;
		int32 St = 0;
		FVector LocalV;
		bool bAirPose = false;
		GetPose(St, LocalV, bAirPose);
		S.Stance = (EMW19TPStance)St;
		A->SetDebugInputs(S, LocalV, bAirPose);
	}
	// Muerte animada: mide las velocidades de los huesos y suelta el ragdoll al rato.
	if (bDeathAnim)
	{
		DeathTimer += DeltaSeconds;
		Tracker.Sample(Body, DeltaSeconds);
		if (Motion.Tick(this, Body, DeltaSeconds))
		{
			StartRagdoll();
		}
	}
	// cg_ragdollLog 1: altura de la cadera y velocidad máxima de los cuerpos cada 0,1 s durante 2 s (peso de la caída).
	if (bRagdolling && CVarRagdollLog.GetValueOnGameThread() != 0 && RagdollLogCount < 16 && (RagdollLogTimer += DeltaSeconds) >= 0.25f)
	{
		RagdollLogTimer = 0.f;
		++RagdollLogCount;
		MW19Ragdoll::LogSettle(Body, RagdollLogCount * 0.25f, *GetName());
	}
	TimeSinceHit += DeltaSeconds;
	if ((bDown && TimeSinceHit > DownTime) || (!bDown && Health < MaxHealth && TimeSinceHit > ResetDelay))
	{
		ResetDummy();
	}
}

// Muerte: cuerpo y cabeza siempre juntos. La cabeza es hija del cuerpo y copia su pose (leader pose), así que el ragdoll del
// cuerpo la lleva; ocultar el cuerpo solo (SetHiddenInGame sin propagar) dejaba la cabeza flotando.
void AMW19TargetDummy::GoDown(const FVector& HitDir, const FVector& HitPoint, FName HitBone, EMW19DeathZone Zone, const FVector* Blast)
{
	const UPhysicsAsset* PA = Body->GetPhysicsAsset();
	// Un ragdoll sin restricciones se desarma en pedazos: en ese caso se oculta entero.
	const bool bCanRagdoll = bRagdollOnDeath && CVarDummyRagdoll.GetValueOnGameThread() != 0 && PA
		&& PA->ConstraintSetup.Num() >= FMath::Max(PA->SkeletalBodySetups.Num() - 1, 1);
	if (!bCanRagdoll)
	{
		SetActorHiddenInGame(true);
		Body->SetHiddenInGame(true, true);
		UE_LOG(LogKeeper, Display, TEXT("[DUMMY] %s: abatido -> oculto entero (cuerpo oculto %d, cabeza oculta %d)"), *GetName(), Body->bHiddenInGame, Head ? Head->bHiddenInGame : -1);
		return;
	}
	// Primero el clip de muerte de su postura (la del maniquí), después el ragdoll.
	PendingDeath = FMW19DeathInfo();
	int32 St = 0;
	FVector LocalV;
	bool bAirPose = false;
	GetPose(St, LocalV, bAirPose);
	PendingDeath.Stance = (EMW19TPStance)St;
	PendingDeath.bInAir = bAirPose;
	PendingDeath.Context = (EMW19DeathContext)FMath::Clamp(PoseContext, 0, 2);
	PendingDeath.Zone = Zone;
	PendingDeath.ShotDir = HitDir.GetSafeNormal();
	PendingDeath.HitPoint = HitPoint;
	PendingDeath.HitBone = HitBone;
	PendingDeath.Velocity = GetActorTransform().TransformVectorNoScale(LocalV);
	PendingDeath.Variant = (uint8)FMath::RandRange(0, 255);
	if (Blast)
	{
		PendingDeath.Kill.Kind = EMW19DamageKind::Explosive;
		FMW19DeathInfo::ApplyBlast(PendingDeath, *Blast, GetActorLocation() + FVector(0.f, 0.f, 90.f));
	}
	UMW19BodyAnimInstance* A = Cast<UMW19BodyAnimInstance>(Body->GetAnimInstance());
	const FString Clip = A ? A->PlayDeath(PendingDeath) : FString();
	Tracker.Reset();
	DeathTimer = 0.f;
	Motion.Begin(this, Body, PendingDeath, A ? A->GetDeathClipLength() : 0.f, A ? A->GetDeathClipVelocity() : FVector::ZeroVector, GetWorld()->GetGravityZ());
	DeathAnimTime = Motion.AnimTime;
	bDeathAnim = true;
	UE_LOG(LogKeeper, Display, TEXT("[DUMMY] %s: abatido -> clip %s, ragdoll a los %.2f s (cabeza pegada a %s)"), *GetName(), Clip.IsEmpty() ? TEXT("(ninguno)") : *Clip,
		DeathAnimTime, Head && Head->GetAttachParent() ? *Head->GetAttachParent()->GetName() : TEXT("-"));
	if (DeathAnimTime <= 0.f)
	{
		StartRagdoll();
	}
}

void AMW19TargetDummy::StartRagdoll()
{
	bDeathAnim = false;
	UE_LOG(LogKeeper, Display, TEXT("[DUMMY] %s: ragdoll a los %.2f s (%s), inercia %.0f cm/s"), *GetName(), Motion.Time, Motion.Reason, Motion.Velocity.Size());
	MW19Ragdoll::Start(Body, &Tracker, PendingDeath.ShotDir, PendingDeath.HitPoint, PendingDeath.HitBone, Motion.Velocity);
	bRagdolling = true;
	RagdollLogTimer = 0.f;
	RagdollLogCount = 0;
}

void AMW19TargetDummy::ResetDummy()
{
	bDeathAnim = false;
	if (UMW19BodyAnimInstance* A = Cast<UMW19BodyAnimInstance>(Body->GetAnimInstance()))
	{
		A->StopDeath();
	}
	if (bRagdolling)
	{
		MW19Ragdoll::Stop(Body);
		// Simular física puede soltar el componente de su padre: se vuelve a pegar en su lugar.
		if (Body->GetAttachParent() != Root)
		{
			Body->AttachToComponent(Root, FAttachmentTransformRules::KeepRelativeTransform);
		}
		Body->SetRelativeTransform(BodyRelative);
		SetBodyQueryCollision();
		Body->RefreshBoneTransforms();
		bRagdolling = false;
	}
	SetActorTransform(HomeTransform);
	SetActorHiddenInGame(false);
	Body->SetHiddenInGame(false, true);
	Health = MaxHealth;
	Shots = 0;
	DamageTotal = 0.f;
	bDown = false;
	TimeSinceHit = 0.f;
	UE_LOG(LogKeeper, Display, TEXT("[DUMMY] %s: vida completa otra vez (cuerpo oculto %d, cabeza oculta %d)"), *GetName(), Body->bHiddenInGame, Head ? Head->bHiddenInGame : -1);
}

float AMW19TargetDummy::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDown)
	{
		return 0.f;
	}
	FName Bone;
	FVector Where = GetActorLocation() + FVector(0, 0, 150.f);
	FVector Dir = -GetActorForwardVector();
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
		Bone = P.HitInfo.BoneName;
		Where = P.HitInfo.ImpactPoint;
		Dir = P.ShotDirection;
	}
	const FRadialDamageEvent* Radial = DamageEvent.IsOfType(FRadialDamageEvent::ClassID) ? static_cast<const FRadialDamageEvent*>(&DamageEvent) : nullptr;
	if (Radial)
	{
		if (Radial->ComponentHits.Num() > 0) Where = Radial->ComponentHits[0].ImpactPoint;
		Dir = (GetActorLocation() - Radial->Origin).GetSafeNormal2D();
	}
	const AMW19Character* Shooter = Cast<AMW19Character>(DamageCauser);
	const EWeaponHitZone Zone = Shooter ? Shooter->ResolveHitZone(Bone) : EWeaponHitZone::None;
	const float Mult = Shooter ? Shooter->GetHitZoneMultiplier(Zone) : 1.f;
	const FString ZoneName = StaticEnum<EWeaponHitZone>()->GetNameStringByValue((int64)Zone);
	Health -= DamageAmount;
	DamageTotal += DamageAmount;
	++Shots;
	TimeSinceHit = 0.f;

	const FColor Color = Zone == EWeaponHitZone::Head ? FColor::Red : Zone == EWeaponHitZone::Neck ? FColor::Orange
		: (Zone == EWeaponHitZone::UpperTorso || Zone == EWeaponHitZone::LowerTorso) ? FColor::Yellow : FColor::White;
	// Distancia del tirador y daño base del tramo (antes de la zona): muestra la caída por distancia.
	// La misma distancia con la que el tirador calculó el daño (ojo -> impacto); si no la hay, del actor al impacto.
	const float DistM = (Shooter && Shooter->GetLastDamageDistanceCm() >= 0.f) ? Shooter->GetLastDamageDistanceCm() / 100.f
		: (DamageCauser ? FVector::Dist(DamageCauser->GetActorLocation(), Where) / 100.f : 0.f);
	const FString Msg = FString::Printf(TEXT("[DUMMY] %s %d a %.1f m: %s -> %s, base %.1f x%.2f = %.1f de dano | vida %.0f/%.0f"), Radial ? TEXT("explosion") : TEXT("tiro"), Shots, DistM,
		Bone.IsNone() ? TEXT("(sin hueso)") : *Bone.ToString(), *ZoneName, Mult > 0.f ? DamageAmount / Mult : DamageAmount, Mult, DamageAmount,
		FMath::Max(Health, 0.f), MaxHealth);
	UE_LOG(LogKeeper, Display, TEXT("%s"), *Msg);
	if (GEngine && bShowDamageText) GEngine->AddOnScreenDebugMessage(-1, 4.f, Color, Msg);
	if (GetWorld() && bShowDamageText) DrawDebugString(GetWorld(), Where, FString::Printf(TEXT("%s %.0f"), *ZoneName, DamageAmount), nullptr, Color, 1.5f, true, 1.2f);

	// Con 0,01 de margen: 50/34 x 34 da 49,99999 y dos tiros de 50 tienen que matar.
	if (Health <= 0.01f)
	{
		bDown = true;
		const FString Down = FString::Printf(TEXT("[DUMMY] abatido en %d tiros (%.1f de dano total)"), Shots, DamageTotal);
		UE_LOG(LogKeeper, Display, TEXT("%s"), *Down);
		if (GEngine && bShowDamageText) GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green, Down);
		const FVector From = Radial ? FVector(Radial->Origin) : FVector::ZeroVector;
		GoDown(Dir, Where, Bone, FMW19DeathInfo::ZoneFromHit((uint8)Zone, Bone), Radial ? &From : nullptr);
	}
	return DamageAmount;
}

// cg_spawnDummy [distancia_cm=600]: pone un dummy delante del jugador local, apoyado en el piso y mirándolo.
static void SpawnDummyCommand(const TArray<FString>& Args, UWorld* World)
{
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Pawn) return;
	const float Dist = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 600.f;
	const FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D();
	FVector Loc = Pawn->GetActorLocation() + Fwd * Dist;
	FHitResult Floor;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19DummyFloor), false, Pawn);
	if (World->LineTraceSingleByChannel(Floor, Loc + FVector(0, 0, 200.f), Loc - FVector(0, 0, 1000.f), ECC_Visibility, Q))
	{
		Loc = Floor.ImpactPoint;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	World->SpawnActor<AMW19TargetDummy>(AMW19TargetDummy::StaticClass(), Loc, (-Fwd).Rotation(), SP);
}
// cg_spawnWall <superficie> <grosor_cm> [distancia_cm=300] [ancho_cm=300] [alto_cm=260]: pared de prueba de wallbang delante del
// jugador, con la etiqueta surf_<superficie> (plaster, wood, sheet_metal, brick, concrete, metal, glass...).
static void SpawnWallCommand(const TArray<FString>& Args, UWorld* World)
{
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Pawn || !Cube || Args.Num() < 2) return;
	const FString Surf = Args[0].ToLower();
	const float Thick = FMath::Max(FCString::Atof(*Args[1]), 0.1f);
	const float Dist = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 300.f;
	const float Width = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 300.f;
	const float H = Args.Num() > 4 ? FCString::Atof(*Args[4]) : 260.f;
	const FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D();
	FVector Base = Pawn->GetActorLocation() + Fwd * (Dist + Thick * 0.5f);
	FHitResult Floor;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19WallFloor), false, Pawn);
	if (World->LineTraceSingleByChannel(Floor, Base + FVector(0, 0, 50.f), Base - FVector(0, 0, 1000.f), ECC_Visibility, Q)) Base = Floor.ImpactPoint;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Wall = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Base + FVector(0, 0, H * 0.5f), Fwd.Rotation(), SP);
	if (!Wall) return;
	UStaticMeshComponent* C = Wall->GetStaticMeshComponent();
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Cube);
	C->ComponentTags.Add(FName(*(TEXT("surf_") + Surf)));
	Wall->SetActorScale3D(FVector(Thick / 100.f, Width / 100.f, H / 100.f));
	C->SetCollisionProfileName(TEXT("BlockAll"));
	UE_LOG(LogTemp, Display, TEXT("[WALLBANG] pared de prueba %s de %.1f cm a %.0f cm (cara en %.0f cm)"), *Surf, Thick, Dist + Thick * 0.5f, Dist);
}
static FAutoConsoleCommandWithWorldAndArgs GSpawnWallCommand(TEXT("cg_spawnWall"),
	TEXT("Pared de prueba de wallbang: cg_spawnWall <superficie> <grosor_cm> [distancia_cm=300] [ancho_cm=300] [alto_cm=260]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SpawnWallCommand));

static FAutoConsoleCommandWithWorldAndArgs GSpawnDummyCommand(TEXT("cg_spawnDummy"),
	TEXT("Pone un muñeco de prueba de daño por zona (red_dummy) delante del jugador: cg_spawnDummy [distancia_cm=600]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SpawnDummyCommand));

// cg_deathMatrix [distancia=900]: fila de maniquíes en cada postura x dirección del tiro y los mata a los 2 s. Con cg_ragdollLog 1 el log
// trae el asentamiento de cada uno. Nombre = postura_dirección.
static void DeathMatrixCommand(const TArray<FString>& Args, UWorld* World)
{
	APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Pawn) return;
	struct FCase { const TCHAR* Name; int32 Stance; float Speed; float Yaw; bool bAir; int32 Ctx; float Height; };
	static const FCase Cases[] = {
		{ TEXT("depie"), 0, 0.f, 0.f, false, 0, 0.f }, { TEXT("corriendo"), 0, 480.f, 0.f, false, 0, 0.f }, { TEXT("agachado"), 1, 0.f, 0.f, false, 0, 0.f },
		{ TEXT("agachadoandando"), 1, 210.f, 90.f, false, 0, 0.f }, { TEXT("tirado"), 2, 0.f, 0.f, false, 0, 0.f }, { TEXT("arrastrandose"), 2, 80.f, 0.f, false, 0, 0.f },
		{ TEXT("slide"), 1, 700.f, 0.f, false, 1, 0.f }, { TEXT("saltando"), 0, 450.f, 0.f, true, 0, 90.f }, { TEXT("cayendo"), 0, 100.f, 0.f, true, 0, 450.f }, { TEXT("mantle"), 0, 0.f, 0.f, true, 2, 120.f } };
	static const struct { const TCHAR* Name; float Yaw; const TCHAR* Bone; } Hits[] = {
		{ TEXT("frente"), 0.f, TEXT("j_spine4") }, { TEXT("espalda"), 180.f, TEXT("j_spine4") }, { TEXT("cabeza"), 20.f, TEXT("j_head") }, { TEXT("pierna"), 90.f, TEXT("j_knee_ri") } };
	const float Dist = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 900.f;
	const FString Mode = Args.Num() > 1 ? Args[1].ToLower() : FString(); // pared = muro 55 cm atrás; borde = parado en el borde de un cajón de 1,5 m
	const FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D(), Right = FVector::CrossProduct(FVector::UpVector, Fwd);
	for (int32 c = 0; c < UE_ARRAY_COUNT(Cases); ++c)
	{
		for (int32 h = 0; h < UE_ARRAY_COUNT(Hits); ++h)
		{
			FVector Loc = Pawn->GetActorLocation() + Fwd * (Dist + h * 620.f) + Right * (c - 4.5f) * 520.f;
			FHitResult Floor;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19DummyFloor), false, Pawn);
			if (World->LineTraceSingleByChannel(Floor, Loc + FVector(0, 0, 200.f), Loc - FVector(0, 0, 1000.f), ECC_Visibility, Q)) Loc = Floor.ImpactPoint;
			if (!Mode.IsEmpty())
			{
				const bool bWall = Mode == TEXT("pared");
				// El maniquí mira a -Right: "atrás" es +Right.
				const FVector Size = bWall ? FVector(20.f, 300.f, 260.f) : FVector(200.f, 200.f, 150.f);
				const FVector At = Loc + Right * (bWall ? 65.f : -75.f) + FVector(0, 0, Size.Z * 0.5f);
				FActorSpawnParameters WP;
				WP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (AStaticMeshActor* W = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), At, Right.Rotation(), WP))
				{
					W->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
					W->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
					W->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
					W->SetActorScale3D(Size / 100.f);
				}
				if (!bWall) Loc.Z += Size.Z;
			}
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			SP.Name = FName(*FString::Printf(TEXT("D_%s_%s"), Cases[c].Name, Hits[h].Name));
			SP.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
			AMW19TargetDummy* D = World->SpawnActor<AMW19TargetDummy>(AMW19TargetDummy::StaticClass(), Loc + FVector(0, 0, Cases[c].Height), (-Right).Rotation(), SP);
			if (!D) continue;
			D->PoseStance = Cases[c].Stance;
			D->PoseSpeed = Cases[c].Speed;
			D->PoseYaw = Cases[c].Yaw;
			D->bPoseAir = Cases[c].bAir;
			D->PoseContext = Cases[c].Ctx;
			D->DownTime = 60.f;
			FTimerHandle T;
			const FName Bone(Hits[h].Bone);
			const float Yaw = Hits[h].Yaw;
			World->GetTimerManager().SetTimer(T, FTimerDelegate::CreateWeakLambda(D, [D, Bone, Yaw]() { D->KillFrom(Bone, Yaw); }), 2.f, false);
		}
	}
}
// cg_viewFrom <x> <y> <z> <pitch> <yaw> [fov=70]: cámara fija de revisión. cg_viewFrom sin argumentos: vuelve al jugador.
static TWeakObjectPtr<ACameraActor> GViewCam;
static ACameraActor* PlaceViewCam(UWorld* World, const FVector& Loc, const FRotator& Rot, float Fov)
{
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC) return nullptr;
	if (!GViewCam.IsValid())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GViewCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Loc, Rot, SP);
		if (!GViewCam.IsValid()) return nullptr;
		GViewCam->GetCameraComponent()->SetMobility(EComponentMobility::Movable);
		GViewCam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	GViewCam->SetActorLocationAndRotation(Loc, Rot);
	GViewCam->GetCameraComponent()->SetFieldOfView(Fov);
	PC->SetViewTarget(GViewCam.Get());
	return GViewCam.Get();
}
static FAutoConsoleCommandWithWorldAndArgs GViewFromCommand(TEXT("cg_viewFrom"), TEXT("cg_viewFrom <x> <y> <z> <pitch> <yaw> [fov=70]: cámara fija de revisión (sin argumentos: vuelve al jugador)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (A.Num() < 5)
		{
			if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr) PC->SetViewTarget(PC->GetPawn());
			return;
		}
		PlaceViewCam(World, FVector(FCString::Atof(*A[0]), FCString::Atof(*A[1]), FCString::Atof(*A[2])), FRotator(FCString::Atof(*A[3]), FCString::Atof(*A[4]), 0.f), A.Num() > 5 ? FCString::Atof(*A[5]) : 70.f);
	}));

// cg_watch <other|self|nombre> <distancia> <yaw> <altura> [fov=55]: la cámara de revisión sigue a un personaje (yaw = respecto del mundo).
// Para mirar en pruebas de red cómo ve el anfitrión al jugador remoto. cg_watch sin argumentos: vuelve al jugador.
static TWeakObjectPtr<AActor> GWatchTarget;
static FString GWatchWho;
static FVector4 GWatchArgs(350.f, 90.f, 40.f, 55.f);
static FTSTicker::FDelegateHandle GWatchTicker;
static AActor* FindWatchTarget(UWorld* World, const FString& Who)
{
	const APawn* Mine = World && World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		if (Who == TEXT("self") ? *It == Mine : Who == TEXT("other") ? (*It != Mine && It->GetPlayerState() != nullptr) : It->GetName().Contains(Who)) return *It;
	}
	return nullptr;
}
static FAutoConsoleCommandWithWorldAndArgs GWatchCommand(TEXT("cg_watch"), TEXT("cg_watch <other|self|nombre> <distancia> <yaw> <altura> [fov=55]: la cámara sigue a un personaje (sin argumentos: vuelve al jugador)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (GWatchTicker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(GWatchTicker); GWatchTicker.Reset(); }
		if (A.Num() < 1 || !World)
		{
			if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr) PC->SetViewTarget(PC->GetPawn());
			return;
		}
		GWatchWho = A[0].ToLower();
		for (int32 i = 1; i < 5 && i < A.Num(); ++i) GWatchArgs[i - 1] = FCString::Atof(*A[i]);
		TWeakObjectPtr<UWorld> W = World;
		GWatchTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([W](float)
		{
			if (!W.IsValid()) return false;
			if (!GWatchTarget.IsValid() || !GWatchTarget->GetName().Contains(GWatchWho)) GWatchTarget = FindWatchTarget(W.Get(), GWatchWho);
			const ACharacter* C = Cast<ACharacter>(GWatchTarget.Get());
			if (!C) return true;
			// Desde los pies: la cápsula cambia de alto al agacharse y la cámara no tiene que saltar con ella.
			const FVector Aim = C->GetActorLocation() - FVector(0, 0, C->GetSimpleCollisionHalfHeight()) + FVector(0, 0, 80.f);
			const FVector Eye = Aim + FRotator(0.f, GWatchArgs.Y, 0.f).RotateVector(FVector(GWatchArgs.X, 0, 0)) + FVector(0, 0, GWatchArgs.Z);
			PlaceViewCam(W.Get(), Eye, (Aim - Eye).Rotation(), GWatchArgs.W);
			return true;
		}));
	}));

// cg_shotDummies <prefijo> [dist=260] [altura=130] [etiqueta]: una foto de cada maniquí cuyo nombre empieza así (Saved/DeathShots/<etiqueta>).
static void ShotNextDummy(TWeakObjectPtr<UWorld> W, TArray<TWeakObjectPtr<AMW19TargetDummy>> List, int32 i, float Dist, float Height, FString Tag)
{
	if (!W.IsValid() || i >= List.Num()) return;
	FTimerHandle T;
	if (AMW19TargetDummy* D = List[i].Get())
	{
		const FVector Hip = D->Body->GetSocketLocation(TEXT("j_mainroot"));
		const FVector Eye = Hip + FVector(Dist * 0.8f, Dist * 0.6f, Height);
		PlaceViewCam(W.Get(), Eye, (Hip - Eye).Rotation(), 55.f);
		const FString File = FPaths::ProjectSavedDir() / TEXT("DeathShots") / Tag / D->GetName() + TEXT(".png");
		W->GetTimerManager().SetTimer(T, FTimerDelegate::CreateLambda([W, List, i, Dist, Height, Tag, File]()
		{
			FScreenshotRequest::RequestScreenshot(File, false, false);
			FTimerHandle T2;
			if (W.IsValid()) W->GetTimerManager().SetTimer(T2, FTimerDelegate::CreateLambda([=]() { ShotNextDummy(W, List, i + 1, Dist, Height, Tag); }), 0.05f, false);
		}), 0.2f, false);
	}
	else W->GetTimerManager().SetTimer(T, FTimerDelegate::CreateLambda([=]() { ShotNextDummy(W, List, i + 1, Dist, Height, Tag); }), 0.02f, false);
}
static FAutoConsoleCommandWithWorldAndArgs GShotDummiesCommand(TEXT("cg_shotDummies"), TEXT("cg_shotDummies <prefijo> [dist=260] [altura=130] [etiqueta]: foto de cada maniquí en Saved/DeathShots."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (!World) return;
		TArray<TWeakObjectPtr<AMW19TargetDummy>> List;
		for (TActorIterator<AMW19TargetDummy> It(World); It; ++It) if (A.Num() == 0 || It->GetName().StartsWith(A[0])) List.Add(*It);
		ShotNextDummy(World, List, 0, A.Num() > 1 ? FCString::Atof(*A[1]) : 260.f, A.Num() > 2 ? FCString::Atof(*A[2]) : 130.f, A.Num() > 3 ? A[3] : FString(TEXT("x")));
	}));

static FAutoConsoleCommandWithWorldAndArgs GDeathMatrixCommand(TEXT("cg_deathMatrix"),
	TEXT("Prueba de muertes: maniquíes en 10 situaciones (de pie, corriendo, agachado, tirado, slide, saltando, cayendo, mantle...) x 4 tiros. cg_deathMatrix [distancia=900] [pared|borde]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DeathMatrixCommand));
