// MW19WeaponActor.h
// Actor de arma modular. Cada pieza es un Skeletal Mesh que sigue la pose del Receiver
// (Leader Pose Component), y se attachea jerárquicamente (ej: Muzzle -> Barrel -> Receiver).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WeaponPartTypes.h"
#include "WeaponStats.h"
#include "MW19WeaponActor.generated.h"

class UWeaponReceiverDataAsset;
class UWeaponPartDataAsset;
class USkeletalMeshComponent;
class UMaterialInstanceDynamic;

UCLASS()
class AMW19WeaponActor : public AActor
{
	GENERATED_BODY()

public:
	AMW19WeaponActor();

	// Raíz invisible del actor. El Receiver cuelga de acá (no es el root) para poder
	// desplazarlo y compensar su propio offset interno al alinear el agarre con la mano.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<USceneComponent> WeaponRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<USkeletalMeshComponent> ReceiverMeshComp;

	// Hueso invisible que marca el punto de agarre real del arma. En tu rig, "j_gun" existe
	// idéntico tanto en el esqueleto del Receiver como en el del cuerpo/personaje — por eso
	// alcanza con el mismo nombre en ambos lados (ver AttachToHandSocket).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Align")
	FName GripAlignBoneName = TEXT("j_gun");

	// Hueso invisible (asa delantera, normalmente en el Barrel) por donde sale la bala — es
	// el punto que debe quedar centrado en cámara durante el ADS.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Align")
	FName AimFocusBoneName = TEXT("tag_weapon_focus");

	// Hueso invisible en el asa TRASERA (normalmente Grip o Receiver). Junto con AimFocusBoneName
	// (asa delantera) define el EJE de puntería del arma — no se usa la rotación de un solo
	// hueso, se calcula la dirección real trasera→delantera, que es más robusto ante rigs con
	// la rotación del hueso no perfectamente alineada al caño.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Align")
	FName AimRearBoneName = TEXT("tag_align_gun");

	// ---------------- IK DE MANOS ----------------
	// Socket en el RECEIVER donde tiene que agarrar la mano derecha (gatillo/grip trasero).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|IK")
	FName RightHandIKSocketName = TEXT("tag_ik_loc_ri");

	// Socket en el BARREL donde tiene que agarrar la mano de apoyo (izquierda).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|IK")
	FName LeftHandIKSocketName = TEXT("tag_ik_loc_le");

	// Transform mundial (world space) del punto de agarre de la mano derecha, leído en vivo
	// del Receiver — cambia solo si reemplazás el receiver, no depende de las demás piezas.
	UFUNCTION(BlueprintPure, Category = "Weapon|IK")
	FTransform GetRightHandIKTransform() const;

	// Transform mundial del punto de agarre de la mano izquierda, leído en vivo del Barrel
	// actualmente equipado — cambia automáticamente si cambiás de cañón (distinta longitud).
	UFUNCTION(BlueprintPure, Category = "Weapon|IK")
	FTransform GetLeftHandIKTransform() const;

	// Arma el arma desde cero: setea el Receiver y equipa todas sus piezas default.
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void InitializeWeapon(UWeaponReceiverDataAsset* InReceiverData);

	// Piezas de la armería: reemplazan por slot a las de fábrica. Hay que darlas antes de InitializeWeapon / InitializeWorldModel.
	void SetPartOverrides(const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts) { PartOverrides = Parts; }
	const TArray<TObjectPtr<UWeaponPartDataAsset>>& GetPartOverrides() const { return PartOverrides; }

	// Equipa (o reemplaza) una pieza en su slot. Recalcula stats automáticamente.
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void EquipPart(UWeaponPartDataAsset* PartData);

	UFUNCTION(BlueprintPure, Category = "Weapon")
	UWeaponPartDataAsset* GetEquippedPart(EWeaponPartSlot Slot) const;

