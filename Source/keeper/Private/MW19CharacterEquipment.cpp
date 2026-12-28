// MW19CharacterEquipment.cpp
// Equipo arrojadizo de AMW19Character: sacar, sostener, tirar o guardar, y lo que hacen las granadas de otros (cegar, aturdir, sacudir).
// El que tira decide todo en su máquina y ve su granada al instante; el servidor valida y hace volar la que vale (MW19Grenade.cpp).
// Ver Docs/EQUIPMENT.md.
#include "MW19Character.h"
#include "MW19Loadout.h"
#include "keeper.h"
#include "MW19AudioComponent.h"
#include "MW19BurstFX.h"
#include "MW19CameraComponent.h"
#include "MW19Grenade.h"
#include "MW19Look.h"
#include "MW19MovementComponent.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19WeaponComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarEquipInfinite(TEXT("cg_equipInfinite"), 0, TEXT("1 = el equipo no se gasta (pruebas)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarEquipLog(TEXT("cg_equipLog"), 0, TEXT("1 = [EQUIP] de cada fase de la mano, con el segundo en que pasa."), ECVF_Default);

namespace
{
	/** Dos manos: lo que tarda en bajar el arma, el máximo que tarda en volver y cuánto antes del final ya se puede usar (s). */
	constexpr float EquipStowTime = 0.12f, EquipReturnMax = 0.42f, EquipReturnLead = 0.1f;
	/** El arma empieza a subir antes de que termine el gesto: en el video asoma 0,44 s después de soltar y está en su lugar a los 0,6. */
	constexpr float EquipReturnEarly = 0.06f;
	/** Una mano: entrada del gesto del brazo izquierdo (s). */
	constexpr float EquipGestureIn = 0.12f;
	/** Alcances de cegadora y aturdidora (cm): 540 y 512 unidades de IW; las propias cuentan solo hasta 256. */
	constexpr float FlashReachCm = 540.f * 2.54f, StunReachCm = 512.f * 2.54f, OwnReachCm = 256.f * 2.54f;
	/** Temblor de una explosión: earthquake(0.45, 0.7, 800 unidades). */
	constexpr float QuakeScale = 0.45f, QuakeTime = 0.7f, QuakeReachCm = 2032.f;
	/** Aturdido: velocidad y giro que quedan, tope de giro (grados/s) y segundos finales en que se va. */
	constexpr float StunLookScale = 0.5f, StunLookMax = 90.f, StunFade = 2.f;

	float EquipClipLen(const UAnimSequence* C) { return C ? C->GetPlayLength() : 0.f; }

	/** Los tres clips de una fase: brazos (o gesto), arma y objeto. */
	struct FEquipClips { UAnimSequence* Arms = nullptr; UAnimSequence* Gun = nullptr; UAnimSequence* Item = nullptr; };
	FEquipClips EquipClipsOf(const UMW19EquipmentDataAsset* D, EMW19EquipPhase P)
	{
		switch (P)
		{
		case EMW19EquipPhase::In: return { D->InClip, D->InClipGun, D->InClipItem };
		case EMW19EquipPhase::Hold: return { D->HoldClip, D->HoldClipGun, D->HoldClipItem };
		case EMW19EquipPhase::Throw: return { D->ThrowClip, D->ThrowClipGun, D->ThrowClipItem };
		case EMW19EquipPhase::Cancel: return { D->CancelClip, D->CancelClipGun, D->CancelClipItem };
		default: return {};
		}
	}
}

