// MW19Match.cpp
// Reglas de la partida. Dónde aparece cada uno está en MW19MatchSpawns.cpp; los bots, en MW19Bot.cpp; lo que se ve, en MW19HUDMatch.cpp.
#include "MW19Match.h"
#include "MW19PlayerController.h"
#include "Engine/DamageEvents.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "keeper.h"
#include "MW19Bot.h"
#include "MW19Character.h"
#include "MW19Equipment.h"
#include "MW19Grenade.h"
#include "MW19HUD.h"
#include "MW19WeaponPickup.h"
#include "WeaponReceiverDataAsset.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** Puntos por baja (125: video 2026-12-26 21-04-33, un duelo por equipos) y por medalla (25: primera sangre y a quemarropa en los dos videos). */
	constexpr int32 KillPoints = 125, MedalPoints = 25;
	/** Ayuda: base, y con cuánto daño vale doble y triple (damage.gsc). */
	constexpr int32 AssistBase = 20;
	constexpr float AssistDouble = 35.f, AssistTriple = 70.f;
	/** events.gsc: a quemarropa 96 unidades; vengador 1,5 s; defensor 1,75 s; bajas encadenadas 4 s. */
	constexpr float PointBlankCm = 96.f * 2.54f, AvengerTime = 1.5f, DefenderTime = 1.75f, ChainTime = 4.f;
	/** Cuánto duran el cartel del final y la tabla (gamelogic.gsc: roundenddelay 6 s con la última cámara de muerte, que acá no hay). */
	constexpr float EndedTime = 4.5f, ResultsTime = 12.f;
	/** Fuera de la zona: segundos hasta morir (el script da 3, con los bordes puestos a mano; acá la zona es un recorte de un mapa grande) y por cuánto
	 *  se acuerda de lo que quedaba si uno entra y vuelve a salir (outofbounds.gsc: 3). */
	constexpr float BoundsTime = 5.f, BoundsMemory = 3.f, BoundsSlackCm = 100.f;
	/** Tope para armar el mapa de navegación: pasado esto se juega con lo que haya. */
	constexpr double MaxLoadTime = 45.0;

	float LongshotCm(EMW19WeaponClass C)
	{
		switch (C)
		{
		case EMW19WeaponClass::SMG: return 1200.f * 2.54f;
		case EMW19WeaponClass::Shotgun: return 500.f * 2.54f;
		case EMW19WeaponClass::Sniper: return 2000.f * 2.54f;
		default: return 1500.f * 2.54f;
		}
	}

	const APlayerState* StateOf(const AActor* A)
	{
		if (const APawn* P = Cast<APawn>(A)) return P->GetPlayerState();
		if (const AController* C = Cast<AController>(A)) return C->PlayerState;
		return Cast<APlayerState>(A);
	}
}

TConstArrayView<MW19Medal::FInfo> MW19Medal::All()
{
	static const FInfo L[] = {
		{ FirstBlood, TEXT("PRIMERA SANGRE") }, { Multi, TEXT("MULTIBAJA") }, { Quad, TEXT("BAJA CUÁDRUPLE") }, { Triple, TEXT("BAJA TRIPLE") }, { Double, TEXT("BAJA DOBLE") },
		{ Headshot, TEXT("DISPARO A LA CABEZA") }, { OneShot, TEXT("DE UN DISPARO") }, { Longshot, TEXT("DISPARO LEJANO") }, { PointBlank, TEXT("A QUEMARROPA") },
		{ Backstab, TEXT("POR LA ESPALDA") }, { ThrowingKnife, TEXT("CUCHILLO ARROJADIZO") }, { GunButt, TEXT("CULATAZO") }, { Fists, TEXT("A PUÑO LIMPIO") },
		{ SlideKill, TEXT("BAJA DESLIZÁNDOTE") }, { Stunned, TEXT("ENEMIGO ATURDIDO") }, { Revenge, TEXT("REVANCHA") }, { Avenger, TEXT("VENGADOR") },
		{ Defender, TEXT("DEFENSOR") }, { Buzzkill, TEXT("AGUAFIESTAS") }, { Comeback, TEXT("REMONTADA") }, { LowHealth, TEXT("AL LÍMITE") }, { Posthumous, TEXT("PÓSTUMA") } };
	return L;
}

// ---------------- Jugador ----------------
AMW19PlayerState::AMW19PlayerState()
{
	SetNetUpdateFrequency(4.f);
}

void AMW19PlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMW19PlayerState, Team);
	DOREPLIFETIME(AMW19PlayerState, Kills);
	DOREPLIFETIME(AMW19PlayerState, Deaths);
	DOREPLIFETIME(AMW19PlayerState, Assists);
	DOREPLIFETIME(AMW19PlayerState, Streak);
	DOREPLIFETIME(AMW19PlayerState, Card);
	DOREPLIFETIME(AMW19PlayerState, Operator);
}

bool AMW19PlayerState::IsLocalHuman() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC && PC->IsLocalController();
}

FString AMW19PlayerState::GetLocalName()
{
	FString N;
	if (!GConfig->GetString(TEXT("MW19.Perfil"), TEXT("Nombre"), N, GGameUserSettingsIni) || N.TrimStartAndEnd().IsEmpty()) N = FPlatformProcess::UserName(false);
	N = N.TrimStartAndEnd().Left(16);
	return N.IsEmpty() ? TEXT("Jugador") : N;
}

