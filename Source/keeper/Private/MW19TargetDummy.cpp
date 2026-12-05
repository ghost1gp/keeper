// MW19TargetDummy.cpp — ver el header.
#include "MW19TargetDummy.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19BodyAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ConstructorHelpers.h"

AMW19TargetDummy::AMW19TargetDummy()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMesh(TEXT("/Game/_main/placeholder/agents/red_dummy/body_c_jup_mp_alpha_15_LOD0/body_c_red_dummy.body_c_red_dummy"));
	if (BodyMesh.Succeeded()) Body->SetSkeletalMeshAsset(BodyMesh.Object);
	// Solo consultas: el canal Bullet (y Visibility) pegan en los cuerpos del Physics Asset; nada lo empuja ni lo atraviesa.
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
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

void AMW19TargetDummy::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	if (Head && Body)
	{
		Head->SetLeaderPoseComponent(Body);
	}
	if (UMW19BodyAnimInstance* A = Body ? Cast<UMW19BodyAnimInstance>(Body->GetAnimInstance()) : nullptr)
	{
		A->SetStaticIdle(true);
	}
	const UPhysicsAsset* PA = Body ? Body->GetPhysicsAsset() : nullptr;
	UE_LOG(LogKeeper, Display, TEXT("[DUMMY] %s listo en %s: vida %.0f, %d cuerpos de impacto (%s), fisica creada %d, cuerpos instanciados %d, Bullet=%d"),
		*GetName(), *GetActorLocation().ToCompactString(), MaxHealth, PA ? PA->SkeletalBodySetups.Num() : 0, PA ? *PA->GetName() : TEXT("sin Physics Asset"),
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

void AMW19TargetDummy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TimeSinceHit += DeltaSeconds;
	if ((bDown && TimeSinceHit > 1.5f) || (!bDown && Health < MaxHealth && TimeSinceHit > ResetDelay))
	{
		Health = MaxHealth;
		Shots = 0;
		DamageTotal = 0.f;
		bDown = false;
		Body->SetHiddenInGame(false);
		UE_LOG(LogKeeper, Display, TEXT("[DUMMY] %s: vida completa otra vez"), *GetName());
	}
}

float AMW19TargetDummy::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDown)
	{
		return 0.f;
	}
	FName Bone;
	FVector Where = GetActorLocation() + FVector(0, 0, 150.f);
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
		Bone = P.HitInfo.BoneName;
		Where = P.HitInfo.ImpactPoint;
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
	const FString Msg = FString::Printf(TEXT("[DUMMY] tiro %d: %s -> %s x%.2f = %.1f de dano | vida %.0f/%.0f"), Shots,
		Bone.IsNone() ? TEXT("(sin hueso)") : *Bone.ToString(), *ZoneName, Mult, DamageAmount, FMath::Max(Health, 0.f), MaxHealth);
	UE_LOG(LogKeeper, Display, TEXT("%s"), *Msg);
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 4.f, Color, Msg);
	if (GetWorld()) DrawDebugString(GetWorld(), Where, FString::Printf(TEXT("%s %.0f"), *ZoneName, DamageAmount), nullptr, Color, 1.5f, true, 1.2f);

	if (Health <= 0.f)
	{
		bDown = true;
		const FString Down = FString::Printf(TEXT("[DUMMY] abatido en %d tiros (%.1f de dano total)"), Shots, DamageTotal);
		UE_LOG(LogKeeper, Display, TEXT("%s"), *Down);
		if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green, Down);
		Body->SetHiddenInGame(true);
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
static FAutoConsoleCommandWithWorldAndArgs GSpawnDummyCommand(TEXT("cg_spawnDummy"),
	TEXT("Pone un muñeco de prueba de daño por zona (red_dummy) delante del jugador: cg_spawnDummy [distancia_cm=600]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SpawnDummyCommand));
