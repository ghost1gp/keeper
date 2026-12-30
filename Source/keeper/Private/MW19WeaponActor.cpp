// MW19WeaponActor.cpp
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/PrimitiveComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Math/RotationMatrix.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetRegistry/AssetData.h"
#include "Misc/PackageName.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MW19WeaponAnimInstance.h"
#include "HAL/IConsoleManager.h"

// Desfase (s) del clip del arma respecto del tiempo de la acción de los brazos (para calibrar la sincronía).
static TAutoConsoleVariable<float> CVarWeaponAnimTimeOffset(TEXT("cg_weaponAnimTimeOffset"), 0.f,
	TEXT("Desfase en segundos del clip del arma respecto de los brazos (negativo = el arma va detrás)."));
#include "WeaponAnimSet.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimData/IAnimationDataModel.h"

/** ¿El clip mueve algún hueso? En el juego empaquetado los datos crudos no están: se mira la tabla de pistas comprimidas. */
static bool HasTracks(const UAnimSequence* Seq)
{
#if WITH_EDITOR
	if (const IAnimationDataModel* Model = Seq->GetDataModel()) return Model->GetNumBoneTracks() > 0;
#endif
	return Seq->GetCompressedTrackToSkeletonMapTable().Num() > 0;
}

AMW19WeaponActor::AMW19WeaponActor()
{
	PrimaryActorTick.bCanEverTick = false;

	// Root neutro: nos deja desplazar el Receiver por debajo sin mover el punto de attach del actor.
	WeaponRoot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponRoot"));
	SetRootComponent(WeaponRoot);

	ReceiverMeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ReceiverMesh"));
	ReceiverMeshComp->SetupAttachment(WeaponRoot);
	ReceiverMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ReceiverMeshComp->bReceivesDecals = false;		// la pintura del piso y las quemaduras no se pintan sobre el arma

	// Marca este mesh para el sistema de First Person Rendering de Unreal (5.5+): se renderiza
	// con el FOV/profundidad custom de la cámara en vez del FOV normal de la escena, así no se
	// mete dentro de otra geometría (paredes) ni la cámara se mete dentro de él. Necesita que
	// FirstPersonFieldOfView/FirstPersonScale estén configurados en la cámara para hacer algo.
	ReceiverMeshComp->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
}

void AMW19WeaponActor::InitializeWeapon(UWeaponReceiverDataAsset* InReceiverData)
{
	if (!InReceiverData)
	{
		UE_LOG(LogTemp, Warning, TEXT("MW19WeaponActor: InitializeWeapon llamado con ReceiverData nulo."));
		return;
	}

	ReceiverData = InReceiverData;

	ReceiverMeshComp->SetSkeletalMesh(ReceiverData->ReceiverMesh);
	if (ReceiverData->AnimBlueprintClass)
	{
		ReceiverMeshComp->SetAnimInstanceClass(ReceiverData->AnimBlueprintClass);
	}

	// Limpiamos piezas previas (por si se re-arma el arma, ej: cambiar de arma entera)
	for (auto& Pair : PartMeshComponents)
	{
		if (Pair.Value)
		{
			Pair.Value->DestroyComponent();
		}
	}
	PartMeshComponents.Empty();
	CurrentParts.Empty();
	RecalculateStats();	// sin piezas (cuchillo, puños) nadie más las calcula: corrían a la velocidad por defecto del personaje

	// Importante: equipamos primero las piezas que attachean directo al Receiver, y recién
	// después las que dependen de otra pieza (ej: Muzzle depende de Barrel). Dos pasadas simples
	// alcanzan porque en este sistema una pieza solo puede depender de otra, no encadenar 3+.
	TArray<UWeaponPartDataAsset*> DirectToReceiver;
	TArray<UWeaponPartDataAsset*> DependsOnOtherPart;

	TMap<EWeaponPartSlot, TObjectPtr<UWeaponPartDataAsset>> Loadout = ReceiverData->DefaultParts;
	for (UWeaponPartDataAsset* Part : PartOverrides)
	{
		if (Part) Loadout.Add(Part->Slot, Part);
	}
	for (const auto& DefaultPart : Loadout)
	{
		if (!DefaultPart.Value) continue;

		if (DefaultPart.Value->AttachToSlot == EWeaponPartSlot::Receiver)
		{
			DirectToReceiver.Add(DefaultPart.Value);
		}
		else
		{
			DependsOnOtherPart.Add(DefaultPart.Value);
		}
	}

	for (UWeaponPartDataAsset* Part : DirectToReceiver) EquipPart(Part);
	for (UWeaponPartDataAsset* Part : DependsOnOtherPart) EquipPart(Part);
	UpdateIronSights();
}

USkeletalMeshComponent* AMW19WeaponActor::GetOrCreatePartComponent(EWeaponPartSlot Slot)
{
	if (TObjectPtr<USkeletalMeshComponent>* Existing = PartMeshComponents.Find(Slot))
	{
		return *Existing;
	}

	const FName CompName = *FString::Printf(TEXT("PartMesh_%s"), *UEnum::GetValueAsString(Slot));
	USkeletalMeshComponent* NewComp = NewObject<USkeletalMeshComponent>(this, CompName);
	NewComp->SetupAttachment(ReceiverMeshComp);
	NewComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NewComp->SetCanEverAffectNavigation(false);
	NewComp->bReceivesDecals = false;

	// Marcamos TODAS las piezas como First Person (uniforme) — se probó separar solo las
	// piezas traseras (Receiver/Magazine/Stock/Grip) del cañón/boca para lograr el efecto de
	// "atrás se ve más grande, adelante normal", pero como son piezas físicamente pegadas de
	// un mismo objeto rígido, tener cada mitad en un modo de proyección distinto rompía la
	// continuidad visual en la unión (se veían desalineadas). El motor no tiene un blend
	// nativo entre ambos modos para partes de un mismo objeto — es un interruptor binario por
	// componente. Volvemos a lo que sí funciona sin romper nada.
	NewComp->FirstPersonPrimitiveType = bWorldModel ? EFirstPersonPrimitiveType::None : EFirstPersonPrimitiveType::FirstPerson;
	NewComp->SetOnlyOwnerSee(ReceiverMeshComp->bOnlyOwnerSee);
	NewComp->SetOwnerNoSee(ReceiverMeshComp->bOwnerNoSee);

	NewComp->RegisterComponent();

	PartMeshComponents.Add(Slot, NewComp);
	return NewComp;
}

USkeletalMeshComponent* AMW19WeaponActor::ResolveParentComponent(EWeaponPartSlot AttachToSlot) const
{
	if (AttachToSlot == EWeaponPartSlot::Receiver)
	{
		return ReceiverMeshComp;
	}

	if (const TObjectPtr<USkeletalMeshComponent>* Found = PartMeshComponents.Find(AttachToSlot))
	{
		return *Found;
	}

	// La pieza "padre" (ej: Barrel) todavía no fue equipada; devolvemos el Receiver como fallback
	// para no romper el ensamble, pero avisamos por log porque probablemente sea un error de setup.
	UE_LOG(LogTemp, Warning, TEXT("MW19WeaponActor: no se encontró la pieza padre para AttachToSlot=%s. "
		"Asegurate de equipar esa pieza antes (o revisa el orden en DefaultParts)."),
		*UEnum::GetValueAsString(AttachToSlot));
	return ReceiverMeshComp;
}

void AMW19WeaponActor::EquipPart(UWeaponPartDataAsset* PartData)
{
	if (!PartData || PartData->Slot == EWeaponPartSlot::Receiver)
	{
		return;
	}

	CurrentParts.Add(PartData->Slot, PartData);
	AttachPartMesh(PartData);
	RecalculateStats();
	UpdateIronSights();
}