// Las que importa Scripts/ui_stage.py.
TConstArrayView<int16> AMW19PlayerState::AllCards()
{
	static const int16 L[] = { 34, 35, 37, 44, 48, 54, 63, 116, 155, 156, 159, 160, 161, 162, 163, 166, 209, 214, 252, 253, 256, 453, 454, 455, 456, 458 };
	return L;
}

int16 AMW19PlayerState::GetLocalCard()
{
	int32 N = 160;
	GConfig->GetInt(TEXT("MW19.Perfil"), TEXT("Tarjeta"), N, GGameUserSettingsIni);
	return AllCards().Contains(static_cast<int16>(N)) ? static_cast<int16>(N) : 0;
}

void AMW19PlayerState::SetLocalProfile(const FString& Name, int16 InCard)
{
	const FString N = Name.TrimStartAndEnd().Left(16);
	if (!N.IsEmpty()) GConfig->SetString(TEXT("MW19.Perfil"), TEXT("Nombre"), *N, GGameUserSettingsIni);
	GConfig->SetInt(TEXT("MW19.Perfil"), TEXT("Tarjeta"), InCard, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AMW19PlayerState::SendProfile()
{
	Server_SetProfile(GetLocalName(), GetLocalCard(), FMW19Loadout::FromSettings(), FMW19OperatorPick::FromSettings());
}

void AMW19PlayerState::ClientInitialize(AController* C)
{
	Super::ClientInitialize(C);
	if (const APlayerController* PC = Cast<APlayerController>(C); PC && PC->IsLocalController()) Server_SetProfile(GetLocalName(), GetLocalCard(), FMW19Loadout::FromSettings(), FMW19OperatorPick::FromSettings());
}

void AMW19PlayerState::OnRep_Operator()
{
	if (Operator) Operator->Preload();
}

void AMW19PlayerState::PickOperator()
{
	UMW19OperatorDataAsset* O = Pick.For(Team);
	if (O == Operator) return;
	Operator = O;
	OnRep_Operator();
	Changed();
}

void AMW19PlayerState::Server_SetProfile_Implementation(const FString& InName, int16 InCard, const FMW19Loadout& InLoadout, const FMW19OperatorPick& InPick)
{
	// En la práctica se aparece con las armas del personaje hasta que la persona elige otras (Server_SetLoadout).
	const AMW19GameState* G = AMW19GameState::Get(this);
	SetProfile(InName, InCard, G && G->IsMatch() ? InLoadout : FMW19Loadout(Loadout), InPick);
}

void AMW19PlayerState::SetProfile(const FString& InName, int16 InCard, const FMW19Loadout& InLoadout, const FMW19OperatorPick& InPick)
{
	Pick = InPick;
	Pick.Sanitize();
	PickOperator();
	Card = AllCards().Contains(InCard) ? InCard : 0;
	const FString N = InName.TrimStartAndEnd().Left(16);
	if (!N.IsEmpty())
	{
		// Dos con el mismo nombre: el segundo lleva un número.
		FString Free = N;
		const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
		auto Taken = [this, GS](const FString& X) { return GS && GS->PlayerArray.ContainsByPredicate([this, &X](const APlayerState* O) { return O && O != this && O->GetPlayerName().Equals(X, ESearchCase::IgnoreCase); }); };
		for (int32 i = 2; i < 30 && Taken(Free); ++i) Free = FString::Printf(TEXT("%s (%d)"), *N, i);
		SetPlayerName(Free);
	}
	Loadout = InLoadout;
	Loadout.Sanitize();
	bProfileReady = true;
	Changed();
	UE_LOG(LogKeeper, Display, TEXT("[MATCH] %s: %s + %s"), *GetPlayerName(), *GetNameSafe(Loadout.Primary), *GetNameSafe(Loadout.Secondary));
}

void AMW19PlayerState::ResetMatch()
{
	Kills = Deaths = Assists = Streak = Chain = DeathStreak = Shots = BulletHits = 0;
	SetScore(0.f);
	LastKillTime = LastDeathTime = -100.0;
	LastKiller = nullptr;
	LastDeath = LastKillerAt = LastSpawn = FVector::ZeroVector;
	Changed();
}

static FAutoConsoleCommandWithWorldAndArgs GNameCommand(TEXT("cg_name"), TEXT("Tu nombre en la partida (queda guardado): cg_name <nombre>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (Args.Num() == 0) return;
		AMW19PlayerState::SetLocalProfile(FString::Join(Args, TEXT(" ")), AMW19PlayerState::GetLocalCard());
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (AMW19PlayerState* S = PC ? PC->GetPlayerState<AMW19PlayerState>() : nullptr) S->SendProfile();
	}));

// ---------------- Estado de la partida ----------------
AMW19GameState::AMW19GameState()
{
	TeamScore[0] = TeamScore[1] = 0;
	SetNetUpdateFrequency(10.f);
}

void AMW19GameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMW19GameState, Mode);
	DOREPLIFETIME(AMW19GameState, Phase);
	DOREPLIFETIME(AMW19GameState, EndReason);
	DOREPLIFETIME(AMW19GameState, TeamScore);
	DOREPLIFETIME(AMW19GameState, ScoreLimit);
	DOREPLIFETIME(AMW19GameState, PhaseEnd);
	DOREPLIFETIME(AMW19GameState, WinnerTeam);
	DOREPLIFETIME(AMW19GameState, Winner);
	DOREPLIFETIME(AMW19GameState, AreaMin);
	DOREPLIFETIME(AMW19GameState, AreaMax);
}