// ---------------- Datos ----------------
UMW19EquipmentDataAsset* AMW19Character::FindEquipmentAsset(const FString& Name)
{
	return Name.IsEmpty() ? nullptr : LoadObject<UMW19EquipmentDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/DA_Equip_%s.DA_Equip_%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

void AMW19Character::SetEquipment(UMW19EquipmentDataAsset* Lethal, UMW19EquipmentDataAsset* Tactical)
{
	if (Lethal && Lethal->IsLethal()) LethalItem = Lethal;
	if (Tactical && !Tactical->IsLethal()) TacticalItem = Tactical;
	LethalCount = LethalItem ? (uint8)FMath::Clamp(LethalItem->MaxCount, 0, 255) : 0;
	TacticalCount = TacticalItem ? (uint8)FMath::Clamp(TacticalItem->MaxCount, 0, 255) : 0;
	if (HasAuthority()) ForceNetUpdate();
	else Server_SetEquipment(LethalItem, TacticalItem);
}

void AMW19Character::Server_SetEquipment_Implementation(UMW19EquipmentDataAsset* Lethal, UMW19EquipmentDataAsset* Tactical)
{
	// Una vez por vida: volver a elegir no puede ser una forma de rellenar.
	if (bDead || (bEquipChosen && CVarEquipInfinite.GetValueOnGameThread() == 0)) { Client_SetEquipCounts(LethalCount, TacticalCount); return; }
	bEquipChosen = true;
	SetEquipment(Lethal, Tactical);
}

void AMW19Character::ApplyLoadout(const FMW19Loadout& L)
{
	if (!HasAuthority() || !L.IsSet()) return;
	SetLoadout(L.Primary, L.PrimaryParts, L.Secondary, L.SecondaryParts, L.Melee);
	SetEquipment(L.Lethal, L.Tactical);
	if (!IsLocallyControlled()) Client_SetEquipCounts(LethalCount, TacticalCount);
}

void AMW19Character::RefillEquipment()
{
	if (HasAuthority()) SetEquipment(LethalItem, TacticalItem);
}

bool AMW19Character::Auth_GiveEquipment(UMW19EquipmentDataAsset* Item)
{
	if (!HasAuthority() || bDead || !Item || GetEquipment(Item->Slot) != Item) return false;
	uint8& Count = EquipCountRef(Item->Slot);
	if (Count >= Item->MaxCount) return false;
	++Count;
	ForceNetUpdate();
	UE_LOG(LogKeeper, Display, TEXT("[EQUIP] %s junta %s"), *GetName(), *Item->GetName());
	if (IsLocalHuman()) Client_EquipmentPickup_Implementation(Item->Kind);
	else if (IsPlayerControlled()) Client_EquipmentPickup(Item->Kind);
	return true;
}

void AMW19Character::Client_EquipmentPickup_Implementation(EMW19EquipmentKind Kind)
{
	if (AudioComponent) AudioComponent->PlayEquipmentPickup(Kind);
}

void AMW19Character::Client_SetEquipCounts_Implementation(uint8 Lethal, uint8 Tactical)
{
	LethalCount = Lethal;
	TacticalCount = Tactical;
}

void AMW19Character::InitLocalEquipment()
{
	bLocalEquipReady = true;
	AMW19BurstFX::Warmup(GetWorld());
	if (UMW19LookSubsystem* Look = GetWorld()->GetSubsystem<UMW19LookSubsystem>()) Look->WarmBlast();
	// Lo elegido en el menú (el mismo archivo que las armas).
	const FMW19Loadout L = FMW19Loadout::FromSettings();
	SetEquipment(L.Lethal, L.Tactical);
}

// ---------------- Teclas ----------------
void AMW19Character::RequestEquipment(EMW19EquipmentSlot Slot)
{
	if (IsMatchFrozen()) return;
	const int32 i = (int32)Slot;
	bEquipKey[i] = true;
	bEquipFresh[i] = !IsUsingEquipment() && !TryStartEquipment(Slot) && GetEquipmentCount(Slot) > 0;
}

void AMW19Character::ReleaseEquipment(EMW19EquipmentSlot Slot)
{
	bEquipKey[(int32)Slot] = bEquipFresh[(int32)Slot] = false;
	if (Equip.Phase != EMW19EquipPhase::None && Equip.Slot == Slot) Equip.bHeld = false;
}

float AMW19Character::GetCookFraction() const
{
	return EquipItem && EquipItem->bCookable && Equip.bPinned && !Equip.bThrown && EquipItem->Fuse > 0.f ? FMath::Clamp(Equip.Cook / EquipItem->Fuse, 0.f, 1.f) : -1.f;
}

// ---------------- La mano ----------------
bool AMW19Character::TryStartEquipment(EMW19EquipmentSlot Slot)
{
	UMW19EquipmentDataAsset* D = GetEquipment(Slot);
	if (!D || GetEquipmentCount(Slot) <= 0 || bDead || bSwitchingWeapon || IsMantling() || !WeaponComponent || !OwnsAmmoState() || !TryCutMelee()) return false;
	if (Equip.Phase != EMW19EquipPhase::None) EndEquipment(); // quedaba el brazo volviendo de la táctica anterior

	UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
	const EMW19WeaponAction Was = AI && AI->IsActionRunningPublic() ? AI->GetCurrentAction() : EMW19WeaponAction::None;
	if (WeaponComponent->IsReloading())
	{
		WeaponComponent->CancelReload();
		if (CurrentWeapon) CurrentWeapon->StopReloadMontage();
		bPendingEmptyReload = WeaponComponent->IsMagazineEmpty(); // con el cargador vacío se retoma sola después de tirar
	}
	CommitAimState(false);
	if (UMW19MovementComponent* Move = GetMW19Movement()) Move->SetMeleeBlocksSprint(true);

	Equip = FMW19EquipState();
	Equip.Slot = Slot;
	Equip.bHeld = true;
	EquipItem = D;
	SetTPEquip(EMW19TPAction::EquipPrepare);
	if (D->bTwoHanded)
	{
		SetEquipPhase(EMW19EquipPhase::Stow);
		if (AI && CurrentWeapon)
		{
			AI->PlayDrop(true);
			AI->ActionPlayRate = FMath::Max(AI->GetActionDuration() / EquipStowTime, 1.f);
		}
	}
	else
	{
		SetEquipPhase(EMW19EquipPhase::In);
		// El arma sigue en la derecha: lo que necesitaba las dos manos se corta.
		if (AI && (Was == EMW19WeaponAction::Reload || Was == EMW19WeaponAction::ReloadEmpty || Was == EMW19WeaponAction::Inspect))
		{
			AI->ForceReadyState();
			AI->RequestPoseInertia(0.18f);
		}
	}
	return true;
}

void AMW19Character::SetEquipPhase(EMW19EquipPhase Phase)
{
	Equip.Phase = Phase;
	Equip.Time = 0.f;
	if (CVarEquipLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[EQUIP] %s t=%.3f %s: %s (mecha %.2f)"), *GetName(), GetWorld()->GetTimeSeconds(), *GetNameSafe(EquipItem),
			*StaticEnum<EMW19EquipPhase>()->GetNameStringByValue((int64)Phase), Equip.Cook);
	}
}

void AMW19Character::SetTPEquip(EMW19TPAction Action)
{
	// Los demás ven el gesto con los clips de cuerpo (UMW19BodyAnimInstance::StartEquip).
	TPAnimState.Action = Action;
	TPAnimState.ActionVariant = EquipItem ? (uint8)EquipItem->Kind : 0;
	++TPAnimState.ActionSeq;
}