	// True si esta pieza quedó realmente attacheada (su socket existe en el arma actual).
	// Usar esto en la UI de un gunsmith para saber si mostrar un slot como disponible o no
	// (ej: Stock deshabilitado/oculto en una pistola).
	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool IsSlotAttached(EWeaponPartSlot Slot) const;

	// Todos los slots que están actualmente attacheados y visibles en esta arma
	UFUNCTION(BlueprintPure, Category = "Weapon")
	TArray<EWeaponPartSlot> GetAttachedSlots() const;

	// Stats finales ya combinadas (base del receiver + todos los modificadores de piezas equipadas)
	UFUNCTION(BlueprintPure, Category = "Weapon")
	const FWeaponAggregatedStats& GetAggregatedStats() const { return CachedStats; }

	// Socket de salida del disparo (prioriza el Muzzle equipado; si no, cae al Receiver)
	UFUNCTION(BlueprintPure, Category = "Weapon")
	FTransform GetMuzzleTransform() const;

	// Reproduce el FireMontage definido en el Receiver Data Asset actual, en el AnimInstance
	// del Receiver. Como las piezas siguen su pose vía Leader Pose, esto anima el arma entera.
	UFUNCTION(BlueprintCallable, Category = "Weapon|Animation")
	void PlayFireMontage();

	// Igual que PlayFireMontage pero con el ReloadMontage (cargador saliendo/entrando en el arma).
	UFUNCTION(BlueprintCallable, Category = "Weapon|Animation")
	void PlayReloadMontage(float PlayRate = 1.f);

	// Corta el ReloadMontage si se está reproduciendo (recarga cancelada por sprint, etc.).
	UFUNCTION(BlueprintCallable, Category = "Weapon|Animation")
	void StopReloadMontage();

	// Transform mundial del hueso de agarre (tag_align_gun). Usalo para alinear la mano del
	// personaje AL arma (o el arma a la mano, ver AttachToHandSocket).
	UFUNCTION(BlueprintPure, Category = "Weapon|Align")
	FTransform GetGripAlignTransform() const;

	// Transform mundial del punto de foco de apuntado (tag_weapon_focus). Prioriza el Barrel;
	// si esa pieza no tiene el hueso, cae al Receiver.
	UFUNCTION(BlueprintPure, Category = "Weapon|Align")
	FTransform GetAimFocusTransform() const;

	// Todos los mesh components del arma (Receiver + cada pieza equipada) — usalo para
	// poblar listas de visibilidad como ShowOnlyComponents de un SceneCaptureComponent2D,
	// sin necesitar acceso directo a PartMeshComponents (que es protected).
	UFUNCTION(BlueprintPure, Category = "Weapon")
	TArray<USkeletalMeshComponent*> GetAllMeshComponents() const;

	// Arma TP del dueño: todas sus mallas (piezas y cartuchos) proyectan sombra aunque estén ocultas para él.
	void SetHiddenShadow(bool bCastHidden);

	// Balas visibles en el cargador: un cartucho (MagRoundMesh del arma) en cada hueso j_ammo_NN del cargador.
	// Los de j_mag1 (cargador puesto; 01 = el de arriba) se ven mientras haya esa cantidad de balas, así el cargador
	// se vacía junto con el contador del HUD. Los de j_mag2 son el cargador nuevo de la recarga: llenos, y sólo cuando
	// ese cargador está fuera del arma. Se llama cada frame (sigue al cargador estacionado / en la mano).
	void SetVisibleRounds(int32 Rounds);
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UStaticMeshComponent>> RoundComps;
	TArray<int32> RoundSlot;          // por cartucho: posición en su cargador (1 = arriba); negativo = cargador nuevo
	float RoundsDepthScale = 1.f; // ViewmodelDepthScale ya aplicada a los cartuchos
	TWeakObjectPtr<USkeletalMeshComponent> RoundsMag;
	int32 LastVisRounds1 = -1, LastVisRounds2 = -1;