// La basura de objetos se junta en cada reaparición, con la pantalla en negro (AMW19Character::PawnClientRestart): la pasada automática del motor, cada
// 61 s, es un tirón de ~0,1 s en cualquier momento. Queda solo por si alguien pasa diez minutos sin morir.
void AMW19GameState::BeginPlay()
{
	Super::BeginPlay();
	IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("gc.TimeBetweenPurgingPendingKillObjects"));
	if (!V || !GetWorld()->IsGameWorld()) return;
	NormalGCTime = V->GetFloat();
	V->Set(600.f, ECVF_SetByCode);
}

void AMW19GameState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("gc.TimeBetweenPurgingPendingKillObjects"));
	if (V && NormalGCTime > 0.f) V->Set(NormalGCTime, ECVF_SetByCode);
	Super::EndPlay(EndPlayReason);
}

AMW19GameState* AMW19GameState::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetGameState<AMW19GameState>() : nullptr;
}

bool AMW19GameState::AreEnemies(const APlayerState* A, const APlayerState* B)
{
	if (A && A == B) return false;
	const AMW19PlayerState* P = Cast<AMW19PlayerState>(A);
	const AMW19PlayerState* Q = Cast<AMW19PlayerState>(B);
	return !P || !Q || P->Team == AMW19PlayerState::NoTeam || P->Team != Q->Team;
}

bool AMW19GameState::AreEnemies(const AActor* A, const AActor* B)
{
	return A != B && AreEnemies(StateOf(A), StateOf(B));
}

float AMW19GameState::GetTimeLeft() const
{
	return PhaseEnd > 0.f ? FMath::Max(PhaseEnd - static_cast<float>(GetServerWorldTimeSeconds()), 0.f) : 0.f;
}

float AMW19GameState::GetPhaseTime() const
{
	return GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds()) - PhaseSince : 0.f;
}

const TCHAR* AMW19GameState::GetModeName() const
{
	return Mode == EMW19Mode::TeamDeathmatch ? TEXT("DUELO POR EQUIPOS") : Mode == EMW19Mode::FreeForAll ? TEXT("TODOS CONTRA TODOS") : TEXT("PRÁCTICA");
}

TArray<AMW19PlayerState*> AMW19GameState::GetRanking(uint8 Team) const
{
	TArray<AMW19PlayerState*> L;
	for (APlayerState* P : PlayerArray)
	{
		AMW19PlayerState* M = Cast<AMW19PlayerState>(P);
		if (M && !M->IsOnlyASpectator() && (Team == AMW19PlayerState::NoTeam || M->Team == Team)) L.Add(M);
	}
	const bool bTeams = IsTeamMode();
	L.Sort([bTeams](const AMW19PlayerState& A, const AMW19PlayerState& B)
	{
		if (bTeams && A.GetPoints() != B.GetPoints()) return A.GetPoints() > B.GetPoints();
		if (A.Kills != B.Kills) return A.Kills > B.Kills;
		if (A.Deaths != B.Deaths) return A.Deaths < B.Deaths;
		return A.GetPlayerId() < B.GetPlayerId();
	});
	return L;
}

int32 AMW19GameState::GetRank(const AMW19PlayerState* P) const
{
	return GetRanking().IndexOfByKey(P) + 1;
}

bool AMW19GameState::IsWinner(const AMW19PlayerState* P) const
{
	if (!P) return false;
	if (IsTeamMode()) return WinnerTeam != AMW19PlayerState::NoTeam && P->Team == WinnerTeam;
	const int32 Rank = GetRank(P);
	return Rank == 1 || (Rank <= 3 && PlayerArray.Num() >= 6 && P->Kills > 0);
}

void AMW19GameState::SetPhase(EMW19Phase P, float Seconds)
{
	Phase = P;
	PhaseEnd = Seconds > 0.f ? static_cast<float>(GetServerWorldTimeSeconds()) + Seconds : 0.f;
	ForceNetUpdate();
	OnRep_Phase();
}

void AMW19GameState::OnRep_Phase()
{
	PhaseSince = GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds()) : 0.f;
	if (Phase == EMW19Phase::Prematch || Phase == EMW19Phase::Loading) Feed.Reset();
	UE_LOG(LogKeeper, Display, TEXT("[MATCH] fase %s"), *StaticEnum<EMW19Phase>()->GetNameStringByValue((int64)Phase));
}

void AMW19GameState::Multicast_Kill_Implementation(const FMW19KillEvent& E)
{
	++FeedCount;
	FMW19KillEvent& K = Feed.Add_GetRef(E);
	K.Time = GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds()) : 0.f;
	if (Feed.Num() > 16) Feed.RemoveAt(0);
	UE_LOG(LogKeeper, Display, TEXT("[MATCH] %s mata a %s con %s: +%d, medallas %x, %d.ª de esta vida, ayudas %d"), E.Killer ? *E.Killer->GetPlayerName() : TEXT("(nadie)"),
		E.Victim ? *E.Victim->GetPlayerName() : TEXT("?"), *GetNameSafe(E.Weapon), E.Points, E.Medals, E.LifeKills, E.Assists.Num());
}

// ---------------- Reglas ----------------
AMW19GameMode::AMW19GameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	GameStateClass = AMW19GameState::StaticClass();
	PlayerStateClass = AMW19PlayerState::StaticClass();
	HUDClass = AMW19HUD::StaticClass();
	PlayerControllerClass = AMW19PlayerController::StaticClass();
}

AMW19GameMode* AMW19GameMode::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetAuthGameMode<AMW19GameMode>() : nullptr;
}

