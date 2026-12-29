// MW19Frontend.h
// Nivel frontend (/Game/Maps/frontend/L_Frontend): inicio con la escuadra, operadores, armería y campo de tiro.
// AMW19Frontend maneja el menú: cambia de cámara por zona, muestra el operador o el arma elegida y suelta al jugador en el campo de
// tiro. Todo lo que usa lo encuentra por etiqueta en el nivel (Scripts/frontend/build_level.py las pone):
//   cámaras FE.Cam.Inicio / Operadores / Armeria / Campo / Arma / Armero, actores FE.Operador (en orden de Order) y los pivotes del
//   arma FE.Arma (acostada en el banco) y FE.Armero (de perfil en el vacío negro).
// La armería tiene cuatro pasos, como MW19: Equipo -> Arma -> Armero -> Pieza. Medidas y colores: Docs/FRONTEND.md.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MW19MatchSetup.h"
#include "WeaponPartTypes.h"
#include "MW19Frontend.generated.h"

class ACameraActor;
class AMW19HUD;
struct FMW19MenuPaint;
enum class EMW19MenuSound : uint8;
class AMW19WeaponActor;
class UAnimSequence;
class UWeaponPartDataAsset;
class USkeletalMesh;
class USkeletalMeshComponent;
class UMW19FaceMeshComponent;
class UWeaponReceiverDataAsset;

/** Operador de exhibición: cuerpo + cabeza (leader pose) con un clip en bucle y el arma en la mano. Sin colisión ni lógica. */
UCLASS()
class KEEPER_API AMW19DisplayOperator : public AActor
{
	GENERATED_BODY()

public:
	AMW19DisplayOperator();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Frontend")
	TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Frontend")
	TObjectPtr<UMW19FaceMeshComponent> Head;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	TObjectPtr<USkeletalMesh> BodyMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	TObjectPtr<USkeletalMesh> HeadMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	TObjectPtr<UAnimSequence> Clip;
	/** Segundo en que arranca el clip (para que la escuadra no se mueva a la vez). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	float StartTime = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	TObjectPtr<UWeaponReceiverDataAsset> Weapon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	FName WeaponSocket = TEXT("j_gun");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	FText Faction;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	int32 Order = 0;

	void SetShown(bool bShown);
	/** Cambia el clip del cuerpo (y la cara que va con él). */
	void PlayClip(UAnimSequence* NewClip);

private:
	void Refresh();
	UPROPERTY() TObjectPtr<AMW19WeaponActor> WeaponActor;
};

UENUM()
enum class EMW19FrontendZone : uint8 { Inicio, Operadores, Armeria, Campo, Num };

/** Páginas dentro de una zona. La armería: equipo (primaria y secundaria), elección de arma, armero con sus ranuras y elección de la pieza.
 *  Inicio: la lista de siempre (Equipo, la primera), el armado de la partida y las opciones. */
UENUM()
enum class EMW19MenuStep : uint8 { Equipo, Arma, Armero, Pieza, Partida, Opciones };

/** Piezas montadas en un arma (una por ranura). Las de fábrica no se anotan. */
USTRUCT()
struct FMW19WeaponBuild
{
	GENERATED_BODY()

	UPROPERTY() TArray<TObjectPtr<UWeaponPartDataAsset>> Parts;

	UWeaponPartDataAsset* Find(EWeaponPartSlot Slot) const;
	void Set(EWeaponPartSlot Slot, UWeaponPartDataAsset* Part);
};

UCLASS()
class KEEPER_API AMW19Frontend : public AActor
{
	GENERATED_BODY()

public:
	AMW19Frontend();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Armas de la armería, en orden. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	TArray<TObjectPtr<UWeaponReceiverDataAsset>> Weapons;

