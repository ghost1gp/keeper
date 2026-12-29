// MW19BodyAnimInstance.h
// Animación del cuerpo de tercera persona (lo que ven los demás jugadores, y la sombra/reflejo propios).
//
// Evaluación nativa (sin AnimGraph): cada cuadro arma la pose por nombre de hueso, así sirve para cualquier agente de IW
// (white_dummy, red_dummy...) aunque cada uno tenga su propio esqueleto.
//   1. Locomoción por postura (de pie / agachado / cuerpo a tierra), cada una con su idle y sus andares en 8 direcciones,
//      mezcladas por velocidad y dirección, con la fase sincronizada y la velocidad de reproducción sacada del avance real
//      de cada clip (tag_origin). Las posturas se funden entre sí.
//   1b. Salto: despegue -> en el aire (bucle) -> aterrizaje, quieto o corriendo en 8 direcciones.
//   2. ADS: aditivo del arma (iw9_mp_addoff_ar_<arma>_ads) pesado con la entrada/salida de ADS.
//   3. Acciones de torso (disparo, recarga normal/vacía, inspect, subir arma): reemplazan los huesos que trae el clip, con
//      fundido de entrada/salida.
//   4. Pitch de la mira repartido en la columna y el cuello.
// Búsqueda de clips por prioridad: wm_ (world model) -> iw9_mp_ -> iw8 (sdr_mp_ / mp_) -> vm_ del arma (solo dedos).
//   1c. Slide: sdr_mp_strafe_slide_{7,8,9} (pierna de adelante estirada) mientras dura el deslizamiento.
//   1d. Giro en el sitio (quieto en el piso): los pies quedan anclados en el mundo mientras la cámara gira; la pelvis y la
//       columna absorben la diferencia (IK de dos huesos en las piernas para que las plantas no patinen). Pasado el umbral
//       (cg_turnThreshold) se reproduce el clip de giro (iw9_ -> iw8_ -> sdr_mp_*_turn_{l,r}_90), que lleva los pies.
//   5. Muerte: clip según postura, zona del impacto y dirección del tiro (sdr_mp_exposed_*_death*, sdr_mp_strafe_jog_*_death*,
//      sdr_mp_death_inair_*), sobre todo el cuerpo y con el avance de tag_origin. El dueño pasa a ragdoll al rato (MW19Ragdoll).
// Malla del cuerpo en primera persona: otra instancia con SetPoseSource copia la pose (sin el pitch de la mira) y arquea hacia
// atrás la columna de arriba, el cuello y los brazos (truco de IW) para que el dueño vea piernas y abdomen enteros sin que el
// pecho, los brazos ni el cuello entren en cámara.
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "MW19Combat.h"
#include "MW19BodyAnimInstance.generated.h"

class UAnimSequence;
class AMW19Character;
class UWeaponAnimSet;
struct FMW19AnimTriplet;
class USkeleton;

// Acción de tercera persona (lo que se replica a los demás jugadores).
UENUM(BlueprintType)
enum class EMW19TPAction : uint8
{
	None,
	Reload,
	ReloadEmpty,
	Inspect,
	Raise,
	Lower,
	Melee,
	// Equipo arrojadizo: ActionVariant = EMW19EquipmentKind.
	EquipPrepare,
	EquipThrow,
	EquipCancel
};

// Postura del cuerpo (replicada en FMW19TPAnimState).
UENUM(BlueprintType)
enum class EMW19TPStance : uint8
{
	Stand,
	Crouch,
	Prone
};

// Estado de tercera persona que el dueño manda al servidor y el servidor replica a los demás (COND_SkipOwner).
USTRUCT(BlueprintType)
struct FMW19TPAnimState
{
	GENERATED_BODY()