AMW19GameState* AMW19GameMode::MatchState() const { return GetGameState<AMW19GameState>(); }
bool AMW19GameMode::IsPlaying() const { const AMW19GameState* G = MatchState(); return !IsMatch() || (G && G->Phase == EMW19Phase::Playing); }
bool AMW19GameMode::CanRespawn() const { const AMW19GameState* G = MatchState(); return !IsMatch() || (G && (G->Phase == EMW19Phase::Playing || G->Phase == EMW19Phase::Prematch)); }

void AMW19GameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	MapShortName = FPackageName::GetShortName(MapName);
	const FString M = UGameplayStatics::ParseOption(Options, TEXT("mode")).ToLower();
	Mode = M == TEXT("tdm") ? EMW19Mode::TeamDeathmatch : M == TEXT("ffa") ? EMW19Mode::FreeForAll : EMW19Mode::Practice;
	if (!IsMatch()) return;
	auto Num = [&Options](const TCHAR* Key, float Default)
	{
		const FString V = UGameplayStatics::ParseOption(Options, Key);
		return V.IsEmpty() ? Default : FCString::Atof(*V);
	};
	const bool bTeams = Mode == EMW19Mode::TeamDeathmatch;
	WantedPlayers = FMath::Clamp(FMath::RoundToInt(Num(TEXT("players"), bTeams ? 12.f : 8.f)), 1, 24);
	BotSkill = FMath::Clamp(FMath::RoundToInt(Num(TEXT("diff"), 1.f)), 0, 3);
	ScoreLimit = FMath::Max(FMath::RoundToInt(Num(TEXT("score"), bTeams ? 75.f : 30.f)), 0);
	TimeLimit = FMath::Max(Num(TEXT("time"), 600.f), 0.f);
	PrematchTime = FMath::Max(Num(TEXT("pre"), 5.f), 1.f);
	UE_LOG(LogKeeper, Display, TEXT("[MATCH] %s en %s: %d jugadores, dificultad %d, a %d, %.0f s"), bTeams ? TEXT("duelo por equipos") : TEXT("todos contra todos"), *MapShortName, WantedPlayers, BotSkill,
		ScoreLimit, TimeLimit);
}

void AMW19GameMode::InitGameState()
{
	Super::InitGameState();
	if (AMW19GameState* G = MatchState())
	{
		G->Mode = Mode;
		G->ScoreLimit = IsMatch() ? ScoreLimit : 0;
		G->Phase = IsMatch() ? EMW19Phase::Loading : EMW19Phase::Playing;
	}
}

void AMW19GameMode::StartPlay()
{
	Super::StartPlay();
	if (!IsMatch()) return;
	LoadStart = FPlatformTime::Seconds();
	BeginNavigation();
}

void AMW19GameMode::PostLogin(APlayerController* PC)
{
	if (AMW19PlayerState* P = PC ? PC->GetPlayerState<AMW19PlayerState>() : nullptr)
	{
		P->JoinTime = GetWorld()->GetTimeSeconds();
		if (PC->IsLocalController()) P->SetProfile(AMW19PlayerState::GetLocalName(), AMW19PlayerState::GetLocalCard(), IsMatch() ? FMW19Loadout::FromSettings() : FMW19Loadout(), FMW19OperatorPick::FromSettings());
		if (IsMatch()) AssignTeam(P);
	}
	Super::PostLogin(PC);
	NextBotCheck = 0.0;
}

void AMW19GameMode::Logout(AController* C)
{
	Super::Logout(C);
	NextBotCheck = 0.0;
}

void AMW19GameMode::HandleStartingNewPlayer_Implementation(APlayerController* PC)
{
	// En una partida aparecen todos juntos cuando el mapa está listo (TickMatch).
	if (!IsMatch()) Super::HandleStartingNewPlayer_Implementation(PC);
}

void AMW19GameMode::AssignTeam(AMW19PlayerState* P)
{
	if (!P) return;
	if (Mode != EMW19Mode::TeamDeathmatch) { P->Team = AMW19PlayerState::NoTeam; return; }
	int32 N[2] = { 0, 0 }, Humans[2] = { 0, 0 };
	for (const APlayerState* O : GameState->PlayerArray)
	{
		const AMW19PlayerState* M = Cast<AMW19PlayerState>(O);
		if (!M || M == P || M->Team > 1) continue;
		++N[M->Team];
		if (!M->IsABot()) ++Humans[M->Team];
	}
	// Las personas se reparten entre ellas (los bots se acomodan después); los bots van adonde falte gente.
	P->Team = P->IsABot() ? (N[1] < N[0] ? 1 : 0) : (Humans[1] < Humans[0] ? 1 : 0);
	P->Changed();
}

bool AMW19GameMode::ChangeTeam(APlayerController* PC)
{
	const AMW19GameState* G = MatchState();
	AMW19PlayerState* Me = PC ? PC->GetPlayerState<AMW19PlayerState>() : nullptr;
	if (!Me || Me->Team > 1 || !G->IsTeamMode() || (G->Phase != EMW19Phase::Prematch && G->Phase != EMW19Phase::Playing)) return false;
	const uint8 From = Me->Team, To = 1 - From;
	int32 N[2] = { 0, 0 };
	AMW19PlayerState* Swap = nullptr;		// el bot que menos bajas lleva
	for (APlayerState* O : GameState->PlayerArray)
	{
		AMW19PlayerState* M = Cast<AMW19PlayerState>(O);
		if (!M || M->Team > 1) continue;
		++N[M->Team];
		if (M->Team == To && M->IsABot() && (!Swap || M->Kills < Swap->Kills)) Swap = M;
	}
	if (!Swap && N[To] >= N[From]) return false;
	auto Move = [this](AMW19PlayerState* P, uint8 Team)
	{
		P->Team = Team;
		P->Changed();
		AController* C = P->GetOwningController();
		APawn* Body = C ? C->GetPawn() : nullptr;
		if (!Body) return;
		C->UnPossess();
		Body->Destroy();
		RestartPlayer(C);
	};
	Move(Me, To);
	if (Swap) Move(Swap, From);
	UE_LOG(LogKeeper, Display, TEXT("[MATCH] %s pasa a %s%s"), *Me->GetPlayerName(), AMW19GameState::TeamName(To), Swap ? *FString::Printf(TEXT(" y %s a %s"), *Swap->GetPlayerName(), AMW19GameState::TeamName(From)) : TEXT(""));
	return true;
}