	/** Balanceo de la cámara de cada zona (grados y cm): respira como la del menú de MW19. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Frontend")
	float CameraSwayDeg = 0.35f;

	/** El que hay en el mundo, o nulo si el nivel no es el frontend. */
	static AMW19Frontend* Get(const UWorld* World);
	/** Avisos del motor que el menú tiene que contar: se cortó la conexión, no se pudo abrir el mapa. */
	static void Register();
	bool IsInMenu() const { return bInMenu; }
	void DrawMenu(AMW19HUD& HUD, class UCanvas& Canvas) const;

	void SetZone(EMW19FrontendZone NewZone, bool bInstant = false) { GoTo(NewZone, EMW19MenuStep::Equipo, bInstant); }
	void GoTo(EMW19FrontendZone NewZone, EMW19MenuStep NewStep, bool bInstant = false);
	void Move(int32 DX, int32 DY);
	void MoveTab(int32 Dir);
	void Accept();
	void Back();
	void OpenGunsmith();
	void Unequip(bool bAll);
	void EnterRange();
	void BackToMenu();
	/** Se eligió otro armamento en la pausa del campo de tiro: lo carga y lo pone en las manos. */
	void UseActiveLoadout() { LoadLoadout(); GiveLoadout(); }
	/** Página para armar una partida de ese modo. */
	void OpenSetup(EMW19Mode Mode);
	void StartMatch();
	void Command(const TArray<FString>& Args);

private:
	/** Lo que se toca con el ratón. HitKey: una ayuda de abajo; su número es la tecla (EMW19MenuKey). */
	enum EHit : uint8 { HitZone, HitClass, HitItem, HitKey, HitLess, HitMore, HitDialog };

	void Apply(bool bCut);
	void ApplyStep(bool bFromArmory, EMW19MenuStep OldStep);
	void SetFocus(int32 NewFocus);
	void SetClass(int32 NewClass);
	void RefreshWeapon(bool bSpin);
	void ShowOperator(int32 Index);
	void SaveLoadout() const;
	void LoadLoadout();
	void GiveLoadout();
	/** A quién se le dio el equipo: si aparece otro personaje (reapareció) se lo vuelve a dar. */
	TWeakObjectPtr<APawn> LoadoutPawn;
	void EquipWeapon(int32 Index);
	/** Una tecla del menú que no es de moverse (EMW19MenuKey). */
	void PressKey(int32 Key);
	void PlaceWeapon(float DeltaSeconds);
	bool InSetup() const { return Zone == EMW19FrontendZone::Inicio && Step == EMW19MenuStep::Partida; }
	bool InOptions() const { return Zone == EMW19FrontendZone::Inicio && Step == EMW19MenuStep::Opciones; }
	/** Hay un cartel adelante: el de salir o un aviso. */
	bool HasDialog() const { return bAskQuit || !NoticeTitle.IsEmpty(); }
	/** Corre el valor de una fila de la partida. */
	void StepRow(int32 Row, int32 Dir, bool bWrap);
	/** Mientras se está yendo a otro lado (fundido, viaje a la partida) no se atiende nada. */
	bool IsBusy() const { return FadeOut >= 0.f || LeaveTime >= 0.f; }
	bool InVoid() const { return Zone == EMW19FrontendZone::Armeria && (Step == EMW19MenuStep::Armero || Step == EMW19MenuStep::Pieza); }
	bool OffersSlot(int32 WeaponIndex, EWeaponPartSlot Slot) const;
	void TickInput(float DeltaSeconds);
	void TickCamera(float DeltaSeconds);
	void Play(EMW19MenuSound Sound) const;
	int32 FocusCount() const;
	int32 ShownWeapon() const;
	class ACameraActor* ViewCamera() const;
	APlayerController* GetPC() const;
	/** Las seis barras del armero de MW19 (precisión, daño, alcance, cadencia, movilidad, control), de 0 a 1. */
	static void StatBars(const AMW19WeaponActor& Weapon, float Out[6]);
	void MeasureBars(UWeaponReceiverDataAsset* Weapon, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, float Out[6]) const;
	/** Punto del arma al que apunta la ficha de una ranura del armero (mundo). */
	FVector SlotAnchor(int32 Card) const;

