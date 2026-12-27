// MW19MovementNet.cpp — ver MW19MovementNet.h.
#include "MW19MovementNet.h"
#include "MW19MovementComponent.h"
#include "MW19Character.h"
#include "keeper.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarMoveNet(TEXT("cg_moveNet"), 1,
	TEXT("1 = el servidor simula cada movimiento con el estado, tope de velocidad y cápsula que mandó el cliente. 0 = solo los flags del motor (antes: el sprint y el slide se corregían siempre)."), ECVF_Default);

static UMW19MovementComponent* GetMW(const ACharacter* C)
{
	return C ? Cast<UMW19MovementComponent>(C->GetCharacterMovement()) : nullptr;
}

// ---------------- MOVIMIENTO GUARDADO (cliente) ----------------

void FSavedMove_MW19::Clear()
{
	Super::Clear();
	Net = FMW19MoveNetState();
	bSlideAir = false;
	SlideAirCap = 0.f;
}

void FSavedMove_MW19::SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData)
{
	Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
	if (UMW19MovementComponent* Move = GetMW(C))
	{
		Move->BeginRecordedMove(*this);
	}
}

bool FSavedMove_MW19::CanCombineWith(const FSavedMovePtr& NewMovePtr, ACharacter* InCharacter, float MaxDelta) const
{
	const FSavedMove_MW19* New = static_cast<const FSavedMove_MW19*>(NewMovePtr.Get());
	if (!(Net == New->Net) || Net.Flags & (FMW19MoveNetState::SlideStart | FMW19MoveNetState::SlideJump) || bSlideAir || New->bSlideAir)
	{
		return false;
	}
	return Super::CanCombineWith(NewMovePtr, InCharacter, MaxDelta);
}

void FSavedMove_MW19::CombineWith(const FSavedMove_Character* OldMove, ACharacter* InCharacter, APlayerController* PC, const FVector& OldStartLocation)
{
	Super::CombineWith(OldMove, InCharacter, PC, OldStartLocation);
}

void FSavedMove_MW19::PrepMoveFor(ACharacter* C)
{
	Super::PrepMoveFor(C);
	if (UMW19MovementComponent* Move = GetMW(C))
	{
		Move->ApplyNetState(Net, false);
		Move->SetSlideAir(bSlideAir, SlideAirCap);
	}
}

bool FSavedMove_MW19::IsImportantMove(const FSavedMovePtr& LastAckedMove) const
{
	const FSavedMove_MW19* Acked = static_cast<const FSavedMove_MW19*>(LastAckedMove.Get());
	// Un cambio de estado perdido (empezar el slide, el salto que lo corta) se vuelve a mandar hasta que el servidor lo confirme.
	if (Net.State != Acked->Net.State || (Net.Flags & (FMW19MoveNetState::SlideStart | FMW19MoveNetState::SlideJump)) != 0)
	{
		return true;
	}
	return Super::IsImportantMove(LastAckedMove);
}

// ---------------- DATOS QUE VIAJAN ----------------

void FMW19NetworkMoveData::ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove, ENetworkMoveType MoveType)
{
	Super::ClientFillNetworkMoveData(ClientMove, MoveType);
	Net = static_cast<const FSavedMove_MW19&>(ClientMove).Net;
}

bool FMW19NetworkMoveData::Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap, ENetworkMoveType MoveType)
{
	if (!Super::Serialize(CharacterMovement, Ar, PackageMap, MoveType))
	{
		return false;
	}
	// 3 bytes + 1 bit parado; 4 bytes más mientras la cápsula está agachada, tumbada o cambiando.
	uint8 Packed = (Net.State & 0x0F) | (Net.Flags << 4);
	Ar << Packed;
	Ar << Net.SpeedCap10;
	if ((Packed >> 4) & FMW19MoveNetState::Lunge)
	{
		Ar << Net.LungeYaw;
		Ar << Net.LungeSpeed;
	}
	else
	{
		Net.LungeYaw = Net.LungeSpeed = 0;
	}
	const UMW19MovementComponent* Move = Cast<UMW19MovementComponent>(&CharacterMovement);
	const float Standing = Move ? Move->GetStandingCapsuleHalfHeight() : 88.f;
	uint8 bStanding = Net.HalfHeight == Standing ? 1 : 0;
	Ar.SerializeBits(&bStanding, 1);
	if (!bStanding)
	{
		Ar << Net.HalfHeight;
	}
	if (Ar.IsLoading())
	{
		Net.State = Packed & 0x0F;
		Net.Flags = Packed >> 4;
		if (bStanding) Net.HalfHeight = Standing;
	}
	return !Ar.IsError();
}