void AMW19WeaponActor::AttachPartMesh(UWeaponPartDataAsset* PartData)
{
	if (!PartData || !PartData->PartMesh)
	{
		return;
	}

	USkeletalMeshComponent* ParentComp = ResolveParentComponent(PartData->AttachToSlot);
	USkeletalMeshComponent* PartComp = GetOrCreatePartComponent(PartData->Slot);

	// Chequeamos el socket ANTES de tocar nada: así una pieza sin socket disponible (ej: Stock
	// en una pistola cuyo Receiver nunca tuvo "Socket_Stock") queda prolijamente oculta,
	// en vez de aparecer mal posicionada en el origen del componente padre.
	const bool bSocketExists = !PartData->AttachSocketName.IsNone() && ParentComp->DoesSocketExist(PartData->AttachSocketName);

	if (!bSocketExists)
	{
		PartComp->SetSkeletalMesh(nullptr);
		PartComp->SetVisibility(false);
		SuccessfullyAttachedSlots.Remove(PartData->Slot);

		UE_LOG(LogTemp, Verbose, TEXT("MW19WeaponActor: '%s' no tiene el socket '%s' en '%s' — este arma no soporta ese slot, se omite."),
			*PartData->DisplayName.ToString(), *PartData->AttachSocketName.ToString(), *ParentComp->GetName());
		return;
	}

	PartComp->SetSkeletalMesh(PartData->PartMesh);
	PartComp->SetVisibility(true);

	// Leader Pose: la pieza sigue la animación del componente padre (huesos compartidos se sincronizan solos).
	// Esto es lo que hace que, al disparar o recargar, TODAS las piezas se muevan juntas automáticamente.
	// Excepción: piezas con miras abatibles propias (tag_sight_on2/off2 en el cañón). Una malla con Leader Pose no puede
	// ocultar huesos (ShouldUpdateBoneVisibility = false), y estas piezas no comparten huesos animados con el padre
	// (solo el de anclaje, que el attach ya resuelve), así que van sin Leader Pose.
	const bool bHasOwnSightBones = PartComp->GetBoneIndex(TEXT("tag_sight_on2")) != INDEX_NONE || PartComp->GetBoneIndex(TEXT("tag_sight_off2")) != INDEX_NONE;
	PartComp->SetLeaderPoseComponent(bHasOwnSightBones ? nullptr : ParentComp);

	// Attach "crudo": pega el ORIGEN del componente al socket del padre. Si el pivote del mesh
	// no está exactamente en el punto de conexión, esto solo, queda descalzado.
	PartComp->AttachToComponent(
		ParentComp,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		PartData->AttachSocketName
	);

	// Corrección por match de huesos: si la propia pieza (ej: el Barrel) tiene un hueso con el
	// MISMO nombre que el socket de conexión (ej: "tag_barrel_attach" en ambos lados), usamos
	// ESE hueso como punto de referencia real en vez del origen/pivote del mesh. Así el ensamble
	// no depende de que el pivote esté perfecto en Blender — solo de que el hueso esté bien puesto.
	const bool bPartHasMatchingBone = !PartData->AttachSocketName.IsNone() && PartComp->DoesSocketExist(PartData->AttachSocketName);

	if (bPartHasMatchingBone)
	{
		const FTransform BoneLocalOffset = PartComp->GetSocketTransform(PartData->AttachSocketName, RTS_Component);
		// Combinamos con el RelativeOffset manual del Data Asset (para ajuste fino extra si hace falta).
		PartComp->SetRelativeTransform(BoneLocalOffset.Inverse() * PartData->RelativeOffset);
	}
	else
	{
		// Fallback: sin hueso propio que matchear, usamos el pivote del mesh tal cual (comportamiento anterior)
		PartComp->SetRelativeTransform(PartData->RelativeOffset);

		UE_LOG(LogTemp, Verbose, TEXT("MW19WeaponActor: '%s' no tiene un hueso propio llamado '%s' — usando el pivote del mesh, revisá que esté bien puesto en Blender."),
			*PartData->DisplayName.ToString(), *PartData->AttachSocketName.ToString());
	}

	SuccessfullyAttachedSlots.Add(PartData->Slot);
}

bool AMW19WeaponActor::IsSlotAttached(EWeaponPartSlot Slot) const
{
	return SuccessfullyAttachedSlots.Contains(Slot);
}

TArray<EWeaponPartSlot> AMW19WeaponActor::GetAttachedSlots() const
{
	return SuccessfullyAttachedSlots.Array();
}

UWeaponPartDataAsset* AMW19WeaponActor::GetEquippedPart(EWeaponPartSlot Slot) const
{
	if (const TObjectPtr<UWeaponPartDataAsset>* Found = CurrentParts.Find(Slot))
	{
		return *Found;
	}
	return nullptr;
}

void AMW19WeaponActor::RecalculateStats()
{
	FWeaponAggregatedStats NewStats;

	if (ReceiverData)
	{
		NewStats.Damage = ReceiverData->BaseDamage;
		NewStats.RoundsPerMinute = ReceiverData->BaseRoundsPerMinute;
		NewStats.EffectiveRange = ReceiverData->BaseEffectiveRange;
		NewStats.MagazineCapacity = ReceiverData->BaseMagazineCapacity;
		NewStats.Full = ReceiverData->Stats;
	}

	// Multiplicadores "nuevos" de las piezas, acumulados aparte y aplicados a Full al final.
	float DamageRangeMult = 1.f;
	float RangeBonusCm = 0.f;
	float BulletVelocityMult = 1.f;
	float ReloadTimeMult = 1.f;
	float ActionToFireMult = 1.f;
	float RecoilControlMult = 1.f;
	float IdleSwayMult = 1.f;
	float ADSMoveSpeedMult = 1.f;

	// Los multiplicadores se acumulan multiplicando (ej: dos piezas con 1.1x de recoil dan 1.21x total);
	// los "bonus" (rango, capacidad de cargador) se acumulan sumando.
	for (const auto& Pair : CurrentParts)
	{
		const UWeaponPartDataAsset* Part = Pair.Value;
		if (!Part) continue;

		// Si el slot no llegó a attachearse de verdad (ej: Stock en una pistola sin ese socket),
		// no debe aportar stats tampoco — sería raro que algo invisible afecte el recoil.
		if (!SuccessfullyAttachedSlots.Contains(Pair.Key)) continue;

		NewStats.RecoilMultiplier *= Part->RecoilMultiplier;
		NewStats.SpreadMultiplier *= Part->SpreadMultiplier;
		NewStats.ADSSpeedMultiplier *= Part->ADSSpeedMultiplier;
		NewStats.MovementSpeedMultiplier *= Part->MovementSpeedMultiplier;

		NewStats.EffectiveRange += Part->RangeBonus;
		RangeBonusCm += Part->RangeBonus;

		DamageRangeMult *= Part->DamageRangeMultiplier;
		BulletVelocityMult *= Part->BulletVelocityMultiplier;
		ReloadTimeMult *= Part->ReloadTimeMultiplier;
		ActionToFireMult *= Part->ActionToFireMultiplier;
		RecoilControlMult *= Part->RecoilControlMultiplier;
		IdleSwayMult *= Part->IdleSwayMultiplier;
		ADSMoveSpeedMult *= Part->ADSMoveSpeedMultiplier;

		if (Part->Slot == EWeaponPartSlot::Magazine)
		{
			NewStats.MagazineCapacity += Part->MagazineCapacityBonus;
		}
	}

	NewStats.MagazineCapacity = FMath::Max(NewStats.MagazineCapacity, 1);
	NewStats.EffectiveRange = FMath::Max(NewStats.EffectiveRange, 0.f);

	// --- Aplicar piezas a las stats completas ---
	FWeaponBaseStats& Full = NewStats.Full;

	Full.DamageRanges.Sort([](const FWeaponDamageRangeBracket& A, const FWeaponDamageRangeBracket& B)
	{
		return A.StartMeters < B.StartMeters;
	});
	for (FWeaponDamageRangeBracket& Bracket : Full.DamageRanges)
	{
		if (Bracket.StartMeters > 0.f)
		{
			Bracket.StartMeters = FMath::Max(Bracket.StartMeters * DamageRangeMult + RangeBonusCm / 100.f, 0.f);
		}
	}

	Full.BulletVelocity *= BulletVelocityMult;
	Full.Handling.ReloadTimeMs *= ReloadTimeMult;
	Full.Handling.ADSTimeMs *= NewStats.ADSSpeedMultiplier;
	Full.Handling.ADSInAirTimeMs *= NewStats.ADSSpeedMultiplier;
	Full.Handling.ADSOutTimeMs *= NewStats.ADSSpeedMultiplier;
	Full.Handling.SprintToFireMs *= ActionToFireMult;
	Full.Handling.SprintToFireInAirMs *= ActionToFireMult;
	Full.Handling.SlideToFireMs *= ActionToFireMult;
	Full.Handling.DiveToFireMs *= ActionToFireMult;
	Full.Recoil.HorizontalRecoilControlDegPerSec *= RecoilControlMult;
	Full.Recoil.VerticalRecoilControlDegPerSec *= RecoilControlMult;
	Full.Sway.IdleADSSwayDegPerSec *= IdleSwayMult;
	Full.Mobility.ADSMoveSpeed *= ADSMoveSpeedMult;

	CachedStats = NewStats;

	// Cada vez que cambian las piezas (equipar/reemplazar), volvemos a armar las MID — piezas
	// nuevas necesitan su propia instancia para el efecto de compresión por distancia.
	SetupDepthCompressionMaterials();
}