	// Dibujo (MW19FrontendDraw.cpp).
	void DrawStats(const FMW19MenuPaint& P, float X, float Y, float W, float H, float LabelX, float BarX, float BarW, float FirstRow) const;
	void DrawList(const FMW19MenuPaint& P, int32 Num, TFunctionRef<FString(int32)> Name, TFunctionRef<class UTexture2D*(int32)> Icon, TFunctionRef<bool(int32)> Equipped) const;
	void DrawHome(const FMW19MenuPaint& P) const;
	void DrawSetup(const FMW19MenuPaint& P, float ScreenW) const;
	void DrawLoadout(const FMW19MenuPaint& P) const;
	void DrawWeaponInfo(const FMW19MenuPaint& P) const;
	void DrawGunsmith(const FMW19MenuPaint& P) const;
	void DrawPartList(const FMW19MenuPaint& P, float Sel) const;

	UPROPERTY() TArray<TObjectPtr<ACameraActor>> Cameras;
	TArray<FTransform> CameraHome;
	UPROPERTY() TArray<TObjectPtr<AMW19DisplayOperator>> Operators;
	UPROPERTY() TObjectPtr<AActor> BenchPivot;
	UPROPERTY() TObjectPtr<AActor> VoidPivot;
	UPROPERTY() TObjectPtr<AMW19WeaponActor> WeaponActor;
	UPROPERTY() TArray<FMW19WeaponBuild> Builds;						// una por arma de Weapons
	UPROPERTY() TArray<TObjectPtr<UWeaponPartDataAsset>> PartCache;		// todas las piezas ofrecidas, cargadas al entrar
	UPROPERTY() TArray<TObjectPtr<UWeaponPartDataAsset>> Options;		// paso Pieza: [0] = de fábrica (nulo)

	FVector WeaponCenter = FVector::ZeroVector, WeaponSize = FVector::ZeroVector;
	EMW19FrontendZone Zone = EMW19FrontendZone::Inicio, PendingZone = EMW19FrontendZone::Inicio;
	EMW19MenuStep Step = EMW19MenuStep::Equipo, PendingStep = EMW19MenuStep::Equipo;
	int32 Loadout[2] = { 0, 1 };
	int32 EditRow = 0, ShownRow = 0, Focus = 0, ClassTab = 0, SlotCard = 1, OperatorIndex = 0;
	TArray<int32> ClassWeapons;			// índices en Weapons de la clase elegida
	float Scroll = 0.f;
	float BaseBars[6] = {}, NowBars[6] = {}, ShownBars[6] = {};
	FRotator WeaponSpin = FRotator::ZeroRotator, WeaponSpinTarget = FRotator::ZeroRotator;
	FVector GunCam = FVector::ZeroVector;	// armero: desplazamiento en X y Z y distancia de la cámara, suavizados
	bool bGunCamSet = false, bDragging = false;
	float DragIdle = 0.f, IdleTime = 0.f, FadeOut = -1.f, ZoneTime = 0.f, SelectTime = 0.f, DenyTime = 9.f;
	bool bInMenu = false, bStarted = false, bWantRange = false;
	FMW19MatchSetup Setup;
	/** Segundos desde COMENZAR: la pantalla se cierra y se abre el mapa. */
	float LeaveTime = -1.f;
	/** Pregunta de salir del juego; QuitFocus: 0 = salir, 1 = quedarse. */
	bool bAskQuit = false;
	int32 QuitFocus = 1;
	/** Aviso con un solo botón; vacío: no hay. */
	FString NoticeTitle, NoticeBody;
	/** Lo leído del teclado, el ratón o el mando, lo que se puede tocar y la página de opciones (MW19FrontendShared.h). */
	TSharedPtr<struct FMW19FrontendMenu> Menu;
};
