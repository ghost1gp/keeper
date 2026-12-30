// MW19Character.h
// Personaje base que junta Movement + Camera + Weapon component. Lo que hace la persona entra por las funciones Input_* (MW19CharacterInput.cpp).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "WeaponStats.h"
#include "MW19BodyAnimInstance.h"
#include "MW19Ragdoll.h"
#include "MW19MantleComponent.h"
#include "MW19HitMarker.h"
#include "MW19MovementComponent.h"
#include "MW19Melee.h"
#include "MW19Equipment.h"
#include "MW19Loadout.h"
#include "MW19Character.generated.h"

class UMW19MovementComponent;
class UMW19AudioComponent;

// Inicio de un mantle que el servidor replica a los demás (COND_SkipOwner): +1 por mantle, tier y si pasa por encima.
USTRUCT()
struct FMW19MantleRep
{
	GENERATED_BODY()
	UPROPERTY() uint8 Seq = 0;
	UPROPERTY() uint8 Tier = 0;
	UPROPERTY() bool bVault = false;
};
class UMW19CameraComponent;
class UMW19WeaponComponent;
class USpringArmComponent;
class USkeletalMeshComponent;
class UMW19FaceMeshComponent;
class AMW19WeaponActor;
class UMW19OperatorDataAsset;
class UPhysicsAsset;
class UWeaponReceiverDataAsset;
class UMW19WeaponAnimInstance;
class UAnimInstance;
class UAnimSequence;

class AMW19Character;
class AMW19WeaponPickup;
class APlayerController;
enum class EMW19Key : uint8;

// Un slot del inventario (primaria = 0, secundaria = 1): qué arma es y con cuánta munición quedó la última vez que se
// guardó (al cambiar de arma o al soltarla). Serial cambia cada vez que entra un arma nueva al slot, para que los
// clientes sepan que tienen que rearmar el viewmodel aunque sea el mismo Data Asset.
USTRUCT(BlueprintType)
struct FMW19WeaponSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Inventory")
	TObjectPtr<UWeaponReceiverDataAsset> Weapon;

	// -1 = cargador lleno / reserva inicial.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Inventory")
	int32 AmmoInMagazine = -1;

	UPROPERTY(BlueprintReadOnly, Category = "MW19|Inventory")
	int32 ReserveAmmo = -1;

	// Piezas de la armería que reemplazan a las de fábrica (vacío = arma de fábrica). Viajan con el arma: manos, cuerpo y piso.
	UPROPERTY(BlueprintReadOnly, Category = "MW19|Inventory")
	TArray<TObjectPtr<class UWeaponPartDataAsset>> Parts;

	UPROPERTY()
	int32 Serial = 0;

	bool HasWeapon() const { return Weapon != nullptr; }
};

// Tick extra del Character que corre DESPUÉS de que los brazos terminaron de evaluar su animación
// de este frame (prerequisitos: el Tick del Character y el del mesh de brazos). Ahí se aplica la
// alineación de ADS y el bloqueo del foco durante el disparo con la pose REAL de este frame (sin
// el retraso de un frame que había al leer los huesos en el Tick normal).
USTRUCT()
struct FMW19PostArmsAnimTickFunction : public FTickFunction
{
	GENERATED_BODY()

	AMW19Character* Target = nullptr;

	virtual void ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent) override;
	virtual FString DiagnosticMessage() override { return TEXT("FMW19PostArmsAnimTickFunction"); }
};

template<>
struct TStructOpsTypeTraits<FMW19PostArmsAnimTickFunction> : public TStructOpsTypeTraitsBase2<FMW19PostArmsAnimTickFunction>
{
	enum { WithCopy = false };
};

// Bala en vuelo (balística real).
struct FMW19Bullet
{
	FVector Pos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector; // cm/s
	float Traveled = 0.f;              // cm recorridos (para la caída de daño)
	float Age = 0.f;                   // s
	FVector StartPos = FVector::ZeroVector;
	FVector StartDir = FVector::ForwardVector;
	FVector EyePos = FVector::ZeroVector; // ojo del tirador al disparar: de acá se mide la distancia de los tramos de daño
	bool bHasEye = false;
	// Penetración (wallbang): poder que le queda (cm de yeso), capas atravesadas y fracción de daño que conserva.
	float PenPowerLeft = 0.f;
	float PenPowerTotal = 0.f;
	int32 PenLayers = 0;
	int32 PenMaxLayers = 0;
	float PenMinDamage = 0.35f;
	float PenSpreadDeg = 0.f;
	float DamageScale = 1.f;
	/** La de otro: silba y pega contra las paredes, pero el daño ya lo resolvió quien disparó (MW19RemoteFire.cpp). */
	bool bCosmetic = false;
};

UCLASS()
class AMW19Character : public ACharacter
{
	GENERATED_BODY()
	/** El bot maneja al personaje con las mismas teclas que una persona (Input_*). */
	friend class AMW19BotController;

public:
	AMW19Character(const FObjectInitializer& ObjectInitializer);

	// ---------------- COMPONENTES ----------------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19")
	TObjectPtr<UMW19CameraComponent> FirstPersonCamera;

	// Mesh de brazos en primera persona. Es HIJO de la cámara (no del cuerpo), así sigue
	// cualquier dirección a la que mires 1:1, como en un shooter tipo CoD, sin las limitaciones
	// de rotación del mesh de cuerpo completo.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19")
	TObjectPtr<USkeletalMeshComponent> FirstPersonArmsMesh;

	// Cabeza del cuerpo de tercera persona (los agentes de IW vienen en cuerpo + cabeza). Hija del mesh del cuerpo y con su
	// pose (UMW19FaceMeshComponent::Follow), más la cara. El dueño no la ve (OwnerNoSee): no tapa la cámara ni el ADS, pero proyecta sombra y
	// cuenta para la luz indirecta / reflejos de Lumen. Los demás jugadores la ven normal.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Cuerpo")
	TObjectPtr<UMW19FaceMeshComponent> HeadMesh;

	// Cuerpo en primera persona (truco de MW19): la misma malla del cuerpo, visible SOLO para el dueño y sin sombra. Copia la
	// pose del cuerpo de tercera persona (sin el pitch de la mira) y arquea hacia atrás la columna de arriba, el cuello y los
	// brazos (UMW19BodyAnimInstance::ApplyFPArch, cg_fpArch*), así al mirar abajo se ven piernas, abdomen y pecho continuos y ni
	// los brazos ni el cuello entran en cámara. La sombra y los reflejos los sigue dando GetMesh() entero (oculto al dueño,
	// bCastHiddenShadow).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Cuerpo")
	TObjectPtr<USkeletalMeshComponent> FPBodyMesh;

	// Corrimiento de la malla de primera persona respecto del cuerpo (cm, ejes del actor: X adelante, Z arriba). Negativo en X =
	// más atrás: se ve menos torso y los pies quedan donde caen al mirar abajo.
	UPROPERTY(EditDefaultsOnly, Category = "MW19|Cuerpo")
	// 2026-12-07: 0 (antes -6 y cg_fpBodyCamFollow 0,5): el cuerpo FP queda exactamente donde el TP, sobre su sombra.
	FVector FPBodyOffset = FVector::ZeroVector;

	void UpdateFPBody();
	bool IsFPBodyProne() const;
	bool bFPBodyLinked = false;

	/** Operador que se ve: cuerpo, cabeza y brazos (MW19Operator.h). Nulo: los del Blueprint. */
	UPROPERTY(ReplicatedUsing = OnRep_Operator)
	TObjectPtr<UMW19OperatorDataAsset> Operator;
	UFUNCTION()
	void OnRep_Operator() { ApplyOperator(); }
	void ApplyOperator();
	UPROPERTY(Transient) TObjectPtr<UMW19OperatorDataAsset> ShownOperator;
	/** El del cuerpo del Blueprint, con las zonas de daño ajustadas: vale para todos (mismos huesos). */
	UPROPERTY(Transient) TObjectPtr<UPhysicsAsset> BodyZones;

	// Malla de la cabeza si el Blueprint no le asigna una (white_dummy).
	UPROPERTY(EditDefaultsOnly, Category = "MW19|Cuerpo")
	TSoftObjectPtr<USkeletalMesh> DefaultHeadMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19")
	TObjectPtr<UMW19WeaponComponent> WeaponComponent;


	UFUNCTION(BlueprintPure, Category = "MW19")
	UMW19MovementComponent* GetMW19Movement() const;

	// ---------------- ARMA MODULAR ----------------
	// El arma actualmente en mano (spawneada y attacheada por EquipWeapon)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Weapon")
	TObjectPtr<AMW19WeaponActor> CurrentWeapon;