void AMW19Character::TickEquipment(float DeltaTime)
{
	TickStun(DeltaTime);
	if (!OwnsAmmoState()) return;
	if (!bLocalEquipReady && IsLocalHuman()) InitLocalEquipment();

	// Apretada mientras las manos estaban en otra cosa: sale apenas se liberan, si se sigue apretando.
	for (int32 i = 0; i < 2 && !IsUsingEquipment(); ++i)
	{
		if (bEquipFresh[i] && bEquipKey[i] && TryStartEquipment((EMW19EquipmentSlot)i)) bEquipFresh[i] = false;
	}
	if (Equip.Phase == EMW19EquipPhase::None) return;
	UMW19EquipmentDataAsset* D = EquipItem;
	if (!D) { AbortEquipment(); return; }

	Equip.Time += DeltaTime;
	if (Equip.bPinned && D->bCookable && !Equip.bThrown)
	{
		Equip.Cook += DeltaTime;
		if (Equip.Cook >= D->Fuse) { ThrowEquipment(true); if (D->bTwoHanded && Equip.bGunAway) TakeGunBack(true); return; } // le explotó en la mano
	}
	switch (Equip.Phase)
	{
	case EMW19EquipPhase::Stow:
		if (Equip.Time < EquipStowTime) return;
		PutEquipmentInHands();
		SetEquipPhase(EMW19EquipPhase::In);
		break;
	case EMW19EquipPhase::In:
		if (!Equip.bShown && Equip.Time >= D->ShowTime) ShowViewEquipment(true);
		if (!Equip.bPinned && Equip.Time >= D->PinTime)
		{
			Equip.bPinned = true;
			if (D->bCookable) { if (HasAuthority()) Server_EquipmentPin_Implementation(Equip.Slot); else Server_EquipmentPin(Equip.Slot); }
		}
		if (!Equip.bHeld && Equip.Time >= FMath::Max(D->QuickInTime, D->PinTime)) BeginEquipmentThrow();
		else if (Equip.Time >= EquipClipLen(D->InClip)) SetEquipPhase(EMW19EquipPhase::Hold);
		break;
	case EMW19EquipPhase::Hold:
		if (!Equip.bHeld) BeginEquipmentThrow();
		break;
	case EMW19EquipPhase::Throw:
		if (!Equip.bThrown && Equip.Time >= D->ReleaseTime) ThrowEquipment(false);
		if (D->bTwoHanded)
		{
			if (Equip.Time >= D->RecoverTime - EquipReturnEarly) { TakeGunBack(true); return; }
		}
		else if (Equip.Time >= FMath::Max(D->ThrowBlendOut.Y, D->RecoverTime)) { EndEquipment(); return; }
		else if (Equip.Time >= D->RecoverTime) FreeHands();
		break;
	case EMW19EquipPhase::Cancel:
		if (D->bTwoHanded)
		{
			if (Equip.Time >= FMath::Max(D->CancelTime, EquipClipLen(D->CancelClip))) { TakeGunBack(true); return; }
		}
		else if (Equip.Time >= FMath::Max(D->CancelBlendOut.Y, D->CancelTime)) { EndEquipment(); return; }
		else if (Equip.Time >= D->CancelTime) FreeHands();
		break;
	case EMW19EquipPhase::Return:
		if (Equip.Time >= Equip.ReturnLen) { EndEquipment(); return; }
		break;
	default: break;
	}
	TickEquipmentCues();
}

void AMW19Character::TickEquipmentCues()
{
	const UMW19EquipmentDataAsset* D = EquipItem;
	if (!D) return;
	for (int32 i = 0; i < FMath::Min(D->Cues.Num(), 32); ++i)
	{
		const FMW19EquipCue& Q = D->Cues[i];
		if (Q.Phase != Equip.Phase || Equip.Time < Q.Time || (Equip.Cues & (1u << i)) || !Q.Sounds.Num()) continue;
		Equip.Cues |= 1u << i;
		USoundBase* Sound = Q.Sounds[FMath::RandRange(0, Q.Sounds.Num() - 1)];
		if (IsLocalHuman()) UGameplayStatics::PlaySound2D(this, Sound, Q.Volume);
		else if (AudioComponent) AudioComponent->PlayEquipmentCue(Sound, GetPawnViewLocation(), Q.Volume);
	}
	if (!EquipViewMesh || !Equip.bShown) return;
	for (const FMW19EquipHide& H : D->Hides)
	{
		if (H.Phase != Equip.Phase || Equip.Time < H.Time) continue;
		if (H.Bone.IsNone()) { ShowViewEquipment(false); return; }
		if (EquipViewMesh->GetBoneIndex(H.Bone) != INDEX_NONE && !EquipViewMesh->IsBoneHiddenByName(H.Bone)) EquipViewMesh->HideBoneByName(H.Bone, PBO_None);
	}
}

void AMW19Character::PutEquipmentInHands()
{
	Equip.bGunAway = true;
	bPendingRaiseOnLand = false;
	if (CurrentWeapon) CurrentWeapon->SetActorHiddenInGame(true);
	if (FirstPersonCamera) FirstPersonCamera->SetWeaponHipViewmodelFOV(0.f);
	if (UMW19WeaponAnimInstance* AI = GetArmsAnimInstance())
	{
		AI->SetAnimSet(EquipItem->ArmsAnimSet);
		AI->SetMeleeWeapon(true); // sin arma en las manos: ni IK ni la izquierda clavada al guardamanos
		AI->PlayRaise(false, false);
		AI->RequestPoseInertia(0.05f);
	}
}