void AMW19WeaponActor::SetupDepthCompressionMaterials()
{
	DepthCompressionMIDs.Reset();

	if (!bEnableDepthCompressionEffect)
	{
		return;
	}

	TArray<USkeletalMeshComponent*> AllComps;
	AllComps.Add(ReceiverMeshComp);
	for (const auto& Pair : PartMeshComponents)
	{
		if (Pair.Value)
		{
			AllComps.Add(Pair.Value);
		}
	}

	for (USkeletalMeshComponent* Comp : AllComps)
	{
		if (!Comp) continue;

		const int32 NumMats = Comp->GetNumMaterials();
		for (int32 MatIndex = 0; MatIndex < NumMats; ++MatIndex)
		{
			if (UMaterialInstanceDynamic* MID = Comp->CreateAndSetMaterialInstanceDynamic(MatIndex))
			{
				DepthCompressionMIDs.Add(MID);
			}
		}
	}
}

void AMW19WeaponActor::UpdateDepthCompressionReferencePoint()
{
	if (!bEnableDepthCompressionEffect || !ReceiverMeshComp)
	{
		return;
	}

	// Si por algún motivo las MID no se armaron todavía (ej: se llamó antes de que el arma
	// termine de inicializarse), las armamos acá como red de seguridad.
	if (DepthCompressionMIDs.Num() == 0)
	{
		SetupDepthCompressionMaterials();
	}

	if (!ReceiverMeshComp->DoesSocketExist(AimRearBoneName))
	{
		return;
	}

	const FVector RefPointWorld = ReceiverMeshComp->GetSocketLocation(AimRearBoneName);

	for (UMaterialInstanceDynamic* MID : DepthCompressionMIDs)
	{
		if (MID)
		{
			MID->SetVectorParameterValue(DepthCompressionReferencePointParamName, FVector4(RefPointWorld, 0.f));
		}
	}
}

FTransform AMW19WeaponActor::GetGripAlignTransform() const
{
	if (ReceiverMeshComp && ReceiverMeshComp->DoesSocketExist(GripAlignBoneName))
	{
		return ReceiverMeshComp->GetSocketTransform(GripAlignBoneName);
	}

	UE_LOG(LogTemp, Warning, TEXT("MW19WeaponActor: no se encontró el hueso de agarre '%s' en el Receiver."),
		*GripAlignBoneName.ToString());
	return ReceiverMeshComp ? ReceiverMeshComp->GetComponentTransform() : GetActorTransform();
}

FTransform AMW19WeaponActor::GetAimFocusTransform() const
{
	// --- Punto delantero (tag_weapon_focus): asa delantera, por donde sale la bala ---
	FTransform FrontTransform;
	bool bFoundFront = false;

	if (const TObjectPtr<USkeletalMeshComponent>* BarrelComp = PartMeshComponents.Find(EWeaponPartSlot::Barrel))
	{
		if (*BarrelComp && (*BarrelComp)->DoesSocketExist(AimFocusBoneName))
		{
			FrontTransform = (*BarrelComp)->GetSocketTransform(AimFocusBoneName);
			bFoundFront = true;
		}
	}
	if (!bFoundFront && ReceiverMeshComp && ReceiverMeshComp->DoesSocketExist(AimFocusBoneName))
	{
		FrontTransform = ReceiverMeshComp->GetSocketTransform(AimFocusBoneName);
		bFoundFront = true;
	}

	if (!bFoundFront)
	{
		// El cuchillo y los puños no tienen miras; en un arma de fuego se avisa una vez (antes, una línea por cuadro).
		if (!bNoSightWarned && GetReceiverData() && GetReceiverData()->WeaponClass != EMW19WeaponClass::Melee)
		{
			UE_LOG(LogTemp, Warning, TEXT("MW19WeaponActor: %s no tiene el hueso delantero '%s'."), *GetReceiverData()->GetName(), *AimFocusBoneName.ToString());
		}
		bNoSightWarned = true;
		return GetMuzzleTransform();
	}

	// --- Punto trasero (tag_align_gun): asa trasera, normalmente en el Grip o el Receiver ---
	FTransform RearTransform;
	bool bFoundRear = false;

	if (const TObjectPtr<USkeletalMeshComponent>* GripComp = PartMeshComponents.Find(EWeaponPartSlot::Grip))
	{
		if (*GripComp && (*GripComp)->DoesSocketExist(AimRearBoneName))
		{
			RearTransform = (*GripComp)->GetSocketTransform(AimRearBoneName);
			bFoundRear = true;
		}
	}
	if (!bFoundRear && ReceiverMeshComp && ReceiverMeshComp->DoesSocketExist(AimRearBoneName))
	{
		RearTransform = ReceiverMeshComp->GetSocketTransform(AimRearBoneName);
		bFoundRear = true;
	}

	if (!bFoundRear)
	{
		// Sin punto trasero no podemos calcular el eje; usamos la rotación propia del hueso
		// delantero como fallback (comportamiento del sistema anterior).
		UE_LOG(LogTemp, Warning, TEXT("MW19WeaponActor: no se encontró el hueso trasero '%s', usando solo la rotación del delantero."), *AimRearBoneName.ToString());
		return FrontTransform;
	}

	// --- Eje de puntería real: trasero -> delantero (no confiamos en la rotación de un solo hueso) ---
	const FVector AimAxis = (FrontTransform.GetLocation() - RearTransform.GetLocation()).GetSafeNormal();
	if (AimAxis.IsNearlyZero())
	{
		return FrontTransform;
	}

	// Mantenemos el "arriba" del hueso delantero como referencia para que no gire feo en roll.
	const FVector UpHint = FrontTransform.GetRotation().GetAxisZ();

	FTransform Result;
	Result.SetLocation(FrontTransform.GetLocation());
	Result.SetRotation(FRotationMatrix::MakeFromXZ(AimAxis, UpHint).ToQuat());
	return Result;
}