	// Nombre del hueso/socket en el mesh DE LOS BRAZOS donde se attachea el arma ("j_gun").
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "MW19|Weapon")
	FName WeaponHandSocketName = TEXT("j_gun");

	// ---------------- DEBUG DE ALINEACIÓN DE MIRA (para calibrar la pose de ADS Idle) ----------------
	// Hueso de REFERENCIA en el mesh de brazos — a dónde tiene que llegar tag_weapon_focus
	// (la mira del arma) para que la puntería quede perfectamente centrada en cámara.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Debug")
	FName CameraSyncBoneName = TEXT("tag_sync");

	// Prendé esto y entrá a ADS — vas a ver dos esferas (una en tag_weapon_focus del arma,
	// otra en tag_sync de los brazos) y una línea entre ellas, con la distancia en pantalla.
	// Ajustá la pose de ADS Idle en tu DCC hasta que las dos esferas coincidan (distancia ~0).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Debug")
	bool bShowAimAlignmentDebug = false;

	// ---------------- ADS: FOCO FIJO DURANTE LA ANIMACIÓN DE DISPARO ----------------
	// En ADS, mientras se reproduce la animación de disparo (Fire / ADSFire / ADSFireLast y su
	// crossfade de salida), el hueso ADSFireLockBoneName del arma se queda donde estaba antes del
	// disparo: los brazos y el resto del arma siguen recibiendo la animación (giran y se mueven
	// alrededor de ese punto), pero ese hueso no se desplaza en pantalla. Peso = ADSAlpha.
	// Limitación: el arma es rígida (no tiene AnimBlueprint propio y el esqueleto de brazos no tiene
	// sus huesos), así que el hueso no se puede "desenganchar" del resto de la malla: lo que se
	// cancela es su DESPLAZAMIENTO moviendo todo el viewmodel en sentido contrario. La rotación
	// del disparo se conserva (el cañón cabecea alrededor del foco).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ADS")
	bool bLockADSFocusDuringFire = true;

	// Hueso que no recibe la animación de disparo en ADS. Se busca en el arma (barrel, receiver y
	// demás piezas) y, si no está, en los brazos.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ADS", meta = (EditCondition = "bLockADSFocusDuringFire"))
	FName ADSFireLockBoneName = TEXT("tag_weapon_focus");

	// También bloquear la profundidad (el retroceso del arma hacia la cámara). Apagado: el foco no
	// se mueve en pantalla (costado/altura) pero el arma sí "patea" hacia atrás.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ADS", meta = (EditCondition = "bLockADSFocusDuringFire"))
	bool bADSFireLockDepth = false;

	// Segundos en los que se suelta el bloqueo al terminar la animación de disparo (para que no
	// haya un salto si la última pose no coincide exacto con la de ADS).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ADS", meta = (EditCondition = "bLockADSFocusDuringFire", ClampMin = "0.0", Units = "s"))
	float ADSFireLockReleaseTime = 0.12f;

	// ---------------- COMPRESIÓN DE PROFUNDIDAD DEL VIEWMODEL (estilo CoD) ----------------
	// Acerca TODOS los vértices de brazos+arma hacia la cámara en la misma proporción (vía
	// World Position Offset en sus materiales). Sobre la línea de visión no cambia nada: en
	// pantalla se ve idéntico, pero queda tan cerca que ninguna pared puede taparlo. Requiere
	// el nodo de WPO descrito en el README en el/los material(es) maestros del viewmodel.
	// 1.0 = sin efecto. 0.2 = viewmodel a 1/5 de su distancia real.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ViewmodelDepth", meta = (ClampMin = "0.01", ClampMax = "1"))
	float ViewmodelDepthScale = 0.2f;

	// Nombre del Scalar Parameter en los materiales — tiene que coincidir EXACTO.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "MW19|ViewmodelDepth")
	FName ViewmodelDepthScaleParamName = TEXT("ViewmodelDepthScale");

	// Aplica ViewmodelDepthScale a los materiales de brazos + arma actual. Se llama solo en
	// BeginPlay y al equipar; llamalo si cambiás el valor en runtime.
	UFUNCTION(BlueprintCallable, Category = "MW19|ViewmodelDepth")
	void ApplyViewmodelDepthScale();

	// ---------------- RETROCESO CONTRA PAREDES (opcional, desactivado) ----------------
	// CoD NO hace esto (el viewmodel siempre se ve, por la compresión de arriba). Queda como
	// opción para pegarse a paredes con un gesto de "arma bajada" si alguna vez lo querés.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction")
	bool bEnableWallObstruction = false;

	// Largo de la traza (uu). Debería ser aprox. lo que sobresale el cañón delante de la cámara.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction", meta = (ClampMin = "1"))
	float WallCheckDistance = 75.f;

	// Radio de la traza (sphere) — más grande = reacciona también a bordes/esquinas cercanas.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction", meta = (ClampMin = "0"))
	float WallCheckRadius = 6.f;

	// Cuánto se retrae el viewmodel hacia la cámara con la pared pegada (uu).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction")
	float WallPullBackDistance = 20.f;

	// Cuánto baja el viewmodel con la pared pegada (uu).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction")
	float WallDropDistance = 6.f;

	// Cuánto inclina el cañón hacia abajo con la pared pegada (grados).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction")
	float WallPitchDown = 25.f;

	// Con clips retracted del arma: se recoge cuando la pared llega a esta fracción de la traza (1 = pegado) y
	// se vuelve a sacar por debajo de RetractExitAlpha (histéresis para que no titile).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction")
	float RetractEnterAlpha = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction")
	float RetractExitAlpha = 0.3f;

	// Apuntando contra la pared no se recoge el arma (se puede entrar a ADS pegado a la pared, como en MW): en su lugar el
	// viewmodel se acerca al ojo por el eje de la vista (el poste no se corre en pantalla) hasta estos cm con la pared pegada.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction", meta = (ClampMin = "0"))
	float WallADSPullBackDistance = 6.f;

	// Velocidad de entrada/salida del retroceso.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction", meta = (ClampMin = "0"))
	float WallObstructionInterpSpeed = 10.f;

	// Dibuja la traza (verde libre / roja con impacto) para calibrar WallCheckDistance.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|WallObstruction")
	bool bShowWallObstructionDebug = false;

	// 0 = libre, 1 = pared pegada. Expuesto por si querés bloquear el disparo o reproducir
	// una animación de "arma contra la pared" desde Blueprint.
	UFUNCTION(BlueprintPure, Category = "MW19|WallObstruction")
	float GetWallObstructionAlpha() const { return WallObstructionAlpha; }

	// Distancia mínima a la que el motor todavía dibuja geometría (por default Unreal usa 10).
	// En ADS el arma queda muy cerca de la cámara y partes del mesh (mira, cañón) quedan más
	// cerca que eso — se ven "cortadas" con un borde recto. Bajar este valor (ej. 1.0) hace
	// que el motor pueda dibujar geometría mucho más cerca sin recortarla. Es un ajuste GLOBAL
	// del motor (no solo del arma), pero en la práctica no afecta nada más ya que ningún otro
	// objeto de la escena debería estar tan pegado a la cámara.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "MW19|Camera")
	float NearClipPlane = 1.0f;

	// El Anim Blueprint (con parent class UMW19WeaponAnimInstance) que corre en los brazos.
	// Asignalo en el Blueprint del personaje (tu Anim BP con la State Machine + layered blend).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "MW19|Weapon")
	TSubclassOf<UAnimInstance> ArmsAnimInstanceClass;

	UFUNCTION(BlueprintPure, Category = "MW19|Weapon")
	UMW19WeaponAnimInstance* GetArmsAnimInstance() const;

	// Qué tan rápido "engancha" la alineación de ADS de los brazos (además de ADSAlpha de la
	// cámara, que ya viene suavizado por ADSInTime/ADSOutTime). Más alto = más snap/directo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon")
	float ArmsADSInterpSpeed = 20.f;

	// Pone el arma en el slot activo (cargador lleno + reserva inicial) y la equipa: spawnea el viewmodel, lo
	// attachea a los brazos usando j_gun y aplica sus stats. En red lo decide el servidor (en un cliente no hace
	// nada: el arma llega replicada en el inventario).
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	void EquipWeapon(UWeaponReceiverDataAsset* ReceiverData);

	// ---------------- INVENTARIO (primaria / secundaria) Y ARMAS EN EL PISO ----------------
	// Arma que se pone en el slot vacío al empezar (la primaria la da el Blueprint con EquipWeapon). Vacío = nada.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory")
	TSoftObjectPtr<UWeaponReceiverDataAsset> DefaultSecondaryWeapon;

	// Huecos del inventario: 0 y 1 armas de fuego, 2 el arma cuerpo a cuerpo del equipo (cuchillo), 3 los puños (siempre).
	static constexpr int32 NumGunSlots = 2, MeleeWeaponSlot = 2, FistsSlot = 3, NumWeaponSlots = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory")
	TSoftObjectPtr<UWeaponReceiverDataAsset> DefaultMeleeWeapon;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory")
	TSoftObjectPtr<UWeaponReceiverDataAsset> FistsWeapon;
	/** Equipo arrojadizo de quien no eligió otro (y de los bots). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory")
	TSoftObjectPtr<UMW19EquipmentDataAsset> DefaultLethal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory")
	TSoftObjectPtr<UMW19EquipmentDataAsset> DefaultTactical;

	// Distancia máxima (cm, desde los ojos) para que aparezca el aviso de recoger un arma del piso.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory", meta = (ClampMin = "0"))
	float WeaponPickupRange = 250.f;

	// Ángulo máximo entre la mira y el arma para que cuente como "mirándola".
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory", meta = (ClampMin = "0", ClampMax = "90"))
	float WeaponPickupMaxAngle = 30.f;

	// Segundos que hay que mantener la tecla de interactuar para cambiar de arma.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory", meta = (ClampMin = "0"))
	float WeaponPickupHoldTime = 0.3f;

	// Tope de armas soltadas por jugadores al mismo tiempo en el mapa (se borra la más vieja). 0 = sin tope.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Inventory", meta = (ClampMin = "0"))
	int32 MaxDroppedWeapons = 16;

	UFUNCTION(BlueprintPure, Category = "MW19|Inventory")
	FMW19WeaponSlot GetWeaponSlot(int32 SlotIndex) const { return WeaponSlots.IsValidIndex(SlotIndex) ? WeaponSlots[SlotIndex] : FMW19WeaponSlot(); }

	UFUNCTION(BlueprintPure, Category = "MW19|Inventory")
	int32 GetActiveWeaponSlot() const { return ActiveWeaponSlot; }

	// Arma del piso que se está mirando (la del aviso). Solo en el jugador local.
	UFUNCTION(BlueprintPure, Category = "MW19|Inventory")
	AMW19WeaponPickup* GetFocusedPickup() const { return FocusedPickup.Get(); }

	// 0..1 mientras se mantiene la tecla de interactuar sobre un arma.
	UFUNCTION(BlueprintPure, Category = "MW19|Inventory")
	float GetPickupHoldProgress() const { return WeaponPickupHoldTime > 0.f ? FMath::Clamp(InteractHeldTime / WeaponPickupHoldTime, 0.f, 1.f) : 0.f; }

	// true si recoger el arma enfocada iría a un slot vacío (aviso "recoger" en vez de "cambiar por").
	UFUNCTION(BlueprintPure, Category = "MW19|Inventory")
	bool HasEmptyWeaponSlot() const;

	UFUNCTION(BlueprintPure, Category = "MW19|Inventory")
	bool IsSwitchingWeapon() const { return bSwitchingWeapon; }

	// Cambia a ese slot (0 primaria, 1 secundaria, 2 cuchillo, 3 puños; -1 = la otra arma de fuego, o volver a la última desde el
	// cuchillo o los puños). Baja el arma actual y sube la nueva.
	UFUNCTION(BlueprintCallable, Category = "MW19|Inventory")
	void RequestSwitchWeapon(int32 SlotIndex = -1);

	// Recoge un arma del piso: va al slot vacío si hay uno; si no, reemplaza la de la mano, que cae al piso con su munición.
	UFUNCTION(BlueprintCallable, Category = "MW19|Inventory")
	void RequestPickupWeapon(AMW19WeaponPickup* Pickup);

	// Servidor: pone un arma en un slot (-1 = el activo) con esa munición (-1 = llena) y la equipa si es el activo.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "MW19|Inventory")
	void GiveWeapon(UWeaponReceiverDataAsset* Weapon, int32 SlotIndex = -1, int32 InAmmoInMagazine = -1, int32 InReserveAmmo = -1);
	// Igual, con piezas de la armería (reemplazan por slot a las de fábrica).
	void GiveWeaponWithParts(UWeaponReceiverDataAsset* Weapon, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, int32 SlotIndex = -1, int32 InAmmoInMagazine = -1, int32 InReserveAmmo = -1);
	// Servidor: equipo completo de la armería (primaria en la mano y secundaria guardada), cargadores llenos.
	void SetLoadout(UWeaponReceiverDataAsset* Primary, const TArray<TObjectPtr<UWeaponPartDataAsset>>& PrimaryParts, UWeaponReceiverDataAsset* Secondary, const TArray<TObjectPtr<UWeaponPartDataAsset>>& SecondaryParts, UWeaponReceiverDataAsset* MeleeWeapon = nullptr);
	/** Servidor, antes de BeginPlay: aparece con este equipo en vez del de fábrica (partidas). */
	void SetSpawnLoadout(const FMW19Loadout& L) { SpawnLoadout = L; }
	/** Servidor: con qué operador se ve (también antes de BeginPlay). */
	void SetOperator(UMW19OperatorDataAsset* O);
	UMW19OperatorDataAsset* GetOperator() const { return Operator; }
	/** Servidor: cambia en el momento las armas y el equipo, con todo lleno. */
	void ApplyLoadout(const FMW19Loadout& L);
	/** Carga una vez por proceso todo lo que el juego usa de golpe (efectos, sonidos, animaciones). */
	static void PreloadGameplayAssets();
	// Prueba: el próximo arma que se saque usa raise_first (primer desenfunde), como al aparecer.
	void ResetFirstEquipForTest() { bHasEquippedWeaponBefore = false; }

	// Servidor: suelta un arma al piso delante del personaje (con su munición). Para cambiar armas o al morir.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "MW19|Inventory")
	AMW19WeaponPickup* SpawnDroppedWeapon(UWeaponReceiverDataAsset* Weapon, int32 InAmmoInMagazine, int32 InReserveAmmo);
	AMW19WeaponPickup* SpawnDroppedWeaponWithParts(UWeaponReceiverDataAsset* Weapon, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, int32 InAmmoInMagazine, int32 InReserveAmmo);
	// Al morir (servidor): el arma de la mano cae al piso como pickup físico, donde estaba el arma TP y con su munición.
	AMW19WeaponPickup* DropWeaponOnDeath(const FVector& ShotDir, bool bDrop = true);
	// La cabeza tiene que ser hija directa de CharacterMesh0, sin desplazamiento y con su Leader Pose (también en la muerte y el
	// ragdoll). bFix corrige lo que encuentre distinto (p. ej. un override del BP); siempre escribe [HEAD] con lo medido.
	void CheckHeadAnchor(const TCHAR* When, bool bFix);
	float HeadLogTimer = 0.f;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
	virtual void PostNetReceiveLocationAndRotation() override;

	// Estado del movimiento y altura de la cápsula para las copias de los demás clientes (MW19MovementNet).
	UPROPERTY(ReplicatedUsing = OnRep_MoveRep)
	FMW19MoveRep MoveRep;
	UFUNCTION()
	void OnRep_MoveRep();

	// Para pruebas (cg_autoTest): simula mantener/soltar la tecla de interactuar.
	void SetInteractHeld(bool bHeld);

protected:
	UPROPERTY(ReplicatedUsing = OnRep_WeaponInventory, BlueprintReadOnly, Category = "MW19|Inventory")
	TArray<FMW19WeaponSlot> WeaponSlots;
	UPROPERTY(Transient)
	FMW19Loadout SpawnLoadout;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponInventory, BlueprintReadOnly, Category = "MW19|Inventory")
	int32 ActiveWeaponSlot = 0;

	UFUNCTION()
	void OnRep_WeaponInventory();

	UFUNCTION(Server, Reliable)
	void Server_PickupWeapon(AMW19WeaponPickup* Pickup, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo);

	UFUNCTION(Server, Reliable)
	void Server_SwitchWeapon(int32 NewSlot, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo);

	void Auth_PickupWeapon(AMW19WeaponPickup* Pickup, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo);

	// ---------------- Tercera persona (cuerpo que ven los demás + sombra propia) ----------------
	// Lo arma el dueño cada cuadro (acciones de los brazos, disparos, ADS, sprint), lo manda al servidor y el servidor lo
	// replica a los demás. Lo lee UMW19BodyAnimInstance.
	UPROPERTY(Replicated)
	FMW19TPAnimState TPAnimState;
	FMW19TPAnimState LastSentTPAnimState;
	float TPAnimStateResendTimer = 0.f;
	uint8 LastArmsActionForTP = 0;
	UFUNCTION(Server, Unreliable)
	void Server_SetTPAnimState(FMW19TPAnimState NewState);
	void UpdateTPAnimState(float DeltaTime);
	/** Qué cara pone (UMW19FaceMeshComponent). */
	void UpdateMood();
	float MoodHealth = 100.f, MoodPainUntil = -1.f, MoodFireUntil = -1.f, MoodActionUntil = -1.f;
	uint8 MoodFire = 0, MoodAction = 0;
	/** Gestos de las manos al quedarse quieto (UWeaponAnimSet::Fidgets), en primera persona. */
	void UpdateFidget(float DeltaTime);
	struct FMW19Fidget
	{
		const struct FMW19BakedClip* Clip = nullptr;
		TWeakObjectPtr<UAnimSequence> Last;
		TWeakObjectPtr<const UWeaponReceiverDataAsset> Gun;
		float Time = 0.f, Weight = 0.f, Wait = 6.f;
		bool bAim = false;
		uint8 FireCount = 0;
	} Fidget;

	// Audio de movimiento (pasos por superficie, salto, aterrizaje, slide, postura, mantle) y balística (impactos, whizby).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMW19AudioComponent> AudioComponent;

	// ---------------- Mantle (UMW19MantleComponent) ----------------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Mantle", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMW19MantleComponent> MantleComponent;
	UPROPERTY(ReplicatedUsing = OnRep_MantleRep)
	FMW19MantleRep MantleRep;
	uint8 LastMantleRepSeq = 0;
	bool bMantleRepSeen = false;
	UFUNCTION()
	void OnRep_MantleRep();
	UFUNCTION(Server, Reliable)
	void Server_StartMantle(FMantleDetectionResult Detection);
	bool TryStartMantleFromInput();
	UFUNCTION(Server, Reliable)
	void Server_EndMantle();
	UFUNCTION()
	void HandleMantleEnded(EMW19MantleTier Tier);
	// Audio de trepado por tier (también en los remotos: StartMantleVisual dispara el mismo delegado).
	UFUNCTION()
	void HandleMantleStartedAudio(EMW19MantleTier Tier, bool bIsVault);
	// Después de un mantle: movimientos atrasados del cliente (o una corrección) podían dejar el modo de vuelo puesto.
	float MantleFlyGuard = 0.f;
	// Servidor de un cliente remoto: durante el mantle (y un poco después) acepta la posición del cliente.
	float MantleNetGrace = 0.f;
	bool bMantleNetFlags = false;
	void TickMantleNet(float DeltaTime);
	// Servidor: mientras el cliente trepa se acepta su posición (sin correcciones).
	void ApplyMantleNetFlags(bool bFollowClient);
	// Viewmodel: gesto del brazo izquierdo + movimiento del arma del clip _rhand (como el slide).
	bool UpdateMantleAnimation(class UMW19WeaponAnimInstance* AnimInst);
	bool bMantleAnimWasOn = false;
