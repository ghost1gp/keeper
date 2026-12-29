// MW19Match.h
// La partida: equipos, puntaje, tiempo, avisos de bajas, medallas y dónde aparece cada uno, con las reglas de MW19 (scripts mp de
// 1.64.5: war.gsc, dm.gsc, events.gsc, spawnfactor.gsc, spawnscoring.gsc). En el modo práctica, que es el de siempre, no hay nada de
// eso: cada mapa se abre como antes. La partida se pide en la dirección del mapa: /Game/Maps/...?mode=tdm?players=12. Ver Docs/MATCH.md.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "MW19Combat.h"
#include "MW19Loadout.h"
#include "MW19Operator.h"
#include "MW19Match.generated.h"

class AMW19Character;
class AMW19BotController;
class AMW19PlayerState;
class ANavMeshBoundsVolume;

UENUM()
enum class EMW19Mode : uint8 { Practice, TeamDeathmatch, FreeForAll };

UENUM()
enum class EMW19Phase : uint8
{
	Loading,	// armando el mapa de navegación y las apariciones: todavía no hay nadie
	Prematch,	// cuenta regresiva: todos en su lugar, quietos
	Playing,
	Ended,		// VICTORIA o DERROTA, todos quietos
	Results		// tabla final
};

UENUM()
enum class EMW19EndReason : uint8 { None, Score, Time };

/** Medallas de una baja (events.gsc). Van sumadas como bits en el aviso. */
namespace MW19Medal
{
	enum EBit : uint32
	{
		FirstBlood = 1u << 0, Headshot = 1u << 1, PointBlank = 1u << 2, Longshot = 1u << 3, OneShot = 1u << 4, GunButt = 1u << 5, Fists = 1u << 6,
		ThrowingKnife = 1u << 7, Backstab = 1u << 8, SlideKill = 1u << 9, Stunned = 1u << 10, LowHealth = 1u << 11, Revenge = 1u << 12, Avenger = 1u << 13,
		Defender = 1u << 14, Buzzkill = 1u << 15, Comeback = 1u << 16, Posthumous = 1u << 17, Double = 1u << 18, Triple = 1u << 19, Quad = 1u << 20, Multi = 1u << 21
	};
	struct FInfo { uint32 Bit; const TCHAR* Text; };
	/** En el orden en que se muestran. */
	KEEPER_API TConstArrayView<FInfo> All();
}

/** Una baja, para todas las máquinas: lista de bajas, puntos, medallas. */
USTRUCT()
struct KEEPER_API FMW19KillEvent
{
	GENERATED_BODY()

	/** Nulo si se cayó o se mató solo. */
	UPROPERTY() TObjectPtr<AMW19PlayerState> Killer;
	UPROPERTY() TObjectPtr<AMW19PlayerState> Victim;
	/** Los que ayudaron y cuántos puntos les tocan. */
	UPROPERTY() TArray<TObjectPtr<AMW19PlayerState>> Assists;
	UPROPERTY() TArray<uint8> AssistPoints;
	UPROPERTY() TObjectPtr<UObject> Weapon;
	UPROPERTY() EMW19DamageKind Kind = EMW19DamageKind::World;
	UPROPERTY() bool bHeadshot = false;
	/** Cuántas lleva el que mató en esta vida ("2.ª BAJA"). */
	UPROPERTY() uint8 LifeKills = 0;
	UPROPERTY() uint16 Points = 0;
	UPROPERTY() uint32 Medals = 0;
	/** Reloj de esta máquina al llegar. */
	float Time = 0.f;
};

UCLASS()
class KEEPER_API AMW19PlayerState : public APlayerState
{
	GENERATED_BODY()
public:
	AMW19PlayerState();
	static constexpr uint8 NoTeam = 255;

	/** 0 o 1 en duelo por equipos; NoTeam en todos contra todos y en práctica. */
	UPROPERTY(Replicated) uint8 Team = NoTeam;
	UPROPERTY(Replicated) int32 Kills = 0;
	UPROPERTY(Replicated) int32 Deaths = 0;
	UPROPERTY(Replicated) int32 Assists = 0;
	/** Bajas seguidas sin morir. */
	UPROPERTY(Replicated) int32 Streak = 0;
	/** Tarjeta de jugador (/Game/_main/ui/cards/ui_playercard_NNN); 0 = la de fábrica. */
	UPROPERTY(Replicated) int16 Card = 0;
	static TConstArrayView<int16> AllCards();
	int32 GetPoints() const { return FMath::RoundToInt(GetScore()); }
	/** Es la persona de esta máquina. */
	bool IsLocalHuman() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void ClientInitialize(AController* C) override;
	/** Nombre y equipo elegidos en la máquina del jugador. */
	UFUNCTION(Server, Reliable)
	void Server_SetProfile(const FString& InName, int16 InCard, const FMW19Loadout& InLoadout, const FMW19OperatorPick& InPick);
	void SetProfile(const FString& InName, int16 InCard, const FMW19Loadout& InLoadout, const FMW19OperatorPick& InPick);
	static FString GetLocalName();
	static int16 GetLocalCard();
	static void SetLocalProfile(const FString& Name, int16 InCard);
	/** En la máquina del jugador: manda de nuevo lo guardado (nombre, tarjeta y armamento). El armamento vale desde la próxima aparición. */
	void SendProfile();