	// Attachea el arma a un socket/hueso del cuerpo del personaje (en tu rig: "j_gun", presente
	// igual en ambos esqueletos), desplazando internamente el Receiver para que su propio
	// "j_gun" (no el origen del actor) sea el que queda exactamente sobre el del cuerpo.
	// Llamar una vez al equipar el arma.
	UFUNCTION(BlueprintCallable, Category = "Weapon|Align")
	void AttachToHandSocket(USkeletalMeshComponent* HandMesh, FName HandSocketName);

	// ---------------- FIRST PERSON DEPTH COMPRESSION (efecto de tamaño por distancia) ----------------
	// Comprime/expande la geometría del arma según qué tan lejos esté cada vértice de un punto
	// de referencia (cerca del ojo) — el receiver (cerca) se ve a tamaño normal/grande y el
	// cañón (lejos) se ve progresivamente más chico, con un gradiente CONTINUO (no el salto
	// binario que rompía la unión con FirstPersonPrimitiveType). El material del arma tiene que
	// tener armado el nodo correspondiente en World Position Offset (ver instrucciones aparte).
	// DESACTIVADO por default — el efecto de compresión por distancia no dio el resultado
	// esperado (deformaba el arma en vez de dar un gradiente sutil). Queda el código por si en
	// algún momento se quiere retomar con otro enfoque, pero no se usa activamente. Si lo
	// reactivás, acordate de poner DepthCompressionFactor < 1.0 en el material (con 1.0 el
	// efecto queda matemáticamente en cero sin importar este flag).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|DepthCompression")
	bool bEnableDepthCompressionEffect = false;

	// Nombre del parámetro Vector en los materiales del arma que recibe la posición mundial del
	// punto de referencia — tiene que coincidir EXACTO con el nombre del parámetro creado en el
	// Material Editor.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|DepthCompression")
	FName DepthCompressionReferencePointParamName = TEXT("DepthCompression_ReferencePoint");

	// Llamar cada frame (ya lo hace AMW19Character::Tick) para mantener el punto de referencia
	// sincronizado con la animación actual del arma (recoil, sway, etc.) — si no se actualiza en
	// vivo, el efecto queda "pegado" a donde estaba el arma cuando se equipó.
	UFUNCTION(BlueprintCallable, Category = "Weapon|DepthCompression")
	void UpdateDepthCompressionReferencePoint();

	const UWeaponReceiverDataAsset* GetReceiverData() const { return ReceiverData; }

	// Agarre de la mano izquierda definido en los Data Assets (muñeca en espacio de j_gun): primero el de una pieza
	// equipada que lo reemplace, si no el del arma. false = no hay (se usa el agarre aprendido en el juego).
	bool GetLeftHandGrip(FVector& OutLocation, FQuat& OutRotation) const;

	// Arma "de mundo" (en el piso o en las manos del cuerpo en tercera persona): se dibuja con la proyección normal
	// (no la de primera persona) y proyecta sombra. Arma las piezas y deja j_gun en el origen del actor.
	void InitializeWorldModel(UWeaponReceiverDataAsset* InReceiverData);
	bool IsWorldModel() const { return bWorldModel; }

	// Visibilidad por dueño para todas las mallas (viewmodel: solo el dueño; tercera persona: todos menos el dueño).
	void SetOwnerVisibility(bool bOnlyOwnerSee, bool bOwnerNoSee);

	// Miras de hierro abatibles: el receiver (tag_sight_on/off) y el cañón (tag_sight_on2/off2) traen las dos
	// versiones de la misma mira. Sin óptica se muestra la levantada (on) y se oculta la plegada (off); con óptica,
	// al revés.
	void UpdateIronSights();