public:
	UMW19MantleComponent* GetMantleComponent() const { return MantleComponent; }
	bool IsMantling() const;
private:


public:
	const FMW19TPAnimState& GetTPAnimState() const { return TPAnimState; }
	UWeaponReceiverDataAsset* GetActiveWeaponData() const;
	// Arma de tercera persona (world model pegado al j_gun del cuerpo), null si no hay.
	AMW19WeaponActor* GetThirdPersonWeapon() const { return ThirdPersonWeapon; }
	// Multiplicador de daño del arma actual para una zona (1 si no hay arma).
	float GetHitZoneMultiplier(EWeaponHitZone Zone) const;
	// Esta máquina lleva la cuenta real de la munición de este personaje (el jugador local o un bot en el servidor).
	bool OwnsAmmoState() const;
protected:
	void Auth_SwitchWeapon(int32 NewSlot, int32 CurrentAmmoInMagazine, int32 CurrentReserveAmmo);

	// Rearma el viewmodel (y el arma en tercera persona) con el slot activo si cambió.
	void ApplyActiveWeapon(bool bPlayRaise);
	void SpawnViewmodelWeapon(UWeaponReceiverDataAsset* ReceiverData, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, bool bPlayRaise);
	void UpdateThirdPersonWeapon();
	void EnsureWeaponSlots();
	/** Servidor: arma cuerpo a cuerpo del equipo (null = la de fábrica, si no hay) y los puños. */
	void GiveMeleeSlots(UWeaponReceiverDataAsset* MeleeWeapon);

	int32 DisplayedWeaponSlot = -1;
	int32 DisplayedWeaponSerial = -1;
	int32 NextWeaponSerial = 1;
	int32 LastGunSlot = 0; // última arma de fuego en la mano: a la que se vuelve desde el cuchillo o los puños
	// Hueco de arma de fuego que se usa al recoger, soltar o morir (el activo, o el último si en la mano hay cuchillo o puños).
	int32 GetGunSlot() const { return ActiveWeaponSlot < NumGunSlots ? ActiveWeaponSlot : FMath::Clamp(LastGunSlot, 0, NumGunSlots - 1); }

	bool bSwitchingWeapon = false;
	float SwitchDropTimeLeft = 0.f;
	int32 PendingSwitchSlot = -1;
	void TickWeaponSwitch(float DeltaTime);

	// Interactuar (F): busca el arma enfocada y cuenta el tiempo mantenido.
	TWeakObjectPtr<AMW19WeaponPickup> FocusedPickup;
	bool bInteractHeld = false;
	bool bInteractConsumed = false;
	float InteractHeldTime = 0.f;
	void UpdatePickupFocus(float DeltaTime);
	void Input_InteractStarted();
	void Input_InteractReleased();
	void Input_SwitchWeapon();
	void Input_WeaponSlot1();
	void Input_WeaponSlot2();
	void Input_WeaponSlot3();
	void Input_WeaponSlot4();
	void Input_Melee();
	void Input_LethalPressed();
	void Input_LethalReleased();
	void Input_TacticalPressed();
	void Input_TacticalReleased();

	// Arma en las manos del cuerpo (la ven los demás jugadores). Solo si el cuerpo tiene malla con j_gun.
	UPROPERTY(Transient)
	TObjectPtr<AMW19WeaponActor> ThirdPersonWeapon;
	float RagdollTime = 0.f;
	float RagdollLogTimer = 0.f;

	// Armas soltadas por este servidor, de la más vieja a la más nueva (para el tope MaxDroppedWeapons).
	static TArray<TWeakObjectPtr<AMW19WeaponPickup>> DroppedWeaponsQueue;