	/** Con qué operador va a aparecer: lo decide el servidor y las demás máquinas ya lo van cargando. */
	UPROPERTY(ReplicatedUsing = OnRep_Operator) TObjectPtr<UMW19OperatorDataAsset> Operator;
	UFUNCTION() void OnRep_Operator();
	/** Servidor: elige el operador según el equipo (con aspecto al azar, otro en cada aparición). */
	void PickOperator();

	// ---- Solo servidor ----
	UPROPERTY(Transient) FMW19Loadout Loadout;
	UPROPERTY(Transient) FMW19OperatorPick Pick;
	bool bProfileReady = false;
	double JoinTime = 0.0;
	/** Cuándo mató por última vez y cuántas lleva encadenadas (menos de 4 s entre una y otra). */
	double LastKillTime = -100.0;
	int32 Chain = 0;
	/** Muertes seguidas sin matar. */
	int32 DeathStreak = 0;
	/** Tiros hechos y balas que dieron: puntería (cg_matchStats). */
	int32 Shots = 0, BulletHits = 0;
	TWeakObjectPtr<AMW19PlayerState> LastKiller;	// el que lo mató la última vez: matarlo es la revancha
	FVector LastDeath = FVector::ZeroVector, LastKillerAt = FVector::ZeroVector, LastSpawn = FVector::ZeroVector;
	double LastDeathTime = -100.0;
	void ResetMatch();
	void Changed() { ForceNetUpdate(); }
};

UCLASS()
class KEEPER_API AMW19GameState : public AGameStateBase
{
	GENERATED_BODY()
public:
	UPROPERTY(Replicated) EMW19Mode Mode = EMW19Mode::Practice;
	UPROPERTY(ReplicatedUsing = OnRep_Phase) EMW19Phase Phase = EMW19Phase::Playing;
	UPROPERTY(Replicated) EMW19EndReason EndReason = EMW19EndReason::None;
	UPROPERTY(Replicated) int32 TeamScore[2];
	UPROPERTY(Replicated) int32 ScoreLimit = 0;
	/** Hora del servidor en que termina la fase (0 = no termina sola). */
	UPROPERTY(Replicated) float PhaseEnd = 0.f;
	/** Ganador: equipo (NoTeam = empate) o jugador. */
	UPROPERTY(Replicated) uint8 WinnerTeam = AMW19PlayerState::NoTeam;
	UPROPERTY(Replicated) TObjectPtr<AMW19PlayerState> Winner;
	/** Lugar de juego (cm). Vacío = todo el mapa. */
	UPROPERTY(Replicated) FVector AreaMin = FVector::ZeroVector;
	UPROPERTY(Replicated) FVector AreaMax = FVector::ZeroVector;

	AMW19GameState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	static AMW19GameState* Get(const UObject* WorldContext);
	bool IsMatch() const { return Mode != EMW19Mode::Practice; }
	bool IsTeamMode() const { return Mode == EMW19Mode::TeamDeathmatch; }
	/** Nadie se mueve ni dispara: cuenta regresiva y final. */
	bool IsFrozen() const { return IsMatch() && Phase != EMW19Phase::Playing; }
	/** Contra ese se puede disparar. Fuera de una partida, contra todos. */
	static bool AreEnemies(const AActor* A, const AActor* B);
	static bool AreEnemies(const APlayerState* A, const APlayerState* B);
	/** Segundos que le quedan a la fase. */
	float GetTimeLeft() const;
	/** Segundos desde que esta máquina se enteró de la fase (animaciones de los carteles). */
	float GetPhaseTime() const;
	/** De mayor a menor: bajas en todos contra todos, puntos en equipos. Team = NoTeam: todos. */
	TArray<AMW19PlayerState*> GetRanking(uint8 Team = AMW19PlayerState::NoTeam) const;
	/** 1 = primero (todos contra todos). */
	int32 GetRank(const AMW19PlayerState* P) const;
	/** Ganó el jugador (en todos contra todos, los tres primeros). */
	bool IsWinner(const AMW19PlayerState* P) const;
	static const TCHAR* TeamName(uint8 Team) { return Team == 0 ? TEXT("COALICIÓN") : TEXT("LEALTAD"); }
	const TCHAR* GetModeName() const;

	void SetPhase(EMW19Phase P, float Seconds);
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Kill(const FMW19KillEvent& E);
	/** Las últimas bajas, en esta máquina, y cuántas llegaron en total. */
	UPROPERTY(Transient) TArray<FMW19KillEvent> Feed;
	int32 FeedCount = 0;

private:
	UFUNCTION() void OnRep_Phase();
	float PhaseSince = 0.f;
	float NormalGCTime = 0.f;
};

