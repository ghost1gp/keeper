// MW19Loadout.cpp
#include "MW19Loadout.h"
#include "MW19Equipment.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/StrongObjectPtr.h"

/** Con qué viene cada armamento: principal, secundaria, letal y táctica. Los primeros NumCustom son los propios antes de tocarlos. */
struct FMW19Kit { const TCHAR* Title; const TCHAR* Primary; const TCHAR* Secondary; const TCHAR* Lethal; const TCHAR* Tactical; };
static const FMW19Kit& KitOf(int32 Index)
{
	static const FMW19Kit T[] = {
		{ nullptr, TEXT("AR15"), TEXT("MP5"), TEXT("Frag"), TEXT("Flash") }, { nullptr, TEXT("MP5"), TEXT("AR15"), TEXT("Semtex"), TEXT("Stun") }, { nullptr, TEXT("Kastov762"), TEXT("MP5"), TEXT("ThrowingKnife"), TEXT("Smoke") },
		{ nullptr, TEXT("AR15"), TEXT("Kastov762"), TEXT("Semtex"), TEXT("Smoke") }, { nullptr, TEXT("MP5"), TEXT("Kastov762"), TEXT("Frag"), TEXT("Stun") }, { nullptr, TEXT("Kastov762"), TEXT("AR15"), TEXT("Frag"), TEXT("Flash") },
		{ nullptr, TEXT("AR15"), TEXT("MP5"), TEXT("ThrowingKnife"), TEXT("Stun") }, { nullptr, TEXT("MP5"), TEXT("AR15"), TEXT("Frag"), TEXT("Smoke") }, { nullptr, TEXT("Kastov762"), TEXT("MP5"), TEXT("Semtex"), TEXT("Flash") },
		{ nullptr, TEXT("AR15"), TEXT("Kastov762"), TEXT("Frag"), TEXT("Stun") },
		{ TEXT("Fusilero"), TEXT("AR15"), TEXT("MP5"), TEXT("Frag"), TEXT("Flash") }, { TEXT("Asalto"), TEXT("Kastov762"), TEXT("MP5"), TEXT("Semtex"), TEXT("Stun") }, { TEXT("Combate cercano"), TEXT("MP5"), TEXT("AR15"), TEXT("Semtex"), TEXT("Flash") },
		{ TEXT("Infiltrado"), TEXT("MP5"), TEXT("Kastov762"), TEXT("ThrowingKnife"), TEXT("Smoke") }, { TEXT("Apoyo"), TEXT("Kastov762"), TEXT("AR15"), TEXT("Frag"), TEXT("Smoke") } };
	static_assert(UE_ARRAY_COUNT(T) == FMW19Loadout::NumCustom + FMW19Loadout::NumPresets);
	return T[FMath::Clamp(Index, 0, static_cast<int32>(UE_ARRAY_COUNT(T)) - 1)];
}

const TArray<UWeaponReceiverDataAsset*>& FMW19Loadout::AllGuns()
{
	static TArray<TStrongObjectPtr<UWeaponReceiverDataAsset>> Keep;
	static TArray<UWeaponReceiverDataAsset*> Guns;
	if (Guns.Num() == 0)
	{
		TArray<FAssetData> Found;
		IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Reg.ScanPathsSynchronous({ TEXT("/Game/_main") }, /*bForceRescan*/ false);
		Reg.GetAssetsByPath(TEXT("/Game/_main"), Found, false);
		Found.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
		for (const FAssetData& D : Found)
		{
			if (!D.AssetName.ToString().StartsWith(TEXT("DA_Weapon_"))) continue;
			UWeaponReceiverDataAsset* W = Cast<UWeaponReceiverDataAsset>(D.GetAsset());
			if (!W || W->IsMelee()) continue;
			Keep.Emplace(W);
			Guns.Add(W);
		}
	}
	return Guns;
}