public:

	// ---------------- DISPARO ----------------
	// El trace REAL de impacto sale de la cámara (para que siempre pegue exactamente donde
	// apunta la mira, sin importar el sway/recoil visual del arma) — pero este evento te
	// pasa tanto el punto de la cámara/mira como la posición del hueso tag_weapon_focus (el
	// "cañón" visual), para que desde Blueprint armes la trazadora yendo de uno al otro, el
	// fogonazo en MuzzleWorldLocation, y el impacto en HitResult. Se dispara UNA VEZ por tiro,
	// justo después de calcular el trace en C++.
	UFUNCTION(BlueprintImplementableEvent, Category = "MW19|Weapon|Fire")
	void OnWeaponFired(const FVector& MuzzleWorldLocation, const FVector& HitLocation, const FHitResult& HitResult);

	// Canal de colisión del trace de disparo: Bullet (ECC_GameTraceChannel1, DefaultEngine.ini). La cápsula lo ignora y la
	// malla del cuerpo lo bloquea con su Physics Asset, así cada impacto trae el hueso real (zona de daño).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon|Fire")
	TEnumAsByte<ECollisionChannel> FireTraceChannel = ECC_GameTraceChannel1;

	// Largo MÁXIMO del trace de disparo (cm). Antes el trace medía exactamente EffectiveRange
	// (20 m), así que más allá de eso las balas no pegaban en nada. 30000 = 300 m.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon|Fire", meta = (ClampMin = "100"))
	float MaxFireRange = 30000.f;

	// Caída de daño: hasta EffectiveRange (stat del arma) el daño es 100%. Desde ahí baja
	// linealmente hasta MinDamageMultiplier, que se alcanza a EffectiveRange * este valor.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon|Fire", meta = (ClampMin = "1.0"))
	float DamageFalloffEndRangeMultiplier = 2.5f;

	// Daño mínimo (fracción del daño base) a partir del final de la caída.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon|Fire", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinDamageMultiplier = 0.6f;

	// Devuelve el multiplicador de daño (0..1) para un impacto a Distance cm, según el arma actual.
	UFUNCTION(BlueprintPure, Category = "MW19|Weapon|Fire")
	float GetDamageFalloffMultiplier(float Distance) const;

	// Zona del cuerpo por nombre de hueso EXACTO (tiene prioridad). Si un hueso no está acá, se
	// adivina por subcadenas típicas (head, neck, spine, pelvis, upperarm, forearm/hand,
	// thigh, calf/foot). Hace falta que el trace pegue en el Physics Asset del mesh para que
	// haya BoneName; si pega en la cápsula, la zona es None (x1.0 = daño base del tramo).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon|Fire")
	TMap<FName, EWeaponHitZone> BoneToHitZone;

	UFUNCTION(BlueprintPure, Category = "MW19|Weapon|Fire")
	EWeaponHitZone ResolveHitZone(FName BoneName) const;

	// Daño final de un impacto: tramo de distancia (o falloff antiguo) × multiplicador de zona.
	UFUNCTION(BlueprintPure, Category = "MW19|Weapon|Fire")
	float ComputeShotDamage(float DistanceCm, FName BoneName) const;
	// Distancia (cm) con la que se calculó el daño del último impacto propio (la muestra el dummy; -1 = ninguno).
	float GetLastDamageDistanceCm() const { return LastDamageDistanceCm; }

	// ---------------- RECARGA / INSPECCIÓN ----------------
	// Pide una recarga (tecla R). No hace nada si el cargador está lleno, no hay reserva o ya
	// se está recargando. Sale de ADS al empezar.
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon|Ammo")
	void RequestReload();

	// Si se aprieta el gatillo con el cargador vacío, recarga automáticamente (como en MW19).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Weapon|Ammo")
	bool bAutoReloadOnEmptyTrigger = true;

	// Se dispara al apretar el gatillo sin balas y sin reserva — para un sonido de "clic".
	UFUNCTION(BlueprintImplementableEvent, Category = "MW19|Weapon|Ammo")
	void OnDryFire();

	// Llamar después de cambiar una pieza en el gunsmith (WeaponActor->EquipPart(...)) para
	// refrescar recoil/spread/velocidad de movimiento con las stats nuevas.
	UFUNCTION(BlueprintCallable, Category = "MW19|Weapon")
	void RefreshWeaponStats();

	// ---------------- WEAPON SWAY (giro de cámara) ----------------
	// El "balanceo" del arma al girar la cámara — el arma se atrasa un poco (inercia) y
	// después vuelve sola a su lugar. Grados de rotación del arma por cada SwayLookUnit grados
	// de giro en un cuadro de 1/60 s (X=yaw/horizontal, Y=pitch/vertical).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	float SwayYawStrength = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	float SwayPitchStrength = 1.5f;

	// Tope máximo (en grados) del balanceo, sin importar qué tan fuerte/rápido sea el
	// movimiento de mouse — sin esto, un flick brusco puede desfasar tanto el arma que se
	// pierde la noción de dónde está el centro de la mira. Aplica por separado a cada eje
	// (yaw y pitch).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	float MaxSwayAngle = 4.f;

	// Inclinación (Roll) del arma al girar la cámara horizontalmente — el arma se "recuesta"
	// hacia el lado que mirás, como en la referencia que mandaste. Grados de Roll por unidad
	// de input horizontal de mouse. Si sale para el lado contrario al que querés, poné este
	// valor en negativo (más fácil que tocar el signo en el código).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	float SwayRollStrength = 3.f;

	// Tope máximo del Roll, mismo criterio que MaxSwayAngle pero para este eje (suele
	// necesitar un valor distinto al de yaw/pitch).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	float MaxSwayRollAngle = 6.f;

	// El Roll solo se aplica caminando (Jog) o parado (Idle, a menor intensidad) — nunca en
	// ADS, Sprint o Super Sprint. Este es el multiplicador para Idle específicamente (Jog
	// siempre usa 1.0, intensidad completa).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	float IdleRollMultiplier = 0.3f;

	// Qué tan rápido el arma "persigue" el balanceo target y vuelve a cero cuando dejás de
	// mover el mouse — más alto = más rígido/rápido, más bajo = más flojo/lento.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	float SwayInterpSpeed = 8.f;

	// En hip-fire, el sway rota desde el origen de los brazos (pivote "normal" — el cañón,
	// lejos de ahí, se mueve mucho más que el receiver, que queda cerca). En ADS, este offset
	// desplaza el punto de pivote HACIA ADELANTE (hacia la boca del cañón) en el espacio local
	// de los brazos — invirtiendo el efecto: el receiver (ahora lejos del pivote) se mueve
	// más, y el cañón (ahora cerca del pivote) se mueve menos. Ajustá el eje según cuál sea
	// "adelante" en tu rig (normalmente X, pero puede variar).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Sway")
	FVector ADSSwayPivotOffset = FVector(40.f, 0.f, 0.f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PawnClientRestart() override;
	virtual void Tick(float DeltaTime) override;

	// Lo que puede hacer una persona, un bot, una grabación o una prueba. X = derecha, Y = adelante.
	void Input_Move(const FVector2D& Value);
	void Input_MoveReleased();
	/** Grados de giro de la vista: X = derecha, Y = arriba. */
	void Input_Look(const FVector2D& Degrees);
	void Input_SprintPressed();
	void Input_SprintReleased();
	void Input_SlideOrCrouch();
	void Input_JumpOrMantle();
	void Input_Prone();
	void Input_AimStart();
	void Input_AimStop();
	void Input_Fire();
	void Input_FireStarted();
	void Input_Reload();
	void Input_Inspect();
	void Input_FireReleased();
	void Input_ToggleFireMode();
	// Arma recogida contra una pared (clips retracted_in/idle/out): no dispara ni apunta.
	bool bWeaponRetracted = false;
	bool IsWeaponRetracted() const { return bWeaponRetracted; }

	// Hace el line trace REAL de impacto (desde la cámara, no desde el arma) y aplica daño si
	// corresponde — llamado desde Input_Fire(). Ver comentario de OnWeaponFired más arriba.
	void PerformFireTrace();

	// ---- Balística: la bala es un proyectil simulado por tramos (velocidad del arma, gravedad, arrastre) ----
	TArray<FMW19Bullet> ActiveBullets;
	void StepBullets(float DeltaTime);
	bool StepBullet(FMW19Bullet& B, float Dt);          // true = terminó (pegó o se agotó)
	void IntegrateBullet(FMW19Bullet& B, float Dt, FVector& OutNewPos) const;
	bool TraceBulletSegment(const FVector& A, const FVector& B, FHitResult& OutHit) const;
	bool PredictBulletImpact(const FMW19Bullet& Start, FHitResult& OutHit, FVector& OutLocation) const;
	void ResolveBulletHit(const FHitResult& Hit, const FVector& Dir, float DistanceCm, float DamageScale = 1.f, int32 PenLayers = 0);
	// Wallbang: si la bala puede atravesar lo que golpeó, busca la salida (traza inversa contra ese componente), descuenta poder y
	// daño, hace efectos y sonido de entrada y salida, y deja la bala del otro lado con un leve desvío. false = se queda ahí.
	bool TryPenetrate(FMW19Bullet& B, const FHitResult& Hit);
	// Impacto de una bala (para efectos: polvo, chispas, agujero según el material).
	void OnBulletImpact(const FHitResult& Hit);
	// Punto del mundo que se ve donde está un hueso del viewmodel (que usa otro FOV).
	FVector ViewmodelToVisualWorld(const FVector& WorldPos) const;
	// Fogonazo, humo de boca y casquillo de cada disparo.
	void SpawnWeaponFireFX(const FVector& FireDirection);
	bool IsTracerRound() const;

private:
	// Estado de movimiento del frame anterior (para detectar fin de slide → slide-to-fire).
	uint8 PreviousMovementStateRaw = 0;

	// Kick de recoil del último tiro que todavía falta aplicar a la mira (se reparte en varios frames
	// con un resorte amortiguado, ver KickSmoothingMs en el Data Asset del arma).
	FVector2D PendingAimKick = FVector2D::ZeroVector;
	FVector2D AimKickVelocity = FVector2D::ZeroVector; // derivada de lo que falta aplicar (resorte del kick)
	FVector2D PendingAimAttack = FVector2D::ZeroVector; // filtro de 2do orden (ataque en S de 35-45 ms)
	FVector2D AimAttackVelocity = FVector2D::ZeroVector;
	float KickOmegaScale = 1.f; // variación por tiro del ritmo de subida
	// Ataque del golpe de cada tiro (cg_kickAttackMs): los impulsos de velocidad del tiro (mira y viewmodel) no entran enteros en
	// el cuadro del disparo sino repartidos con curva S en ~2-3 cuadros. Mismo total: no cambia stats ni tiempos de vuelta.
	struct FKickAttack
	{
		FVector2D Aim = FVector2D::ZeroVector, Gun = FVector2D::ZeroVector;
		FVector Pos = FVector::ZeroVector, Wrist = FVector::ZeroVector;
		float Roll = 0.f, Len = 0.018f, T = 0.f, Done = 0.f;
	};
	TArray<FKickAttack> KickAttacks;
	int32 KickOrganicShot = 0;      // índice para la variación orgánica (ruido suave entre tiros)
	float KickOrganicSeed = 0.f;
	void ReleaseKickAttacks(float DeltaTime);
	// Kick de cada tiro repartido en el tiempo hasta el tiro siguiente (estilo procedural): en fuego sostenido los
	// tramos se solapan y la mira sube de forma continua en vez de a escalones. Total y patrón por bala = los de IW.
	struct FShotKick { FVector2D Total; FVector2D Applied; float Elapsed; float Duration; float Punch; };
	TArray<FShotKick> ShotKicks;
	FVector2D StepShotKicks(float DeltaTime);
	// Kick visual del arma por tiro (resorte subamortiguado, al azar): en MW el alza salta ±3 px a 640 en ADS en cada tiro.
	FVector2D GunKickAngle = FVector2D::ZeroVector; // grados (yaw, pitch)
	FVector2D GunKickVel = FVector2D::ZeroVector;
	FVector HipWristAngle = FVector::ZeroVector; // cadera: golpe del arma en la muñeca derecha (yaw, pitch, roll; grados)
	FVector HipWristVel = FVector::ZeroVector;
	FVector HipWristHold = FVector::ZeroVector; // parte del golpe que queda sostenida y vuelve lento (HipWristHoldShare)
	FVector HipWristHoldVel = FVector::ZeroVector;
	// 0 durante la espera después del último tiro, 1 con la vuelta de cadera a pleno.
	float GetHipRecoveryAlpha() const;
	float ADSSightSagTarget = 0.f; // grados que la mira baja en ADS por la ráfaga (objetivo)
	float ADSSightSag = 0.f;       // aplicado (suavizado)
	FVector2D IdleSwayGunLP = FVector2D::ZeroVector;      // sway idle de la vista filtrado (donde está el arma)
	// Animaciones de postura de IW (UpdateStanceAnims): tirarse y arrastrarse cuerpo a tierra.
	bool bStanceWasProne = false;
	float StanceDropTime = 99.f;   // segundos desde que se tiró
	float CrawlInTime = 0.f;       // reloj de crawl_in (sube al arrastrarse, baja al frenar)
	float CrawlLoopW = 0.f;        // peso del loop de arrastre
	float CrawlPhase = 0.f;        // reloj del loop (avanza con la velocidad)
	FVector CrawlDirW = FVector(1.f, 0.f, 0.f); // pesos suavizados de los loops adelante / izquierda / derecha
	FTransform VmStanceOffset = FTransform::Identity; // tag_ads (+ pose agachado): el viewmodel respecto del ojo
	float CrouchPoseProneW = 0.f; // apaga la pose de agachado cuerpo a tierra
	float AdsCantTime = 0.f;      // segundos en ADS completo (canteo del arma)
	float JumpAnimTime = 100.f;   // segundos desde el despegue (iw8_vm_default_jump)
	float LandAnimTime = 100.f;   // segundos desde el aterrizaje (iw8_vm_default_land)
	float LandAnimScale = 1.f;    // escala del aterrizaje según la velocidad de caída
	bool bStanceWasFalling = false;
	float LastStanceFallZ = 0.f;  // velocidad vertical (cm/s) del último cuadro en el aire
	FVector2D IdleSwayGunCounter = FVector2D::ZeroVector; // giro del arma respecto de la cámara por ese atraso (grados)
	int32 TracerShotCounter = 0;
	float LastSagShotTime = -10.f;
	void AddGunKickImpulse();
	// Asentamiento del arma al entrar en ADS justo después de sprint/slide (cg_adsSettleFromMove): solo viewmodel.
	void UpdateAdsSettle(float DeltaTime);
	FVector AdsSettle = FVector::ZeroVector; // (pitch°, roll°, cm de altura) aplicado este cuadro
	float AdsSettleT = -1.f;                 // segundos desde que arrancó (< 0 = inactivo)
	float AdsSettleMoveTime = -10.f;         // último instante en sprint o slide
	float AdsSettleRollSign = 1.f;
	bool bAdsSettleArmed = false, bAdsSettlePrevAim = false;
	bool bFeelInitialized = false;
	TWeakObjectPtr<const UWeaponReceiverDataAsset> FeelOf;
	void UpdateWeaponFeel(float DeltaTime);
	void ClampADSFrontPost();
public:
	// Sensación de disparo vigente (mezclada hacia la del arma equipada). Pública para cg_feelDump.
	FWeaponFeelStats CurrentFeel;
	// Preset de prueba (cg_feelPreset); vacío = el del Data Asset.
	TOptional<FWeaponFeelStats> FeelPresetOverride;
private:
	// Resortes del viewmodel (cadena de retroceso): posición en cm de espacio de cámara y roll; GunKickAngle es (yaw, pitch).
	FVector2D SwayVel = FVector2D::ZeroVector; // resorte del atraso al girar
	float SwayRollVel = 0.f;
	FVector VmKickPos = FVector::ZeroVector;
	FVector VmKickPosVel = FVector::ZeroVector;
	FVector PendingVmPosImpulse = FVector::ZeroVector; // filtro de 2do orden para impulso suave de posición
	FVector2D PendingVmRotImpulse = FVector2D::ZeroVector; // filtro de 2do orden para rotación (yaw, pitch)
	float PendingVmRollImpulse = 0.f;
	float VmKickRisePending = 0.f; // cm de golpe ADS que faltan por aplicar (cg_adsKickRiseMs)
	float VmKickRoll = 0.f;
	float VmKickRollVel = 0.f;
	TArray<float> VmKickBurstTable;
	int32 VmKickBurstShot = 0;
	// Respiración / micro-sway orgánico del viewmodel (ruido de Perlin).
	FVector VmBreathPos = FVector::ZeroVector;
	FRotator VmBreathRot = FRotator::ZeroRotator;
	float VmBreathTime = 0.f;
	void UpdateViewmodelBreath(float DeltaTime);

	// Juego de la mano derecha / culata (FWeaponFeelStats Play*). X = cm hacia atrás, Y = pitch, Z = roll.
	FVector GunPlay = FVector::ZeroVector;
	FVector GunPlayVel = FVector::ZeroVector;
	FRandomStream GunPlayRand{7919}; // propio: no toca la secuencia al azar de la trepada
	float GunPlayPrevADS = 0.f;
	float GunPlayPrevYaw = 0.f;
	float GunPlayTime = 0.f;
	void AddGunPlayImpulse();
	void UpdateGunPlay(float DeltaTime);
	void ApplyGunPlay(FTransform& InOutArmsRel) const;
	// Movimiento en cadera (MW19WeaponMotion::GetHipMotionTuning): baile de yaw por tiro con pivote en la culata
	// (grados) e inercia lateral de strafe (X = cm a la derecha, Y = yaw de muñeca en grados).
	float GunHipYaw = 0.f;
	float GunHipYawVel = 0.f;
	float GunHipDanceSign = 1.f;
	FRandomStream GunHipDanceRand{3571}; // propio: no corre las secuencias del juego ni de la trepada
	FVector2D StrafeLag = FVector2D::ZeroVector;
	FVector2D StrafeLagVel = FVector2D::ZeroVector;
	float StrafeLatVel = 0.f; // velocidad lateral filtrada (cm/s)
	// Rapidez "de compuerta" (cm/s): la que decide qué partes del sway se apagan al caminar. Con tecla de movimiento apretada no
	// baja de 150 (al invertir A-D la rapidez real cae a 0 tres cuadros) y pasa por un resorte crítico (~0,1 s).
	float MoveGateSpeed = 0.f;
	float MoveGateSpeedVel = 0.f;
	void UpdateMoveGateSpeed(float DeltaTime);
	float StrafeFwdVel = 0.f; // velocidad hacia adelante filtrada (cm/s)
	// Inercia adelante / atrás: X = cm hacia adelante, Y = cm hacia arriba, Z = cabeceo (grados, + = boca arriba).
	FVector MoveLag = FVector::ZeroVector;
	FVector MoveLagVel = FVector::ZeroVector;
	// Roll de strafe en cadera en su propio resorte (cg_strafeRollSpring).
	float StrafeRoll = 0.f;
	float StrafeRollVel = 0.f;
	// Contra-sway de giro desde la culata (cadera): X = yaw, Y = cabeceo (grados, + = boca arriba).
	FVector2D TurnStockSway = FVector2D::ZeroVector;
	FVector2D TurnStockSwayVel = FVector2D::ZeroVector;
	// Grados de giro pedidos desde el último Tick (X = derecha, Y = arriba), sin el recoil: los suma Input_Look y los consume UpdateWeaponSway.
	FVector2D LookDegThisFrame = FVector2D::ZeroVector;
	float LastDamageDistanceCm = -1.f;
	// Juego de la parte delantera (yaw, pitch en grados).
	FVector2D GunFront = FVector2D::ZeroVector;
	FVector2D GunFrontVel = FVector2D::ZeroVector;
	FRandomStream GunFrontRand{104729};
	void ApplyGunFront(FTransform& InOutArmsRel) const;
	// Movimiento por tiro como MW19 (MW19ShotMotion.cpp).
	bool IsShotMotionActive() const;
	void ShotMotionFire();
	void ApplyShotMotion(FTransform& InOutArmsRel, float DeltaTime);
	EMW19ShotMotionSet ShotMotionSet = EMW19ShotMotionSet::None;
	FTransform ShotMotionCam = FTransform::Identity; // lo aplicado este cuadro (espacio de camara)
	FTransform ShotCarry = FTransform::Identity;
	float ShotTime = 100.f, ShotBurstTime = 0.f, ShotClipW = 0.f, ShotSustainW = 0.f, ShotBurstHeat = 0.f;
	float ShotPunch = 0.f, ShotPunchVel = 0.f, ShotPunchPending = 0.f, ShotRoll = 0.f, ShotRollVel = 0.f;
	int32 ShotBurstShots = 0;
	FRandomStream ShotRand{15485863};
	// Golpe al hombro: cm hacia atrás por el eje ojo -> boca (cadera) / ojo -> poste (ADS), con resorte propio rápido.
	float ShoulderKick = 0.f;
	float ShoulderKickVel = 0.f;
	void UpdateStanceAnims(float DeltaTime);
public:
	// Impulso externo al viewmodel (flinch, golpes): velocidad en cm/s (cámara) y grados/s (pitch, yaw, roll).
	void AddViewmodelImpulse(const FVector& PosVelCm, const FVector& RotVelDeg);
private:
	void ApplyGunKick(float DeltaTime);
	bool IsReloadADSEnabled() const; // cg_reloadADS: recargar apuntando
	// Registro por cuadro del disparo (cg_fireLog): tiempo desde el último tiro, nº de tiro y giro de mira aplicado.
	float FireLogTime = 99.f;
	int32 FireLogShots = 0;
	FVector2D FireLogAimDelta = FVector2D::ZeroVector;
	FVector2D FireLogKick = FVector2D::ZeroVector;
	void LogFireFrame(float DeltaTime);

	FVector2D CurrentSwayOffset = FVector2D::ZeroVector;
	float CurrentSwayRoll = 0.f;

	void UpdateWeaponSway(float DeltaTime);

public:
	// ---------------- Teclado, ratón y mando (MW19CharacterInput.cpp) ----------------
	/** Lo llama AMW19PlayerController una vez por cuadro, justo antes de girar la vista: mira qué está apretado y llama a las Input_*. */
	void TickInput(float DeltaTime);
	/** Vibración del mando, de 0 a 1: motor grande (grave) y chico (agudo). Solo si se está usando el mando. */
	void Rumble(float Big, float Small, float Seconds) const;

private:
	/** Agacharse en el mando es un solo botón: tocarlo o mantenerlo. Qué está esperando mientras sigue apretado. */
	enum class EMW19StanceButton : uint8 { None, Sprinting, Crouched, Standing };
	struct FMW19HeldInput
	{
		uint32 Keys = 0, Pad = 0;				// acciones apretadas (un bit por EMW19Key) y cuáles de ellas con el mando
		bool bMoving = false;
		bool bAimLatched = false;				// apuntando con la opción "alternar": nadie va a soltar la tecla
		bool bStandUp = false;					// se soltó agacharse (opción "mantener"): se para apenas pueda
		EMW19StanceButton Stance = EMW19StanceButton::None;
		float StanceTime = 0.f, UseTime = -1.f, SprintWait = 0.f;
		FVector2D Mouse = FVector2D::ZeroVector;		// grados que el filtro todavía no entregó
		FVector2D PadRate = FVector2D::ZeroVector;		// °/s
		TWeakObjectPtr<const AActor> AssistTarget;
		FRotator AssistDir = FRotator::ZeroRotator;
	};
	FMW19HeldInput Held;
	void ReleaseInput();
	void PressKey(EMW19Key Key, bool bDown);
	void TickMoveInput(const APlayerController& PC, const FVector2D& Stick, float DeltaTime);
	void TickHeldKeys(float DeltaTime);
	FVector2D MouseLook(const APlayerController& PC, float DeltaTime);
	FVector2D PadLook(const FVector2D& Stick, const FVector2D& MoveStick, float DeltaTime);
	/** Devuelve cuánto se frena el giro (1 = nada) y en OutTurn los grados que acompañan al enemigo. */
	float AssistAim(bool bSticks, FVector2D& OutTurn);

public:
	// ---------------- Grabación y repetición de input (MW19InputRecorder.cpp) ----------------
	// Tecla "´" (o cg_record start/stop): graba cuadro por cuadro lo que llega a las funciones Input_* y lo guarda en
	// Saved/Recordings/<nombre>.rec. cg_replay <nombre> (o el paso de prueba replay=<nombre>) lo repite por las mismas
	// funciones, desde la misma posición, mirada, arma, munición y semilla al azar. Exacto con paso de tiempo fijo
	// (-UseFixedTimeStep -FPS=60, ver Scripts/tests/grabar_sesion.bat).
	enum class EMW19RecInput : uint8
	{
		Move, Look, SprintPressed, SlideOrCrouch, Prone, JumpOrMantle, AimStart, AimStop, FireStarted, Fire, FireReleased,
		Reload, Inspect, ToggleFireMode, InteractStarted, InteractReleased, SwitchWeapon, Slot1, Slot2,
		Melee, Slot3, Slot4, LethalPressed, LethalReleased, TacticalPressed, TacticalReleased, SprintReleased, Num // los nuevos van al final: el archivo guarda el nombre, pero las pruebas comparan el orden
	};
	void StartInputRecording(const FString& Name);
	void StopInputRecording();
	bool IsInputRecording() const { return bInputRecording; }
	bool StartInputReplay(const FString& Name);
	bool IsInputReplayBusy() const { return bInputReplayActive || bInputReplayPending; }
	// Durante una repetición se ignora el input real (teclado y mouse) para que no se mezcle.
	bool ShouldIgnoreRealInput() const { return (bInputReplayActive || bInputReplayPending) && !bInputReplayDispatching; }
	void RecordInputEvent(EMW19RecInput Type, const FVector2D& Value = FVector2D::ZeroVector);

	// Contadores de capas de sonido (para las pruebas: cuántas veces sonó cada una).
	int32 TestSndShots = 0, TestSndFirst = 0, TestSndLastFire = 0, TestSndLastClick = 0, TestSndDry = 0, TestSndAtmo = 0;

private:
	struct FMW19RecEvent { int32 Frame = 0; EMW19RecInput Type = EMW19RecInput::Move; FVector2D Value = FVector2D::ZeroVector; };
	struct FMW19RecStart
	{
		FVector Location = FVector::ZeroVector; FRotator ControlRotation = FRotator::ZeroRotator; FVector Velocity = FVector::ZeroVector;
		int32 Slot = 0; int32 Ammo = -1; int32 Reserve = -1; int32 Seed = 1; bool bAimHeld = false;
	};
	TArray<FMW19RecEvent> RecEvents;
	FMW19RecStart RecStart;
	FString RecName;
	int32 RecFrame = 0;
	bool bInputRecording = false;
	TArray<FMW19RecEvent> ReplayEvents;
	FMW19RecStart ReplayStart;
	FString ReplayName;
	int32 ReplayFrame = 0, ReplayIndex = 0, ReplayLastFrame = 0;
	bool bInputReplayActive = false, bInputReplayPending = false, bInputReplayDispatching = false, bReplaySwitchRequested = false;
	FDelegateHandle RecPreTickHandle;
	TSharedPtr<class IInputProcessor> RecKeyProcessor;
	void SetupInputRecorder();
	void ShutdownInputRecorder();
	void TickInputRecorder();
	void DispatchRecordedEvent(const FMW19RecEvent& E);
	FMW19RecStart CaptureRecStart() const;
	void ApplyRecStart(const FMW19RecStart& S);

	// Métricas de la prueba automática por paso (name=<etiqueta>): se imprimen como [METRIC] al terminar el paso.
	struct FMW19StepMetrics
	{
		int32 Frames = 0, HandFrames = 0; double HandSum = 0.0; float HandMax = 0.f, HandPop = 0.f, GunPop = 0.f, RelPop = 0.f;
		bool bHasPrev = false; FVector PrevWrist = FVector::ZeroVector, PrevGun = FVector::ZeroVector;
		float SightRest = -1.f, SightMin = 1e9f, SightFirst = 1e9f, SightLateMax = -1.f, CurDepth = -1.f, PrevDepth = -1.f; float FirstShotTime = -1.f;
		FRotator StartRot = FRotator::ZeroRotator; float PitchPeak = 0.f, YawPeak = 0.f; int32 StartAmmo = -1, Shots = 0, LastAmmo = -1;
		FVector StartPos = FVector::ZeroVector; float MaxSpeed = 0.f, Dist = 0.f, MaxRise = 0.f, SlideTime = 0.f, AirTime = 0.f; FVector PrevPos = FVector::ZeroVector;
		int32 Snd[6] = { 0, 0, 0, 0, 0, 0 };
		TArray<float> SightPxX, SightPxY; // alza en pantalla (px a 1080p, desde el centro), en ADS y pasado el primer 0,6 s del paso
		TArray<float> SpreadPx; // apertura de la cruz de cadera (px a 1080p, como el HUD), pasado el primer 0,6 s del paso
		float SightProbeAlpha = -1.f; // Kastov: fracción fija del hueso trasero al guión donde está el alza (se toma una vez por paso)
	};
	FMW19StepMetrics StepMetrics;
	void ResetStepMetrics();
	void UpdateStepMetrics(float DeltaTime);
	void PrintStepMetrics(const FString& Name);

public:
	// ---------------- Prueba automática (MW19AutoTest.cpp) ----------------
	// Comando de consola cg_autoTest <acciones> [segundos] [°/s]: simula input real (mover, sprint,
	// girar, apuntar, disparar, captura...) en pasos que se ejecutan en orden. Ver el .cpp.
	void QueueAutoTest(const TArray<FString>& Args);

private:
	struct FMW19AutoTestStep
	{
		TArray<FString> Actions;
		float Duration = 2.f;
		float Rate = 90.f;
	};
	TArray<FMW19AutoTestStep> AutoTestQueue;
	/** Al cambiar de mapa, lo que falta de la prueba sigue en el personaje del mapa nuevo. */
	void CarryAutoTest();
	static TArray<FMW19AutoTestStep> CarriedAutoTest;
	float AutoTestStepElapsed = 0.f;
	bool bAutoTestStepStarted = false;
	FVector AutoTestPrevPose = FVector::ZeroVector;
	bool bAutoTestHasPrevPose = false;
	float AutoTestPoseDeltaMax = 0.f;
	float AutoTestPoseDeltaMaxTime = 0.f;
	float AutoTestPoseDeltaSum = 0.f;
	int32 AutoTestPoseFrames = 0;
	void TickAutoTest(float DeltaTime);
	void EndAutoTestStep(const FMW19AutoTestStep& Step);
	void AutoTestKeys(const FMW19AutoTestStep& Step, bool bPressed);

	// Bob procedural del viewmodel estilo MW (MW19WeaponMotion.cpp): amplitud = velocidad × multiplicador
	// de la postura (bg_weaponBobAmplitude*), ritmo con mínimo por postura y lag. Se suma después del sway.
	void UpdateWeaponBob(float DeltaTime);
	FVector2D WeaponBobAmplitude = FVector2D::ZeroVector; // pulgadas (X horizontal, Y vertical), ya con lag
	float WeaponBobRate = 0.f;  // pulgadas/s equivalentes, ya con lag
	float WeaponBobPhase = 0.f; // rad

	// Pasos del jog / sprint del arma, medidos en vivo: la altura de las manos (espacio del componente, sin el bob procedural)
	// baja en cada pisada del clip. Mínimos con histéresis -> período del paso y fase. MW19WeaponMotion.cpp.
	// OutU = 0 en cada pisada, 2π por paso (dos pasos = 4π, para el vaivén lateral). Devuelve false si no hay pasos medidos.
	bool GetStepPhase(float& OutU, bool& bOutSprint, float& OutTrackWeight);
	float StepZFilt = 0.f, StepZPrev1 = 0.f, StepZPrev2 = 0.f, StepMaxSinceMin = -1e9f;
	float StepLastMinTime = -100.f, StepPeriod = 0.5f, StepTrackW = 0.f;
	int32 StepCount = 0;
	bool bStepFiltInit = false;
	float HeadBobAmp = 0.f;     // 0-1 (ya con fundido)
	float HipBreathPhase = 0.f; // rad, respiración del sway idle de cadera
	float SmoothedWeaponZVel = 0.f; // m/s, velocidad vertical suavizada (salto/caída)
	float WeaponZSpringPos = 0.f; // cm, resorte vertical (salto/aterrizaje)
	float WeaponZSpringVel = 0.f; // cm/s
	float LastFallZVelMs = 0.f;
	bool bWasFallingForMotion = false;
	FVector2D WeaponTurnStride = FVector2D::ZeroVector; // stride virtual por giro (X yaw→lateral, Y pitch→vertical), pulgadas/s
	FVector2D LastTurnRateDegPerSec = FVector2D::ZeroVector; // giro de la cámara (yaw, pitch) en °/s, lo llena el Tick
	FVector2D WeaponStrideVelocity = FVector2D::ZeroVector; // pulgadas/s locales (X adelante, Y derecha), con tope y suavizado
	float WeaponStrideSprintW = 0.f; // 1 = esprintando (el stride se apaga: el arma la lleva el clip), suavizado

	// Giro de la cámara del frame anterior (para la velocidad de giro que atenúa el sway idle).
	FRotator PreviousControlRotationForMotion = FRotator::ZeroRotator;
	bool bHasPreviousControlRotationForMotion = false;

	// Transform "de cadera" de los brazos, capturada al empezar a jugar. Cada Tick se parte de
	// acá y se suman el sway y la pared; después, ya con la animación evaluada, la alineación de
	// ADS (cg_adsAlignMode) y el foco fijo del disparo (UpdateArmsADSAlignment).
	FTransform ArmsBaseRelativeTransform = FTransform::Identity;

	// True después del primer EquipWeapon exitoso — para distinguir Raise normal vs RaiseFirst.
	bool bHasEquippedWeaponBefore = false;

	// Offset Z (relativo) del Camera Boom estando tumbado — bien más bajo que de pie, para que
	// el ojo quede a la altura real de estar acostado en el piso. Vos ya ajustaste el offset de
	// PIE a mano (63 en tu caso); esto define a dónde bajar cuando entrás a Prone.
	UPROPERTY(EditAnywhere, Category = "MW19|Camera|Prone")
	float ProneCameraBoomZOffset = 5.f;

	// Qué tan rápido interpola el Camera Boom entre la altura de pie/agachado y la de Prone.
	UPROPERTY(EditAnywhere, Category = "MW19|Camera|Prone")
	float ProneCameraInterpSpeed = 10.f;

	// Cacheado en BeginPlay: el offset Z que YA tenías puesto a mano en el Camera Boom (tu
	// ajuste de altura de ojo estando de pie/agachado) — es a donde vuelve al salir de Prone.
	float StandingCameraBoomZOffset = 0.f;

	// True si equipamos el arma mientras estábamos cayendo (spawn en el aire, o saltando) —
	// el Raise queda pendiente hasta tocar el suelo (ver Landed()). Mientras tanto, el arma ya
	// está "lista" (ForceReadyState), así que apuntar/disparar funciona de entrada.
	bool bPendingRaiseOnLand = false;

	// Se llama automáticamente cuando el personaje toca el suelo después de estar cayendo —
	// acá reproducimos el Raise que quedó pendiente, si hay alguno.
	virtual void Landed(const FHitResult& Hit) override;
	virtual bool CanJumpInternal_Implementation() const override;
	bool bSlideCancelJump = false;
	uint32 LastSlideCancelCount = 0;
	float MantleHitchLogTime = 0.f; // cg_mantleHitchLog: segundos que quedan de log de cuadros después de empezar un mantle // GetSlideCancelCount del movimiento ya visto por la animación del slide
	// Gestos de slide en los brazos (in -> loop -> out) mientras el movimiento está en Sliding.
	bool bSlideAnimActive = false;
	void UpdateSlideAnimation();
	int32 SlidePhase = 0; // 0 nada, 1 entrada, 2 loop, 3 salida
	float SlidePhaseTime = 0.f;
	float SlideOutDur = 0.3f; // segundos que tarda la salida (normal o cancelada)
	bool bWasSlidingAnim = false;
	FTransform SlideWeaponDelta = FTransform::Identity;
	float SlidePoseWeight = 0.f;
	FTransform LastFinalArmsRel = FTransform::Identity;
	bool bHasLastFinalArms = false;
	FTransform InertiaOffset = FTransform::Identity;
	float InertiaTime = 99.f;
	int32 InertiaLastPhase = 0;
	bool bInertiaLastGestureOn = false;
	void ApplyViewmodelInertia(float DeltaTime);
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> SlideGestureClips;
	void ApplySlideWeaponDelta();
	// Delta de tag_weapon del clip _rhand (sin pesos) y mezcla corta al cambiar de fase.
	FTransform SlideClipDelta = FTransform::Identity;
	FTransform SlideBlendFrom = FTransform::Identity;
	float SlideBlendTime = 99.f;
	int32 SlideBlendPhase = 0;
	// Disparo durante el slide: segundos que lleva el slide y salida del gesto a la cadera al disparar.
	float SlideElapsed = 0.f;
	// Centrado del pitch al empezar el slide (cg_slidePitchCenter*): grados a sumar en total, tiempo y parte ya sumada (0-1).
	float SlidePitchCenterTotal = 0.f;
	float SlidePitchCenterT = 0.f;
	float SlidePitchCenterDone = 0.f;
	// Corrimiento del cuerpo en primera persona hacia adelante durante el slide (0-1, cg_slideFPBodyForward).
	float FPBodySlideAlpha = 0.f;
	// Arco extra de la columna del cuerpo FP por el slide (cg_slideFPArch, 0-1). Al cortar el slide sigue la cápsula (cg_slideArchSync).
	float FPBodyArchAlpha = 0.f;
	bool bSlideArchHold = false; // slide recién terminado: arco entero hasta que la cápsula se estire
	TWeakObjectPtr<class ULightComponent> CachedSun;
	class ULightComponent* GetSunLight();
	// Mallas propias que en primera persona son solo sombra (MW19OwnShadow.cpp).
	TSharedPtr<struct FMW19OwnShadow> OwnShadow;
	void UpdateOwnShadow();
	void UpdateViewmodelShadow();
	// Sol espejo del cuerpo FP (cg_fpBodySelfShadow): FPBody va en el canal de luz 1 y solo lo ilumina esta copia del sol, sin
	// sombras; así la sombra del cuerpo TP oculto (torso, brazos, arma) no le cae encima. La sombra del mundo se aproxima con
	// rayos hacia el sol desde la cadera, rodillas y pies (FPBodySunLit).
	UPROPERTY(Transient)
	TObjectPtr<class UDirectionalLightComponent> FPBodySun;
	float FPBodySunLit = 1.f;
	bool bMarksWarmed = false;	// MW19Effects::WarmMarks
	FVector FPBodySunDir = FVector::ZeroVector;
	FLinearColor FPBodySunTint = FLinearColor::White;
	void UpdateFPBodySun(bool bVisible);
	// Topes de pitch de la cámara cuerpo a tierra (0-1 hacia cg_pronePitchMin/Max) y los del PlayerCameraManager de pie.
	float PronePitchAlpha = 0.f;
	// Tope de pitch del slide (cg_slidePitchMin): piso con trinquete (arranca en el pitch al empezar y solo sube, hasta el tope)
	// y peso con que se suelta al terminar.
	float SlidePitchAlpha = 0.f;
	float SlidePitchFloor = -89.9f;
	bool bSlidePitchFloorOn = false;
	float DefaultViewPitchMin = -89.9f, DefaultViewPitchMax = 89.9f;
	bool bViewPitchDefaultsSaved = false;
	void UpdateProneViewPitch(float DeltaTime);
public:
	float GetFPBodySlideAlpha() const { return FPBodySlideAlpha; }
	float GetFPBodyArchAlpha() const { return FPBodyArchAlpha; }
private:
	void TickSlidePitchCenter(float DeltaTime, bool bSliding, bool bWasSliding);
	bool bSlideFired = false;
	float SlideFireBlend = 0.f;
	bool IsSlideFireBlocked() const;

	// Estado actual de apuntado ya aplicado — evita trabajo redundante si se pide el mismo
	// estado dos veces seguidas (p.ej. por algún evento de más del input).
	bool bCommittedAimState = false;

	void CommitAimState(bool bNewIsAiming);

	// Alineación de ADS (cg_adsAlignMode) + foco fijo durante el disparo. Corre en PostArmsAnimTick,
	// con la pose de este frame, y suma su corrección encima de base + sway + pared.
	void UpdateArmsADSAlignment(float DeltaTime);
	void ApplyADSSightLock(FTransform& InOutArmsRel, float ADSAlpha, float DeltaTime);
	// Mirando muy arriba/abajo en cadera el cañón apunta al centro de la pantalla (como en MW).
	void ApplyPitchAim(FTransform& InOutArmsRel, float ADSAlpha);
public:
	// Para pruebas: punta del arma en pantalla (px en 640x360) y ángulo del cañón en pantalla.
	bool GetGunScreenLine(FVector2D& OutFront, float& OutAngleDeg, float& OutCenterMissPx) const;
private:
	FVector2D ADSSightRefDir = FVector2D::ZeroVector; // diferencia de ángulos en pantalla guión - alza en reposo
	bool bADSSightRefValid = false;
	TWeakObjectPtr<const AActor> ADSSightRefWeapon; // arma con la que se tomó la referencia
	FString ADSSightRefKey; // nombre del receiver (clave en Game.ini)
	FVector2D ADSSightRefSaved = FVector2D(1e6f, 1e6f);

	friend struct FMW19PostArmsAnimTickFunction;
	FMW19PostArmsAnimTickFunction PostArmsAnimTick;
	void PostArmsAnimationUpdate(float DeltaTime);
	// Mallas del arma después de PostArmsAnimTick (cg_weaponTickAfterArms).
	void UpdateWeaponTickOrder();
	TWeakObjectPtr<AMW19WeaponActor> TickOrderWeapon;
	bool bTickOrderOn = false;

	// Transform relativa de los brazos que dejó el Tick (base + sway + pared), antes de la alineación.
	FTransform ArmsPreAlignRelativeTransform = FTransform::Identity;
	bool bHasArmsPreAlignTransform = false;

	// Estado del foco fijo durante el disparo.
	FVector ADSFireLockReference = FVector::ZeroVector;
	bool bADSFireLockReferenceValid = false;
	float ADSFireLockWeight = 0.f;
	bool bADSFireLockRefInPose = false; // la referencia se tomó en ADS completo y sin recarga

	// Dónde queda el foco en el ADS quieto de esta arma (sin ADSViewmodelDepthCm). Arranca con [Keeper.ADSFocusRef] de Game.ini.
	FVector ADSFocusRef = FVector::ZeroVector;
	bool bADSFocusRefValid = false;
	TWeakObjectPtr<const AActor> ADSFocusRefWeapon;
	float ReloadADSDepthWeight = 0.f;
	float ReloadADSTiltWeight = 0.f; // entra en 0,3 s y sale en 0,15 s para que ReloadADSSightLock no dé un salto
	// Filtro del roll del arma recargando en ADS (ver ReloadADSRollScale/Smooth en WeaponStats.h).
	float ReloadADSHoldTimer = 0.f; // segundos que el peso de la recarga en ADS sigue en 1 tras el clip (mezcla de salida)
	// Vaivén del clip que queda en pantalla recargando en ADS (ReloadADSLife): posición lenta del foco (tan del ángulo, Y/Z).
	FVector2D ReloadFocusSlow = FVector2D::ZeroVector;
	FVector2D ReloadFocusKeep = FVector2D::ZeroVector;
	float ReloadFocusWeight = 0.f;
	bool bReloadRollActive = false;
	float ReloadRollBase = 0.f;
	float ReloadRollFilt = 0.f;
	float ReloadRollVel = 0.f;
	float ADSMoveGapWeight = 0.f; // 0..1: cuánto se afloja el bloqueo alza/poste por caminar (ADSSightLockMoving)
	FVector2D ADSTurnGap = FVector2D::ZeroVector; // grados (yaw, pitch) que el arma se atrasa alrededor del poste al girar
	FVector2D ADSTurnGapVel = FVector2D::ZeroVector;
	FVector2D TurnGapLookDeg = FVector2D::ZeroVector; // giro de la vista pedido por el mouse desde el último cuadro (sin recoil)
	float InspectProcWeight = 0.f; // 0..1: capas procedurales apagadas durante el inspect

	// Malla del viewmodel que tiene el hueso (primero el arma y sus piezas, después los brazos).
public:
	USkeletalMeshComponent* FindViewmodelBoneComponent(FName BoneName) const;
private:

	// Posición del hueso en espacio de la cámara como si los brazos estuvieran en su transform base
	// (sin sway ni correcciones), con la pose de animación actual.
	FVector GetViewmodelBoneInCameraAtBase(const USkeletalMeshComponent* Comp, FName BoneName) const;

	// Dibuja las dos esferas + línea de calibración — ver comentario en bShowAimAlignmentDebug.
	void DrawAimAlignmentDebug() const;

	// Retrae/baja el viewmodel cuando hay una pared delante — se aplica DESPUÉS del sway.
	void UpdateWallObstruction(float DeltaTime);
	// Saca el arma del retraído contra la pared para entrar a ADS (sin esperar el RetractedOut).
	void ExitRetractForADS();
	float WallObstructionAlpha = 0.f;

	// Suma recoil (grados; X = yaw, Y = pitch, positivo = arriba) directo a la Control Rotation.
	void ApplyAimRecoil(const FVector2D& RecoilDegrees);

	// true después del primer Input_Fire con cargador vacío de este apretón de gatillo — evita
	// spamear OnDryFire / auto-recarga cada frame mientras se mantiene el botón.
	bool bEmptyTriggerHandled = false;
	// Salió la última bala: el Tick recarga solo apenas se pueda, aunque ya se haya soltado el gatillo.
	bool bPendingEmptyReload = false;
	bool CanReactToEmptyMagazine() const;
	void UpdateEmptyMagazine();

	// Sonidos: disparos en el apretón actual (el primero lleva la capa FirstShot) y última variación usada
	// de cada lista (para no repetirla).
	int32 ShotsThisTriggerPull = 0;
	bool bFireHeld = false; // gatillo apretado: Input_Fire no hace nada si ya se soltó
	TMap<const void*, int32> LastSoundVariation;
	// Pitch = multiplicador de tono (micro-variación por disparo). ReverbSend = nivel de envío a SMX_WeaponReverb (0 = sin envío).
	void PlayWeaponSoundLayer(const TArray<TObjectPtr<class USoundBase>>& Variations, float Volume, class USoundConcurrency* Concurrency = nullptr, float FadeAfterSec = 0.f,
		float Pitch = 1.f, float ReverbSend = 0.f);
	// Límite de voces por capa (UE tiene 32 voces por defecto y en full auto se robaban las colas).
	class USoundConcurrency* GetWeaponConcurrency(TObjectPtr<class USoundConcurrency>& Slot, int32 MaxCount, float FadeSec);
	UPROPERTY(Transient) TObjectPtr<class USoundConcurrency> ShotConcurrency;
	UPROPERTY(Transient) TObjectPtr<class USoundConcurrency> LFEConcurrency;
	UPROPERTY(Transient) TObjectPtr<class USoundConcurrency> ReflConcurrency;
	UPROPERTY(Transient) TObjectPtr<class USoundConcurrency> TailConcurrency;
	UPROPERTY(Transient) TObjectPtr<class USoundConcurrency> AtmoConcurrency;
	class USoundBase* PickSoundVariation(const TArray<TObjectPtr<class USoundBase>>& Variations);
	// Reflexión puntual: suena en 3D en el punto de rebote, con el retardo de ida y vuelta del sonido y sin sub (HPF).
	void PlayReflectionAt(class USoundBase* Sound, const FVector& Location, float Volume, float DelaySec, float HighPassHz);
	UPROPERTY(Transient)
	TObjectPtr<class USoundAttenuation> ReflectionAttenuation;
	// Bus del arma del jugador (assets /Game/_main/audio/mix/SMX_WeaponFire y SMX_WeaponReverb). La cadena DSP se arma en
	// tiempo de ejecución sobre el dispositivo de audio (no toca los assets): compresor + limitador en el bus del arma,
	// pasa-altos + reverb en el bus de envío. Lo usan las capas de PlayWeaponSoundLayer.
	UPROPERTY(Transient)
	TObjectPtr<class USoundSubmix> WeaponFireSubmix;
	UPROPERTY(Transient)
	TObjectPtr<class USoundSubmix> WeaponReverbSubmix;
	UPROPERTY(Transient)
	TObjectPtr<class USubmixEffectDynamicsProcessorPreset> WeaponFireCompressor;
	UPROPERTY(Transient)
	TObjectPtr<class USubmixEffectDynamicsProcessorPreset> WeaponFireLimiter;
	UPROPERTY(Transient)
	TObjectPtr<class USubmixEffectFilterPreset> WeaponReverbFilter;
	UPROPERTY(Transient)
	TObjectPtr<class USubmixEffectReverbPreset> WeaponReverbPreset;
	// Dispositivo de audio sobre el que se armó la cadena (INDEX_NONE = sin armar).
	int32 WeaponMixDeviceId = INDEX_NONE;
	class USoundSubmix* GetWeaponFireSubmix();
	// Pone un sonido del arma propia (reflexión, cola, atmo) en el bus del arma: el limitador ve el disparo entero.
	void RouteToWeaponBus(class USoundBase* Sound);
	// Ajusta la sala de la reverb del arma a la lectura acústica y devuelve el nivel de envío del estampido.
	float UpdateWeaponReverb(const struct FMW19AcousticEnv* Env);
	// Sala aplicada a la reverb (para no reconfigurarla en cada tiro si no cambió).
	float WeaponReverbDecayApplied = -1.f;
	bool bWeaponReverbIndoorApplied = false;
	// Control Rotation al final del cuadro anterior (para medir cuánto giró el jugador con el mouse).
	FRotator LastAimRotation = FRotator::ZeroRotator;
	bool bHasLastAimRotation = false;
	void PlayFireSounds(bool bFirstShotOfPull, int32 AmmoLeftAfterShot);
	// Sistema de alias de IW (UIWWeaponAudioComponent), aislado del anterior: true si el arma tiene IWSoundBank y sonó por ahí.
	bool PlayIWFireSounds(bool bFirstShotOfPull, int32 AmmoLeftAfterShot);
	bool PlayIWDryFireSound();
	UPROPERTY(Transient)
	TObjectPtr<class UIWWeaponAudioComponent> IWWeaponAudio;
	// Origen y dirección del tiro: cadera = cámara al centro; ADS = mira delantera del arma (tag_weapon_focus) con el
	// eje de la mira tal como se VE en pantalla (incluye gun kick y la animación de disparo). Mezcla por ADSAlpha.
	void GetFireOriginAndDirection(FVector& OutOrigin, FVector& OutDirection) const;
public:
	// Flinch: al recibir daño la mira salta (menos con FlinchResistance del arma). Solo en el jugador que controla.
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	/** En una partida no hay daño entre compañeros, ni antes de empezar ni después de terminar. */
	virtual bool ShouldTakeDamage(float Damage, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) const override;
	/** Controlado por la persona de esta máquina. IsLocallyControlled() también es verdadero para los bots en el servidor. */
	bool IsLocalHuman() const { return Controller && Controller->IsLocalController() && Controller->IsPlayerController(); }
	/** Alguien mira por los ojos de este personaje: la persona de esta máquina o quien lo observa (cg_watchBot). */
	bool bFirstPersonLive = true;
	TWeakObjectPtr<AMW19WeaponActor> FirstPersonOffWeapon;
	void UpdateFirstPersonLive();
	/** Persona de esta máquina: mantiene enteras las texturas de las manos y de las armas que lleva, y avisa cuándo se puede sacar la pantalla de carga. */
	void TickPresentation();
	/** Se fue la pantalla de carga: abre desde negro y saca el arma. */
	void OnWorldShown();
	TArray<TWeakObjectPtr<UTexture2D>> HeldTextures;
	uint32 HeldTexturesKey = 0;
	double HeldTexturesTime = 0.0;
	/** Cliente -> servidor: lo que queda en el arma que tiene en la mano (para el arma que suelta al morir). */
	void TickAmmoReport();
	UFUNCTION(Server, Unreliable)
	void Server_ReportAmmo(uint8 Slot, int16 Mag, int16 Reserve);
	FIntPoint ReportedAmmo = FIntPoint(-1, -1);
	int32 ReportedAmmoSlot = -1;
	double NextAmmoReport = 0.0;
	/** Servidor: pasar por encima de un arma igual a una de las propias se lleva sus balas. */
	void TickAmmoGrab();
	double NextAmmoGrab = 0.0;
	/** Balas para el arma de la mano: las suma el dueño, que es quien lleva la cuenta. */
	UFUNCTION(Client, Reliable)
	void Client_GiveAmmo(int16 Amount, bool bToHeld);
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_WeaponPicked(UWeaponReceiverDataAsset* Gun);
	/** Una línea con todo lo que puede quedar trabado: postura, arma, acciones, balas (cg_stateDump). */
	void DumpState(const TCHAR* Label) const;
	/** Cuándo tomó el control la persona de esta máquina (la pantalla abre desde negro). */
	float SpawnFadeStart = -100.f;
	/** Fuera de la zona de juego: hora del servidor en que muere si no vuelve (0 = adentro). Le llega solo al dueño. */
	UPROPERTY(Replicated)
	float OutOfBoundsEnd = 0.f;
	/** Servidor: lo que le quedaba al volver, y cuándo volvió. */
	float OutOfBoundsLeft = 0.f, OutOfBoundsBack = -100.f;
	/** Cuenta regresiva o final de la partida: no se mueve, no salta, no dispara. */
	bool IsMatchFrozen() const;
	/** La partida terminó: tampoco se mira ni se apunta. */
	bool IsMatchOver() const;
	/** Lo que se ve y se oye de los disparos de los demás: fogonazo, casquillo, trazadora, impactos y el arma según la distancia (MW19RemoteFire.cpp). */
	void TickRemoteFire(float DeltaTime);
	// Público para cg_testFlinch (probar el flinch sin que nadie dispare).
	void ApplyFlinch(float Damage);

	// ---- Vida y muerte ----
	// La vida la lleva el servidor. Al llegar a 0, Multicast_Die: cada máquina reproduce el clip de muerte (postura, zona,
	// dirección del tiro) y suelta el ragdoll con el impulso de la bala; el dueño ve su cuerpo desde una cámara de muerte. A
	// los RespawnDelay s el servidor reaparece al jugador (RestartPlayer) y el cuerpo queda unos segundos más.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Vida")
	float MaxHealth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MW19|Vida")
	float RespawnDelay = 5.f;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "MW19|Vida")
	float Health = 100.f;
	bool IsDead() const { return bDead; }
	// Servidor: mata al personaje (también cg_killSelf). ShotDir = hacia donde iba la bala.
	void Die(EWeaponHitZone Zone, FName HitBone, const FVector& ShotDir, const FVector& HitPoint, const FMW19KillInfo& Kill = FMW19KillInfo());
	/** Con poca vida (entra bajo el 55 %, sale sobre el 80 %): respiración de dolor, venas y color apagado. */
	bool IsAtDeathsDoor() const { return bDeathsDoor; }
	/** Lo que se ve del dolor en pantalla (0 = sano, 1 = casi muerto), suavizado. */
	float GetPainView() const { return PainView; }
	const TArray<FMW19DamageMark>& GetDamageMarks() const { return DamageMarks; }
	float LastPainTime = -100.f, LastPainAmount = 0.f;	// último daño recibido por el jugador de esta máquina
	/** Arma o equipo con el que este personaje hace un daño de ese tipo (data asset con icono y nombre). */
	UObject* GetDamageItem(EMW19DamageKind Kind, const AActor* Causer) const;
	const TArray<FMW19Attacker>& GetAttackers() const { return Attackers; }
	const FMW19DeathInfo& GetDeathInfo() const { return DeathInfo; }
	/** Segundos desde la muerte. */
	float GetDeathTime() const { return DeathTimer; }
	bool IsDeathFirstPerson() const { return bDeathFirstPerson; }
	bool CanSkipRespawn() const;
	UFUNCTION(Server, Reliable)
	void Server_RequestRespawn();
	/** Daño por caída según la velocidad con que toca el piso (servidor). */
	void ApplyFallDamage(float FallSpeed);
	bool TickVoidFall(float DeltaTime);
	virtual void FellOutOfWorld(const class UDamageType& DmgType) override;
	float VoidFallTime = 0.f;
	UFUNCTION(Client, Reliable)
	void Client_DamageFeedback(float Damage, FVector_NetQuantize From, EMW19DamageKind Kind, bool bHead);
	void OnLocalDamage(float Damage, const FVector& From, EMW19DamageKind Kind, bool bHead);
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Die(const FMW19DeathInfo& Info);
	// Un cliente que simula su bala y pega en un actor replicado (otro jugador) le pide al servidor que aplique el daño.
	UFUNCTION(Server, Reliable)
	void Server_ApplyBulletDamage(AActor* Victim, float Damage, FVector_NetQuantizeNormal Dir, const FHitResult& Hit);
	// El servidor le confirma al cliente que disparó que su bala hizo daño (hitmarker normal / crítico / baja).
	UFUNCTION(Client, Reliable)
	void Client_OnHitConfirmed(EMW19HitMarker Type, FVector_NetQuantize Where);
	// ---- Hitmarker (lo lee AMW19HUD) ----
	EMW19HitMarker HitMarkerType = EMW19HitMarker::None;
	float HitMarkerTime = -100.f; // segundos de mundo del último hitmarker
	int32 HitMarkerCount = 0;
	// Tipo de hitmarker según el resultado del daño ya aplicado (None si no fue a un personaje o dummy, o no hizo daño).
	EMW19HitMarker ComputeHitMarker(const AActor* Victim, FName Bone, float AppliedDamage) const;
	// Local si este personaje es el del jugador; si no, RPC al cliente dueño.
	void NotifyHitConfirmed(EMW19HitMarker Type, const FVector& Where);
	// En el cliente que disparó: guarda el hitmarker para el HUD y lo hace sonar.
	void ConfirmHitMarker(EMW19HitMarker Type, const FVector& Where);
	// Duck corto del bus del arma al confirmar un impacto (snd_hitMarkerDuck*): el tic queda arriba del disparo en ráfaga.
	void UpdateHitMarkerDuck();
	float HitMarkerDuckGain = 1.f;
