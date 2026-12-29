// MW19WeaponPickup.cpp
#include "MW19WeaponPickup.h"
#include "MW19AudioComponent.h"
#include "keeper.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AMW19WeaponPickup::AMW19WeaponPickup()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicatingMovement(true);

	CollisionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("CollisionBox"));
	SetRootComponent(CollisionBox);
	CollisionBox->SetBoxExtent(FVector(40.f, 12.f, 4.f));
	CollisionBox->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	// Los jugadores no la empujan, y no frena balas ni la cámara.
	CollisionBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	CollisionBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CollisionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	CollisionBox->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore); // Bullet: las balas no frenan en armas tiradas
	CollisionBox->SetSimulatePhysics(false);
	CollisionBox->SetHiddenInGame(true);
	CollisionBox->SetLinearDamping(0.3f);
	CollisionBox->SetAngularDamping(1.5f);
	// Caja chica cayendo sobre pisos finos: CCD para que no los atraviese.
	CollisionBox->BodyInstance.bUseCCD = true;
	CollisionBox->SetCanEverAffectNavigation(false); // un arma tirada no corta el camino de los bots
	CollisionBox->SetNotifyRigidBodyCollision(true);
	CollisionBox->SetGenerateOverlapEvents(false);   // nadie los usa: se junta por mirada y distancia
}

void AMW19WeaponPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMW19WeaponPickup, WeaponData);
	DOREPLIFETIME(AMW19WeaponPickup, Parts);
	DOREPLIFETIME(AMW19WeaponPickup, AmmoInMagazine);
	DOREPLIFETIME(AMW19WeaponPickup, ReserveAmmo);
	DOREPLIFETIME(AMW19WeaponPickup, bDropped);
}

void AMW19WeaponPickup::InitPickup(UWeaponReceiverDataAsset* InWeapon, int32 InAmmoInMagazine, int32 InReserveAmmo, bool bInDropped)
{
	WeaponData = InWeapon;
	AmmoInMagazine = InAmmoInMagazine;
	ReserveAmmo = InReserveAmmo;
	bDropped = bInDropped;
}

bool AMW19WeaponPickup::TryClaim()
{
	if (bClaimed || !WeaponData)
	{
		return false;
	}
	bClaimed = true;
	return true;
}

FVector AMW19WeaponPickup::GetFocusLocation() const
{
	return CollisionBox ? CollisionBox->GetComponentLocation() : GetActorLocation();
}

FText AMW19WeaponPickup::GetWeaponDisplayName() const
{
	return WeaponData ? WeaponData->WeaponName : FText::GetEmpty();
}

void AMW19WeaponPickup::BeginPlay()
{
	Super::BeginPlay();
	BuildVisual();
	if (CollisionBox) CollisionBox->OnComponentHit.AddDynamic(this, &AMW19WeaponPickup::OnBoxHit);
	if (HasAuthority() && bSimulatePhysics && CollisionBox)
	{
		CollisionBox->SetMassOverrideInKg(NAME_None, MassKg, true);
		CollisionBox->SetSimulatePhysics(true);
	}
}

void AMW19WeaponPickup::OnBoxHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	const float Now = GetWorld()->GetTimeSeconds(), Speed = static_cast<float>(Impulse.Size()) / FMath::Max(MassKg, 0.1f);
	if (Speed < 60.f || HitsHeard >= 4 || Now - LastHitTime < 0.13f) return;
	LastHitTime = Now;
	++HitsHeard;
	if (UMW19AudioComponent* A = UMW19AudioComponent::Local(GetWorld())) A->PlayWeaponDrop(WeaponData, Hit.ImpactPoint, A->DetectSurfaceFromHit(Hit), Speed);
}

void AMW19WeaponPickup::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Visual)
	{
		Visual->Destroy();
		Visual = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void AMW19WeaponPickup::OnRep_WeaponData()
{
	BuildVisual();
}

void AMW19WeaponPickup::BuildVisual()
{
	if (!WeaponData || !GetWorld() || (Visual && VisualBuiltFor == WeaponData && Visual->GetPartOverrides() == Parts))
	{
		return;
	}
	if (Visual)
	{
		Visual->Destroy();
		Visual = nullptr;
	}
	FActorSpawnParameters Params;
	Params.Owner = this;
	Visual = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), GetActorTransform(), Params);
	if (!Visual)
	{
		return;
	}
	VisualBuiltFor = WeaponData;
	Visual->SetPartOverrides(Parts);
	Visual->InitializeWorldModel(WeaponData);
	Visual->AttachToComponent(CollisionBox, FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	// Acostada de costado (como quedan las armas tiradas en MW) y centrada en la caja; la caja toma el tamaño del arma.
	const FBox LocalBox = Visual->CalculateComponentsBoundingBoxInLocalSpace(true, false);
	if (LocalBox.IsValid)
	{
		const FQuat LieOnSide = FRotator(0.f, 0.f, 90.f).Quaternion();
		Visual->SetActorRelativeTransform(FTransform(LieOnSide, -LieOnSide.RotateVector(LocalBox.GetCenter())));
		const FVector Ext = LieOnSide.RotateVector(LocalBox.GetExtent()).GetAbs();
		CollisionBox->SetBoxExtent(FVector(FMath::Max(Ext.X, 5.f), FMath::Max(Ext.Y, 4.f), FMath::Max(Ext.Z, 4.f)));
	}
	// En el piso no se anima: armada la pose, las mallas dejan de actualizarse (16 armas tiradas eran ~110 mallas por cuadro).
	FTimerHandle Still;
	GetWorldTimerManager().SetTimer(Still, FTimerDelegate::CreateWeakLambda(Visual.Get(), [V = Visual.Get()]()
	{
		for (USkeletalMeshComponent* M : V->GetAllMeshComponents()) if (M) M->SetComponentTickEnabled(false);
	}), 0.5f, false);
	UE_LOG(LogKeeper, Display, TEXT("[PICKUP] %s: %s (balas %d + %d) caja %s"), *GetName(), *WeaponData->WeaponName.ToString(),
		AmmoInMagazine, ReserveAmmo, *CollisionBox->GetUnscaledBoxExtent().ToString());
}
