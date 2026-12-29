// MW19Operator.h
// Operadores: el cuerpo, la cabeza y los brazos de primera persona con los que se juega, y cuál eligió cada persona para cada facción.
// Un Data Asset por aspecto (/Game/_main/operators/DA_Oper_*, los arma Scripts/frontend/operators_setup.py). Ver Docs/FRONTEND.md.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MW19Operator.generated.h"

class UAnimSequence;
class USkeletalMesh;
class UTexture2D;

/** Las dos facciones de MWII/MWIII. La primera juega con el equipo 0 y la segunda con el 1. */
UENUM(BlueprintType)
enum class EMW19Faction : uint8 { SpecGru, KorTac };

UCLASS(BlueprintType)
class KEEPER_API UMW19OperatorDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	/** Quién es: los aspectos del mismo operador comparten el nombre. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") FText OperatorName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") FText SkinName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha", meta = (MultiLine = true)) FText Description;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") EMW19Faction Faction = EMW19Faction::SpecGru;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") int32 Order = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ficha") TObjectPtr<UTexture2D> Portrait;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mallas") TSoftObjectPtr<USkeletalMesh> Body;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mallas") TSoftObjectPtr<USkeletalMesh> Head;
	/** Brazos de primera persona; vacío: los del Blueprint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mallas") TSoftObjectPtr<USkeletalMesh> Arms;

	/** Clip de cuerpo entero (página del operador) y el de la página de facciones; vacíos: el del nivel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menú") TSoftObjectPtr<UAnimSequence> MenuClip;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menú") TSoftObjectPtr<UAnimSequence> FactionClip;

	/** Carga las mallas: en segundo plano (la pantalla de carga las espera con IsReady) o ya mismo. */
	void Preload(bool bNow = false) const;
	bool IsReady() const;

	/** Todos, por facción y orden. */
	static const TArray<UMW19OperatorDataAsset*>& All();
	static UMW19OperatorDataAsset* Find(const FString& Name);
	/** Los aspectos del mismo operador, en orden. */
	static TArray<UMW19OperatorDataAsset*> SkinsOf(const UMW19OperatorDataAsset* One);
	/** El primer aspecto de cada operador de una facción. */
	static TArray<UMW19OperatorDataAsset*> Roster(EMW19Faction Faction);
	static const TCHAR* FactionName(EMW19Faction F) { return F == EMW19Faction::SpecGru ? TEXT("SPECGRU") : TEXT("KORTAC"); }
};

/** Lo elegido en el menú: un operador por facción y la favorita (la que se usa cuando no hay equipos). */
USTRUCT()
struct KEEPER_API FMW19OperatorPick
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UMW19OperatorDataAsset> Choice[2];
	/** Aspecto al azar: en cada aparición, uno de los de ese operador. */
	UPROPERTY() uint8 RandomSkin[2] = { 0, 0 };
	UPROPERTY() uint8 Favorite = 0;

	static FMW19OperatorPick FromSettings(bool bForMenu = false);
	/** Un aspecto al azar de cada facción. */
	static FMW19OperatorPick ForBot(FRandomStream& Rand);
	void Save() const;
	/** El que toca en ese equipo (NoTeam: la facción favorita). Nulo: el cuerpo del Blueprint. */
	UMW19OperatorDataAsset* For(uint8 Team) const;
	/** Servidor: cada operador en su facción. */
	void Sanitize();
};