void AMW19Character::ShowViewEquipment(bool bShow)
{
	Equip.bShown = bShow;
	if (!FirstPersonArmsMesh || !IsLocalHuman()) return;
	if (!EquipViewMesh)
	{
		EquipViewMesh = NewObject<USkeletalMeshComponent>(this, TEXT("EquipViewMesh"));
		EquipViewMesh->SetupAttachment(FirstPersonArmsMesh);
		EquipViewMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		EquipViewMesh->SetOnlyOwnerSee(true);
		EquipViewMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		EquipViewMesh->SetGenerateOverlapEvents(false);
		EquipViewMesh->SetCanEverAffectNavigation(false);
		EquipViewMesh->SetReceivesDecals(false);
		EquipViewMesh->bForceMipStreaming = true;
		EquipViewMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		EquipViewMesh->SetVisibility(false);
		EquipViewMesh->RegisterComponent();
	}
	if (bShow && EquipItem)
	{
		if (EquipViewMesh->GetSkeletalMeshAsset() != EquipItem->ViewMesh)
		{
			EquipViewMesh->EmptyOverrideMaterials();
			EquipViewMesh->SetSkeletalMesh(EquipItem->ViewMesh);
			ApplyViewmodelDepthScale();
		}
		for (const FMW19EquipHide& H : EquipItem->Hides) if (!H.Bone.IsNone()) EquipViewMesh->UnHideBoneByName(H.Bone);
		EquipViewMesh->AttachToComponent(FirstPersonArmsMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, EquipItem->bTwoHanded ? TEXT("tag_weapon") : TEXT("tag_accessory_left"));
	}
	EquipViewMesh->SetVisibility(bShow);
}

void AMW19Character::BeginEquipmentThrow()
{
	const bool bCut = Equip.Phase == EMW19EquipPhase::In; // toque corto: el brazo larga desde la mitad del clip de sacar
	SetEquipPhase(EMW19EquipPhase::Throw);
	SetTPEquip(EMW19TPAction::EquipThrow);
	if (UMW19WeaponAnimInstance* AI = GetArmsAnimInstance())
	{
		if (EquipItem->bTwoHanded) AI->PlayMelee(EMW19MeleeOutcome::Miss, 0);
		AI->RequestPoseInertia(bCut ? 0.12f : 0.06f);
	}
}

void AMW19Character::ThrowEquipment(bool bInHand)
{
	UMW19EquipmentDataAsset* D = EquipItem;
	if (!D || Equip.bThrown || !GetWorld()) return;
	Equip.bThrown = true;
	++EquipThrown;

	const FRotator View = GetControlRotation();
	const FVector Eye = GetMeleeEye(), Dir = View.Vector(), Up = FRotationMatrix(View).GetUnitAxis(EAxis::Z);
	// Sale de adelante de los ojos; contra una pared, de donde entre.
	FVector Start = Eye + Dir * 30.f;
	FHitResult Wall;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19ThrowStart), true, this);
	if (GetWorld()->SweepSingleByChannel(Wall, Eye, Start, FQuat::Identity, ECC_GameTraceChannel1, FCollisionShape::MakeSphere(FMath::Max(D->Radius, 1.f)), Q)) Start = Wall.bStartPenetrating ? Eye : FVector(Wall.Location);
	const FVector Carry = GetVelocity().GetClampedToMaxSize(500.f);

	FMW19ThrowInfo I;
	I.Item = D;
	I.Thrower = this;
	I.Start = Start;
	I.Velocity = bInHand ? Carry * 0.5f : Dir * D->ThrowSpeed + Up * D->ThrowUp + Carry;
	I.Fuse = D->Fuse > 0.f ? FMath::Max(D->Fuse - Equip.Cook, 0.01f) : 0.f;
	I.Seq = ++NextThrowSeq;
	if (IsLocalHuman() && EquipViewMesh && Equip.bShown) I.VisualOffset = ViewmodelToVisualWorld(EquipViewMesh->Bounds.Origin) - Start;
	if (CVarEquipInfinite.GetValueOnGameThread() == 0) { uint8& N = EquipCountRef(Equip.Slot); N = N > 0 ? N - 1 : 0; }
	if (CVarEquipLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[EQUIP] %s t=%.3f suelta %s%s: %.0f cm/s, mecha %.2f, dibujo a %.0f cm"), *GetName(), GetWorld()->GetTimeSeconds(), *D->GetName(),
			bInHand ? TEXT(" en la mano") : TEXT(""), I.Velocity.Size(), I.Fuse, I.VisualOffset.Size());
	}
	if (HasAuthority())
	{
		ServerPinTime = -1.f;
		AMW19Grenade::Throw(GetWorld(), I, false);
		ForceNetUpdate();
	}
	else
	{
		if (!bInHand) AMW19Grenade::Throw(GetWorld(), I, true);
		Server_ThrowEquipment(Equip.Slot, I.Start, I.Velocity, Equip.Cook, I.Seq);
	}
	ShowViewEquipment(false);
}

void AMW19Character::FreeHands()
{
	if (Equip.bFree) return;
	Equip.bFree = true;
	if (UMW19MovementComponent* Move = GetMW19Movement()) Move->SetMeleeBlocksSprint(false);
}

void AMW19Character::TakeGunBack(bool bPlayRaise)
{
	const bool bWasAway = Equip.bGunAway;
	Equip.bGunAway = false;
	ShowViewEquipment(false);
	const UWeaponReceiverDataAsset* Gun = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
	UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
	if (bWasAway)
	{
		if (CurrentWeapon) CurrentWeapon->SetActorHiddenInGame(bDead);
		if (FirstPersonCamera && Gun) FirstPersonCamera->SetWeaponHipViewmodelFOV(Gun->HipViewmodelFOV);
		if (AI && Gun)
		{
			AI->SetAnimSet(Gun->ArmsAnimSet);
			AI->SetMeleeWeapon(Gun->IsMelee());
		}
	}
	float Len = 0.f;
	if (AI && Gun)
	{
		if (bPlayRaise)
		{
			AI->PlayRaise(false, true);
			Len = AI->GetActionDuration();
			AI->ActionPlayRate = FMath::Max(Len / EquipReturnMax, 1.f);
			Len /= AI->ActionPlayRate;
			AI->RequestPoseInertia(bWasAway ? 0.05f : 0.15f);
		}
		else AI->ForceReadyState();
	}
	Equip.ReturnLen = FMath::Max(Len - EquipReturnLead, 0.f);
	SetEquipPhase(EMW19EquipPhase::Return);
}