FString AMW19GameMode::PickBotName() const
{
	static const TCHAR* Names[] = { TEXT("Kovač"), TEXT("Rourke"), TEXT("Vega"), TEXT("Haskell"), TEXT("Okafor"), TEXT("Lindqvist"), TEXT("Tamura"), TEXT("Bishop"), TEXT("Marek"), TEXT("Sable"),
		TEXT("Dax"), TEXT("Petrov"), TEXT("Quill"), TEXT("Ortega"), TEXT("Brandt"), TEXT("Ishii"), TEXT("Navarro"), TEXT("Pike"), TEXT("Salko"), TEXT("Ferro"), TEXT("Wolff"), TEXT("Reyes"),
		TEXT("Castell"), TEXT("Moro"), TEXT("Halloran"), TEXT("Szabo"), TEXT("Duarte"), TEXT("Renko") };
	TArray<FString> Free;
	for (const TCHAR* N : Names)
	{
		if (!GameState->PlayerArray.ContainsByPredicate([N](const TObjectPtr<APlayerState>& P) { return P && P->GetPlayerName() == N; })) Free.Add(N);
	}
	return Free.Num() ? Free[FMath::RandHelper(Free.Num())] : FString::Printf(TEXT("Recluta %d"), Bots.Num() + 1);
}

AMW19BotController* AMW19GameMode::AddBot()
{
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	AMW19BotController* B = GetWorld()->SpawnActor<AMW19BotController>(AMW19BotController::StaticClass(), FTransform::Identity, P);
	AMW19PlayerState* S = B ? B->GetPlayerState<AMW19PlayerState>() : nullptr;
	if (!S) { if (B) B->Destroy(); return nullptr; }
	S->SetIsABot(true);
	S->SetPlayerName(PickBotName());
	FRandomStream Rand(FMath::Rand());
	S->Loadout = FMW19Loadout::ForBot(Rand);
	S->Card = AMW19PlayerState::AllCards()[GetTypeHash(S->GetPlayerName()) % AMW19PlayerState::AllCards().Num()];
	S->bProfileReady = true;
	AssignTeam(S);
	S->Pick = FMW19OperatorPick::ForBot(Rand);
	S->PickOperator();
	B->SetSkill(BotSkill);
	Bots.Add(B);
	return B;
}

void AMW19GameMode::FillBots()
{
	Bots.RemoveAll([](const TObjectPtr<AMW19BotController>& B) { return !IsValid(B); });
	const int32 Want = FMath::Max(WantedPlayers - GetNumPlayers(), 0);
	while (Bots.Num() < Want && AddBot()) {}
	while (Bots.Num() > Want)
	{
		// Se va uno del equipo que tiene más.
		int32 N[2] = { 0, 0 };
		for (const APlayerState* O : GameState->PlayerArray) if (const AMW19PlayerState* M = Cast<AMW19PlayerState>(O); M && M->Team < 2) ++N[M->Team];
		const uint8 From = N[1] > N[0] ? 1 : 0;
		int32 Pick = Bots.IndexOfByPredicate([From](const TObjectPtr<AMW19BotController>& B) { const AMW19PlayerState* S = B->GetPlayerState<AMW19PlayerState>(); return S && S->Team == From; });
		if (Pick == INDEX_NONE) Pick = Bots.Num() - 1;
		AMW19BotController* B = Bots[Pick];
		Bots.RemoveAt(Pick);
		if (APawn* Body = B->GetPawn()) Body->Destroy();
		B->Destroy();
	}
}

void AMW19GameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (IsMatch() && MatchState()) TickMatch(DeltaTime);
}