void AMW19WeaponActor::AttachToHandSocket(USkeletalMeshComponent* HandMesh, FName HandSocketName)
{
	if (!HandMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("MW19WeaponActor: AttachToHandSocket llamado con HandMesh nulo."));
		return;
	}

	// 1) Pegamos el ROOT del actor exacto al socket de la mano (posición "cruda", sin corregir todavía)
	AttachToComponent(HandMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocketName);

	// 2) Calculamos dónde está el hueso de agarre (j_gun) relativo AL PROPIO ReceiverMeshComp
	//    (espacio local, fijo, no depende de dónde esté el arma parada en el mundo ahora mismo).
	if (!ReceiverMeshComp->DoesSocketExist(GripAlignBoneName))
	{
		UE_LOG(LogTemp, Warning, TEXT("MW19WeaponActor: no se pudo alinear el agarre, falta el hueso '%s' en el Receiver."),
			*GripAlignBoneName.ToString());
		return;
	}

	const FTransform GripBoneLocalOffset = ReceiverMeshComp->GetSocketTransform(GripAlignBoneName, RTS_Component);

	// 3) Desplazamos el Receiver (no el actor) por el offset inverso, así el hueso de agarre
	//    -y no el pivote del actor- termina exactamente sobre el socket de la mano.
	ReceiverMeshComp->SetRelativeTransform(GripBoneLocalOffset.Inverse());
}

FTransform AMW19WeaponActor::GetMuzzleTransform() const
{
	static const FName MuzzleSocket = TEXT("Socket_MuzzleExit");

	if (const TObjectPtr<USkeletalMeshComponent>* MuzzleComp = PartMeshComponents.Find(EWeaponPartSlot::Muzzle))
	{
		if (*MuzzleComp && (*MuzzleComp)->DoesSocketExist(MuzzleSocket))
		{
			return (*MuzzleComp)->GetSocketTransform(MuzzleSocket);
		}
	}

	if (const TObjectPtr<USkeletalMeshComponent>* BarrelComp = PartMeshComponents.Find(EWeaponPartSlot::Barrel))
	{
		if (*BarrelComp && (*BarrelComp)->DoesSocketExist(MuzzleSocket))
		{
			return (*BarrelComp)->GetSocketTransform(MuzzleSocket);
		}
	}

	if (ReceiverMeshComp && ReceiverMeshComp->DoesSocketExist(MuzzleSocket))
	{
		return ReceiverMeshComp->GetSocketTransform(MuzzleSocket);
	}

	return ReceiverMeshComp ? ReceiverMeshComp->GetComponentTransform() : GetActorTransform();
}

void AMW19WeaponActor::PlayFireMontage()
{
	if (!ReceiverData || !ReceiverData->FireMontage || !ReceiverMeshComp)
	{
		return;
	}

	if (UAnimInstance* AnimInstance = ReceiverMeshComp->GetAnimInstance())
	{
		AnimInstance->Montage_Play(ReceiverData->FireMontage);
	}
}

void AMW19WeaponActor::PlayReloadMontage(float PlayRate)
{
	if (!ReceiverData || !ReceiverData->ReloadMontage || !ReceiverMeshComp)
	{
		return;
	}

	if (UAnimInstance* AnimInstance = ReceiverMeshComp->GetAnimInstance())
	{
		AnimInstance->Montage_Play(ReceiverData->ReloadMontage, FMath::Max(PlayRate, 0.01f));
	}
}

void AMW19WeaponActor::StopReloadMontage()
{
	if (!ReceiverData || !ReceiverData->ReloadMontage || !ReceiverMeshComp)
	{
		return;
	}

	if (UAnimInstance* AnimInstance = ReceiverMeshComp->GetAnimInstance())
	{
		AnimInstance->Montage_Stop(0.15f, ReceiverData->ReloadMontage);
	}
}

// ---------------- IK DE MANOS ----------------

FTransform AMW19WeaponActor::GetRightHandIKTransform() const
{
	if (ReceiverMeshComp && ReceiverMeshComp->DoesSocketExist(RightHandIKSocketName))
	{
		return ReceiverMeshComp->GetSocketTransform(RightHandIKSocketName);
	}
	return GetActorTransform();
}

FTransform AMW19WeaponActor::GetLeftHandIKTransform() const
{
	if (const TObjectPtr<USkeletalMeshComponent>* BarrelComp = PartMeshComponents.Find(EWeaponPartSlot::Barrel))
	{
		if (*BarrelComp && (*BarrelComp)->DoesSocketExist(LeftHandIKSocketName))
		{
			return (*BarrelComp)->GetSocketTransform(LeftHandIKSocketName);
		}
	}
	return GetActorTransform();
}

TArray<USkeletalMeshComponent*> AMW19WeaponActor::GetAllMeshComponents() const
{
	TArray<USkeletalMeshComponent*> Result;
	if (ReceiverMeshComp)
	{
		Result.Add(ReceiverMeshComp);
	}
	for (const TPair<EWeaponPartSlot, TObjectPtr<USkeletalMeshComponent>>& Pair : PartMeshComponents)
	{
		if (Pair.Value)
		{
			Result.Add(Pair.Value);
		}
	}
	return Result;
}

UAnimSequence* AMW19WeaponActor::FindWeaponClip(UAnimSequence* ArmsClip, const UWeaponAnimSet* AnimSet)
{
	if (!ArmsClip || !AnimSet)
	{
		return nullptr;
	}
	if (const TObjectPtr<UAnimSequence>* Mapped = AnimSet->WeaponClips.Find(ArmsClip))
	{
		return Mapped->Get();
	}
	if (const TObjectPtr<UAnimSequence>* Cached = WeaponClipCache.Find(ArmsClip))
	{
		return Cached->Get();
	}
	// Por nombre: <WeaponClipsFolder>/<nombre del clip de brazos>, sobre el esqueleto del receiver.
	UAnimSequence* Found = nullptr;
	if (!AnimSet->WeaponClipsFolder.IsEmpty())
	{
		const FString Name = ArmsClip->GetName();
		const FString Path = FString::Printf(TEXT("%s/%s.%s"), *AnimSet->WeaponClipsFolder, *Name, *Name);
		// Solo si existe (registro de assets): un LoadObject de algo que no existe igual vacía la cola de carga (~100 ms).
		Found = FPackageName::DoesPackageExist(AnimSet->WeaponClipsFolder / Name) ? LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
		if (Found && ReceiverMeshComp && ReceiverMeshComp->GetSkeletalMeshAsset()
			&& Found->GetSkeleton() != ReceiverMeshComp->GetSkeletalMeshAsset()->GetSkeleton())
		{
			UE_LOG(LogTemp, Warning, TEXT("[WEAPON ANIM] %s no está sobre el esqueleto del receiver; se ignora."), *Path);
			Found = nullptr;
		}
	}
	WeaponClipCache.Add(ArmsClip, Found);
	return Found;
}