	// Anima el arma (cargador, cerrojo, selector...) con el clip "de arma" que corresponde a la acción
	// que están haciendo los brazos, en el mismo tiempo. Las piezas siguen al receiver por Leader Pose.
	// Lo llama el Character después de evaluar la animación de los brazos.
	void SyncWeaponAnimation(const class UMW19WeaponAnimInstance* ArmsAnim, const class UWeaponAnimSet* AnimSet);
	// Igual, a partir del clip de brazos (vm_) y su tiempo: el arma en tercera persona lo usa con la acción que reproduce el
	// tren superior del cuerpo (UMW19BodyAnimInstance). ArmsClip null = sin acción (arma en reposo).
	void SyncWeaponAnimationFromClip(UAnimSequence* ArmsClip, float Time, const class UWeaponAnimSet* AnimSet);

protected:
	UPROPERTY()
	TObjectPtr<UWeaponReceiverDataAsset> ReceiverData;

	UPROPERTY()
	TArray<TObjectPtr<UWeaponPartDataAsset>> PartOverrides;

	UPROPERTY()
	TMap<EWeaponPartSlot, TObjectPtr<UWeaponPartDataAsset>> CurrentParts;

	// Un SkeletalMeshComponent por pieza equipada, sincronizado con el Receiver vía Leader Pose
	UPROPERTY()
	TMap<EWeaponPartSlot, TObjectPtr<USkeletalMeshComponent>> PartMeshComponents;

	// Slots cuyo socket existió de verdad y quedaron attacheados visibles (ver IsSlotAttached)
	UPROPERTY()
	TSet<EWeaponPartSlot> SuccessfullyAttachedSlots;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FWeaponAggregatedStats CachedStats;

private:
	bool bWorldModel = false;
	void AttachPartMesh(UWeaponPartDataAsset* PartData);
	USkeletalMeshComponent* GetOrCreatePartComponent(EWeaponPartSlot Slot);

	// Devuelve el componente "padre" al que debe attachearse una pieza según su AttachToSlot
	USkeletalMeshComponent* ResolveParentComponent(EWeaponPartSlot AttachToSlot) const;

	void RecalculateStats();

	// Material Instance Dynamic por cada slot de material de cada componente del arma —
	// creados una vez (y re-creados cuando cambian las piezas), para poder actualizar el
	// parámetro de posición cada frame sin instanciar materiales de nuevo constantemente.
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> DepthCompressionMIDs;

	void SetupDepthCompressionMaterials();

	// Clip del arma que está sonando ahora (null = pose de referencia) y caché de búsquedas por nombre.
	UPROPERTY()
	TObjectPtr<UAnimSequence> CurrentWeaponClip;
	// UPROPERTY: sin esto el recolector de basura liberaba los clips cacheados y el puntero quedaba colgado (crash en
	// PlayClipOnComponent después de un rato de juego).
	UPROPERTY(Transient)
	TMap<TObjectPtr<UAnimSequence>, TObjectPtr<UAnimSequence>> WeaponClipCache;
	UAnimSequence* FindWeaponClip(UAnimSequence* ArmsClip, const class UWeaponAnimSet* AnimSet);
	void SyncPartAnimations(const class UWeaponAnimSet* AnimSet, float Time);
	bool PlayClipOnComponent(USkeletalMeshComponent* Comp, UAnimSequence* Clip, float Time);
	void UpdateParkedMagazineVisibility(USkeletalMeshComponent* Comp);
	FString CurrentArmsClipName;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UAnimSequence>> PartClipCache;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UAnimSequence>> AmmoClipCache;
	// Clips de piezas que existen en WeaponClipsFolder (cargados juntos una vez, ver SyncPartAnimations), por ruta de objeto.
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UAnimSequence>> PrewarmedPartClips;
	FString PrewarmedClipsFolder;
public:
	// Balas que muestra el cargador (bullet_additive_30 / empty_additive). -1 = no tocar.
	void SetDisplayedAmmo(int32 Ammo) { DisplayedAmmo = Ammo; }
private:
	int32 DisplayedAmmo = -1;
	TMap<TObjectPtr<USkeletalMeshComponent>, TWeakObjectPtr<USkinnedMeshComponent>> PartSavedLeaders;
	// Transform relativo que la pieza tenía con Leader Pose (se restaura al soltar su clip propio).
	TMap<TObjectPtr<USkeletalMeshComponent>, FTransform> PartSavedRelative;
};
