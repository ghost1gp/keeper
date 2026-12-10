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
#include "DrawDebugHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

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

void AMW19TargetDummy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UMW19BodyAnimInstance* A = Body && !bRagdolling ? Cast<UMW19BodyAnimInstance>(Body->GetAnimInstance()) : nullptr)
	{
		FMW19TPAnimState S;
		S.Stance = (EMW19TPStance)FMath::Clamp(CVarDummyStance.GetValueOnGameThread(), 0, 2);
		const float Yaw = FMath::DegreesToRadians(CVarDummyMoveYaw.GetValueOnGameThread());
		A->SetDebugInputs(S, FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f) * CVarDummyMove.GetValueOnGameThread(), CVarDummyAir.GetValueOnGameThread() != 0);
	}
	// Muerte animada: mide las velocidades de los huesos y suelta el ragdoll al rato.
	if (bDeathAnim)
	{
		DeathTimer += DeltaSeconds;
		Tracker.Sample(Body, DeltaSeconds);
		if (DeathTimer >= DeathAnimTime)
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
void AMW19TargetDummy::GoDown(const FVector& HitDir, const FVector& HitPoint, FName HitBone, EMW19DeathZone Zone)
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
	PendingDeath.Stance = (EMW19TPStance)FMath::Clamp(CVarDummyStance.GetValueOnGameThread(), 0, 2);
	PendingDeath.bInAir = CVarDummyAir.GetValueOnGameThread() != 0;
	PendingDeath.Zone = Zone;
	PendingDeath.ShotDir = HitDir.GetSafeNormal();
	PendingDeath.HitPoint = HitPoint;
	PendingDeath.HitBone = HitBone;
	const float Yaw = FMath::DegreesToRadians(CVarDummyMoveYaw.GetValueOnGameThread());
	PendingDeath.Velocity = GetActorTransform().TransformVectorNoScale(FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f) * CVarDummyMove.GetValueOnGameThread());
	PendingDeath.Variant = (uint8)FMath::RandRange(0, 255);
	UMW19BodyAnimInstance* A = Cast<UMW19BodyAnimInstance>(Body->GetAnimInstance());
	const FString Clip = A ? A->PlayDeath(PendingDeath) : FString();
	Tracker.Reset();
	DeathTimer = 0.f;
	DeathAnimTime = MW19Ragdoll::GetDeathAnimTime(A ? A->GetDeathClipLength() : 0.f);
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
	MW19Ragdoll::Start(Body, &Tracker, PendingDeath.ShotDir, PendingDeath.HitPoint, PendingDeath.HitBone);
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
	const FString Msg = FString::Printf(TEXT("[DUMMY] tiro %d a %.1f m: %s -> %s, base %.1f x%.2f = %.1f de dano | vida %.0f/%.0f"), Shots, DistM,
		Bone.IsNone() ? TEXT("(sin hueso)") : *Bone.ToString(), *ZoneName, Mult > 0.f ? DamageAmount / Mult : DamageAmount, Mult, DamageAmount,
		FMath::Max(Health, 0.f), MaxHealth);
	UE_LOG(LogKeeper, Display, TEXT("%s"), *Msg);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 4.f, Color, Msg);
	if (GetWorld()) DrawDebugString(GetWorld(), Where, FString::Printf(TEXT("%s %.0f"), *ZoneName, DamageAmount), nullptr, Color, 1.5f, true, 1.2f);

	// Con 0,01 de margen: 50/34 x 34 da 49,99999 y dos tiros de 50 tienen que matar.
	if (Health <= 0.01f)
	{
		bDown = true;
		const FString Down = FString::Printf(TEXT("[DUMMY] abatido en %d tiros (%.1f de dano total)"), Shots, DamageTotal);
		UE_LOG(LogKeeper, Display, TEXT("%s"), *Down);
		if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green, Down);
		GoDown(Dir, Where, Bone, FMW19DeathInfo::ZoneFromHit((uint8)Zone, Bone));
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