void AMW19Character::EndEquipment()
{
	if (Equip.bGunAway) TakeGunBack(false);
	if (Equip.bShown) ShowViewEquipment(false);
	if (UMW19MovementComponent* Move = GetMW19Movement()) { if (!Melee.bActive) Move->SetMeleeBlocksSprint(false); }
	if (Equip.Weight > 0.01f) { if (UMW19WeaponAnimInstance* AI = GetArmsAnimInstance()) AI->RequestPoseInertia(0.12f); }
	Equip = FMW19EquipState();
	EquipItem = nullptr;
}

void AMW19Character::AbortEquipment()
{
	if (Equip.Phase == EMW19EquipPhase::None) return;
	// Con la anilla afuera no se puede guardar: cae ahí mismo (al morir la suelta el servidor, DropLiveEquipment).
	if (!bDead && Equip.bPinned && !Equip.bThrown && EquipItem && EquipItem->bCookable) ThrowEquipment(false);
	if (!Equip.bThrown) SetTPEquip(EMW19TPAction::EquipCancel);
	EndEquipment();
}

bool AMW19Character::CancelEquipment()
{
	const UMW19EquipmentDataAsset* D = EquipItem;
	if (!IsUsingEquipment() || Equip.bThrown || !D) return false;
	if (Equip.Phase != EMW19EquipPhase::Stow && Equip.Phase != EMW19EquipPhase::In && Equip.Phase != EMW19EquipPhase::Hold) return false;
	if (D->bCookable && Equip.bPinned) return false;
	bEquipKey[(int32)Equip.Slot] = false;
	SetTPEquip(EMW19TPAction::EquipCancel);
	if (Equip.Phase == EMW19EquipPhase::Stow || (D->bTwoHanded && !D->CancelClip)) { TakeGunBack(true); return true; }
	SetEquipPhase(EMW19EquipPhase::Cancel);
	if (UMW19WeaponAnimInstance* AI = GetArmsAnimInstance())
	{
		if (D->bTwoHanded) AI->PlayDrop(false); // el "Drop" del juego del objeto es guardarlo
		AI->RequestPoseInertia(0.1f);
	}
	return true;
}

// ---------------- Una mano ----------------
void AMW19Character::UpdateEquipmentGesture()
{
	UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
	if (!AI || !GetWorld()) return;
	const float Dt = GetWorld()->GetDeltaSeconds();
	const UMW19EquipmentDataAsset* D = Equip.Phase != EMW19EquipPhase::None ? EquipItem.Get() : nullptr;
	FTransform Want = FTransform::Identity;
	Equip.Weight = 0.f;
	if (Equip.bGunAway)
	{
		// Las dos manos en el objeto: el gesto y la inclinación del slide son del arma.
		AI->SetGesture(nullptr, 0.f, 0.f);
		SlideWeaponDelta = FTransform::Identity;
		SlidePoseWeight = 0.f;
	}
	if (D)
	{
		const FEquipClips C = EquipClipsOf(D, Equip.Phase);
		auto At = [this](const UAnimSequence* Clip)
		{
			const float Len = EquipClipLen(Clip);
			return Equip.Phase == EMW19EquipPhase::Hold && Len > 0.f ? FMath::Fmod(Equip.Time, Len) : FMath::Min(Equip.Time, Len);
		};
		if (!D->bTwoHanded && C.Arms)
		{
			// Las manos se necesitan para otra cosa mientras el brazo volvía: se apura.
			const bool bNeeded = Equip.bFree && (Melee.bActive || bSwitchingWeapon || (WeaponComponent && WeaponComponent->IsReloading()));
			if (bNeeded) Equip.TailFade = FMath::Min(Equip.TailFade + Dt / 0.1f, 1.f);
			float W = Equip.Phase == EMW19EquipPhase::In ? FMath::SmoothStep(0.f, EquipGestureIn, Equip.Time) : 1.f;
			if (Equip.Phase == EMW19EquipPhase::Throw) W = 1.f - FMath::SmoothStep(float(D->ThrowBlendOut.X), float(D->ThrowBlendOut.Y), Equip.Time);
			if (Equip.Phase == EMW19EquipPhase::Cancel) W = 1.f - FMath::SmoothStep(float(D->CancelBlendOut.X), float(D->CancelBlendOut.Y), Equip.Time);
			Equip.Weight = W * (1.f - Equip.TailFade) * (1.f - (FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f));
			AI->SetGesture(C.Arms, At(C.Arms), Equip.Weight);
			// El arma se corre con su brazo como en el clip _r (tag_weapon respecto de la pose quieta).
			const USkeleton* Skel = C.Gun ? C.Gun->GetSkeleton() : nullptr;
			const int32 Bone = Skel ? Skel->GetReferenceSkeleton().FindBoneIndex(TEXT("tag_weapon")) : INDEX_NONE;
			if (Bone != INDEX_NONE)
			{
				C.Gun->GetBoneTransform(Want, FSkeletonPoseBoneIndex(Bone), At(C.Gun), true);
				Want.NormalizeRotation();
				Want.SetScale3D(FVector::OneVector);
				Want.BlendWith(FTransform::Identity, 1.f - Equip.Weight);
			}
		}
		// Anilla, espoleta y cuchara.
		if (C.Item && EquipViewMesh && Equip.bShown)
		{
			const UAnimSingleNodeInstance* Node = EquipViewMesh->GetSingleNodeInstance();
			if (!Node || Node->GetAnimationAsset() != C.Item)
			{
				EquipViewMesh->PlayAnimation(C.Item, false);
				EquipViewMesh->SetPlayRate(0.f);
			}
			EquipViewMesh->SetPosition(At(C.Item), false);
		}
	}
	FTransform& Cur = AI->GunGesture;
	Cur.BlendWith(Want, 1.f - FMath::Exp(-Dt * 30.f));
	if (!D && Cur.GetLocation().SizeSquared() < 0.0004f && Cur.GetRotation().AngularDistance(FQuat::Identity) < 0.0005f) Cur = FTransform::Identity;
}

