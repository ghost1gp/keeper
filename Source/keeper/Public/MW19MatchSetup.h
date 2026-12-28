// MW19MatchSetup.h
// Qué partida se juega: mapa, modo, cantidad de jugadores, nivel de los bots y límites. La arma el menú, queda guardada en
// GameUserSettings.ini y termina en la dirección del mapa (?mode=tdm?players=12...), que es lo que lee AMW19GameMode::InitGame.
#pragma once

#include "CoreMinimal.h"
#include "MW19Match.h"

class UTexture2D;

/** Un mapa que se puede elegir. */
struct FMW19MapInfo
{
	/** Nombre corto del nivel; con él se busca también su foto: /Game/_main/ui/match/load_<Id>. */
	const TCHAR* Id;
	const TCHAR* Path;
	const TCHAR* Title;
	const TCHAR* About;
	int32 MaxPlayers;
	/** La foto desde arriba de la pausa (/Game/_main/ui/match/aerial_<Id>, Scripts/match/aerial.py): su centro en el mundo y cuánto abarca, en cm. */
	FVector2D ViewCenter = FVector2D::ZeroVector;
	float ViewSize = 0.f;
};

struct KEEPER_API FMW19MatchSetup
{
	/** Filas de la página "Partida", en orden. */
	static constexpr int32 RowMap = 0;
	static constexpr int32 RowPlayers = 1;
	static constexpr int32 RowSkill = 2;
	static constexpr int32 RowScore = 3;
	static constexpr int32 RowTime = 4;
	static constexpr int32 RowNum = 5;

	static TConstArrayView<FMW19MapInfo> Maps();
	/** El mapa de la tabla que corresponde a un nivel o a una dirección; nulo si no está. */
	static const FMW19MapInfo* FindMap(const FString& NameOrPath);
	static UTexture2D* MapPicture(const FMW19MapInfo* Map);
	static UTexture2D* ModeBadge(EMW19Mode Mode);
	static const TCHAR* ModeName(EMW19Mode Mode);
	/** "tdm", "ffa" o nada. */
	static const TCHAR* ModeKey(EMW19Mode Mode);
	static EMW19Mode ModeFromKey(const FString& Key);
	/** Ruta del nivel del menú. */
	static const TCHAR* MenuMap() { return TEXT("/Game/Maps/frontend/L_Frontend"); }
	/** Vuelve al menú desde una partida. */
	static void OpenMenu(UWorld* World);

	EMW19Mode Mode = EMW19Mode::TeamDeathmatch;
	int32 Map = 0, Players = 12, Skill = 1, Score = 75, Minutes = 10;

	void Load(EMW19Mode InMode);
	void Save() const;
	const FMW19MapInfo& GetMap() const { return Maps()[FMath::Clamp(Map, 0, Maps().Num() - 1)]; }
	/** Lo que va en la dirección del mapa, después del primer signo de pregunta. */
	FString Options() const;
	/** Abre el mapa con esta partida. */
	void Open(UWorld* World) const;

	const TCHAR* RowName(int32 Row) const;
	FString RowValue(int32 Row) const;
	const TCHAR* RowAbout(int32 Row) const;
	/** Pasa al valor de al lado. Con bWrap, después del último viene el primero. Falso si no cambió. */
	bool Step(int32 Row, int32 Dir, bool bWrap = false);
	bool CanStep(int32 Row, int32 Dir) const { FMW19MatchSetup T = *this; return T.Step(Row, Dir); }
};