	// Última acción de torso y un contador que cambia cada vez que empieza una (así se repite la misma acción).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") EMW19TPAction Action = EMW19TPAction::None;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") uint8 ActionSeq = 0;
	// Cuerpo a cuerpo: variante del clip (4 bits de abajo) y si conectó (los de arriba, EMW19MeleeOutcome).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") uint8 ActionVariant = 0;
	// +1 por cada disparo.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") uint8 FireCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") bool bAiming = false;
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") bool bSprinting = false;
	// Agachado (también deslizando) o cuerpo a tierra. El salto no va acá: los demás lo ven por el modo de movimiento replicado.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") EMW19TPStance Stance = EMW19TPStance::Stand;
	// Deslizándose (Stance queda en Crouch): el cuerpo usa el clip de slide con la pierna de adelante estirada.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") bool bSliding = false;
	// Dirección del input de movimiento respecto del actor: 0 = sin input, 1..64 = ángulo en pasos de 5,625°. Los demás no tienen
	// la aceleración del CharacterMovement (solo la velocidad, que al invertir la marcha pasa por cero).
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Body") uint8 InputDir = 0;

	bool operator==(const FMW19TPAnimState& O) const
	{
		return Action == O.Action && ActionSeq == O.ActionSeq && ActionVariant == O.ActionVariant && FireCount == O.FireCount && bAiming == O.bAiming && bSprinting == O.bSprinting
			&& Stance == O.Stance && bSliding == O.bSliding && InputDir == O.InputDir;
	}
	bool operator!=(const FMW19TPAnimState& O) const { return !(*this == O); }
};

// Zona de la muerte (elige el clip): cabeza, torso, pierna o brazo de cada lado (los brazos usan los clips de torso).
UENUM()
enum class EMW19DeathZone : uint8
{
	Head,
	Torso,
	LegLeft,
	LegRight,
	ArmLeft,
	ArmRight
};

// Qué estaba haciendo el cuerpo además de la postura: cambia cuánto clip se ve y con qué inercia cae.
UENUM()
enum class EMW19DeathContext : uint8
{
	Normal,
	Slide,
	Mantle
};

// Lo que hace falta para la muerte de un cuerpo (se replica con el multicast de la muerte del personaje).
USTRUCT()
struct FMW19DeathInfo
{
	GENERATED_BODY()

	UPROPERTY() EMW19TPStance Stance = EMW19TPStance::Stand;
	UPROPERTY() bool bInAir = false;
	UPROPERTY() EMW19DeathContext Context = EMW19DeathContext::Normal;
	UPROPERTY() EMW19DeathZone Zone = EMW19DeathZone::Torso;
	// Dirección en la que viajaba la bala (mundo) y punto / hueso del impacto.
	UPROPERTY() FVector_NetQuantizeNormal ShotDir = FVector::BackwardVector;
	UPROPERTY() FVector_NetQuantize HitPoint = FVector::ZeroVector;
	UPROPERTY() FName HitBone;
	// Velocidad del cuerpo al morir (mundo, cm/s): corriendo usa los clips de muerte del jog.
	UPROPERTY() FVector_NetQuantize10 Velocity = FVector::ZeroVector;
	// Para que todas las máquinas elijan la misma variante.
	UPROPERTY() uint8 Variant = 0;
	UPROPERTY() FMW19KillInfo Kill;

	// Zona de muerte a partir de la zona de daño y el hueso (lado _le / _ri).
	static EMW19DeathZone ZoneFromHit(uint8 WeaponHitZone, FName Bone);
	// Muerte por explosión: el cuerpo sale para el otro lado del estallido (los clips de IW traen el vuelo; en el aire lo hace la inercia).
	static void ApplyBlast(FMW19DeathInfo& I, const FVector& From, const FVector& Body);
};

// Clip muestreado a cuadros fijos (pose local por hueso), independiente del esqueleto.
struct FMW19BakedClip
{
	FString Name;
	float FrameRate = 30.f;
	int32 NumFrames = 0;
	TArray<FName> Bones;
	TArray<FTransform3f> Frames;    // NumFrames * Bones.Num()
	FTransform Key(int32 Frame, int32 Track) const { return FTransform(Frames[Frame * Bones.Num() + Track]); }
	FVector RootMotion = FVector::ZeroVector; // avance de tag_origin en todo el clip (espacio del componente)
	bool bAdditive = false;
	float GetLength() const { return NumFrames > 1 ? float(NumFrames - 1) / FrameRate : 0.f; }
};