void AMW19GameMode::TickMatch(float DeltaTime)
{
	AMW19GameState* G = MatchState();
	const double Now = GetWorld()->GetTimeSeconds();
	if (G->Phase == EMW19Phase::Loading)
	{
		// Los assets del personaje se cargan acá, con la pantalla de carga puesta, y no al aparecer el primero.
		AMW19Character::PreloadGameplayAssets();
		const double Waited = FPlatformTime::Seconds() - LoadStart;
		FillBots();
		// También los cuerpos con los que se va a jugar: cada operador son cientos de MB de texturas y mallas.
		const bool bDressed = !GameState->PlayerArray.ContainsByPredicate([](const TObjectPtr<APlayerState>& P) { const AMW19PlayerState* M = Cast<AMW19PlayerState>(P); return M && M->Operator && !M->Operator->IsReady(); });
		if (GetWorld()->GetTimeSeconds() < 0.5 || ((!IsNavigationReady() || !bDressed) && Waited < MaxLoadTime)) return;
		BuildSpawnPoints();
		UE_LOG(LogKeeper, Display, TEXT("[MATCH] mapa listo en %.1f s: %d puntos caminables, %d apariciones"), Waited, RoamPoints.Num(), SpawnPoints.Num());
		BeginPrematch();
		return;
	}
	if (G->Phase == EMW19Phase::Prematch || G->Phase == EMW19Phase::Playing)
	{
		if (Now >= NextBotCheck) { NextBotCheck = Now + 1.0; FillBots(); }
		// De a uno por cuadro: armar un personaje con sus armas cuesta unos milisegundos.
		for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
		{
			AController* C = It->Get();
			const AMW19PlayerState* P = C && !C->GetPawn() ? C->GetPlayerState<AMW19PlayerState>() : nullptr;
			if (!P || (!P->bProfileReady && Now - P->JoinTime < 30.0)) continue;		// un cliente manda su perfil cuando terminó de cargar
			RestartPlayer(C);
			if (C->GetPawn()) break;
		}
		TickSpawnSight();
		HotSpots.RemoveAll([Now](const FHotSpot& H) { return Now - H.Time > 20.0; });
	}
	if (G->Phase == EMW19Phase::Playing) TickBounds();
	switch (G->Phase)
	{
	case EMW19Phase::Prematch: if (G->GetTimeLeft() <= 0.f) G->SetPhase(EMW19Phase::Playing, TimeLimit); break;
	case EMW19Phase::Playing: if (TimeLimit > 0.f && G->GetTimeLeft() <= 0.f) EndMatch(EMW19EndReason::Time); break;
	case EMW19Phase::Ended: if (G->GetTimeLeft() <= 0.f) G->SetPhase(EMW19Phase::Results, ResultsTime); break;
	case EMW19Phase::Results: if (G->GetTimeLeft() <= 0.f) Rematch(); break;
	default: break;
	}
}

void AMW19GameMode::TickBounds()
{
	const float Now = static_cast<float>(MatchState()->GetServerWorldTimeSeconds());
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		AMW19Character* C = *It;
		const FVector P = C->GetActorLocation();
		// De los costados y de abajo: subirse a un techo no es irse.
		const bool bOut = !C->IsDead() && (P.X < PlayBox.Min.X - BoundsSlackCm || P.X > PlayBox.Max.X + BoundsSlackCm || P.Y < PlayBox.Min.Y - BoundsSlackCm || P.Y > PlayBox.Max.Y + BoundsSlackCm || P.Z < PlayBox.Min.Z);
		if (!bOut)
		{
			if (C->OutOfBoundsEnd <= 0.f) continue;
			C->OutOfBoundsLeft = FMath::Max(C->OutOfBoundsEnd - Now, 0.f);
			C->OutOfBoundsBack = Now;
			C->OutOfBoundsEnd = 0.f;
		}
		else if (C->OutOfBoundsEnd <= 0.f)
		{
			C->OutOfBoundsEnd = Now + (Now - C->OutOfBoundsBack < BoundsMemory ? C->OutOfBoundsLeft : BoundsTime);
			UE_LOG(LogKeeper, Display, TEXT("[MATCH] %s se fue de la zona en %s: le quedan %.1f s"), *GetNameSafe(C->GetPlayerState()), *P.ToCompactString(), C->OutOfBoundsEnd - Now);
		}
		else if (Now >= C->OutOfBoundsEnd) C->TakeDamage(C->MaxHealth * 10.f, FDamageEvent(), nullptr, nullptr);
	}
}

void AMW19GameMode::BeginPrematch()
{
	AMW19GameState* G = MatchState();
	G->TeamScore[0] = G->TeamScore[1] = 0;
	G->WinnerTeam = AMW19PlayerState::NoTeam;
	G->Winner = nullptr;
	G->EndReason = EMW19EndReason::None;
	bFirstBlood = false;
	HotSpots.Reset();
	NextStart[0] = NextStart[1] = 0;
	if (FMath::RandBool()) Swap(StartSpots[0], StartSpots[1]);
	FillBots();
	NextBotCheck = GetWorld()->GetTimeSeconds() + 1.0;
	G->SetPhase(EMW19Phase::Prematch, PrematchTime);
}

void AMW19GameMode::Rematch()
{
	if (!IsMatch() || !HasAuthority()) return;
	auto Clear = [this](UClass* Class)
	{
		TArray<AActor*> L;
		UGameplayStatics::GetAllActorsOfClass(this, Class, L);
		for (AActor* A : L) if (AMW19WeaponPickup* W = Cast<AMW19WeaponPickup>(A); !W || W->bDropped) A->Destroy();
	};
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It) if (It->IsValid() && It->Get()->GetPawn()) It->Get()->UnPossess();
	Clear(AMW19Character::StaticClass());
	Clear(AMW19WeaponPickup::StaticClass());
	Clear(AMW19Grenade::StaticClass());
	for (APlayerState* P : GameState->PlayerArray) if (AMW19PlayerState* M = Cast<AMW19PlayerState>(P)) M->ResetMatch();
	BeginPrematch();
}

void AMW19GameMode::EndMatch(EMW19EndReason Reason)
{
	AMW19GameState* G = MatchState();
	if (!G || G->Phase != EMW19Phase::Playing) return;
	G->EndReason = Reason;
	const TArray<AMW19PlayerState*> Top = G->GetRanking();
	G->Winner = Top.Num() ? Top[0] : nullptr;
	G->WinnerTeam = G->TeamScore[0] == G->TeamScore[1] ? AMW19PlayerState::NoTeam : G->TeamScore[0] > G->TeamScore[1] ? 0 : 1;
	G->SetPhase(EMW19Phase::Ended, EndedTime);
	UE_LOG(LogKeeper, Display, TEXT("[MATCH] termina por %s: %d a %d"), Reason == EMW19EndReason::Score ? TEXT("puntaje") : TEXT("tiempo"), G->TeamScore[0], G->TeamScore[1]);
	for (const AMW19PlayerState* P : Top) UE_LOG(LogKeeper, Display, TEXT("[MATCH]   %-16s equipo %d  %4d puntos  %d/%d/%d"), *P->GetPlayerName(), P->Team, P->GetPoints(), P->Kills, P->Deaths, P->Assists);
}

