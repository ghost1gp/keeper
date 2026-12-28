// MW19Equipment.h
// Equipo arrojadizo: un letal y una táctica por persona, con sus números en un Data Asset. La mano está en MW19CharacterEquipment.cpp y
// el objeto que vuela en MW19Grenade.cpp. De dónde sale cada número: Docs/EQUIPMENT.md.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MW19Equipment.generated.h"

class UAnimSequence;
class USkeletalMesh;
class USoundBase;
class UTexture2D;
class UWeaponAnimSet;

UENUM(BlueprintType)
enum class EMW19EquipmentSlot : uint8
{
	Lethal		UMETA(DisplayName = "Letal"),
	Tactical	UMETA(DisplayName = "Táctica")
};

UENUM(BlueprintType)
enum class EMW19EquipmentKind : uint8
{
	Frag			UMETA(DisplayName = "Fragmentación"),
	Semtex			UMETA(DisplayName = "Semtex"),
	ThrowingKnife	UMETA(DisplayName = "Cuchillo arrojadizo"),
	Flash			UMETA(DisplayName = "Cegadora"),
	Stun			UMETA(DisplayName = "Aturdidora"),
	Smoke			UMETA(DisplayName = "Humo")
};

/** En qué anda la mano. */
UENUM()
enum class EMW19EquipPhase : uint8
{
	None,
	Stow,		// dos manos: el arma baja
	In,			// aparece el objeto y sale la anilla
	Hold,		// apretado: se sostiene (la de fragmentación se va cocinando)
	Throw,		// el brazo larga
	Cancel,		// se guarda sin tirar
	Return		// dos manos: vuelve el arma
};

/** Un sonido de la mano, por fase y segundo del clip. */
USTRUCT(BlueprintType)
struct FMW19EquipCue
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipo") EMW19EquipPhase Phase = EMW19EquipPhase::In;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipo") float Time = 0.f;
	/** Uno al azar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipo") TArray<TObjectPtr<USoundBase>> Sounds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipo") float Volume = 1.f;
};

/** Pieza que se va del modelo de la mano (anilla, espoleta, cuchara): los clips de IW la mandan lejos, acá se oculta. */
USTRUCT(BlueprintType)
struct FMW19EquipHide
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipo") FName Bone;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipo") EMW19EquipPhase Phase = EMW19EquipPhase::In;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipo") float Time = 0.f;
};

UCLASS(BlueprintType)
class KEEPER_API UMW19EquipmentDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha", meta = (MultiLine = true)) FText Description;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") EMW19EquipmentSlot Slot = EMW19EquipmentSlot::Lethal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") EMW19EquipmentKind Kind = EMW19EquipmentKind::Frag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha", meta = (ClampMin = "1")) int32 MaxCount = 1;
	/** Blanco para el HUD y los avisos; en color para las tarjetas del menú. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") TObjectPtr<UTexture2D> IconColor;

	// ---------------- Manos ----------------
	/** Letales: se guarda el arma y van las dos manos. Tácticas: la izquierda sola, el arma sigue en la derecha. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") bool bTwoHanded = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<USkeletalMesh> ViewMesh;
	/** Dos manos: juego de clips de los brazos (Raise = saca y quita la anilla, Idle = sostiene, golpe al aire = tira, Drop = guarda). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UWeaponAnimSet> ArmsAnimSet;
	/** Los clips por fase: con una mano son el gesto del brazo izquierdo (y su pareja _r mueve el arma); los del objeto abren la anilla y la cuchara. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> InClip;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> HoldClip;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> ThrowClip;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> CancelClip;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> InClipGun;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> HoldClipGun;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> ThrowClipGun;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> CancelClipGun;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> InClipItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> HoldClipItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> ThrowClipItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TObjectPtr<UAnimSequence> CancelClipItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TArray<FMW19EquipHide> Hides;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Manos") TArray<FMW19EquipCue> Cues;

	/** Segundos desde que arranca su fase: aparece el objeto, sale la anilla (ya no hay vuelta atrás si se cocina), sale de la mano y el arma vuelve a servir. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") float ShowTime = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") float PinTime = 0.4f;
	/** Con un toque corto de la tecla, desde cuándo puede largar el brazo (contado desde que aparecen las manos). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") float QuickInTime = 0.57f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") float ReleaseTime = 0.33f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") float RecoverTime = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") float CancelTime = 0.2f;
	/** Una mano: cuándo se apaga el gesto (del brazo izquierdo) en el tiro y al guardar. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") FVector2D ThrowBlendOut = FVector2D(0.867, 1.033);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempos") FVector2D CancelBlendOut = FVector2D(0.2, 0.367);

	// ---------------- Vuelo ----------------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") TObjectPtr<USkeletalMesh> ProjectileMesh;
	/** cm/s hacia donde se mira, más un empujón hacia arriba. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") float ThrowSpeed = 2540.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") float ThrowUp = 330.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") float Gravity = 2032.f;
	/** Qué parte de la velocidad queda en un rebote: contra la superficie y a lo largo de ella. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") float Bounce = 0.36f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") float Slide = 0.68f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") float Radius = 3.5f;
	/** Se pega a lo primero que toca (semtex). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") bool bSticks = false;
	/** Vueltas por segundo en el aire. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vuelo") float SpinRate = 2.2f;

	// ---------------- Mecha y efecto ----------------
	/** Segundos hasta que estalla; se cocina en la mano desde que sale la anilla si bCookable. 0 = no estalla (cuchillo). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efecto") float Fuse = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efecto") bool bCookable = false;
	/** Daño en el centro y en el borde, con bajada recta; y el del golpe del objeto contra un cuerpo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efecto") float InnerDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efecto") float OuterDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efecto") float DamageRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efecto") float ImpactDamage = 10.f;
	/** Cegadora y aturdidora: hasta dónde llegan (cm) y sus segundos (los que tira uno mismo cuentan menos). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efecto") float StunRadius = 0.f;

	bool IsLethal() const { return Slot == EMW19EquipmentSlot::Lethal; }
	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId("MW19Equipment", GetFName()); }
};