static UMW19EquipmentDataAsset* LoadKitItem(const FString& Name)
{
	return LoadObject<UMW19EquipmentDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/DA_Equip_%s.DA_Equip_%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

/** Section vacía: el arma como viene de fábrica. */
static UWeaponReceiverDataAsset* LoadGun(const FString& Section, const TCHAR* Key, const TCHAR* Factory, TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts)
{
	const FString Own = FString(TEXT("DA_Weapon_")) + Factory;
	FString Name, Line;
	if (Section.IsEmpty() || !GConfig->GetString(*Section, Key, Name, GGameUserSettingsIni) || Name.IsEmpty()) Name = Own;
	auto Load = [](const FString& N) { return LoadObject<UWeaponReceiverDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/%s.%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	UWeaponReceiverDataAsset* W = Load(Name);
	if (!W && Name != Own) W = Load(Name = Own);		// el arma guardada ya no existe
	if (!W || Section.IsEmpty() || !GConfig->GetString(*Section, *Name, Line, GGameUserSettingsIni)) return W;
	TArray<FString> Names;
	Line.ParseIntoArray(Names, TEXT("+"));
	for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : W->AvailableParts)
	{
		if (Names.Contains(Ref.GetAssetName())) if (UWeaponPartDataAsset* P = Ref.LoadSynchronous()) Parts.Add(P);
	}
	return W;
}

int32 FMW19Loadout::GetActive()
{
	int32 N = 1;
	GConfig->GetInt(TEXT("MW19.Loadout"), TEXT("Activo"), N, GGameUserSettingsIni);
	return FMath::Clamp(N - 1, 0, NumCustom + NumPresets - 1);
}

void FMW19Loadout::SetActive(int32 Index)
{
	GConfig->SetInt(TEXT("MW19.Loadout"), TEXT("Activo"), FMath::Clamp(Index, 0, NumCustom + NumPresets - 1) + 1, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

FString FMW19Loadout::GetTitle(int32 Index)
{
	const TCHAR* T = KitOf(Index).Title;
	return T ? FString(T) : FString::Printf(TEXT("Personalizado %d"), Index + 1);
}

FString FMW19Loadout::GetSection(int32 Custom) { return Custom <= 0 ? FString(TEXT("MW19.Loadout")) : FString::Printf(TEXT("MW19.Loadout.%d"), Custom + 1); }

FMW19Loadout FMW19Loadout::FromSettings(int32 Index)
{
	const FMW19Kit& K = KitOf(Index);
	const FString Section = Index < NumCustom ? GetSection(Index) : FString();
	FMW19Loadout L;
	L.Primary = LoadGun(Section, TEXT("Primaria"), K.Primary, L.PrimaryParts);
	L.Secondary = LoadGun(Section, TEXT("Secundaria"), K.Secondary, L.SecondaryParts);
	auto Item = [&Section](const TCHAR* Key, const TCHAR* Factory)
	{
		FString Name;
		UMW19EquipmentDataAsset* E = !Section.IsEmpty() && GConfig->GetString(*Section, Key, Name, GGameUserSettingsIni) && !Name.IsEmpty() ? LoadKitItem(Name) : nullptr;
		return E ? E : LoadKitItem(Factory);
	};
	L.Lethal = Item(TEXT("Letal"), K.Lethal);
	L.Tactical = Item(TEXT("Tactica"), K.Tactical);
	FString Blade;
	if (!Section.IsEmpty()) GConfig->GetString(*Section, TEXT("CuerpoACuerpo"), Blade, GGameUserSettingsIni);
	if (Blade.IsEmpty()) Blade = TEXT("DA_Weapon_Knife");
	L.Melee = LoadObject<UWeaponReceiverDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/%s.%s"), *Blade, *Blade), nullptr, LOAD_NoWarn | LOAD_Quiet);
	return L;
}

FMW19Loadout FMW19Loadout::ForBot(FRandomStream& Rand)
{
	FMW19Loadout L;
	const TArray<UWeaponReceiverDataAsset*>& Guns = AllGuns();
	if (Guns.Num() == 0) return L;
	const int32 First = Rand.RandHelper(Guns.Num());
	L.Primary = Guns[First];
	if (Guns.Num() > 1) L.Secondary = Guns[(First + 1 + Rand.RandHelper(Guns.Num() - 1)) % Guns.Num()];
	auto Pick = [&Rand](std::initializer_list<const TCHAR*> Names)
	{
		return LoadKitItem(*(Names.begin() + Rand.RandHelper(static_cast<int32>(Names.size()))));
	};
	L.Lethal = Pick({ TEXT("Frag"), TEXT("Frag"), TEXT("Semtex"), TEXT("Semtex"), TEXT("ThrowingKnife") });
	L.Tactical = Pick({ TEXT("Flash"), TEXT("Stun"), TEXT("Smoke") });
	return L;
}

void FMW19Loadout::Sanitize()
{
	auto Gun = [](TObjectPtr<UWeaponReceiverDataAsset>& W, TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts)
	{
		if (W && W->IsMelee()) W = nullptr;
		if (!W) { Parts.Reset(); return; }
		const UWeaponReceiverDataAsset* Gun = W;
		Parts.RemoveAll([Gun](const TObjectPtr<UWeaponPartDataAsset>& P)
		{
			return !P || !Gun->AvailableParts.ContainsByPredicate([&P](const TSoftObjectPtr<UWeaponPartDataAsset>& R) { return R.ToSoftObjectPath() == FSoftObjectPath(P); });
		});
	};
	Gun(Primary, PrimaryParts);
	Gun(Secondary, SecondaryParts);
	if (!Primary && Secondary)
	{
		Swap(Primary, Secondary);
		Swap(PrimaryParts, SecondaryParts);
	}
	if (Melee && !Melee->IsMelee()) Melee = nullptr;
	if (Lethal && !Lethal->IsLethal()) Lethal = nullptr;
	if (Tactical && Tactical->IsLethal()) Tactical = nullptr;
}