/** Zona de juego de un mapa (cm). */
USTRUCT()
struct FMW19PlayArea
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "MW19") FString Map;
	UPROPERTY(EditAnywhere, Category = "MW19") FVector Center = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "MW19") FVector Extent = FVector(4000.f, 4000.f, 1500.f);
};

/** Un lugar donde aparecer. */
struct FMW19SpawnPoint
{
	FVector Feet = FVector::ZeroVector;
	float Yaw = 0.f;
	double LastUsed = -100.0;
	uint8 LastTeam = AMW19PlayerState::NoTeam;
	TWeakObjectPtr<AMW19PlayerState> LastUser;
	/** Cuándo lo vio por última vez alguien de cada equipo (todos contra todos: cualquiera, en el 0). */
	double Seen[2] = { -100.0, -100.0 };
};

UCLASS(Config = Game)
class KEEPER_API AMW19GameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AMW19GameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void PostLogin(APlayerController* PC) override;
	virtual void Logout(AController* C) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* PC) override;
	virtual void RestartPlayer(AController* C) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* C, const FTransform& Where) override;

	static AMW19GameMode* Get(const UObject* WorldContext);
	bool IsMatch() const { return Mode != EMW19Mode::Practice; }
	bool IsPlaying() const;
	/** Se puede reaparecer (la partida no terminó). */
	bool CanRespawn() const;
	int32 GetBotSkill() const { return BotSkill; }

	/** Murió un personaje (antes de soltar el cuerpo). KillerPlayer es quien hizo el daño aunque ya no tenga cuerpo. */
	void NotifyDeath(AMW19Character* Victim, const FMW19KillInfo& Kill, AMW19PlayerState* KillerPlayer);
	/** Ruido que oyen los bots: disparos, explosiones. */
	void NotifyNoise(const FVector& Where, AActor* Maker, float ReachCm);
	/** Otra partida igual, sin cargar el mapa de nuevo. */
	void Rematch();
	/** Cambia de lugar al jugador con un bot del otro equipo. Falso si no se puede (quedarían más de un lado). */
	bool ChangeTeam(APlayerController* PC);
	/** Lugares donde pasó algo hace poco (tiros, muertes): adonde va la mitad de las veces un bot. */
	struct FHotSpot { FVector Where; double Time; };
	const TArray<FHotSpot>& GetHotSpots() const { return HotSpots; }
	/** Puntos caminables de la zona, todos unidos entre sí. */
	const TArray<FVector>& GetRoamPoints() const { return RoamPoints; }
	const TArray<FMW19SpawnPoint>& GetSpawnPoints() const { return SpawnPoints; }
	FBox GetPlayBox() const { return PlayBox; }
	void DrawSpawnDebug(float Seconds) const;

	/** Zonas de juego por mapa. Un mapa que no está acá usa 40 m alrededor de su primer PlayerStart. */
	UPROPERTY(Config) TArray<FMW19PlayArea> PlayAreas;

protected:
	EMW19Mode Mode = EMW19Mode::Practice;
	int32 WantedPlayers = 12, BotSkill = 1, ScoreLimit = 75;
	float TimeLimit = 600.f, PrematchTime = 5.f;
	bool bFirstBlood = false, bReady = false;
	double LoadStart = 0.0, NextBotCheck = 0.0;
	FString MapShortName;

	UPROPERTY(Transient) TArray<TObjectPtr<AMW19BotController>> Bots;
	UPROPERTY(Transient) TObjectPtr<ANavMeshBoundsVolume> NavArea;
	FBox PlayBox = FBox(ForceInit);
	TArray<FVector> RoamPoints;
	TArray<FMW19SpawnPoint> SpawnPoints;
	/** Puestos de salida de cada equipo. */
	TArray<FTransform> StartSpots[2];
	int32 NextStart[2] = { 0, 0 };
	TArray<FHotSpot> HotSpots;
	int32 SightCursor = 0;

	AMW19GameState* MatchState() const;
	void TickMatch(float DeltaTime);
	void BeginPrematch();
	void EndMatch(EMW19EndReason Reason);
	void AddTeamScore(uint8 Team, int32 N);
	void CheckScoreLimit();
	/** Al que se va de la zona de juego se le termina el tiempo (outofbounds.gsc). */
	void TickBounds();
	void AssignTeam(AMW19PlayerState* P);
	void FillBots();
	AMW19BotController* AddBot();
	FString PickBotName() const;
	uint32 FindMedals(const AMW19Character* Victim, AMW19PlayerState* V, const AMW19Character* Killer, AMW19PlayerState* K, const FMW19KillInfo& Info);

	// MW19MatchSpawns.cpp
	void BeginNavigation();
	bool IsNavigationReady() const;
	void BuildSpawnPoints();
	void TickSpawnSight();
	bool ChooseSpawn(AController* C, FTransform& Out);
	float ScoreSpawn(const FMW19SpawnPoint& P, const AMW19PlayerState* Who, TConstArrayView<FVector> Danger, int32& OutBucket) const;
};