private:
	bool bDead = false;
	bool bDeathsDoor = false;
	float LastDamageTime = -100.f;			// servidor
	TArray<FMW19Attacker> Attackers;		// servidor
	TArray<FMW19DamageMark> DamageMarks;	// jugador de esta máquina
	float PainView = 0.f;
	void TickHealth(float DeltaTime);
	void UpdatePainView(float DeltaTime, float Target);
	// Vista de muerte de MW19: ojos del que murió cayendo al piso, mirando al que lo mató.
	bool bDeathFirstPerson = false, bDeathCamPlaced = false;
	bool bDeathFar = false;		// con la propia granada: vista fija de atrás, a ras del piso, con el cuerpo volando
	FVector DeathEye = FVector::ZeroVector, DeathLookAt = FVector::ZeroVector;
	float DeathFloorZ = 0.f;
	void StartDeathCamera(const FVector& Eye);
	void TickDeathCamera(float DeltaTime);
	void EndDeathFirstPerson();
	bool bRagdolled = false;
	float DeathTimer = 0.f;
	float DeathAnimTime = 0.f;
	FMW19DeathInfo DeathInfo;
	FMW19RagdollTracker DeathTracker;
	FMW19DeathMotion DeathMotion;
	UPROPERTY(Transient)
	TObjectPtr<class ACameraActor> DeathCamera;
	/** Lado desde el que mira la cámara de muerte (grados respecto de la espalda); cambia si ahí hay una pared. */
	float DeathCamYaw = 0.f;
	bool FindDeathCameraSpot(const FVector& Hip, FVector& Out);
	FTimerHandle RespawnTimer;
	uint8 LastFireSeen = 0;			// disparos de este personaje ya mostrados en esta máquina
	bool bFireSeenInit = false;
	int32 RemoteShotsLeft = 0, RemoteBurst = 0;
	float NextRemoteShot = 0.f, LastRemoteShot = -100.f;
	void ShowRemoteShot(bool bFirstOfBurst);
	/** Hacia dónde salió de verdad el último tiro de este personaje, si su bala se simula acá (bots en el servidor). */
	FVector LastShotDir = FVector::ForwardVector;
	/** Bala con la velocidad y la penetración del arma que tiene en la mano. */
	FMW19Bullet MakeBullet(const FVector& Start, const FVector& Dir, const FVector& Eye) const;
	void EjectCasing(const FVector& Where, const FRotator& View, class AMW19WeaponActor* From);
	void HandleDeath(const FMW19DeathInfo& Info);
	void TickDeath(float DeltaTime);
	void Respawn();
