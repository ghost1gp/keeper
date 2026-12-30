// MW19MatchSetup.cpp
#include "MW19MatchSetup.h"
#include "MW19LoadingScreen.h"
#include "MW19UIPaint.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"

TConstArrayView<FMW19MapInfo> FMW19MatchSetup::Maps()
{
	static const FMW19MapInfo All[] = {
		{ TEXT("mp_shipment"), TEXT("/Game/Maps/mp_shipment/mp_shipment"), TEXT("Shipment"), TEXT("Cuatro pilas de contenedores en un puerto y nada más. El mapa más chico y más caótico: se aparece a metros del enemigo."), 12, FVector2D(-855.0, -5000.0), 5600.f },
		{ TEXT("mp_m_king"), TEXT("/Game/Maps/mp_m_king/mp_m_king"), TEXT("King"), TEXT("Un galpón de entrenamiento simétrico: la torre de madera del medio, dos hileras de contenedores a los costados y escaleras en las puntas."), 6, FVector2D(0.0, 0.0), 9000.f },
		{ TEXT("mp_killhouse"), TEXT("/Game/Maps/mp_killhouse/mp_killhouse"), TEXT("Killhouse"), TEXT("Campo de tiro bajo techo: habitaciones de madera y ladrillo en las puntas, vehículos en el centro y líneas largas por los pasillos."), 12, FVector2D(-70.0, -100.0), 9400.f },
		{ TEXT("mp_br_tut"), TEXT("/Game/Maps/mp_br_tut/mp_br_tut"), TEXT("Armistice"), TEXT("Puesto militar abandonado en las montañas: patio de carga, contenedores y edificios de dos plantas. Pasillos cortos y un par de líneas largas."), 12, FVector2D(500.0, 250.0), 18850.f },
		{ TEXT("proto"), TEXT("/Game/proto"), TEXT("Prototipo"), TEXT("El mapa de pruebas: torre, cajas y muros a distintas alturas en un terreno abierto."), 12, FVector2D(-2329.0, 376.0), 10400.f },
	};
	return All;
}

const FMW19MapInfo* FMW19MatchSetup::FindMap(const FString& NameOrPath)
{
	FString Name = FPackageName::GetShortName(NameOrPath);
	Name.RemoveFromStart(TEXT("UEDPIE_0_"));
	for (const FMW19MapInfo& M : Maps()) if (Name.Equals(M.Id, ESearchCase::IgnoreCase)) return &M;
	return nullptr;
}

UTexture2D* FMW19MatchSetup::MapPicture(const FMW19MapInfo* InMap) { return InMap ? MW19UI::Load(*FString::Printf(TEXT("/Game/_main/ui/match/load_%s"), InMap->Id)) : nullptr; }

UTexture2D* FMW19MatchSetup::ModeBadge(EMW19Mode M) { return MW19UI::Load(M == EMW19Mode::FreeForAll ? TEXT("/Game/_main/ui/match/icon_mode_mp_mosh_bare_bones") : TEXT("/Game/_main/ui/match/icon_mode_mp_gungame_tdm")); }

const TCHAR* FMW19MatchSetup::ModeName(EMW19Mode M)
{
	switch (M)
	{
	case EMW19Mode::TeamDeathmatch: return TEXT("Duelo por equipos");
	case EMW19Mode::FreeForAll: return TEXT("Todos contra todos");
	default: return TEXT("Práctica");
	}
}

const TCHAR* FMW19MatchSetup::ModeKey(EMW19Mode M) { return M == EMW19Mode::TeamDeathmatch ? TEXT("tdm") : M == EMW19Mode::FreeForAll ? TEXT("ffa") : TEXT(""); }

EMW19Mode FMW19MatchSetup::ModeFromKey(const FString& Key)
{
	for (const EMW19Mode M : { EMW19Mode::TeamDeathmatch, EMW19Mode::FreeForAll }) if (Key.Equals(ModeKey(M), ESearchCase::IgnoreCase)) return M;
	return EMW19Mode::Practice;
}