// ---------------- COMPONENTE ----------------

FNetworkPredictionData_Client* UMW19MovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		UMW19MovementComponent* Mutable = const_cast<UMW19MovementComponent*>(this);
		Mutable->ClientPredictionData = new FNetworkPredictionData_Client_MW19(*this);
	}
	return ClientPredictionData;
}

bool UMW19MovementComponent::IsNetDriven() const
{
	if (!CharacterOwner || CVarMoveNet.GetValueOnGameThread() == 0)
	{
		return false;
	}
	if (CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		return true;
	}
	return CharacterOwner->GetLocalRole() == ROLE_Authority && CharacterOwner->GetRemoteRole() == ROLE_AutonomousProxy && !CharacterOwner->IsLocallyControlled();
}

void UMW19MovementComponent::BeginRecordedMove(FSavedMove_MW19& Move)
{
	Move.Net = FMW19MoveNetState();
	Move.Net.State = (uint8)CurrentState;
	Move.Net.Flags = (bMoveSlideStart ? FMW19MoveNetState::SlideStart : 0) | (bMoveSlideJump ? FMW19MoveNetState::SlideJump : 0)
		| (bAimingBlocksSprint ? FMW19MoveNetState::Aiming : 0) | (LungeSpeed > 0 ? FMW19MoveNetState::Lunge : 0);
	Move.Net.LungeYaw = LungeSpeed > 0 ? LungeYaw : 0;
	Move.Net.LungeSpeed = LungeSpeed;
	Move.Net.SpeedCap10 = (uint16)FMath::Clamp(FMath::RoundToInt(ComputeMaxSpeed() * 10.f), 0, 65535);
	const UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr;
	Move.Net.HalfHeight = Capsule ? Capsule->GetUnscaledCapsuleHalfHeight() : StandingCapsuleHalfHeight;
	Move.bSlideAir = bSlideJumpAir;
	Move.SlideAirCap = SlideJumpAirCap;
	// La cápsula cambió desde el movimiento anterior: el servidor no junta los dos en un solo barrido.
	if (Move.Net.HalfHeight != LastRecordedHalfHeight)
	{
		Move.bForceNoCombine = true;
	}
	LastRecordedHalfHeight = Move.Net.HalfHeight;
	// El movimiento entero usa el tope redondeado que se manda (también si aterriza en el medio): los dos lados simulan lo mismo.
	if (CVarMoveNet.GetValueOnGameThread() != 0)
	{
		MoveSpeedCap = Move.Net.GetSpeedCap();
	}
}

void UMW19MovementComponent::ReplicateMoveToServer(float DeltaTime, const FVector& NewAcceleration)
{
	Super::ReplicateMoveToServer(DeltaTime, NewAcceleration);
	MoveSpeedCap = -1.f;
	bMoveSlideStart = false;
	bMoveSlideJump = false;
}

void UMW19MovementComponent::SetCapsuleFeetPlanted(float NewHalfHeight)
{
	UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr;
	if (!Capsule) return;
	const float Cur = Capsule->GetUnscaledCapsuleHalfHeight();
	if (FMath::Abs(Cur - NewHalfHeight) < 1e-4f) return;
	Capsule->SetCapsuleHalfHeight(NewHalfHeight);
	CharacterOwner->AddActorWorldOffset(FVector(0.f, 0.f, (NewHalfHeight - Cur) * Capsule->GetComponentScale().Z), false, nullptr, ETeleportType::TeleportPhysics);
}

float UMW19MovementComponent::GetAllowedSpeedCap() const
{
	float M = FMath::Max3(WalkSpeed, SprintSpeed, CrouchSpeed);
	if (IsSuperSprintEnabled()) M = FMath::Max(M, SuperSprintSpeed);
	return M * WeaponSpeedMultiplier;
}