// ---------------- Lo que ven los demás ----------------
void AMW19Character::ShowBodyEquipment(UMW19EquipmentDataAsset* Item, bool bHideGun)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body) return;
	const bool bShow = Item && Item->ProjectileMesh && !bDead;
	if (bShow && !EquipBodyMesh)
	{
		EquipBodyMesh = NewObject<USkeletalMeshComponent>(this, TEXT("EquipBodyMesh"));
		EquipBodyMesh->SetupAttachment(Body);
		EquipBodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		EquipBodyMesh->SetGenerateOverlapEvents(false);
		EquipBodyMesh->SetCanEverAffectNavigation(false);
		EquipBodyMesh->SetReceivesDecals(false);
		EquipBodyMesh->SetOwnerNoSee(true);
		EquipBodyMesh->RegisterComponent();
	}
	if (EquipBodyMesh)
	{
		if (bShow)
		{
			if (EquipBodyMesh->GetSkeletalMeshAsset() != Item->ProjectileMesh) EquipBodyMesh->SetSkeletalMesh(Item->ProjectileMesh);
			EquipBodyMesh->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Item->bTwoHanded ? TEXT("tag_accessory_right") : TEXT("tag_accessory_left"));
		}
		// La sombra del dueño también lo lleva en la mano (con el cuerpo oculto, bCastHiddenShadow la dibuja igual: hay que sacarla a mano).
		EquipBodyMesh->bCastHiddenShadow = bShow && Body->bCastHiddenShadow;
		EquipBodyMesh->SetVisibility(bShow);
		EquipBodyMesh->MarkRenderStateDirty();
	}
	if (ThirdPersonWeapon && ThirdPersonWeapon->IsHidden() != bHideGun)
	{
		ThirdPersonWeapon->SetActorHiddenInGame(bHideGun);
		ThirdPersonWeapon->SetHiddenShadow(!bHideGun && (Body->bCastHiddenShadow || !IsLocalHuman()));
	}
}

void AMW19Character::PlayRemoteEquipment(EMW19EquipPhase Phase, UMW19EquipmentDataAsset* Item)
{
	if (!Item || !AudioComponent || GetNetMode() == NM_DedicatedServer) return;
	const float Base = Phase == EMW19EquipPhase::In && Item->bTwoHanded ? EquipStowTime : 0.f;
	for (const FMW19EquipCue& Q : Item->Cues)
	{
		if (Q.Phase != Phase || !Q.Sounds.Num()) continue;
		const TWeakObjectPtr<USoundBase> Sound = Q.Sounds[FMath::RandRange(0, Q.Sounds.Num() - 1)].Get();
		const float Volume = Q.Volume;
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Sound, Volume]()
		{
			if (!bDead && AudioComponent && Sound.IsValid()) AudioComponent->PlayEquipmentCue(Sound.Get(), GetPawnViewLocation(), Volume);
		}), FMath::Max(Base + Q.Time, 0.02f), false);
	}
}

// ---------------- Servidor ----------------
void AMW19Character::Server_EquipmentPin_Implementation(EMW19EquipmentSlot Slot)
{
	if (bDead || GetEquipmentCount(Slot) <= 0) return;
	ServerPinTime = GetWorld()->GetTimeSeconds();
	ServerPinSlot = Slot;
}

void AMW19Character::Server_ThrowEquipment_Implementation(EMW19EquipmentSlot Slot, FVector_NetQuantize10 Start, FVector_NetQuantize10 Velocity, float Cook, uint8 Seq)
{
	UMW19EquipmentDataAsset* D = GetEquipment(Slot);
	uint8& Count = EquipCountRef(Slot);
	const float Now = GetWorld()->GetTimeSeconds();
	// Con algo en la bolsa, desde donde está parado y a la velocidad que da el brazo (más lo que corría).
	const float From = float(FVector::Dist(Start, GetPawnViewLocation()));
	if (bDead || !D || Count == 0 || From > 300.f || Velocity.Size() > D->ThrowSpeed + D->ThrowUp + 900.f)
	{
		UE_LOG(LogKeeper, Display, TEXT("[EQUIP] %s: tiro rechazado (%s, quedan %d, a %.0f cm, %.0f cm/s)"), *GetName(), *GetNameSafe(D), Count, From, FVector(Velocity).Size());
		Client_SetEquipCounts(LethalCount, TacticalCount);
		return;
	}
	if (CVarEquipInfinite.GetValueOnGameThread() == 0) --Count;
	FMW19ThrowInfo I;
	I.Item = D;
	I.Thrower = this;
	I.Start = Start;
	I.Velocity = Velocity;
	I.Seq = Seq;
	// La mecha la cuenta el que cocina, pero no puede decir que quemó menos de lo que pasó acá desde que salió la anilla.
	float Burnt = D->bCookable ? FMath::Clamp(Cook, 0.f, D->Fuse) : 0.f;
	if (D->bCookable && ServerPinTime >= 0.f) Burnt = FMath::Clamp(Now - ServerPinTime - 0.4f, Burnt, D->Fuse);
	I.Fuse = D->Fuse > 0.f ? FMath::Max(D->Fuse - Burnt, 0.01f) : 0.f;
	const APlayerState* PS = GetPlayerState();
	I.Advance = PS ? FMath::Clamp(PS->ExactPing / 2000.f, 0.f, 0.12f) : 0.f;
	ServerPinTime = -1.f;
	++EquipThrown;
	AMW19Grenade::Throw(GetWorld(), I, false);
	ForceNetUpdate();
}