// ---- Valores que se pueden elegir (los de una partida privada de MW19) ----

namespace MW19SetupValues
{
	static const int32 Players[] = { 2, 4, 6, 8, 10, 12 };
	static const int32 Skill[] = { 0, 1, 2, 3 };
	static const int32 TeamScore[] = { 25, 50, 75, 100, 150, 0 };		// 0 = sin límite
	static const int32 FreeScore[] = { 10, 20, 30, 40, 50, 0 };
	static const int32 Minutes[] = { 5, 10, 15, 20, 30, 0 };

	/** Se corre un lugar en la lista. Un valor que no está (escrito a mano en el .ini) cae en el más cercano de ese lado. */
	static bool Move(TConstArrayView<int32> List, int32& Value, int32 Dir, bool bWrap)
	{
		const int32 N = List.Num();
		int32 i = List.IndexOfByKey(Value);
		if (i == INDEX_NONE) i = 0;
		int32 j = i + Dir;
		if (bWrap) j = (j % N + N) % N;
		if (!List.IsValidIndex(j) || List[j] == Value) return false;
		Value = List[j];
		return true;
	}
}

// ---- Guardado ----

static FString SetupSection(EMW19Mode M) { return FString::Printf(TEXT("MW19.Partida.%s"), FMW19MatchSetup::ModeKey(M)); }

void FMW19MatchSetup::Load(EMW19Mode InMode)
{
	*this = FMW19MatchSetup();
	Mode = InMode;
	if (Mode == EMW19Mode::FreeForAll) { Players = 8; Score = 30; }
	const FString Section = SetupSection(Mode);
	FString Name;
	if (GConfig->GetString(*Section, TEXT("Mapa"), Name, GGameUserSettingsIni))
		for (int32 i = 0; i < Maps().Num(); ++i) if (Name == Maps()[i].Id) Map = i;
	GConfig->GetInt(*Section, TEXT("Jugadores"), Players, GGameUserSettingsIni);
	GConfig->GetInt(*Section, TEXT("Bots"), Skill, GGameUserSettingsIni);
	GConfig->GetInt(*Section, TEXT("Bajas"), Score, GGameUserSettingsIni);
	GConfig->GetInt(*Section, TEXT("Minutos"), Minutes, GGameUserSettingsIni);
	Players = FMath::Clamp(Players, 2, GetMap().MaxPlayers);
	Skill = FMath::Clamp(Skill, 0, 3);
	Score = FMath::Max(Score, 0);
	Minutes = FMath::Max(Minutes, 0);
}