public:
private:
	void PlayDryFireSound();
	// Env: lectura acústica del disparo (UMW19AudioComponent); nullptr = traza de techo propia.
	void PlayReflections(const struct FMW19WeaponReflections& R, float Volume, const struct FMW19AcousticEnv* Env = nullptr);
	void UpdateActionSoundCues(const class UMW19WeaponAnimInstance* AnimInst);
	FName LastCueClip;
	float LastCueTime = 0.f;
	FVector FoleyBoltRest = FVector::ZeroVector; // cg_foleyBoltLog
	float FoleyBoltLast = 0.f;

	// true mientras el jugador MANTIENE apuntar. Separado de bCommittedAimState porque durante la
	// recarga se sale de ADS aunque el botón siga apretado; al terminar, el Tick lo reaplica.
	bool bAimHeld = false;

public:
	// ---------------- CUERPO A CUERPO (MW19CharacterMelee.cpp) ----------------
	// Golpe con lo que hay en la mano: culatazo, puños o cuchillo. bAlternate = clic derecho con cuchillo o puños.
	void RequestMelee(bool bAlternate = false);
	bool IsMeleeing() const { return Melee.bActive; }
	/** El golpe de otro jugador, visto en esta máquina: hace sonar el movimiento. */
	void PlayRemoteMeleeSwing();
	/** Cuchillo o puños en la mano: no hay munición, mira, recarga ni selector. */
	bool IsHoldingMelee() const;
	const FMW19MeleeStats& GetMeleeStats() const;
	/** Distancia (cm) del ojo a la superficie del cuerpo, y el punto del cuerpo más cercano a la línea de la mira. */
	static float MeleeDistance(const AActor* Target, const FVector& Eye, FVector* OutPoint = nullptr);
	/** Cuántos golpes conectó (pruebas). */
	int32 MeleeHits = 0, MeleeSwings = 0;

	UFUNCTION(Server, Reliable)
	void Server_MeleeHit(AActor* Victim, FVector_NetQuantize Point, FName Bone, bool bAlternate);
	/** Golpe contra una pared: solo para que los demás lo vean y lo oigan. */
	UFUNCTION(Server, Unreliable)
	void Server_MeleeWorldHit(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, uint8 Surface);
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_MeleeImpact(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, uint8 Surface, bool bFlesh, bool bFatal);