void AMW19Character::Server_EquipmentHit_Implementation(AActor* Victim, FVector_NetQuantize Point, FName Bone, uint8 Seq)
{
	for (TActorIterator<AMW19Grenade> It(GetWorld()); It; ++It)
	{
		if (It->GetInstigator() != this || It->GetSeq() != Seq || It->HasBurst()) continue;
		It->Auth_ThrowerHit(Victim, Point, Bone);
		return;
	}
}

void AMW19Character::DropLiveEquipment()
{
	if (!HasAuthority() || ServerPinTime < 0.f) return;
	UMW19EquipmentDataAsset* D = GetEquipment(ServerPinSlot);
	const float Burnt = GetWorld()->GetTimeSeconds() - ServerPinTime;
	ServerPinTime = -1.f;
	if (!D || GetEquipmentCount(ServerPinSlot) <= 0) return;
	--EquipCountRef(ServerPinSlot);
	FMW19ThrowInfo I;
	I.Item = D;
	I.Thrower = this;
	I.Start = GetMesh() && GetMesh()->DoesSocketExist(TEXT("j_wrist_ri")) ? GetMesh()->GetSocketLocation(TEXT("j_wrist_ri")) : GetActorLocation();
	I.Velocity = GetVelocity() * 0.6f + FVector(0.f, 0.f, 60.f);
	I.Fuse = FMath::Max(D->Fuse - Burnt, 0.05f);
	I.Seq = ++NextThrowSeq;
	Equip.bThrown = true;
	AMW19Grenade::Throw(GetWorld(), I, false);
	UE_LOG(LogKeeper, Display, TEXT("[EQUIP] %s muere con %s activada: le quedan %.2f s"), *GetName(), *D->GetName(), I.Fuse);
}

// ---------------- Cegado, aturdido, sacudido ----------------
float AMW19Character::StunSecondsFor(EMW19EquipmentKind Kind, const FVector& Where, const AMW19Character* Victim, bool bOwn, float* OutPower)
{
	if (OutPower) *OutPower = 0.f;
	const bool bFlash = Kind == EMW19EquipmentKind::Flash;
	if (!Victim || Victim->bDead || (!bFlash && Kind != EMW19EquipmentKind::Stun)) return 0.f;
	const FVector Eye = Victim->GetMeleeEye();
	const float Dist = float(FVector::Dist(Eye, Where)), Reach = bFlash ? FlashReachCm : StunReachCm;
	if (Dist > Reach || (bOwn && Dist > OwnReachCm)) return 0.f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19StunLOS), true, Victim);
	if (Victim->GetWorld()->LineTraceTestByObjectType(Where, Eye, FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return 0.f;
	const float Near = 1.f - Dist / Reach;
	if (!bFlash)
	{
		if (OutPower) *OutPower = Near;
		return bOwn ? 2.f + 2.f * Near : 3.f + 3.f * Near;
	}
	// flash.gsc: hasta 65 puntos por distancia, 35 más si la estaba mirando (medio campo de visión de 60°), 30 menos si es propia.
	float V = FMath::FloorToFloat(Near * 65.f);
	if (FVector::DotProduct(Victim->GetBaseAimRotation().Vector(), (Where - Eye).GetSafeNormal()) > 0.5f) V += 35.f;
	if (bOwn) V -= 30.f;
	if (V <= 0.f) return 0.f;
	if (OutPower) *OutPower = V / 100.f;
	return 4.f + 2.f * V / 100.f;
}

void AMW19Character::OnBurstNearby(EMW19EquipmentKind Kind, const FVector& Where, bool bOwn)
{
	const float Now = GetWorld()->GetTimeSeconds(), Dist = float(FVector::Dist(GetMeleeEye(), Where));
	const bool bHuman = IsLocalHuman();
	float Power = 0.f;
	const float Seconds = StunSecondsFor(Kind, Where, this, bOwn, &Power);
	if (Kind == EMW19EquipmentKind::Flash && Seconds > 0.f)
	{
		FlashView = { Now, Seconds, Power };
		if (UMW19LookSubsystem* Look = bHuman ? GetWorld()->GetSubsystem<UMW19LookSubsystem>() : nullptr) Look->CaptureGhost(this);
	}
	if (Kind == EMW19EquipmentKind::Stun && Seconds > 0.f) StunView = { Now, Seconds, Power };
	if (CVarEquipLog.GetValueOnGameThread() != 0 && Kind != EMW19EquipmentKind::Smoke)
	{
		UE_LOG(LogKeeper, Display, TEXT("[EQUIP] %s: %s a %.1f m, efecto %.2f s (fuerza %.2f)"), *GetName(), *StaticEnum<EMW19EquipmentKind>()->GetNameStringByValue((int64)Kind), Dist / 100.f, Seconds, Power);
	}
	if (!bHuman || !FirstPersonCamera) return;
	// El piso tiembla aunque haya una pared en el medio.
	const bool bBlast = Kind == EMW19EquipmentKind::Frag || Kind == EMW19EquipmentKind::Semtex;
	const float Reach = bBlast ? QuakeReachCm : QuakeReachCm * 0.5f, Near = 1.f - Dist / Reach;
	if (Near > 0.f && Kind != EMW19EquipmentKind::Smoke && Kind != EMW19EquipmentKind::ThrowingKnife)
	{
		FirstPersonCamera->AddQuake((bBlast ? QuakeScale : QuakeScale * 0.5f) * Near, bBlast ? QuakeTime : QuakeTime * 0.6f);
		Rumble(Near, 0.5f * Near, bBlast ? 0.5f : 0.3f);
	}
}

float AMW19Character::GetFlashView() const
{
	const float Age = GetWorld() ? GetWorld()->GetTimeSeconds() - FlashView.Start : 100.f;
	return Age < 0.f || Age >= FlashView.Seconds ? 0.f : 1.f - FMath::SmoothStep(FlashView.Seconds * 0.45f, FlashView.Seconds, Age);
}

float AMW19Character::GetStunView() const
{
	const float Age = GetWorld() ? GetWorld()->GetTimeSeconds() - StunView.Start : 100.f;
	return Age < 0.f || Age >= StunView.Seconds ? 0.f : 1.f - FMath::SmoothStep(FMath::Max(StunView.Seconds - StunFade, 0.f), StunView.Seconds, Age);
}

bool AMW19Character::IsHudBlinded() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() - FlashView.Start < FlashView.Seconds - 0.5f;
}