void FMW19MatchSetup::Save() const
{
	const FString Section = SetupSection(Mode);
	GConfig->SetString(*Section, TEXT("Mapa"), GetMap().Id, GGameUserSettingsIni);
	GConfig->SetInt(*Section, TEXT("Jugadores"), Players, GGameUserSettingsIni);
	GConfig->SetInt(*Section, TEXT("Bots"), Skill, GGameUserSettingsIni);
	GConfig->SetInt(*Section, TEXT("Bajas"), Score, GGameUserSettingsIni);
	GConfig->SetInt(*Section, TEXT("Minutos"), Minutes, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

// ---- Viajes ----

FString FMW19MatchSetup::Options() const
{
	return FString::Printf(TEXT("mode=%s?players=%d?diff=%d?score=%d?time=%d"), ModeKey(Mode), Players, Skill, Score, Minutes * 60);
}

void FMW19MatchSetup::Open(UWorld* World) const
{
	if (!World) return;
	Save();
	MW19Loading::SetNextMode(Mode);
	UGameplayStatics::OpenLevel(World, FName(GetMap().Path), true, Options());
}

void FMW19MatchSetup::OpenMenu(UWorld* World)
{
	if (World) UGameplayStatics::OpenLevel(World, FName(MenuMap()), true);
}

// ---- Filas ----

const TCHAR* FMW19MatchSetup::RowName(int32 Row) const
{
	static const TCHAR* Names[RowNum] = { TEXT("Mapa"), TEXT("Jugadores"), TEXT("Nivel de los bots"), TEXT("Límite de bajas"), TEXT("Tiempo") };
	return Names[FMath::Clamp(Row, 0, RowNum - 1)];
}

FString FMW19MatchSetup::RowValue(int32 Row) const
{
	static const TCHAR* Skills[] = { TEXT("Recluta"), TEXT("Regular"), TEXT("Curtido"), TEXT("Veterano") };
	switch (Row)
	{
	case RowMap: return GetMap().Title;
	case RowPlayers: return Mode == EMW19Mode::TeamDeathmatch ? FString::Printf(TEXT("%d contra %d"), Players - Players / 2, Players / 2) : FString::Printf(TEXT("%d"), Players);
	case RowSkill: return Skills[FMath::Clamp(Skill, 0, 3)];
	case RowScore: return Score > 0 ? FString::Printf(TEXT("%d"), Score) : FString(TEXT("Sin límite"));
	case RowTime: return Minutes > 0 ? FString::Printf(TEXT("%d min"), Minutes) : FString(TEXT("Sin límite"));
	default: return FString();
	}
}

const TCHAR* FMW19MatchSetup::RowAbout(int32 Row) const
{
	static const TCHAR* Skills[] = {
		TEXT("Recluta: tardan más de medio segundo en reaccionar y fallan casi todo a distancia. Para entrar en calor."), TEXT("Regular: el nivel de siempre. Reaccionan en menos de medio segundo y se cubren."),
		TEXT("Curtido: apuntan rápido, tiran granadas y se mueven mientras disparan."), TEXT("Veterano: casi no fallan y reaccionan en dos décimas de segundo.") };
	switch (Row)
	{
	case RowMap: return GetMap().About;
	case RowPlayers: return Mode == EMW19Mode::TeamDeathmatch ? TEXT("Cuántos hay en cada equipo. Los lugares que no ocupa una persona los ocupan bots.") : TEXT("Cuántos juegan en total. Los lugares que no ocupa una persona los ocupan bots.");
	case RowSkill: return Skills[FMath::Clamp(Skill, 0, 3)];
	case RowScore: return Mode == EMW19Mode::TeamDeathmatch ? TEXT("Gana el equipo que llega primero a esta cantidad de bajas.") : TEXT("Termina cuando alguien llega a esta cantidad de bajas. Los tres primeros ganan.");
	case RowTime: return TEXT("Al terminar el tiempo gana el que va arriba.");
	default: return TEXT("");
	}
}

bool FMW19MatchSetup::Step(int32 Row, int32 Dir, bool bWrap)
{
	using namespace MW19SetupValues;
	switch (Row)
	{
	case RowMap:
	{
		const int32 N = Maps().Num();
		int32 j = Map + Dir;
		if (bWrap) j = (j % N + N) % N;
		if (j < 0 || j >= N || j == Map) return false;
		Map = j;
		Players = FMath::Min(Players, GetMap().MaxPlayers);
		return true;
	}
	case RowPlayers:
	{
		int32 V = Players;
		if (!Move(MW19SetupValues::Players, V, Dir, bWrap) || V > GetMap().MaxPlayers) return false;
		Players = V;
		return true;
	}
	case RowSkill: return Move(MW19SetupValues::Skill, Skill, Dir, bWrap);
	case RowScore: return Mode == EMW19Mode::TeamDeathmatch ? Move(TeamScore, Score, Dir, bWrap) : Move(FreeScore, Score, Dir, bWrap);
	case RowTime: return Move(MW19SetupValues::Minutes, Minutes, Dir, bWrap);
	default: return false;
	}
}