void AMW19GameMode::RestartPlayer(AController* C)
{
	if (AMW19PlayerState* P = C ? C->GetPlayerState<AMW19PlayerState>() : nullptr) P->PickOperator();		// otro equipo u otro aspecto
	if (!IsMatch()) { Super::RestartPlayer(C); return; }
	if (!C || C->IsPendingKillPending() || C->GetPawn() || !bReady || !CanRespawn()) return;
	FTransform Where;
	if (!ChooseSpawn(C, Where)) return;
	RestartPlayerAtTransform(C, Where);
}

APawn* AMW19GameMode::SpawnDefaultPawnAtTransform_Implementation(AController* C, const FTransform& Where)
{
	const AMW19PlayerState* S = C ? C->GetPlayerState<AMW19PlayerState>() : nullptr;
	if (!IsMatch() && !(S && S->Loadout.IsSet()))
	{
		APawn* Body = Super::SpawnDefaultPawnAtTransform_Implementation(C, Where);
		if (AMW19Character* M = Cast<AMW19Character>(Body); M && S) M->SetOperator(S->Operator);
		return Body;
	}
	FActorSpawnParameters P;
	P.Instigator = GetInstigator();
	P.ObjectFlags |= RF_Transient;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;	// el lugar ya se eligió libre
	// El equipo entra antes de BeginPlay: el personaje se arma una sola vez, ya con sus armas.
	P.CustomPreSpawnInitalization = [S](AActor* A) { if (AMW19Character* M = Cast<AMW19Character>(A); M && S) { M->SetOperator(S->Operator); if (S->Loadout.IsSet()) M->SetSpawnLoadout(S->Loadout); } };
	return GetWorld()->SpawnActor<APawn>(GetDefaultPawnClassForController(C), Where, P);
}

// ---------------- Bajas ----------------
void AMW19GameMode::AddTeamScore(uint8 Team, int32 N)
{
	AMW19GameState* G = MatchState();
	if (Team > 1) return;
	G->TeamScore[Team] += N;
	G->ForceNetUpdate();
}

void AMW19GameMode::CheckScoreLimit()
{
	const AMW19GameState* G = MatchState();
	if (ScoreLimit <= 0 || G->Phase != EMW19Phase::Playing) return;
	if (G->IsTeamMode())
	{
		if (FMath::Max(G->TeamScore[0], G->TeamScore[1]) >= ScoreLimit) EndMatch(EMW19EndReason::Score);
		return;
	}
	const TArray<AMW19PlayerState*> Top = G->GetRanking();
	if (Top.Num() && Top[0]->Kills >= ScoreLimit) EndMatch(EMW19EndReason::Score);
}

uint32 AMW19GameMode::FindMedals(const AMW19Character* Victim, AMW19PlayerState* V, const AMW19Character* Killer, AMW19PlayerState* K, const FMW19KillInfo& I)
{
	using namespace MW19Medal;
	const double Now = GetWorld()->GetTimeSeconds();
	uint32 M = 0;
	if (!bFirstBlood) { bFirstBlood = true; M |= FirstBlood; }
	const UWeaponReceiverDataAsset* Gun = Cast<UWeaponReceiverDataAsset>(I.Weapon);
	const float Cm = FVector::Dist(I.From, Victim->GetPawnViewLocation());
	if (I.Kind == EMW19DamageKind::Bullet)
	{
		if (I.bHeadshot) M |= Headshot;
		if (Cm < PointBlankCm) M |= PointBlank;
		else if (Gun && Cm > LongshotCm(Gun->WeaponClass)) M |= Longshot;
		if (I.Hits == 1 && I.Damage >= Victim->MaxHealth) M |= OneShot;
	}
	else if (I.Kind == EMW19DamageKind::Melee)
	{
		if (Cast<UMW19EquipmentDataAsset>(I.Weapon)) M |= ThrowingKnife;
		else if (Gun && !Gun->IsMelee()) M |= GunButt;
		else if (Gun && Killer && Gun == Killer->GetWeaponSlot(AMW19Character::FistsSlot).Weapon) M |= Fists;
		else if (Killer && FMath::Abs(FRotator::NormalizeAxis(Killer->GetActorRotation().Yaw - Victim->GetActorRotation().Yaw)) < 80.f) M |= Backstab;
	}
	if (Killer && Killer->GetPlayerState() == K)
	{
		if (Killer->IsDead()) M |= Posthumous;
		else
		{
			if (Killer->GetTPAnimState().bSliding && I.Kind == EMW19DamageKind::Bullet) M |= SlideKill;
			if (Killer->Health < Killer->MaxHealth * 0.2f) M |= LowHealth;
		}
	}
	if (Victim->GetFlashView() > 0.1f || Victim->GetStunView() > 0.1f) M |= Stunned;
	if (K->LastKiller.IsValid() && K->LastKiller == V) M |= Revenge;
	if (V->Streak >= 5) M |= Buzzkill;
	if (K->DeathStreak >= 4) M |= Comeback;
	if (Mode == EMW19Mode::TeamDeathmatch)
	{
		if (Now - V->LastKillTime < AvengerTime) M |= Avenger;
		for (FMW19Characters It(GetWorld()); It; ++It)
		{
			const AMW19PlayerState* P = It->GetPlayerState<AMW19PlayerState>();
			if (It->IsDead() || !P || P == K || P->Team != K->Team) continue;
			if (It->GetAttackers().ContainsByPredicate([V, Now](const FMW19Attacker& A) { return A.Player == V && Now - A.Time < DefenderTime; })) { M |= Defender; break; }
		}
	}
	K->Chain = Now - K->LastKillTime < ChainTime ? K->Chain + 1 : 1;
	M |= K->Chain == 2 ? Double : K->Chain == 3 ? Triple : K->Chain == 4 ? Quad : K->Chain > 4 ? Multi : 0;
	return M;
}