void AMW19Character::TickStun(float DeltaTime)
{
	const float Stun = GetStunView();
	if (UMW19MovementComponent* Move = GetMW19Movement()) { if (OwnsAmmoState()) Move->SetStunAlpha(Stun); }
	StunLookLeft = Stun > 0.f ? FMath::Lerp(720.f, StunLookMax, FMath::Min(Stun * 2.f, 1.f)) * DeltaTime : 1e6f;
	if (!IsLocalHuman()) return;

	const float Now = GetWorld()->GetTimeSeconds(), Flash = GetFlashView(), Age = Now - FlashView.Start, P = FlashView.Power;
	// La cegadora: blanco entero un momento, después queda la imagen del fogonazo pegada en la vista mientras vuelve lo de atrás.
	const float Hold = 0.15f + 0.75f * P, Fade = 0.6f + 1.6f * P;
	const float White = Flash > 0.f ? 1.f - FMath::SmoothStep(Hold, Hold + Fade, Age) : 0.f;
	const float Shock = FMath::Clamp(1.f - (Now - ShockView.Start) / FMath::Max(ShockView.Seconds, 0.01f), 0.f, 1.f) * ShockView.Power;
	if (UMW19LookSubsystem* Look = GetWorld()->GetSubsystem<UMW19LookSubsystem>())
	{
		Look->SetBlast(White, Flash * 0.85f, FMath::Max3(Flash * 0.7f, Stun * 0.45f, Shock * 0.6f), Stun, FMath::Max(Flash * 0.6f, Stun * 0.35f));
	}
	if (FirstPersonCamera) FirstPersonCamera->StunSway = Stun;
	if (AudioComponent) AudioComponent->SetDeafness(FMath::Max3(Flash, Stun * 0.75f, Shock), Flash * FMath::Clamp(Age / 0.08f, 0.f, 1.f));
}

void AMW19Character::ClearStun()
{
	FlashView = StunView = ShockView = FMW19StunView();
	if (UMW19MovementComponent* Move = GetMW19Movement()) Move->SetStunAlpha(0.f);
	if (!IsLocalHuman()) return;
	if (UMW19LookSubsystem* Look = GetWorld() ? GetWorld()->GetSubsystem<UMW19LookSubsystem>() : nullptr) Look->SetBlast(0.f, 0.f, 0.f, 0.f, 0.f);
	if (FirstPersonCamera) { FirstPersonCamera->StunSway = 0.f; FirstPersonCamera->ClearQuakes(); }
	if (AudioComponent) AudioComponent->SetDeafness(0.f, 0.f);
}

FVector2D AMW19Character::ScaleStunLook(const FVector2D& Degrees)
{
	const float Stun = GetStunView();
	if (Stun <= 0.f) return Degrees;
	const FVector2D Want = Degrees * FMath::Lerp(1.f, StunLookScale, Stun);
	const float Deg = float(Want.Size());
	const float Keep = Deg > StunLookLeft ? StunLookLeft / FMath::Max(Deg, KINDA_SMALL_NUMBER) : 1.f;
	StunLookLeft = FMath::Max(StunLookLeft - Deg * Keep, 0.f);
	return Want * Keep;
}

// ---------------- Consola ----------------
static FAutoConsoleCommandWithWorldAndArgs GGiveEquipCommand(TEXT("cg_giveEquip"), TEXT("Da equipo lleno: cg_giveEquip <Frag|Semtex|ThrowingKnife|Flash|Stun|Smoke> [otro]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr;
		if (!C) return;
		for (const FString& A : Args)
		{
			UMW19EquipmentDataAsset* D = AMW19Character::FindEquipmentAsset(A);
			if (!D) { UE_LOG(LogKeeper, Warning, TEXT("[EQUIP] No existe DA_Equip_%s"), *A); continue; }
			C->SetEquipment(D->IsLethal() ? D : nullptr, D->IsLethal() ? nullptr : D);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBlindCommand(TEXT("cg_blind"), TEXT("Prueba de lo que se ve al recibir una granada: cg_blind <Flash|Stun|Frag> [distancia cm al frente, 300]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr;
		const int64 Kind = Args.Num() ? StaticEnum<EMW19EquipmentKind>()->GetValueByNameString(Args[0]) : INDEX_NONE;
		if (C && Kind != INDEX_NONE) C->OnBurstNearby((EMW19EquipmentKind)Kind, C->GetPawnViewLocation() + C->GetControlRotation().Vector() * (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 300.f), false);
	}));