private:
	struct FMW19MeleeState
	{
		bool bActive = false, bAlternate = false, bSwung = false, bHit = false;
		bool bQueued = false, bQueuedAlternate = false;
		float Time = 0.f, Duration = 0.f, WindUp = 0.f; // WindUp: salida del sprint antes del ataque (negativo en Time)
		EMW19MeleeOutcome Outcome = EMW19MeleeOutcome::Miss;
		TWeakObjectPtr<AActor> Target;
	} Melee;
	int32 LastMeleeVariant[3] = { -1, -1, -1 };
	bool bNextFistRight = false;
	float LastServerMeleeTime = -100.f, LastMeleeEndTime = -100.f;
	TWeakObjectPtr<const class UAnimSequence> ActionCamClip;
	bool CanMelee() const;
	void StartMelee(bool bAlternate);
	void BeginMeleeSwing();
	void TickMelee(float DeltaTime);
	void DoMeleeHit();
	void EndMelee();
	/** Corta el golpe si ya pegó (para recargar o cambiar de arma en la cola del clip). Falso: todavía no se puede. */
	bool TryCutMelee();
	FVector GetMeleeEye() const;
	AActor* FindMeleeTarget(float RangeCm, float& OutDistance) const;
	static bool IsMeleeTargetAlive(const AActor* A);
	static float GetTargetHealth(const AActor* A);
	bool Auth_MeleeHit(AActor* Victim, const FHitResult& Hit, bool bAlternate);
	void PlayMeleeImpact(const FVector& Point, const FVector& Normal, uint8 Surface, bool bFlesh, bool bFatal, bool bFirstPerson);
	/** Cámara de los clips de golpe (tag_camera): sacudida de la vista que trae la animación de IW. */
	void UpdateActionCamera();
	/** Golpe recibido: la vista salta para arriba y al costado (meleestagger de los scripts de MW19). */
	void ApplyMeleeStagger(const FVector& From);
	FVector2D MeleeStaggerLeft = FVector2D::ZeroVector; // grados que faltan aplicar (yaw, pitch)
	void TickMeleeStagger(float DeltaTime);