void AMW19GameMode::NotifyDeath(AMW19Character* Victim, const FMW19KillInfo& Info, AMW19PlayerState* K)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_NotifyDeath);
	AMW19GameState* G = MatchState();
	AMW19PlayerState* V = Victim ? Victim->GetPlayerState<AMW19PlayerState>() : nullptr;
	if (!IsMatch() || !G || !V || G->Phase != EMW19Phase::Playing) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const AMW19Character* Killer = Cast<AMW19Character>(Info.Killer);
	const bool bKill = K && AMW19GameState::AreEnemies(K, V);

	FMW19KillEvent E;
	E.Victim = V;
	E.Weapon = Info.Weapon;
	E.Kind = Info.Kind;
	E.bHeadshot = Info.bHeadshot;
	if (bKill)
	{
		E.Killer = K;
		E.Medals = FindMedals(Victim, V, Killer, K, Info);
		E.Points = static_cast<uint16>(KillPoints + MedalPoints * FMath::CountBits(E.Medals));
		++K->Kills;
		if (!(E.Medals & MW19Medal::Posthumous)) ++K->Streak;
		E.LifeKills = static_cast<uint8>(FMath::Clamp(K->Streak, 1, 255));
		K->DeathStreak = 0;
		K->LastKillTime = Now;
		if (K->LastKiller == V) K->LastKiller = nullptr;
		K->SetScore(K->GetScore() + E.Points);
		K->Changed();
		if (G->IsTeamMode()) AddTeamScore(K->Team, 1);
	}
	if (G->IsTeamMode())
	{
		for (const FMW19Attacker& A : Victim->GetAttackers())
		{
			AMW19PlayerState* P = Cast<AMW19PlayerState>(A.Player.Get());
			if (!P || P == K || !AMW19GameState::AreEnemies(P, V)) continue;
			const int32 Points = AssistBase * (A.Damage >= AssistTriple ? 3 : A.Damage >= AssistDouble ? 2 : 1);
			++P->Assists;
			P->SetScore(P->GetScore() + Points);
			P->Changed();
			E.Assists.Add(P);
			E.AssistPoints.Add(static_cast<uint8>(Points));
		}
	}
	++V->Deaths;
	V->Streak = V->Chain = 0;
	++V->DeathStreak;
	V->LastKiller = bKill ? K : nullptr;
	V->LastDeath = Victim->GetActorLocation();
	V->LastDeathTime = Now;
	V->LastKillerAt = Killer ? Killer->GetActorLocation() : V->LastDeath;
	V->Changed();
	HotSpots.Add({ V->LastDeath, Now });
	G->Multicast_Kill(E);
	if (bKill)
	{
		const FMW19Attacker* A = Victim->GetAttackers().FindByPredicate([K](const FMW19Attacker& X) { return X.Player == K; });
		UE_LOG(LogKeeper, Display, TEXT("[KILL] %s > %s: a %.1f m, %.2f s del primer golpe al último, había vivido %.1f s"), *K->GetPlayerName(), *V->GetPlayerName(),
			FVector::Dist(Info.From, V->LastDeath) / 100.0, A ? Now - A->FirstTime : 0.0, Victim->GetGameTimeSinceCreation());
	}
	CheckScoreLimit();
}

void AMW19GameMode::NotifyNoise(const FVector& Where, AActor* Maker, float ReachCm)
{
	if (!IsMatch()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	// Un lugar por zona de 8 m: una ráfaga no llena la lista.
	FHotSpot* Near = HotSpots.FindByPredicate([&Where](const FHotSpot& H) { return FVector::DistSquared(H.Where, Where) < FMath::Square(800.f); });
	if (Near) Near->Time = Now;
	else HotSpots.Add({ Where, Now });
	for (AMW19BotController* B : Bots) if (IsValid(B)) B->HearNoise(Where, Maker, ReachCm);
}

static FAutoConsoleCommandWithWorldAndArgs GMatchStatsCommand(TEXT("cg_matchStats"), TEXT("Prueba (servidor): puntería y bajas de cada uno hasta ahora: cg_matchStats [título]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		const AMW19GameState* G = AMW19GameState::Get(W);
		if (!G) return;
		UE_LOG(LogKeeper, Display, TEXT("[STATS] === %s"), Args.Num() ? *Args[0] : TEXT("ahora"));
		for (const AMW19PlayerState* P : G->GetRanking())
			UE_LOG(LogKeeper, Display, TEXT("[STATS] %s %s equipo %d: %d/%d/%d, %d tiros, %d dieron (%.1f %%)"), P->IsABot() ? TEXT("bot") : TEXT("persona"), *P->GetPlayerName(), P->Team, P->Kills, P->Deaths, P->Assists,
				P->Shots, P->BulletHits, P->Shots ? 100.f * P->BulletHits / P->Shots : 0.f);
	}));