void UMW19MovementComponent::ApplyNetState(const FMW19MoveNetState& S, bool bFromClient)
{
	const EMW19MovementState NewState = (EMW19MovementState)FMath::Min<uint8>(S.State, (uint8)EMW19MovementState::Prone);
	bool bSlideStart = (S.Flags & FMW19MoveNetState::SlideStart) != 0;
	float Cap = S.GetSpeedCap();
	float Half = S.HalfHeight;
	EMW19MovementState Accepted = NewState;
	if (bFromClient)
	{
		// Lo que puede hacer el arma; al cambiar de arma, un rato, también lo de la anterior (el cliente la cambia un poco después).
		const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		const float Allowed = FMath::Max(GetAllowedSpeedCap(), Now < PrevAllowedCapUntil ? PrevAllowedCap : 0.f) * 1.01f + 1.f;
		Cap = FMath::Min(Cap, Allowed);
		Half = FMath::Clamp(Half, FMath::Min(ProneCapsuleHalfHeight, StandingCapsuleHalfHeight), StandingCapsuleHalfHeight);
		// El slide empieza con el aviso o con el cambio de estado (si se perdió el movimiento que lo avisaba). Uno cada SlideCooldown.
		if (NewState == EMW19MovementState::Sliding && CurrentState != EMW19MovementState::Sliding)
		{
			const float Stamp = GetPredictionData_Server_Character() ? GetPredictionData_Server_Character()->CurrentClientTimeStamp : 0.f;
			const float Since = Stamp - LastServerSlideStamp;
			bSlideStart = Since < 0.f || Since >= SlideCooldown - 0.05f;
			if (bSlideStart)
			{
				LastServerSlideStamp = Stamp;
			}
			else
			{
				Accepted = EMW19MovementState::None;
			}
		}
		else
		{
			bSlideStart = false;
		}
		if (bSlideJumpAir && !IsFalling()) bSlideJumpAir = false;
	}
	LungeYaw = S.LungeYaw;
	LungeSpeed = (S.Flags & FMW19MoveNetState::Lunge) ? S.LungeSpeed : 0;
	if (bFromClient && LungeSpeed > 0)
	{
		// Un envión dura a lo sumo MaxLungeTime y no se encadena sin pausa: si no, sería una forma de correr más rápido.
		const float Stamp = GetPredictionData_Server_Character() ? GetPredictionData_Server_Character()->CurrentClientTimeStamp : 0.f;
		if (Stamp < LungeStampStart || Stamp - LungeStampStart > MinLungeInterval) LungeStampStart = Stamp;
		LungeSpeed = Stamp - LungeStampStart <= MaxLungeTime + 0.05f ? (uint16)FMath::Min<int32>(LungeSpeed, FMath::RoundToInt(MaxLungeSpeed)) : 0;
	}
	CurrentState = Accepted;
	bAimingBlocksSprint = (S.Flags & FMW19MoveNetState::Aiming) != 0;
	MoveSpeedCap = Cap;
	bSlideJumpPending = (S.Flags & FMW19MoveNetState::SlideJump) != 0;
	SetCapsuleFeetPlanted(Half);
	ApplySlideFriction(CurrentState == EMW19MovementState::Sliding);
	if (bSlideStart)
	{
		SlideDirection = Velocity.GetSafeNormal2D();
		Velocity = SlideDirection * SlideImpulse;
	}
}

void UMW19MovementComponent::MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel)
{
	// Servidor, movimiento de un cliente (en las repeticiones del propio cliente el estado lo pone PrepMoveFor).
	if (IsNetDriven() && CharacterOwner->GetLocalRole() == ROLE_Authority)
	{
		if (const FMW19NetworkMoveData* Data = static_cast<const FMW19NetworkMoveData*>(GetCurrentNetworkMoveData()))
		{
			ApplyNetState(Data->Net, true);
		}
	}
	Super::MoveAutonomous(ClientTimeStamp, DeltaTime, CompressedFlags, NewAccel);
}