struct FMW19BodyAnimInstanceProxy : public FAnimInstanceProxy
{
	FMW19BodyAnimInstanceProxy() {}
	FMW19BodyAnimInstanceProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FTransform> Pose; // espacio local, índice de hueso de la malla
};

UCLASS(Transient, NotBlueprintable)
class UMW19BodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// Carpeta con los clips de tercera persona importados (cg_importWeaponAnims sobre el cuerpo).
	UPROPERTY(EditAnywhere, Category = "MW19|Body")
	FString ClipFolder = TEXT("/Game/_main/placeholder/anim/tp");

	/** Clips ya armados por ruta de asset (nulo = no existe). */
	typedef TMap<FString, TSharedPtr<FMW19BakedClip>> FClipLibrary;
	/** Todos los clips de ClipFolder, una sola vez para todos los personajes: armarlos en cada aparición frenaba el juego 280 ms, y cada clip de
	 *  muerte o recarga, 16-29 ms más la primera vez que se usaba. */
	static TSharedPtr<FClipLibrary> LoadClips();
	/** Las claves de un clip por nombre de hueso, para muestrearlo sin el sistema de animación. */
	static const FMW19BakedClip* BakeSequence(FClipLibrary& Into, UAnimSequence* Seq, bool bAdditive);

	// Pose local final (la copia el proxy para evaluar).
	const TArray<FTransform>& GetPose() const { return Pose; }
	// Pose antes de girar la columna con el pitch de la mira (la usa la malla de primera persona).
	const TArray<FTransform>& GetPoseWithoutPitch() const { return PoseNoPitch; }

	// Malla del cuerpo en primera persona: no anima por su cuenta, copia la pose de Source (misma malla) y le aplica el arco
	// hacia atrás de la columna, el cuello y los brazos (ApplyFPArch). Source tiene que actualizarse antes (prerequisito de tick).
	void SetPoseSource(UMW19BodyAnimInstance* Source);

	// Muerte: elige el clip (postura, zona, dirección del tiro, corriendo o en el aire) y lo reproduce sobre todo el cuerpo.
	// Devuelve el nombre del clip ("" si no hay ninguno: el dueño pasa directo a ragdoll).
	FString PlayDeath(const FMW19DeathInfo& Info);
	void StopDeath();
	bool IsPlayingDeath() const { return Death.Clip != nullptr; }
	// Velocidad (mundo) con la que el clip de muerte arranca avanzando en tag_origin (promedio de los primeros 0,2 s).
	FVector GetDeathClipVelocity() const;
	float GetDeathClipLength() const { return Death.Clip ? Death.Clip->GetLength() : 0.f; }

	// Para el dummy: sin personaje, solo idle.
	void SetStaticIdle(bool b) { bStaticIdle = b; }
	// Para el dummy como maniquí de pruebas (cg_dummyStance / cg_dummyMove / cg_dummyAir): estado, velocidad (cm/s, en ejes del
	// actor) y caída forzados en vez de los del personaje.
	void SetDebugInputs(const FMW19TPAnimState& State, const FVector& LocalVelocity, bool bInAir)
	{
		DebugState = State; DebugVelocity = LocalVelocity; bDebugFalling = bInAir;
	}

	// Diagnóstico para el log ([TPANIM]).
	FString DescribeState() const;

	// Giro en el sitio: grados entre donde mira el actor y donde apuntan los pies (+ = el actor está girado a la derecha).
	float GetTurnOffset() const { return TurnOffset; }
	// Clip de giro en curso ("" si no hay) y lo que lleva reproducido (0-1).
	FString GetTurnClipName() const { return Turn && Turn->Clip ? Turn->Clip->Name : FString(); }
	// Mitad de arriba manejada por los clips vm_ del arma: clip base / acción en curso y el error de las manos (cm) del último cuadro.
	FString DescribeVM() const;
	bool IsUpperFromVM() const { return VMSet != nullptr && VMW > 0.f; }

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FMW19BodyAnimInstanceProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }

private:
	struct FLayer
	{
		const FMW19BakedClip* Clip = nullptr;
		float Time = 0.f;
		float Weight = 0.f;
		float FadeIn = 0.12f;
		float FadeOut = 0.2f;
		bool bLoop = false;
		bool bFingersOnly = false;
		float Kill = -1.f; // >= 0: reemplazado por un disparo nuevo, se apaga (1 -> 0 en 0,1 s)
		bool bHoldEnd = false; // se queda en el último cuadro (bajar el arma) hasta que lo reemplace otra acción (tope HoldMax s)
		float HoldMax = 1.f;
		float Rate = 1.f;      // velocidad de reproducción (los clips TP de cambio de arma se ajustan al largo de los de primera persona)
	};
	// Peso del clip TP de cambio de arma (raise / lower) que reemplaza la mitad de arriba del viewmodel (cg_tpVMRaiseClips 2).
	float TPSwitchW = 0.f;

	const FMW19BakedClip* FindClip(const TArray<FString>& Candidates, bool bAdditive = false);
	const FMW19BakedClip* FindAction(const FString& Suffix, const FString& WeaponKey);
	const TArray<int32>& GetBoneMap(const FMW19BakedClip* Clip);
	void ApplyClip(const FMW19BakedClip* Clip, float Time, float Weight, bool bFingersOnly = false, bool bUpperOnly = false, bool bLowerOnly = false);
	void ApplyAdditive(const FMW19BakedClip* Clip, float Weight, float Time = 0.f);
	void ApplyPitch(float PitchDeg);
	FQuat GetComponentRotation(int32 Bone) const;
	void StartAction(EMW19TPAction Action, const FString& WeaponKey);
	void StartFire(bool bADS, const FString& WeaponKey);
	// Culatazo, puño o cuchillo con los clips de cuerpo de IW: quieto mueve el cuerpo entero, andando de la cintura para arriba.
	void StartMelee(const FMW19TPAnimState& S);
	/** Sacar, tirar o guardar una granada o un cuchillo (iw9_mp_*_prepare/throw_*). */
	void StartEquip(const FMW19TPAnimState& S);
	void UpdateEquipItem();
	float EquipItemTime = 0.f;	// segundo del clip en que el objeto aparece (sacar) o sale de la mano (tirar)
	uint8 EquipKind = 0;
	bool bEquipShown = false, bEquipGunHidden = false;
	FLayer PrevAction;           // golpe anterior de una cadena (o sacar la granada), mientras entra el nuevo
	bool bActionProneClip = false; // el clip de la acción es de cuerpo a tierra (golpes y equipo tienen los suyos)
	float MeleeLegsW = 0.f;
	float ActionAppliedW = 0.f;  // peso con que se aplicó la capa de acción (el viewmodel le deja ese lugar)
	FString GetWeaponKey() const;
	void InitClips();
	bool UpdateFromSource();
	// Arco de primera persona (truco de IW): dobla hacia atrás j_spineupper, j_spine4 (y sus ayudantes j_proc_*) y j_neck, y
	// lleva los brazos atrás y abajo, detrás de la cámara. cg_fpArch* lo calibra.
	void ApplyFPArch();
	FTransform GetComponentTransformCS(int32 Bone) const;
	void AimBone(int32 Bone, int32 Child, const FVector& DirCS);
	const FMW19BakedClip* PickDeathClip(const FMW19DeathInfo& Info, int32 HitNumpad, int32 RunNumpad, int32 Side);

	// Juego de locomoción de una postura: idle + hasta 3 andares x 8 direcciones (numpad de IW).
	struct FStanceSet
	{
		const FMW19BakedClip* Idle = nullptr;
		const FMW19BakedClip* Gaits[3][8] = {};
		float Speed[3][8] = {};
		int32 NumGaits = 0;
		float Phase = 0.f;
		float IdleTime = 0.f;
		FQuat RestChest = FQuat::Identity, ChestSway = FQuat::Identity; // pecho en el primer cuadro del idle y cuánto se aparta ahora
		bool bRestChest = false;
	};
	void LoadStance(FStanceSet& Set, const TArray<FString>& IdleNames, const TArray<FString>& GaitPrefixes, const float* FallbackSpeeds);
	// Arma en Pose la locomoción de una postura (idle + andares). SprintW solo la usa la postura de pie (andar 3).
	void ApplyStance(FStanceSet& Set, float Dt, float SprintW, bool bAdvancePhase);
	// Clip por dirección (numpad) con candidatos en orden de prioridad (iw9 -> iw8 -> sdr).
	// Vida al estar parado: la respiración (en bucle) y, cada tanto en los demás jugadores, mirar alrededor o cambiar el peso de pierna. Todos los
	// clips empiezan y terminan en la pose quieta. Cuál toca y cuándo sale de la hora del servidor: en todas las máquinas se ve lo mismo.
	void UpdateIdleLife(const FMW19TPAnimState& S, float Dt, float Speed, bool bFalling);
	const FMW19BakedClip* Breath = nullptr;
	const FMW19BakedClip* LifeClips[3] = {};
	const FMW19BakedClip* LifeClip = nullptr;
	float BreathTime = 0.f, LifeTime = 0.f, LifeW = 0.f, StillTime = 0.f;
	int64 LifeSlot = -1;
	uint8 LifeFire = 0, LifeAction = 0;
	FQuat ChestSway = FQuat::Identity;
	const FMW19BakedClip* FindDirClip(const TArray<FString>& Prefixes, int32 Numpad);

	// --- Giro en el sitio ---
	struct FTurnClip
	{
		const FMW19BakedClip* Clip = nullptr;
		TArray<float> TotalYaw;   // giro del cuerpo desde el cuadro 0 (tag_origin + j_mainroot), grados, + = derecha
		TArray<float> MainYaw;    // la parte de j_mainroot (la que se aplica con el clip y hay que neutralizar)
		float Total = 0.f;
		float Sample(const TArray<float>& Y, float Time) const;
	};
	void InitTurnClips();
	void MeasureTurnClip(FTurnClip& T) const;
	// Estado del giro: ángulo de los pies, umbral, clip. bCanTurn = quieto en el piso (de pie o agachado).
	void UpdateTurnInPlace(float Dt, bool bCanTurn, float ActorYaw, int32 StanceIndex);
	// Capa del clip de giro sobre la mitad de abajo (con su giro de j_mainroot neutralizado: el giro lo pone TurnOffset).
	void ApplyTurnClip();
	// Rotación de los pies al ángulo anclado, pelvis y columna de vuelta hacia la cámara, IK de las piernas.
	void ApplyFootLock();
	void TwistBone(int32 Bone, const FVector& UpCS, float Deg);
	// Objetivos del IK de piernas (espacio de componente): tobillo, rodilla y hacia dónde apunta cada pie (le, ri).
	struct FLegTargets
	{
		FTransform Ankle[2];
		FVector Knee[2] = { FVector::ZeroVector, FVector::ZeroVector };
		FVector Fwd[2] = { FVector::ForwardVector, FVector::ForwardVector };
	};
	void CaptureLegTargets(FLegTargets& T) const;
	void SolveLegIK(const FLegTargets& T, float Weight);
	FTurnClip TurnClips[2][2];        // [de pie / agachado][izquierda / derecha]
	const FTurnClip* Turn = nullptr;
	float TurnTime = 0.f;
	float TurnW = 0.f;
	float TurnStartFeetYaw = 0.f;
	float TurnAmount = 0.f;
	bool bTurnEnding = false;
	float FeetYaw = 0.f;
	bool bFeetYawInit = false;
	float TurnOffset = 0.f;
	float LockW = 0.f;
	FVector TurnPivotCS = FVector::ZeroVector;
	int32 MainRootBone = INDEX_NONE;
	int32 SpineTwistBones[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
	int32 LegBones[2][4] = { { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE }, { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE } }; // cadera, rodilla, tobillo, bola
	float TurnLogTimer = 0.f;

	// --- Mitad de arriba desde el viewmodel (j_spine4 para arriba) ---
	// Las mismas animaciones vm_ del arma equipada (idle, ADS, sprint, disparo, recarga, inspect, subir/bajar) se evalúan sobre el
	// esqueleto del viewmodel (espacio de la cámara), se llevan al cuerpo poniendo la cámara del viewmodel en la cabeza del cuerpo
	// con la rotación de la mira, y de ahí salen el j_gun del cuerpo (donde va el arma TP), las clavículas, las muñecas (IK de dos
	// huesos hombro-codo-muñeca, con el codo del viewmodel como polo) y los dedos. La mano izquierda va por IK al tag_ik_loc_le
	// del guardamanos del arma TP (como en primera persona). La cadera y las piernas siguen con la locomoción TP compartida.
	struct FVMRig
	{
		const UObject* Skel = nullptr;   // malla de brazos (o esqueleto) de la que salen la jerarquía y la referencia
		TArray<FName> Names;
		TArray<int32> Parents;
		TArray<FTransform> Ref;
		int32 Gun = INDEX_NONE, Wrist[2] = { INDEX_NONE, INDEX_NONE }, Elbow[2] = { INDEX_NONE, INDEX_NONE }, Clav[2] = { INDEX_NONE, INDEX_NONE }, Shoulder[2] = { INDEX_NONE, INDEX_NONE };
		int32 TagLeft = INDEX_NONE;
		int32 Spine4 = INDEX_NONE;
		int32 Cam = INDEX_NONE;
		TArray<int32> BodyToVM; // por hueso del cuerpo: dedo del viewmodel con el mismo nombre (o -1)
	};
	bool SetupVM(const UWeaponAnimSet* Set);
	const FMW19BakedClip* GetVMClip(UAnimSequence* Seq);
	// Muestrea un triplete vm_ (Base + PoseL + PoseR, sumados como en el ABP de los brazos con el nodo MDA en modo Add) y lo pasa
	// de delta a pose local como el nodo RefPoseConvert: traslación = referencia + delta; rotación = la del clip salvo que sea la
	// identidad (= sin animar: queda la de referencia). Lo mezcla con Weight sobre VMLocal.
	void SampleVM(const FMW19AnimTriplet* Trip, float Time, float Weight, bool bLoop);
	const TArray<int32>& GetVMBoneMap(const FMW19BakedClip* Clip);
	void StartVMAction(EMW19TPAction NewAction, int32 Variant = 0);
	void StartVMFire(bool bADS);
	void ApplyUpperFromVM(const FMW19TPAnimState& S, float Dt, float Weight);
	FVMRig VM;
	const UWeaponAnimSet* VMSet = nullptr;
	const UWeaponAnimSet* VMSetTried = nullptr;
	TMap<const FMW19BakedClip*, TArray<int32>> VMBoneMaps;
	TArray<FTransform> VMLocal, VMCS;
	const FMW19AnimTriplet* VMBase[3] = {};   // idle, ADS idle, sprint
	const FMW19AnimTriplet* VMActionTrip = nullptr;
	const FMW19AnimTriplet* VMFireTrip = nullptr;
	TArray<FVector> VMDLoc;
	TArray<FQuat> VMDRot;
	TArray<uint8> VMTouched;
	TArray<FTransform> VMSample;
	float VMBaseTime[3] = { 0.f, 0.f, 0.f };
	FLayer VMAction;
	EMW19TPAction VMActionKind = EMW19TPAction::None;
	FLayer VMFire;
	float VMLeftIKW = 1.f;
	float VMW = 0.f;
	int32 BodyGun = INDEX_NONE, BodyHead = INDEX_NONE;
	// Medidas del último cuadro (cg_tpVMLog): distancia muñeca-objetivo (cm) de cada lado, tag de la mano izquierda contra el
	// tag_ik_loc_le del arma (cm) y desvío del cañón contra la mira (grados).
	float VMWristErr[2] = { 0.f, 0.f };
	// Giro del antebrazo: diferencia (°) entre la rotación muñeca-respecto-del-codo del cuerpo y la del viewmodel, y lo mismo
	// para el codo respecto del hombro. Si el roll del codo no es el del viewmodel, los twist del antebrazo retuercen la malla.
	float VMForearmErr[2] = { 0.f, 0.f };
	float VMUpperArmErr[2] = { 0.f, 0.f };
	// Giro puro (twist) del antebrazo respecto del viewmodel, y diferencia de la muñeca izquierda contra la del viewmodel (°).
	float VMForearmTwist[2] = { 0.f, 0.f };
	float VMLeftWristRotErr = 0.f;
	float VMLeftTagErr = 0.f;
	float VMGunAimErr = 0.f;
	float VMLogTimer = 0.f;
	void LogFeet(float Dt);
	void ApplyFootFloor(float Dt, bool bSkip, float Speed);
	float FootFloorOffset = 0.f;
	float FootFloorLow = 0.f;
	bool bFootFloorInit = false;
	float FeetLogTimer = 0.f;

	// Slide (7 / 8 / 9 = adelante-izquierda / adelante / adelante-derecha).
	const FMW19BakedClip* SlideClips[3] = {};
	float SlideW = 0.f;
	float SlideTime = 0.f;
	int32 SlideDir = 1;

	UPROPERTY(Transient)
	TObjectPtr<AMW19Character> Character;

	TArray<FTransform> Pose;
	TArray<FTransform> RefPose;
	TArray<int32> Parents;
	/** La biblioteca que usa este personaje (ver LoadClips). La sostiene: en el editor puede haber otra más nueva. */
	TSharedPtr<FClipLibrary> Library;
	static TSharedPtr<FClipLibrary> SharedLibrary;
	FClipLibrary& Clips() { if (!Library) Library = LoadClips(); return *Library; }
	TMap<const FMW19BakedClip*, TArray<int32>> BoneMaps;
	TSet<FName> FingerBones;

	// Locomoción por postura (de pie: walk/run/sprint; agachado: walk/jog; cuerpo a tierra: arrastrarse).
	FStanceSet Stances[3];
	float StanceW[3] = { 1.f, 0.f, 0.f };
	TArray<FTransform> StanceAcc;
	TArray<FTransform> PoseNoPitch;

	// Salto: despegue / aire (bucle) / aterrizaje, quieto (índice 8) o corriendo (0-7 = dirección).
	const FMW19BakedClip* JumpTakeoff[9] = {};
	const FMW19BakedClip* JumpAir[9] = {};
	const FMW19BakedClip* JumpLand[9] = {};
	bool bWasFalling = false;
	float AirTime = 0.f;
	bool bJumped = false;
	float AirW = 0.f;
	int32 AirDir = 8;      // 8 = quieto
	FLayer Land;

	// Copia de pose (malla de primera persona).
	TWeakObjectPtr<UMW19BodyAnimInstance> PoseSource;
	// Arco de primera persona: índices resueltos al inicializar.
	int32 ArchSpineUpper = INDEX_NONE;
	int32 ArchSpineLower = INDEX_NONE;
	// Primera persona: giro (yaw) del pecho respecto de la cámara antes y después del tope, y giro de piernas recortado (pruebas).
	float FPChestYawIn = 0.f, FPChestYawOut = 0.f, FPTurnIn = 0.f, FPTurnOut = 0.f, FPPelvisYawIn = 0.f, FPPelvisYawOut = 0.f;
public:
	void GetFPYawStats(float& ChestIn, float& ChestOut, float& TurnIn, float& TurnOut) const { ChestIn = FPChestYawIn; ChestOut = FPChestYawOut; TurnIn = FPTurnIn; TurnOut = FPTurnOut; }
	void GetFPPelvisYaw(float& In, float& Out) const { In = FPPelvisYawIn; Out = FPPelvisYawOut; }
	FVector2D FPHipSideInOut = FVector2D::ZeroVector;
private:
	int32 ArchSpine4 = INDEX_NONE;
	int32 ArchNeck = INDEX_NONE;
	TArray<int32> ArchHelpers;               // j_proc_spineupperlift y compañía si no cuelgan de j_spine4
	int32 ClavBones[2] = { INDEX_NONE, INDEX_NONE };
	int32 ArmBones[2][3] = { { INDEX_NONE, INDEX_NONE, INDEX_NONE }, { INDEX_NONE, INDEX_NONE, INDEX_NONE } }; // hombro, codo, muñeca (le, ri)
	TArray<bool> UpperBody;   // hueso de la mitad de arriba (j_spineupper para arriba): ahí mandan las acciones
	float ADSAlpha = 0.f;
	float SprintAlpha = 0.f;
	float SmoothedSpeed = 0.f;
	float SmoothedPitch = 0.f;
	FVector SmoothedDir = FVector::ForwardVector;
	// Locomoción en 8 direcciones (cg_tpDirWeights): dirección pedida sin suavizar y peso de cada clip de dirección
	// (0 adelante, 2 derecha, 4 atrás, 6 izquierda), llevado a su objetivo con un resorte críticamente amortiguado.
	FVector RawDir = FVector::ForwardVector;
	float DirW[8] = { 1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	float DirWVel[8] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	void UpdateDirWeights(float Dt);
	// Después de invertir la marcha con input, el andar se sostiene este tiempo mientras la física vuelve a acelerar.
	float DirHoldTimer = 0.f;
	bool bLandNoInputHold = false; // aterrizó sin input: la locomoción no arranca por la inercia (cg_tpLandNoInput)
	float CrawlVMW = 1.f;
	float MantleW = 0.f;           // peso del clip de mantle a cuerpo entero
	int32 MantlePrewarmIndex = 0; // clips de cuerpo del mantle ya horneados de antemano (uno por cuadro)
	float MantleClipTime = 0.f;
	const FMW19BakedClip* MantleClip = nullptr;
	float MantleLogTimer = 0.f;
	// Pies al final del mantle: corrección de la pose (cm, Z) para que la suela del pie apoyado quede al ras de lo que tiene abajo,
	// entrando en los últimos cg_tpMantleFootBlend s y mientras se desvanece el clip; después la toma ApplyFootFloor.
	float MantleFootOffset = 0.f;
	bool bMantleFootActive = false;
	float MantleFootGap = 0.f; // hueco de la suela antes de corregir (log)
	float MantleEndW = 0.f;
	float MantleFootCorrection(const FTransform& CT);
	void NudgeArms(const FVector& DeltaCS, float Weight);          // peso del tren superior del viewmodel (0 = arrastre cuerpo a tierra)
	float VMSpineDeg = 0.f;        // giro del torso del viewmodel que toma la columna
	float TPChestYawIn = 0.f, TPChestYawOut = 0.f;
	float BoneYawCS(int32 Bone, const FVector& FwdCS) const;
	void ClampChestYaw(const FVector& FwdCS, float Max);

	FLayer Action;
	FLayer Death;
	int32 DeathOriginTrack = INDEX_NONE;     // pista de tag_origin del clip de muerte (el cuerpo se desplaza al caer)
	TArray<FLayer, TInlineAllocator<4>> FireLayers; // disparos aditivos superpuestos (uno por tiro)
	EMW19TPAction CurrentAction = EMW19TPAction::None;
	uint8 LastActionSeq = 0;
	uint8 LastFireCount = 0;
	FString LastWeaponKey;
	bool bStaticIdle = false;
	FMW19TPAnimState DebugState;
	FVector DebugVelocity = FVector::ZeroVector;
	bool bDebugFalling = false;
	bool bInitialized = false;
	float LogTimer = 0.f;
};