void AMW19WeaponActor::SyncWeaponAnimation(const UMW19WeaponAnimInstance* ArmsAnim, const UWeaponAnimSet* AnimSet)
{
	if (!ReceiverMeshComp || !ArmsAnim)
	{
		return;
	}

	// Clip "de arma" para la acción actual de los brazos (recarga, disparo, inspect, raise...).
	UAnimSequence* ArmsClip = nullptr;
	float Time = 0.f;
	if (ArmsAnim->IsActionPlaying() || ArmsAnim->GetActionWeight() > 0.f)
	{
		const FMW19AnimTriplet Triplet = ArmsAnim->GetCurrentActionTriplet();
		// Usamos el clip que lleva el movimiento: la Base si es un clip de verdad, si no la capa L.
		ArmsClip = (Triplet.Base && Triplet.Base->GetPlayLength() >= 0.1f) ? Triplet.Base.Get() : Triplet.PoseL.Get();
		Time = ArmsAnim->ActionTimeElapsed;
	}
	SyncWeaponAnimationFromClip(ArmsClip, Time, AnimSet);
}

void AMW19WeaponActor::SyncWeaponAnimationFromClip(UAnimSequence* ArmsClip, float Time, const UWeaponAnimSet* AnimSet)
{
	if (!ReceiverMeshComp)
	{
		return;
	}
	UAnimSequence* Clip = nullptr;
	CurrentArmsClipName.Reset();
	if (ArmsClip)
	{
		CurrentArmsClipName = ArmsClip->GetName();
		Clip = FindWeaponClip(ArmsClip, AnimSet);
		Time = FMath::Max(0.f, Time + CVarWeaponAnimTimeOffset.GetValueOnGameThread());
	}

	if (Clip)
	{
		if (!PlayClipOnComponent(ReceiverMeshComp, Clip, Time))
		{
			Clip = nullptr;
		}
		CurrentWeaponClip = Clip;
	}
	else if (CurrentWeaponClip)
	{
		// Sin clip de arma: volvemos a la pose de referencia (arma quieta).
		if (UAnimSingleNodeInstance* SNI = ReceiverMeshComp->GetSingleNodeInstance())
		{
			SNI->SetAnimationAsset(nullptr, false);
		}
		CurrentWeaponClip = nullptr;
	}

	// Piezas con esqueleto propio (p. ej. el cargador: j_mag1, j_follower, balas): si hay un clip del
	// mismo nombre en <WeaponClipsFolder>/<pieza>/, se anima esa pieza por separado (sin Leader Pose
	// mientras dura); si no, sigue al receiver por Leader Pose como siempre.
	SyncPartAnimations(AnimSet, CurrentArmsClipName.IsEmpty() ? -1.f : Time);
}