public:
	// ---------------- EQUIPO ARROJADIZO (MW19CharacterEquipment.cpp) ----------------
	/** Letal (G) o táctica (Q): saca el objeto y lo sostiene mientras se aprieta; al soltar lo tira. */
	void RequestEquipment(EMW19EquipmentSlot Slot);
	void ReleaseEquipment(EMW19EquipmentSlot Slot);
	/** Guarda lo que tiene en la mano sin tirarlo. Falso si ya no se puede (la de fragmentación sin anilla). */
	bool CancelEquipment();
	/** Manos ocupadas: no se dispara, apunta, recarga, pega ni esprinta. */
	bool IsUsingEquipment() const { return Equip.Phase != EMW19EquipPhase::None && !Equip.bFree; }
	/** Las dos manos en el objeto: el arma está guardada. */
	bool AreHandsOnEquipment() const { return Equip.bGunAway; }
	/** Ya la tiró y el arma está subiendo. */
	bool IsGunComingBack() const { return Equip.Phase == EMW19EquipPhase::Return; }
	/** Lo que hay en la mano (null = nada). */
	UMW19EquipmentDataAsset* GetEquipmentInHand() const { return IsUsingEquipment() && !Equip.bThrown ? EquipItem.Get() : nullptr; }
	/** Parte de la mecha quemada en la mano (0..1); -1 si no se está cocinando. */
	float GetCookFraction() const;
	UMW19EquipmentDataAsset* GetEquipment(EMW19EquipmentSlot Slot) const { return Slot == EMW19EquipmentSlot::Lethal ? LethalItem : TacticalItem; }
	int32 GetEquipmentCount(EMW19EquipmentSlot Slot) const { return Slot == EMW19EquipmentSlot::Lethal ? LethalCount : TacticalCount; }
	/** Elige el equipo y lo deja lleno. En un cliente se lo pide al servidor. */
	void SetEquipment(UMW19EquipmentDataAsset* Lethal, UMW19EquipmentDataAsset* Tactical);
	/** Servidor: equipo lleno (al aparecer, caja de munición). */
	void RefillEquipment();
	/** Servidor: objeto recogido del piso. Falso si no es el suyo o ya está lleno. */
	bool Auth_GiveEquipment(UMW19EquipmentDataAsset* Item);
	/** DA_Equip_<Nombre> (Frag, Semtex, ThrowingKnife, Flash, Stun, Smoke). */
	static UMW19EquipmentDataAsset* FindEquipmentAsset(const FString& Name);

	/** Segundos que una cegadora o aturdidora deja fuera de combate a Victim (0 = no le llega) y su fuerza 0..1. */
	static float StunSecondsFor(EMW19EquipmentKind Kind, const FVector& Where, const AMW19Character* Victim, bool bOwn, float* OutPower = nullptr);
	/** Algo estalló cerca, en la máquina que controla a este personaje: temblor, ceguera, aturdimiento. */
	void OnBurstNearby(EMW19EquipmentKind Kind, const FVector& Where, bool bOwn);
	/** Cuánto le queda del efecto (0 = nada, 1 = entero). Los bots lo usan para no ver ni apuntar. */
	float GetFlashView() const;
	float GetStunView() const;
	/** Con la pantalla en blanco no hay HUD. */
	bool IsHudBlinded() const;
	/** Cuerpo de tercera persona: el objeto en su mano (null = ninguno) y si el arma se esconde. Lo llama UMW19BodyAnimInstance. */
	void ShowBodyEquipment(UMW19EquipmentDataAsset* Item, bool bHideGun);
	/** Los sonidos de las manos de otro jugador. */
	void PlayRemoteEquipment(EMW19EquipPhase Phase, UMW19EquipmentDataAsset* Item);
	/** Cuántas tiró (pruebas). */
	int32 EquipThrown = 0;

	/** El que tira avisa que su cuchillo o semtex le dio a alguien. */
	UFUNCTION(Server, Reliable)
	void Server_EquipmentHit(AActor* Victim, FVector_NetQuantize Point, FName Bone, uint8 Seq);

protected:
	UPROPERTY(Replicated)
	TObjectPtr<UMW19EquipmentDataAsset> LethalItem;
	UPROPERTY(Replicated)
	TObjectPtr<UMW19EquipmentDataAsset> TacticalItem;
	UPROPERTY(Replicated)
	uint8 LethalCount = 0;
	UPROPERTY(Replicated)
	uint8 TacticalCount = 0;

	UFUNCTION(Server, Reliable)
	void Server_SetEquipment(UMW19EquipmentDataAsset* Lethal, UMW19EquipmentDataAsset* Tactical);
	/** Salió la anilla: desde acá corre la mecha (si muere, la granada queda ahí). */
	UFUNCTION(Server, Reliable)
	void Server_EquipmentPin(EMW19EquipmentSlot Slot);
	UFUNCTION(Server, Reliable)
	void Server_ThrowEquipment(EMW19EquipmentSlot Slot, FVector_NetQuantize10 Start, FVector_NetQuantize10 Velocity, float Cook, uint8 Seq);
	/** El servidor no aceptó el tiro: la cuenta de verdad. */
	UFUNCTION(Client, Reliable)
	void Client_SetEquipCounts(uint8 Lethal, uint8 Tactical);
	UFUNCTION(Client, Reliable)
	void Client_EquipmentPickup(EMW19EquipmentKind Kind);

private:
	struct FMW19EquipState
	{
		EMW19EquipPhase Phase = EMW19EquipPhase::None;
		EMW19EquipmentSlot Slot = EMW19EquipmentSlot::Lethal;
		float Time = 0.f;			// en la fase
		float Cook = 0.f;			// mecha quemada en la mano
		float Weight = 0.f;			// una mano: peso del gesto del brazo izquierdo
		float TailFade = 0.f;		// una mano: el brazo ya libre se necesita para otra cosa (recargar, apuntar)
		float ReturnLen = 0.f;		// dos manos: cuánto tarda en volver el arma
		uint32 Cues = 0;
		bool bHeld = false, bPinned = false, bThrown = false, bShown = false;
		bool bGunAway = false;		// dos manos: el arma está guardada
		bool bFree = false;			// una mano: ya se puede disparar, el brazo está volviendo
	} Equip;
	/** Teclas (letal, táctica): apretada, y apretada sin haber arrancado todavía. */
	bool bEquipKey[2] = { false, false }, bEquipFresh[2] = { false, false };
	UPROPERTY(Transient)
	TObjectPtr<UMW19EquipmentDataAsset> EquipItem;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> EquipViewMesh;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> EquipBodyMesh;
	uint8 NextThrowSeq = 0;
	float ServerPinTime = -1.f;		// servidor: cuándo salió la anilla (-1 = no hay ninguna viva en la mano)
	EMW19EquipmentSlot ServerPinSlot = EMW19EquipmentSlot::Lethal;
	bool bLocalEquipReady = false;
	bool bEquipChosen = false;		// servidor: el cliente ya eligió su equipo en esta vida

	void InitLocalEquipment();
	uint8& EquipCountRef(EMW19EquipmentSlot Slot) { return Slot == EMW19EquipmentSlot::Lethal ? LethalCount : TacticalCount; }
	bool TryStartEquipment(EMW19EquipmentSlot Slot);
	void SetEquipPhase(EMW19EquipPhase Phase);
	void TickEquipment(float DeltaTime);
	void TickEquipmentCues();
	void PutEquipmentInHands();
	void ShowViewEquipment(bool bShow);
	void BeginEquipmentThrow();
	void ThrowEquipment(bool bInHand);
	/** Una mano: el arma ya sirve aunque el brazo izquierdo todavía esté volviendo. */
	void FreeHands();
	/** Vuelve el arma a las manos; bPlayRaise falso = ya, sin animación. */
	void TakeGunBack(bool bPlayRaise);
	void EndEquipment();
	/** Corta lo que haya en curso sin animación (muerte, arma nueva). */
	void AbortEquipment();
	/** Servidor: el que muere con la granada activada la suelta ahí mismo. */
	void DropLiveEquipment();
	/** Una mano: gesto del brazo izquierdo, el arma que se corre y la anilla del objeto. Después de UpdateSlideAnimation. */
	void UpdateEquipmentGesture();
	void SetTPEquip(EMW19TPAction Action);

	// Cegadora, aturdidora y sacudón de una explosión, del jugador de esta máquina (o del bot en el servidor).
	struct FMW19StunView { float Start = -100.f, Seconds = 0.f, Power = 0.f; };
	FMW19StunView FlashView, StunView, ShockView;
	void TickStun(float DeltaTime);
	void ClearStun();
	/** Giro pedido con el mouse o el palanca, frenado mientras está aturdido (grados). */
	FVector2D ScaleStunLook(const FVector2D& Degrees);
	float StunLookLeft = 0.f;
};

/** Todos los personajes de un mundo, vivos y muertos. Se usa como TActorIterator<AMW19Character>, que arma una lista nueva cada vez (0,05 ms): con 12
    jugadores se recorren cientos de veces por cuadro. */
class KEEPER_API FMW19Characters
{
public:
	explicit FMW19Characters(const UWorld* InWorld) : World(InWorld) { ++*this; }
	FMW19Characters& operator++();
	explicit operator bool() const { return Now != nullptr; }
	AMW19Character* operator*() const { return Now; }
	AMW19Character* operator->() const { return Now; }

private:
	friend class AMW19Character;
	static TArray<TWeakObjectPtr<AMW19Character>> All;
	const UWorld* World = nullptr;
	int32 Next = 0;
	AMW19Character* Now = nullptr;
};
