// MW19MovementNet.h
// Red del movimiento. El cliente manda en cada movimiento CON QUÉ lo simuló: estado (sprint, slide, cuerpo a tierra), tope de
// velocidad y altura de la cápsula. El servidor repite el movimiento con esos mismos datos (recortados a lo que permite el arma).
// Antes solo viajaban los flags del motor (salto y agachado): el servidor no sabía de sprint ni de slide y corregía la posición
// todo el tiempo (sprint: 16 correcciones en 0,6 s de hasta 25 cm; slide: terminaba 2 m fuera de lugar).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/CharacterMovementReplication.h"

class UMW19MovementComponent;

struct FMW19MoveNetState
{
	enum EFlags : uint8
	{
		SlideStart = 1 << 0, // al empezar este movimiento se aplicó el impulso del slide
		SlideJump = 1 << 1,  // el salto de este movimiento corta un slide
		Aiming = 1 << 2,
		Lunge = 1 << 3,      // envión de un golpe cuerpo a cuerpo (dirección y velocidad van aparte)
	};
	uint8 State = 0; // EMW19MovementState
	uint8 Flags = 0;
	uint16 SpeedCap10 = 0; // tope de velocidad x 10: el cliente simula con el mismo valor redondeado
	float HalfHeight = 0.f;
	uint16 LungeYaw = 0;   // 65536 = 360 grados
	uint16 LungeSpeed = 0; // cm/s

	float GetSpeedCap() const { return SpeedCap10 * 0.1f; }
	FVector GetLunge() const { return (Flags & Lunge) ? FRotator(0.f, FRotator::DecompressAxisFromShort(LungeYaw), 0.f).Vector() * LungeSpeed : FVector::ZeroVector; }
	bool operator==(const FMW19MoveNetState& O) const
	{
		return State == O.State && Flags == O.Flags && SpeedCap10 == O.SpeedCap10 && HalfHeight == O.HalfHeight && LungeYaw == O.LungeYaw && LungeSpeed == O.LungeSpeed;
	}
};

class FSavedMove_MW19 : public FSavedMove_Character
{
	typedef FSavedMove_Character Super;

public:
	FMW19MoveNetState Net;
	bool bSlideAir = false;    // aire después de saltar desde un slide, al empezar el movimiento
	float SlideAirCap = 0.f;

	virtual void Clear() override;
	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, class FNetworkPredictionData_Client_Character& ClientData) override;
	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override;
	virtual void CombineWith(const FSavedMove_Character* OldMove, ACharacter* InCharacter, APlayerController* PC, const FVector& OldStartLocation) override;
	virtual void PrepMoveFor(ACharacter* C) override;
	virtual bool IsImportantMove(const FSavedMovePtr& LastAckedMove) const override;
};

class FNetworkPredictionData_Client_MW19 : public FNetworkPredictionData_Client_Character
{
	typedef FNetworkPredictionData_Client_Character Super;

public:
	FNetworkPredictionData_Client_MW19(const UCharacterMovementComponent& ClientMovement) : Super(ClientMovement) {}
	virtual FSavedMovePtr AllocateNewMove() override { return FSavedMovePtr(new FSavedMove_MW19()); }
};

struct FMW19NetworkMoveData : public FCharacterNetworkMoveData
{
	typedef FCharacterNetworkMoveData Super;

	FMW19MoveNetState Net;

	virtual void ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove, ENetworkMoveType MoveType) override;
	virtual bool Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap, ENetworkMoveType MoveType) override;
};

struct FMW19NetworkMoveDataContainer : public FCharacterNetworkMoveDataContainer
{
	FMW19NetworkMoveDataContainer()
	{
		NewMoveData = &Moves[0];
		PendingMoveData = &Moves[1];
		OldMoveData = &Moves[2];
	}

private:
	FMW19NetworkMoveData Moves[3];
};