// Una sola vez por carpeta de clips: se cargan juntos todos los clips de piezas que existen (Asset Registry). Antes
// se pedían de a uno con LoadObject en el cuadro en que arrancaba cada acción; aunque el clip no existiera, eso
// vaciaba la cola de carga (FlushAsyncLoading) y el cuadro duraba ~100 ms: el arma saltaba 10-30 cm de golpe
// (medido con cg_autoTest lhand en slide+salto, recarga en el aire y sprint). Lo que no está en el registro ya no
// se busca en disco. La lista vale para todas las armas (antes cada arma nueva volvía a recorrer la carpeta).
const TMap<FString, UAnimSequence*>& AMW19WeaponActor::PartClipsIn(const FString& Folder)
{
	static TMap<FString, TMap<FString, UAnimSequence*>> ByFolder;
	if (const TMap<FString, UAnimSequence*>* Known = ByFolder.Find(Folder)) return *Known;
	TMap<FString, UAnimSequence*>& Out = ByFolder.Add(Folder);
	IAssetRegistry::GetChecked().ScanPathsSynchronous({ Folder }, /*bForceRescan*/ false);
	TArray<FAssetData> Assets;
	IAssetRegistry::GetChecked().GetAssetsByPath(FName(*Folder), Assets, /*bRecursive*/ true);
	for (const FAssetData& A : Assets)
	{
		if (A.AssetClassPath != UAnimSequence::StaticClass()->GetClassPathName()) continue;
		if (UAnimSequence* Seq = Cast<UAnimSequence>(A.GetAsset()))
		{
			Seq->AddToRoot(); // la lista es de punteros comunes
			Out.Add(A.GetObjectPathString(), Seq);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[WEAPON ANIM] %d clips de piezas cargados de %s"), Out.Num(), *Folder);
	return Out;
}

void AMW19WeaponActor::SyncPartAnimations(const UWeaponAnimSet* AnimSet, float Time)
{
	if (!AnimSet || AnimSet->WeaponClipsFolder.IsEmpty())
	{
		return;
	}
	const TMap<FString, UAnimSequence*>& Prewarmed = PartClipsIn(AnimSet->WeaponClipsFolder);
	auto FindClip = [&Prewarmed](const FString& Path) -> UAnimSequence* { return Prewarmed.FindRef(Path); };
	for (const TPair<EWeaponPartSlot, TObjectPtr<USkeletalMeshComponent>>& Pair : PartMeshComponents)
	{
		USkeletalMeshComponent* Comp = Pair.Value;
		if (!Comp || !Comp->GetSkeletalMeshAsset())
		{
			continue;
		}
		UAnimSequence* Clip = nullptr;
		if (Time >= 0.f && !CurrentArmsClipName.IsEmpty())
		{
			FString Slot = UEnum::GetValueAsString(Pair.Key);
			Slot.Split(TEXT("::"), nullptr, &Slot);
			const FString Key = Slot.ToLower() + TEXT("/") + CurrentArmsClipName;
			if (const TObjectPtr<UAnimSequence>* Cached = PartClipCache.Find(Key))
			{
				Clip = Cached->Get();
			}
			else
			{
				const FString Path = FString::Printf(TEXT("%s/%s/%s.%s"), *AnimSet->WeaponClipsFolder, *Slot.ToLower(), *CurrentArmsClipName, *CurrentArmsClipName);
				Clip = FindClip(Path);
				if (Clip && Clip->GetSkeleton() != Comp->GetSkeletalMeshAsset()->GetSkeleton())
				{
					Clip = nullptr;
				}
				PartClipCache.Add(Key, Clip);
				UE_LOG(LogTemp, Verbose, TEXT("[WEAPON ANIM] pieza %s: %s -> %s"), *Slot, *Path, Clip ? TEXT("OK") : TEXT("no encontrado"));
			}
		}

		// Sin acción con clip propio, el cargador muestra las balas que quedan: bullet_additive_30 tiene un
		// cuadro por bala disparada (0 = lleno ... 29 = queda una) y empty_additive es el cargador vacío.
		float PartTime = Time;
		if (!Clip && DisplayedAmmo >= 0 && Pair.Key == EWeaponPartSlot::Magazine && AnimSet->Reload.Base)
		{
			FString Prefix = AnimSet->Reload.Base->GetName();
			Prefix.RemoveFromEnd(TEXT("_reload"));
			auto LoadAmmoClip = [&](const FString& Name) -> UAnimSequence*
			{
				if (const TObjectPtr<UAnimSequence>* Cached = AmmoClipCache.Find(Name))
				{
					return Cached->Get();
				}
				const FString Path = FString::Printf(TEXT("%s/magazine/%s.%s"), *AnimSet->WeaponClipsFolder, *Name, *Name);
				UAnimSequence* Found = FindClip(Path);
				// Clips sin pistas (p. ej. el empty_additive de la M4 sobre el cargador) no sirven.
				if (Found && (Found->GetSkeleton() != Comp->GetSkeletalMeshAsset()->GetSkeleton() || !HasTracks(Found)))
				{
					Found = nullptr;
				}
				AmmoClipCache.Add(Name, Found);
				return Found;
			};
			const float FrameTime = 1.f / 30.f;
			// Kastov: bullet_additive_30 (un cuadro por bala disparada, 0 = lleno) + empty_additive para el vacío.
			// M4: un solo bullet_additive de 31 cuadros (el último = vacío) y un empty_additive sin pistas.
			Clip = DisplayedAmmo == 0 ? LoadAmmoClip(Prefix + TEXT("_empty_additive")) : nullptr;
			if (Clip)
			{
				PartTime = 0.f;
			}
			else if ((Clip = LoadAmmoClip(Prefix + TEXT("_bullet_additive_30"))) != nullptr)
			{
				PartTime = FMath::Clamp(30 - DisplayedAmmo, 0, 29) * FrameTime;
			}
			else if ((Clip = LoadAmmoClip(Prefix + TEXT("_bullet_additive"))) != nullptr)
			{
				const int32 LastFrame = FMath::Max(FMath::RoundToInt(Clip->GetPlayLength() / FrameTime) - 1, 1); // 31 cuadros -> 0..30
				PartTime = FMath::Clamp(LastFrame - DisplayedAmmo, 0, LastFrame) * FrameTime;
			}
		}

		if (Clip)
		{
			if (Comp->LeaderPoseComponent.IsValid())
			{
				PartSavedLeaders.Add(Comp, Comp->LeaderPoseComponent.Get());
				Comp->SetLeaderPoseComponent(nullptr);
				// Con Leader Pose los huesos de la pieza copian el espacio de componente del receiver, por eso
				// el componente se había colocado con la inversa de ESE hueso. Con su propio clip los huesos
				// salen de su esqueleto, así que el componente tiene que ir con la inversa de la referencia
				// propia del hueso de anclaje (si no, el cargador queda en la raíz del arma y no en el encastre).
				PartSavedRelative.Add(Comp, Comp->GetRelativeTransform());
				const FReferenceSkeleton& RefSkel = Comp->GetSkeletalMeshAsset()->GetRefSkeleton();
				int32 BoneIndex = RefSkel.FindBoneIndex(Comp->GetAttachSocketName());
				FTransform OwnRef = FTransform::Identity;
				while (BoneIndex != INDEX_NONE)
				{
					OwnRef = OwnRef * RefSkel.GetRefBonePose()[BoneIndex];
					BoneIndex = RefSkel.GetParentIndex(BoneIndex);
				}
				Comp->SetRelativeTransform(OwnRef.Inverse());
			}
			PlayClipOnComponent(Comp, Clip, PartTime);
			// Los cargadores "estacionados" (el viejo después de tirarlo, el nuevo antes de agarrarlo) en IW se
			// esconden por notetrack; acá se ocultan cuando el hueso está lejos del encastre (si no, flotan en el aire).
			UpdateParkedMagazineVisibility(Comp);
		}
		else if (bWorldModel)
		{
			// El arma del mundo no usa Leader Pose: al terminar la acción la pieza vuelve a su referencia y el cargador de
			// repuesto (j_mag2) se vuelve a esconder.
			UAnimSingleNodeInstance* SNI = Comp->GetSingleNodeInstance();
			if (SNI && SNI->GetAnimationAsset())
			{
				SNI->SetAnimationAsset(nullptr, false);
				if (Comp->GetBoneIndex(TEXT("j_mag2")) != INDEX_NONE) Comp->HideBoneByName(TEXT("j_mag2"), PBO_None);
				if (Comp->GetBoneIndex(TEXT("j_mag1")) != INDEX_NONE) Comp->UnHideBoneByName(TEXT("j_mag1"));
			}
		}
		else if (const TWeakObjectPtr<USkinnedMeshComponent>* Saved = PartSavedLeaders.Find(Comp))
		{
			if (UAnimSingleNodeInstance* SNI = Comp->GetSingleNodeInstance())
			{
				SNI->SetAnimationAsset(nullptr, false);
			}
			Comp->SetLeaderPoseComponent(Saved->Get());
			if (const FTransform* Rel = PartSavedRelative.Find(Comp))
			{
				Comp->SetRelativeTransform(*Rel);
				PartSavedRelative.Remove(Comp);
			}
			PartSavedLeaders.Remove(Comp);
		}
	}
}

bool AMW19WeaponActor::PlayClipOnComponent(USkeletalMeshComponent* Comp, UAnimSequence* Clip, float Time)
{
	// Todo a través de la instancia single-node y con chequeos: en el editor (PIE) la instancia puede
	// no existir todavía en el primer frame y Stop()/SetPosition() del componente la usaban sin
	// verificar (crash reportado por el usuario).
	if (!Comp || !Clip || !Comp->GetSkeletalMeshAsset() || !Comp->IsRegistered())
	{
		return false;
	}
	if (Comp->GetAnimationMode() != EAnimationMode::AnimationSingleNode)
	{
		Comp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	}
	UAnimSingleNodeInstance* SNI = Comp->GetSingleNodeInstance();
	if (!SNI)
	{
		Comp->InitAnim(true);
		SNI = Comp->GetSingleNodeInstance();
		if (!SNI)
		{
			return false;
		}
	}
	if (SNI->GetAnimationAsset() != Clip)
	{
		SNI->SetAnimationAsset(Clip, false);
	}
	SNI->SetPlaying(false);
	SNI->SetPosition(FMath::Clamp(Time, 0.f, Clip->GetPlayLength()), false);
	return true;
}

static TAutoConsoleVariable<float> CVarParkedMagDistance(TEXT("cg_parkedMagDistance"), 35.f,
	TEXT("Distancia (cm) al encastre a partir de la cual un cargador del clip se considera 'estacionado' y se oculta. 0 = nunca."), ECVF_Default);

void AMW19WeaponActor::UpdateParkedMagazineVisibility(USkeletalMeshComponent* Comp)
{
	if (!Comp || Comp->GetBoneIndex(TEXT("tag_mag_attach")) == INDEX_NONE)
	{
		return;
	}
	const float Max = CVarParkedMagDistance.GetValueOnGameThread();
	const FVector Attach = Comp->GetSocketTransform(TEXT("tag_mag_attach"), RTS_Component).GetLocation();
	for (const TCHAR* Bone : { TEXT("j_mag1"), TEXT("j_mag2") })
	{
		const int32 Index = Comp->GetBoneIndex(Bone);
		if (Index == INDEX_NONE) continue;
		// Estacionado = muy atrás del encastre y sin desplazamiento lateral (así esconde IW los cargadores que no se usan,
		// p. ej. (-77, 0, -3)); un cargador en la mano también puede estar lejos pero nunca alineado así.
		const FVector Off = Comp->GetSocketTransform(Bone, RTS_Component).GetLocation() - Attach;
		const bool bHide = Max > 0.f && Off.X < -Max && FMath::Abs(Off.Y) < 3.f;
		if (bHide != Comp->IsBoneHiddenByName(Bone))
		{
			if (bHide) Comp->HideBoneByName(Bone, PBO_None); else Comp->UnHideBoneByName(Bone);
		}
	}
}

void AMW19WeaponActor::InitializeWorldModel(UWeaponReceiverDataAsset* InReceiverData)
{
	bWorldModel = true;
	ReceiverMeshComp->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
	ReceiverMeshComp->CastShadow = true;
	InitializeWeapon(InReceiverData);
	// Mismo criterio que AttachToHandSocket: el agarre (j_gun) queda en el origen del actor.
	if (ReceiverMeshComp->DoesSocketExist(GripAlignBoneName))
	{
		ReceiverMeshComp->SetRelativeTransform(ReceiverMeshComp->GetSocketTransform(GripAlignBoneName, RTS_Component).Inverse());
	}
	// Sin animación las piezas no necesitan Leader Pose, y sin Leader Pose pueden ocultar huesos: el cargador
	// de repuesto (j_mag2) que IW deja "estacionado" en la pose de referencia no se tiene que ver en el piso.
	for (const TPair<EWeaponPartSlot, TObjectPtr<USkeletalMeshComponent>>& Pair : PartMeshComponents)
	{
		USkeletalMeshComponent* Comp = Pair.Value;
		const UWeaponPartDataAsset* Part = GetEquippedPart(Pair.Key);
		if (!Comp || !Comp->GetSkeletalMeshAsset() || !Part || !Comp->LeaderPoseComponent.IsValid())
		{
			continue;
		}
		Comp->SetLeaderPoseComponent(nullptr);
		const FReferenceSkeleton& RefSkel = Comp->GetSkeletalMeshAsset()->GetRefSkeleton();
		int32 BoneIndex = RefSkel.FindBoneIndex(Part->AttachSocketName);
		if (BoneIndex != INDEX_NONE)
		{
			FTransform OwnRef = FTransform::Identity;
			while (BoneIndex != INDEX_NONE)
			{
				OwnRef = OwnRef * RefSkel.GetRefBonePose()[BoneIndex];
				BoneIndex = RefSkel.GetParentIndex(BoneIndex);
			}
			Comp->SetRelativeTransform(OwnRef.Inverse() * Part->RelativeOffset);
		}
		if (Comp->GetBoneIndex(TEXT("j_mag2")) != INDEX_NONE)
		{
			Comp->HideBoneByName(TEXT("j_mag2"), PBO_None);
		}
		// Cartucho suelto que usan las animaciones de la MP5: en reposo queda estacionado debajo del gatillo.
		if (Comp->GetBoneIndex(TEXT("j_loose_round")) != INDEX_NONE)
		{
			Comp->HideBoneByName(TEXT("j_loose_round"), PBO_None);
		}
	}
	UpdateIronSights();
}

void AMW19WeaponActor::SetOwnerVisibility(bool bOnlyOwnerSee, bool bOwnerNoSee)
{
	for (USkeletalMeshComponent* Comp : GetAllMeshComponents())
	{
		Comp->SetOnlyOwnerSee(bOnlyOwnerSee);
		Comp->SetOwnerNoSee(bOwnerNoSee);
	}
	// Cartuchos del cargador (estáticos, aparte de las piezas): se crean copiando la visibilidad del cargador, a veces antes de
	// esta llamada. Sin esto, en el arma TP el dueño veía las balas flotando junto a las piernas al mirar abajo.
	for (UStaticMeshComponent* C : RoundComps)
	{
		if (!C) continue;
		C->SetOnlyOwnerSee(bOnlyOwnerSee);
		C->SetOwnerNoSee(bOwnerNoSee);
	}
}

static TAutoConsoleVariable<int32> CVarForceOptic(TEXT("cg_forceOptic"), 0,
	TEXT("Prueba de miras abatibles: 1 = actuar como si hubiera una óptica (pliega las miras de hierro). Se aplica al equipar."), ECVF_Default);

void AMW19WeaponActor::UpdateIronSights()
{
	const bool bHasOptic = IsSlotAttached(EWeaponPartSlot::Optic) || CVarForceOptic.GetValueOnGameThread() != 0;
	int32 Hidden = 0;
	struct FSightBone { const TCHAR* Name; bool bRaisedVersion; };
	static const FSightBone SightBones[] = {
		{ TEXT("tag_sight_on"), true }, { TEXT("tag_sight_on2"), true },
		{ TEXT("tag_sight_off"), false }, { TEXT("tag_sight_off2"), false },
	};
	for (USkeletalMeshComponent* Comp : GetAllMeshComponents())
	{
		if (!Comp || !Comp->GetSkeletalMeshAsset())
		{
			continue;
		}
		for (const FSightBone& B : SightBones)
		{
			if (Comp->GetBoneIndex(B.Name) == INDEX_NONE)
			{
				continue;
			}
			// Sin óptica: mira levantada visible, plegada oculta. Con óptica: al revés.
			const bool bHide = B.bRaisedVersion ? bHasOptic : !bHasOptic;
			if (bHide) Comp->HideBoneByName(B.Name, PBO_None); else Comp->UnHideBoneByName(B.Name);
			Hidden += bHide ? 1 : 0;
			UE_LOG(LogTemp, Verbose, TEXT("[SIGHTS] %s %s %s"), *Comp->GetName(), B.Name, bHide ? TEXT("oculto") : TEXT("visible"));
		}
	}
}

static TAutoConsoleVariable<int32> CVarMagRounds(TEXT("cg_magRounds"), 1,
	TEXT("Cartuchos visibles en el cargador (huesos j_ammo_NN). 0 = no."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarChamberRound(TEXT("cg_chamberRound"), 1,
	TEXT("1 = bala en la recámara visible (hueso j_ammo que cuelga de tag_mag_attach) cuando el arma tiene munición; el cargador muestra una menos. 0 = como antes."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarMagRoundsDump(TEXT("cg_magRoundsDump"), 0,
	TEXT("Depuración: cada N cuadros loguea la posición/escala de algunos huesos j_ammo respecto de j_mag1."), ECVF_Default);

void AMW19WeaponActor::SetVisibleRounds(int32 Rounds)
{
	const TObjectPtr<USkeletalMeshComponent>* MagPtr = PartMeshComponents.Find(EWeaponPartSlot::Magazine);
	USkeletalMeshComponent* Mag = MagPtr ? MagPtr->Get() : nullptr;
	UStaticMesh* RoundMesh = ReceiverData ? ReceiverData->MagRoundMesh.Get() : nullptr;
	if (!Mag || !Mag->GetSkeletalMeshAsset() || !RoundMesh || CVarMagRounds.GetValueOnGameThread() == 0)
	{
		for (UStaticMeshComponent* C : RoundComps) if (C) C->SetVisibility(false);
		return;
	}
	// (Re)armar los cartuchos cuando cambia el cargador: uno por hueso j_ammo_NN que cuelga de j_mag1 (cargador
	// puesto) o de j_mag2 (cargador nuevo de la recarga, mismas posiciones). Los que cuelgan directo de
	// tag_mag_attach (j_ammo_31 del M4, j_ammo_09 del Kastov) no son del cargador: se ignoran.
	if (RoundsMag.Get() != Mag || (RoundComps.Num() > 0 && RoundComps[0] && RoundComps[0]->GetStaticMesh() != RoundMesh))
	{
		for (UStaticMeshComponent* C : RoundComps) if (C) C->DestroyComponent();
		RoundComps.Reset(); RoundSlot.Reset(); RoundsDepthScale = 1.f;
		RoundsMag = Mag;
		int32 N1 = 0, N2 = 0, NC = 0;
		for (int32 i = 1; i <= 99; ++i)
		{
			const FName Bone(*FString::Printf(TEXT("j_ammo_%02d"), i));
			if (Mag->GetBoneIndex(Bone) == INDEX_NONE)
			{
				if (i > 1) break;
				continue;
			}
			// Por si quedó oculto de la versión anterior (que escondía los huesos).
			Mag->UnHideBoneByName(Bone);
			const FName Parent = Mag->GetParentBone(Bone);
			const bool bNewMag = Parent == TEXT("j_mag2");
			// El j_ammo que cuelga directo de tag_mag_attach es la bala de la RECÁMARA (M4 j_ammo_31, Kastov j_ammo_09: a la
			// altura del cerrojo, delante del cargador). Queda fija al arma aunque el cargador salga en la recarga y se ve en
			// el inspect con el cerrojo abierto. Mismo criterio para cualquier arma de IW.
			const bool bChamber = Parent == TEXT("tag_mag_attach");
			if (!bNewMag && !bChamber && Parent != TEXT("j_mag1"))
			{
				continue;
			}
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetCanEverAffectNavigation(false);
			C->SetStaticMesh(RoundMesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(bWorldModel);
			C->FirstPersonPrimitiveType = Mag->FirstPersonPrimitiveType;
			C->SetOnlyOwnerSee(Mag->bOnlyOwnerSee);
			C->SetOwnerNoSee(Mag->bOwnerNoSee);
			C->SetupAttachment(Mag, Bone);
			C->RegisterComponent();
			RoundComps.Add(C);
			RoundSlot.Add(bChamber ? 0 : (bNewMag ? -(++N2) : ++N1));
			NC += bChamber ? 1 : 0;
		}
		UE_LOG(LogTemp, Log, TEXT("[ROUNDS] %s: %d cartuchos en el cargador, %d en el de recarga, %d en la recámara (%s)"),
			*Mag->GetSkeletalMeshAsset()->GetName(), N1, N2, NC, *RoundMesh->GetName());
	}
	// Un cargador que IW guarda fuera de uso (estacionado atrás, oculto por UpdateParkedMagazineVisibility, o mandado
	// ~1,5 m abajo del arma como hace el M4; estacionado está a ~70-77 cm) no muestra cartuchos: sólo cuentan los que están cerca del encastre. El
	// nuevo, además, sólo cuando está separado del puesto (en reposo puede quedar encima del puesto).
	const FVector Attach = Mag->GetSocketTransform(TEXT("tag_mag_attach"), RTS_Component).GetLocation();
	auto InUse = [Mag, &Attach](const TCHAR* Bone)
	{
		return Mag->GetBoneIndex(Bone) != INDEX_NONE && !Mag->IsBoneHiddenByName(Bone) &&
			FVector::Dist(Mag->GetSocketTransform(Bone, RTS_Component).GetLocation(), Attach) < 65.f;
	};
	const bool bMag1 = InUse(TEXT("j_mag1"));
	const bool bMag2 = InUse(TEXT("j_mag2")) &&
		FVector::DistSquared(Mag->GetSocketLocation(TEXT("j_mag1")), Mag->GetSocketLocation(TEXT("j_mag2"))) > 1.f;
	// Misma compresión de profundidad que el cargador (ViewmodelDepthScale, la pone el personaje en las mallas del arma): sin ella
	// el cartucho queda detrás de la pared del fondo y no se ve por la ventana transparente del cargador de la AR15.
	{
		static const FName DepthParam(TEXT("ViewmodelDepthScale"));
		float MagDepth = 1.f;
		const UMaterialInterface* MagMat = Mag->GetMaterial(0);
		if (MagMat && MagMat->GetScalarParameterValue(DepthParam, MagDepth) && !FMath::IsNearlyEqual(MagDepth, RoundsDepthScale, 1e-4f))
		{
			for (UStaticMeshComponent* C : RoundComps) if (C) C->SetScalarParameterValueOnMaterials(DepthParam, MagDepth);
			RoundsDepthScale = MagDepth;
			UE_LOG(LogTemp, Log, TEXT("[ROUNDS] escala de profundidad %.2f"), MagDepth);
		}
	}
	int32 Vis1 = 0, Vis2 = 0;
	for (int32 k = 0; k < RoundComps.Num(); ++k)
	{
		if (UStaticMeshComponent* C = RoundComps[k])
		{
			const int32 Slot = RoundSlot[k];
			// Munición = cargador + recámara (30+1): con munición hay una bala en la recámara y el resto en el cargador.
			const bool bChamberOn = CVarChamberRound.GetValueOnGameThread() != 0;
			const int32 InMag = (bChamberOn && Rounds > 0) ? Rounds - 1 : Rounds;
			// Con el cargador oculto (cg_drawGun 0, brazos ocultos) tampoco: antes esto los volvía a prender cada cuadro y quedaban
			// flotando delante de la cámara.
			const bool bVis = Mag->IsVisible() && (Slot == 0 ? (bChamberOn && Rounds > 0) : (Slot > 0 ? (bMag1 && Slot <= InMag) : bMag2));
			if (C->IsVisible() != bVis) C->SetVisibility(bVis);
			if (Slot != 0) (Slot > 0 ? Vis1 : Vis2) += bVis ? 1 : 0;
		}
	}
	if (CVarMagRoundsDump.GetValueOnGameThread() > 0 && GFrameCounter % CVarMagRoundsDump.GetValueOnGameThread() == 0)
	{
		const FTransform M1 = Mag->GetSocketTransform(TEXT("j_mag1"), RTS_Component);
		FString Line;
		for (int32 i : { 1, 2, 23, 32, 33, 54 })
		{
			const FName B(*FString::Printf(TEXT("j_ammo_%02d"), i));
			if (Mag->GetBoneIndex(B) == INDEX_NONE) continue;
			const FTransform T = Mag->GetSocketTransform(B, RTS_Component).GetRelativeTransform(i > 30 ? Mag->GetSocketTransform(TEXT("j_mag2"), RTS_Component) : M1);
			Line += FString::Printf(TEXT(" %02d:(%.1f,%.1f,%.1f s%.2f r%.0f,%.0f,%.0f)"), i, T.GetLocation().X, T.GetLocation().Y, T.GetLocation().Z,
				T.GetScale3D().X, T.Rotator().Pitch, T.Rotator().Yaw, T.Rotator().Roll);
		}
		const FTransform M2 = Mag->GetSocketTransform(TEXT("j_mag2"), RTS_Component);
		const FTransform At = Mag->GetSocketTransform(TEXT("tag_mag_attach"), RTS_Component);
		UE_LOG(LogTemp, Display, TEXT("[ROUNDS] dump mun=%d mag1=%d(%s s%.2f) mag2=%d(%s s%.2f)%s"), Rounds,
			bMag1, *(M1.GetLocation() - At.GetLocation()).ToCompactString(), M1.GetScale3D().X,
			bMag2, *(M2.GetLocation() - At.GetLocation()).ToCompactString(), M2.GetScale3D().X, *Line);
	}
	if (Vis1 != LastVisRounds1 || Vis2 != LastVisRounds2)
	{
		LastVisRounds1 = Vis1; LastVisRounds2 = Vis2;
		UE_LOG(LogTemp, Verbose, TEXT("[ROUNDS] visibles: %d en el cargador puesto, %d en el nuevo (munición %d) mag2-mag1=%s"), Vis1, Vis2, Rounds,
			*(Mag->GetSocketTransform(TEXT("j_mag2"), RTS_Component).GetLocation() - Mag->GetSocketTransform(TEXT("j_mag1"), RTS_Component).GetLocation()).ToCompactString());
	}
}

bool AMW19WeaponActor::GetLeftHandGrip(FVector& OutLocation, FQuat& OutRotation) const
{
	for (const TPair<EWeaponPartSlot, TObjectPtr<UWeaponPartDataAsset>>& P : CurrentParts)
	{
		if (P.Value && P.Value->bOverridesLeftHandGrip)
		{
			OutLocation = P.Value->LeftHandGripLocation;
			OutRotation = P.Value->LeftHandGripRotation.Quaternion();
			return true;
		}
	}
	if (ReceiverData && ReceiverData->bHasLeftHandGrip)
	{
		OutLocation = ReceiverData->LeftHandGripLocation;
		OutRotation = ReceiverData->LeftHandGripRotation.Quaternion();
		return true;
	}
	return false;
}
