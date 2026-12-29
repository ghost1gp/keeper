// MW19Operator.cpp
#include "MW19Operator.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19FaceMeshComponent.h"
#include "MW19Options.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UObject/StrongObjectPtr.h"

static const TCHAR* GOperatorSection = TEXT("MW19.Operador");

static TAutoConsoleVariable<FString> CVarOperator(TEXT("cg_operator"), TEXT(""), TEXT("Pruebas: operador que usa esta máquina (Ghost, Jabber, Thirst...), sin tocar lo elegido en el menú."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarOperators(TEXT("cg_operators"), 1, TEXT("Prueba de costo: 0 = todos con el cuerpo del Blueprint."), ECVF_Default);

const TArray<UMW19OperatorDataAsset*>& UMW19OperatorDataAsset::All()
{
	static TArray<TStrongObjectPtr<UMW19OperatorDataAsset>> Keep;
	static TArray<UMW19OperatorDataAsset*> List;
	if (List.Num() == 0)
	{
		TArray<FAssetData> Found;
		IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Reg.ScanPathsSynchronous({ TEXT("/Game/_main/operators") }, /*bForceRescan*/ false);
		Reg.GetAssetsByPath(TEXT("/Game/_main/operators"), Found, false);
		for (const FAssetData& D : Found)
			if (UMW19OperatorDataAsset* O = Cast<UMW19OperatorDataAsset>(D.GetAsset())) { Keep.Emplace(O); List.Add(O); }
		List.Sort([](const UMW19OperatorDataAsset& A, const UMW19OperatorDataAsset& B) { return A.Faction != B.Faction ? A.Faction < B.Faction : A.Order < B.Order; });
	}
	return List;
}

UMW19OperatorDataAsset* UMW19OperatorDataAsset::Find(const FString& Name)
{
	for (UMW19OperatorDataAsset* O : All()) if (O->GetName().Equals(Name, ESearchCase::IgnoreCase) || O->GetName().RightChop(8).Equals(Name, ESearchCase::IgnoreCase)) return O;
	return nullptr;
}

TArray<UMW19OperatorDataAsset*> UMW19OperatorDataAsset::SkinsOf(const UMW19OperatorDataAsset* One)
{
	TArray<UMW19OperatorDataAsset*> L;
	if (One) for (UMW19OperatorDataAsset* O : All()) if (O->Faction == One->Faction && O->OperatorName.EqualTo(One->OperatorName)) L.Add(O);
	return L;
}

TArray<UMW19OperatorDataAsset*> UMW19OperatorDataAsset::Roster(EMW19Faction Faction)
{
	TArray<UMW19OperatorDataAsset*> L;
	for (UMW19OperatorDataAsset* O : All())
		if (O->Faction == Faction && !L.ContainsByPredicate([O](const UMW19OperatorDataAsset* X) { return X->OperatorName.EqualTo(O->OperatorName); })) L.Add(O);
	return L;
}

void UMW19OperatorDataAsset::Preload(bool bNow) const
{
	TArray<FSoftObjectPath> Paths;
	for (const TSoftObjectPtr<USkeletalMesh>* M : { &Body, &Head, &Arms }) if (!M->IsNull() && !M->Get()) Paths.Add(M->ToSoftObjectPath());
	if (Paths.Num() == 0) return;
	// Quedan cargadas mientras dure el juego: volver a leerlas del disco cuesta segundos.
	static TMap<FSoftObjectPath, TSharedPtr<FStreamableHandle>> Held;
	for (const FSoftObjectPath& P : Paths)
	{
		TSharedPtr<FStreamableHandle>& H = Held.FindOrAdd(P);
		if (!H.IsValid()) H = UAssetManager::GetStreamableManager().RequestAsyncLoad(P, FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority);
		if (bNow && H.IsValid()) H->WaitUntilComplete();
	}
}

bool UMW19OperatorDataAsset::IsReady() const
{
	for (const TSoftObjectPtr<USkeletalMesh>* M : { &Body, &Head, &Arms }) if (!M->IsNull() && !M->Get()) return false;
	return true;
}

FMW19OperatorPick FMW19OperatorPick::FromSettings(bool bForMenu)
{
	FMW19OperatorPick P;
	const FString Forced = CVarOperator.GetValueOnGameThread();
	if (!Forced.IsEmpty())
	{
		UMW19OperatorDataAsset* O = UMW19OperatorDataAsset::Find(Forced);
		P.Choice[0] = P.Choice[1] = O;
		P.Favorite = O ? static_cast<uint8>(O->Faction) : 0;
		return P;
	}
	// Las pruebas automáticas van con el cuerpo del Blueprint (es el de las líneas base); en el menú, con lo de fábrica.
	const bool bOwn = !MW19Options::IsIsolated();
	if (!bOwn && !bForMenu) return P;
	static const TCHAR* Key[2] = { TEXT("SpecGru"), TEXT("KorTac") };
	int32 Fav = 0;
	if (bOwn) GConfig->GetInt(GOperatorSection, TEXT("Favorita"), Fav, GGameUserSettingsIni);
	P.Favorite = Fav == 1 ? 1 : 0;
	for (int32 i = 0; i < 2; ++i)
	{
		FString Name;
		if (bOwn) GConfig->GetString(GOperatorSection, Key[i], Name, GGameUserSettingsIni);
		P.RandomSkin[i] = Name.RemoveFromEnd(TEXT("+azar")) ? 1 : 0;
		UMW19OperatorDataAsset* O = Name.IsEmpty() ? nullptr : UMW19OperatorDataAsset::Find(Name);
		if (!O || static_cast<int32>(O->Faction) != i)
		{
			const TArray<UMW19OperatorDataAsset*> L = UMW19OperatorDataAsset::Roster(static_cast<EMW19Faction>(i));
			O = L.Num() ? L[0] : nullptr;
			P.RandomSkin[i] = 0;
		}
		P.Choice[i] = O;
	}
	return P;
}

FMW19OperatorPick FMW19OperatorPick::ForBot(FRandomStream& Rand)
{
	FMW19OperatorPick P;
	P.Favorite = static_cast<uint8>(Rand.RandHelper(2));
	for (int32 i = 0; i < 2; ++i)
	{
		TArray<UMW19OperatorDataAsset*> L;
		for (UMW19OperatorDataAsset* O : UMW19OperatorDataAsset::All()) if (static_cast<int32>(O->Faction) == i) L.Add(O);
		if (L.Num()) P.Choice[i] = L[Rand.RandHelper(L.Num())];
	}
	return P;
}

void FMW19OperatorPick::Save() const
{
	if (MW19Options::IsIsolated()) return;
	static const TCHAR* Key[2] = { TEXT("SpecGru"), TEXT("KorTac") };
	GConfig->SetInt(GOperatorSection, TEXT("Favorita"), Favorite, GGameUserSettingsIni);
	for (int32 i = 0; i < 2; ++i) if (Choice[i]) GConfig->SetString(GOperatorSection, Key[i], *(Choice[i]->GetName() + (RandomSkin[i] ? TEXT("+azar") : TEXT(""))), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

UMW19OperatorDataAsset* FMW19OperatorPick::For(uint8 Team) const
{
	const int32 i = Team < 2 ? Team : FMath::Min<int32>(Favorite, 1);
	if (!Choice[i] || !RandomSkin[i]) return Choice[i];
	const TArray<UMW19OperatorDataAsset*> Skins = UMW19OperatorDataAsset::SkinsOf(Choice[i]);
	return Skins.Num() ? Skins[FMath::RandHelper(Skins.Num())] : Choice[i].Get();
}

void FMW19OperatorPick::Sanitize()
{
	Favorite = FMath::Min<uint8>(Favorite, 1);
	for (int32 i = 0; i < 2; ++i) if (Choice[i] && !Choice[1 - i] && static_cast<int32>(Choice[i]->Faction) != i) Choice[i] = nullptr;
}

// ---------------- El personaje ----------------

// cg_wear <clave>: prueba, el jugador de esta máquina se cambia de operador en el acto (solo en el servidor o sin red).
static FAutoConsoleCommandWithWorldAndArgs GWearCommand(TEXT("cg_wear"), TEXT("cg_wear <Ghost|Thirst|...>: el jugador de esta máquina se cambia de operador en el acto."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr; C && A.Num()) C->SetOperator(UMW19OperatorDataAsset::Find(A[0]));
	}));

void AMW19Character::SetOperator(UMW19OperatorDataAsset* O)
{
	if (Operator == O) return;
	Operator = O;
	if (HasActorBegunPlay()) ApplyOperator();
	ForceNetUpdate();
}

void AMW19Character::ApplyOperator()
{
	if (!Operator || Operator == ShownOperator || !GetMesh() || CVarOperators.GetValueOnGameThread() == 0) return;
	const double T0 = FPlatformTime::Seconds();
	Operator->Preload(true);
	ShownOperator = Operator;
	USkeletalMeshComponent* Skin = GetMesh();
	if (!BodyZones && Skin->GetSkeletalMeshAsset()) BodyZones = Skin->GetPhysicsAsset();
	auto Wear = [](USkeletalMeshComponent* C, USkeletalMesh* M)
	{
		if (!C || !M || C->GetSkeletalMeshAsset() == M) return;
		C->EmptyOverrideMaterials();
		C->SetSkeletalMeshAsset(M);
	};
	if (USkeletalMesh* M = Operator->Body.Get(); M && Skin->GetSkeletalMeshAsset() != M)
	{
		Wear(Skin, M);
		if (BodyZones) Skin->SetPhysicsAsset(BodyZones, true);
		// La copia de primera persona se rehace con la malla nueva (UpdateFPBody).
		bFPBodyLinked = false;
	}
	if (HeadMesh)
	{
		Wear(HeadMesh, Operator->Head.Get());
		HeadMesh->Follow(Skin);
	}
	Wear(FirstPersonArmsMesh, Operator->Arms.Get());
	UE_LOG(LogKeeper, Display, TEXT("[OPERADOR] %s: %s (%.0f ms)"), *GetName(), *Operator->GetName(), (FPlatformTime::Seconds() - T0) * 1000.0);
}
