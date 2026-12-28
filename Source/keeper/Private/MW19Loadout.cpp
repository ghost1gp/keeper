// MW19Loadout.cpp
#include "MW19Loadout.h"
#include "MW19Equipment.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/StrongObjectPtr.h"

static const TCHAR* GLoadoutSection = TEXT("MW19.Loadout");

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

static UWeaponReceiverDataAsset* LoadGun(const TCHAR* Key, TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts)
{
	FString Name, Line;
	if (!GConfig->GetString(GLoadoutSection, Key, Name, GGameUserSettingsIni) || Name.IsEmpty()) return nullptr;
	UWeaponReceiverDataAsset* W = LoadObject<UWeaponReceiverDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!W || !GConfig->GetString(GLoadoutSection, *Name, Line, GGameUserSettingsIni)) return W;
	TArray<FString> Names;
	Line.ParseIntoArray(Names, TEXT("+"));
	for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : W->AvailableParts)
	{
		if (Names.Contains(Ref.GetAssetName())) if (UWeaponPartDataAsset* P = Ref.LoadSynchronous()) Parts.Add(P);
	}
	return W;
}

FMW19Loadout FMW19Loadout::FromSettings()
{
	FMW19Loadout L;
	L.Primary = LoadGun(TEXT("Primaria"), L.PrimaryParts);
	L.Secondary = LoadGun(TEXT("Secundaria"), L.SecondaryParts);
	auto Equip = [](const TCHAR* Key)
	{
		FString Name;
		GConfig->GetString(GLoadoutSection, Key, Name, GGameUserSettingsIni);
		return Name.IsEmpty() ? nullptr : LoadObject<UMW19EquipmentDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/DA_Equip_%s.DA_Equip_%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	L.Lethal = Equip(TEXT("Letal"));
	L.Tactical = Equip(TEXT("Tactica"));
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
		const TCHAR* N = *(Names.begin() + Rand.RandHelper(static_cast<int32>(Names.size())));
		return LoadObject<UMW19EquipmentDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/DA_Equip_%s.DA_Equip_%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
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