void UMW19MovementComponent::OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData, float TimeStamp, FVector NewLocation, FVector NewVelocity,
	UPrimitiveComponent* NewBase, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection)
{
	Super::OnClientCorrectionReceived(ClientData, TimeStamp, NewLocation, NewVelocity, NewBase, NewBaseBoneName, bHasBase, bBaseRelativePosition, ServerMovementMode, ServerGravityDirection);
	UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr;
	if (!Capsule || CVarMoveNet.GetValueOnGameThread() == 0) return;
	// La posición corregida es la del centro de la cápsula con la altura que tenía en ESE movimiento, no con la de ahora.
	if (HalfHeightBeforeCorrection < 0.f)
	{
		HalfHeightBeforeCorrection = Capsule->GetUnscaledCapsuleHalfHeight();
	}
	if (const FSavedMove_MW19* Acked = static_cast<const FSavedMove_MW19*>(ClientData.LastAckedMove.Get()))
	{
		Capsule->SetCapsuleHalfHeight(Acked->Net.HalfHeight);
	}
}

bool UMW19MovementComponent::ClientUpdatePositionAfterServerUpdate()
{
	const FNetworkPredictionData_Client_Character* Data = GetPredictionData_Client_Character();
	if (!Data || !Data->bUpdatePosition || CVarMoveNet.GetValueOnGameThread() == 0)
	{
		return Super::ClientUpdatePositionAfterServerUpdate();
	}
	// Estado real de este cuadro (las entradas ya se procesaron): la repetición lo pisa movimiento por movimiento.
	const EMW19MovementState RealState = CurrentState;
	const bool bRealAim = bAimingBlocksSprint, bRealJumpPending = bSlideJumpPending, bRealAir = bSlideJumpAir;
	const uint16 RealLungeYaw = LungeYaw, RealLungeSpeed = LungeSpeed;
	const float RealAirCap = SlideJumpAirCap;
	const bool bRealCrouched = CharacterOwner && CharacterOwner->bIsCrouched;
	const float RealHalf = HalfHeightBeforeCorrection;

	const bool bReplayed = Super::ClientUpdatePositionAfterServerUpdate();

	CurrentState = RealState;
	bAimingBlocksSprint = bRealAim;
	bSlideJumpPending = bRealJumpPending;
	LungeYaw = RealLungeYaw;
	LungeSpeed = RealLungeSpeed;
	SetSlideAir(bRealAir, RealAirCap);
	ApplySlideFriction(CurrentState == EMW19MovementState::Sliding);
	MoveSpeedCap = -1.f;
	if (CharacterOwner && CharacterOwner->bIsCrouched != bRealCrouched)
	{
		CharacterOwner->bIsCrouched = bRealCrouched;
	}
	if (RealHalf > 0.f)
	{
		SetCapsuleFeetPlanted(RealHalf);
	}
	HalfHeightBeforeCorrection = -1.f;
	// Si el servidor negó un salto, los movimientos repetidos dejan el contador en 1 y el cliente no podía volver a saltar.
	if (CharacterOwner && IsMovingOnGround() && !CharacterOwner->bPressedJump)
	{
		CharacterOwner->ResetJumpState();
	}
	// El slide que empezó en este mismo cuadro (antes de repetir) conserva su impulso.
	if (bMoveSlideStart)
	{
		const FVector Dir = Velocity.GetSafeNormal2D();
		Velocity = (Dir.IsNearlyZero() ? SlideDirection : Dir) * SlideImpulse;
	}
	return bReplayed;
}

// ---------------- COPIAS SIMULADAS (los demás clientes) ----------------

FMW19MoveRep UMW19MovementComponent::MakeMoveRep() const
{
	FMW19MoveRep R;
	R.State = (uint8)CurrentState;
	const UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr;
	R.HalfHeight100 = (uint16)FMath::RoundToInt((Capsule ? Capsule->GetUnscaledCapsuleHalfHeight() : StandingCapsuleHalfHeight) * 100.f);
	return R;
}

void UMW19MovementComponent::ApplyMoveRep(const FMW19MoveRep& R)
{
	if (!IsNetDriven() || R.HalfHeight100 == 0) return;
	CurrentState = (EMW19MovementState)FMath::Min<uint8>(R.State, (uint8)EMW19MovementState::Prone);
	SetCapsuleFeetPlanted(R.HalfHeight100 * 0.01f);
}
