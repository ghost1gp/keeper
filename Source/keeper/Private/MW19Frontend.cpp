// MW19Frontend.cpp
#include "MW19Frontend.h"
#include "MW19LoadingScreen.h"
#include "MW19TargetDummy.h"
#include "MW19Options.h"
#include "keeper.h"
#include "MW19MatchSetup.h"
#include "MW19FrontendShared.h"
#include "MW19Keys.h"
#include "MW19Look.h"
#include "MW19Character.h"
#include "MW19Match.h"
#include "MW19Equipment.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"

#define LOCTEXT_NAMESPACE "MW19Frontend"

// ---------------- Menú ----------------

using namespace MW19Menu;

static const TCHAR* GViewTag[ViewNum] = { TEXT("FE.Cam.Inicio"), TEXT("FE.Cam.Facciones"), TEXT("FE.Cam.Operadores"), TEXT("FE.Cam.Clase"), TEXT("FE.Cam.Arma"), TEXT("FE.Cam.Armero"), TEXT("FE.Cam.Campo") };
static constexpr float FadeTime = 0.14f;

UWeaponPartDataAsset* FMW19WeaponBuild::Find(EWeaponPartSlot Slot) const
{
	for (UWeaponPartDataAsset* P : Parts) if (P && P->Slot == Slot) return P;
	return nullptr;
}

void FMW19WeaponBuild::Set(EWeaponPartSlot Slot, UWeaponPartDataAsset* Part)
{
	Parts.RemoveAll([Slot](const TObjectPtr<UWeaponPartDataAsset>& P) { return !P || P->Slot == Slot; });
	if (Part) Parts.Add(Part);
}

static FAutoConsoleCommandWithWorldAndArgs GMenuCommand(
	TEXT("cg_menu"),
	TEXT("Menú del nivel frontend: cg_menu [0 inicio | 1 operadores | 2 armería | 3 campo] ; equipo|arma|armero [0|1] (paso de la armería) ; aspectos ; objeto [2 cuchillo | 3 táctica | 4 letal] ; ficha ; favorita ; previa ; fabrica ; arriba|abajo|izq|der|ok|atras|tab ; opciones ; partida [tdm|ffa] ; comenzar ; foco <n> ; clase <n> ; pieza <DA_wp_...> (montarla) ; quitar|quitartodo ; jugar ; reset (equipo de fábrica)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (AMW19Frontend* F = AMW19Frontend::Get(W)) F->Command(A);
	}));

AMW19Frontend::AMW19Frontend()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Menu = MakeShared<FMW19FrontendMenu>();
}

/** Aviso que quedó pendiente al volver al menú: lo muestra el próximo AMW19Frontend. */
static FString GFrontendNotice[2];

void AMW19Frontend::Register()
{
	FCoreDelegates::OnPostEngineInit.AddLambda([]()
	{
		if (!GEngine) return;
		GEngine->OnNetworkFailure().AddLambda([](UWorld*, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
		{
			if (!Driver || !Driver->ServerConnection) return;		// al que hospeda no lo saca nadie
			const bool bJoin = Type == ENetworkFailure::PendingConnectionFailure;
			GFrontendNotice[0] = bJoin ? TEXT("NO SE PUDO ENTRAR") : TEXT("SE PERDIÓ LA CONEXIÓN");
			GFrontendNotice[1] = bJoin ? TEXT("La partida no responde.") : TEXT("La partida se cerró o dejó de responder.");
			UE_LOG(LogKeeper, Warning, TEXT("[MENU] %s: %s"), *GFrontendNotice[0], *Error);
		});
		GEngine->OnTravelFailure().AddLambda([](UWorld*, ETravelFailure::Type, const FString& Error)
		{
			if (!GFrontendNotice[0].IsEmpty()) return;
			GFrontendNotice[0] = TEXT("NO SE PUDO ABRIR EL MAPA");
			GFrontendNotice[1] = Error;
		});
	});
}

AMW19Frontend* AMW19Frontend::Get(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<AMW19Frontend> It(World); It; ++It) return *It;
	return nullptr;
}

APlayerController* AMW19Frontend::GetPC() const { return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr; }

void AMW19Frontend::BeginPlay()
{
	Super::BeginPlay();
	Cameras.SetNum(ViewNum);
	CameraHome.SetNum(ViewNum);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		for (int32 i = 0; i < ViewNum; ++i)
			if (It->ActorHasTag(GViewTag[i])) { Cameras[i] = Cast<ACameraActor>(*It); CameraHome[i] = It->GetActorTransform(); }
		if (AMW19DisplayOperator* O = Cast<AMW19DisplayOperator>(*It))
		{
			if (O->ActorHasTag(TEXT("FE.Escuadra"))) Squad.Add(O);
			if (O->ActorHasTag(TEXT("FE.Op.Faccion"))) FactionOps.Add(O);
			if (O->ActorHasTag(TEXT("FE.Op.Aspecto"))) SkinOp = O;
			if (O->ActorHasTag(TEXT("FE.Op.Clase"))) ClassOp = O;
		}
		if (It->ActorHasTag(TEXT("FE.Arma"))) BenchPivot = *It;
		if (It->ActorHasTag(TEXT("FE.Armero"))) VoidPivot = *It;
	}
	int32 Dummies = 0;
	if (!MW19Options::IsIsolated()) GConfig->GetInt(TEXT("MW19.Campo"), TEXT("Maniquies"), Dummies, GGameUserSettingsIni);
	SetDummies(Dummies != 0, false);
	auto ByOrder = [](const AMW19DisplayOperator& A, const AMW19DisplayOperator& B) { return A.Order < B.Order; };
	Squad.Sort(ByOrder);
	FactionOps.Sort(ByOrder);
	Pick = FMW19OperatorPick::FromSettings(true);
	Side = Pick.Favorite;
	for (int32 i = 0; i < 2; ++i)
	{
		Roster[i] = UMW19OperatorDataAsset::Roster(static_cast<EMW19Faction>(i));
		FocusOf[i] = FMath::Max(Roster[i].IndexOfByPredicate([&](const UMW19OperatorDataAsset* O) { return Pick.Choice[i] && O->OperatorName.EqualTo(Pick.Choice[i]->OperatorName); }), 0);
	}
	RefreshFactions();
	Weapons.RemoveAll([](const TObjectPtr<UWeaponReceiverDataAsset>& W) { return !W; });
	Builds.SetNum(Weapons.Num());
	// Las piezas se cargan acá (referencia blanda en el arma): los demás mapas no las pagan.
	for (const UWeaponReceiverDataAsset* W : Weapons)
		for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : W->AvailableParts)
			if (UWeaponPartDataAsset* Part = Ref.LoadSynchronous()) PartCache.Add(Part);
	LoadLoadout(FMW19Loadout::GetActive());
}

void AMW19Frontend::Play(EMW19MenuSound Sound) const { MW19MenuSound::Play(GetWorld(), Sound); }

// ---- Equipo guardado (GameUserSettings.ini) ----

void AMW19Frontend::LoadLoadout(int32 Index)
{
	ClassIndex = FMath::Clamp(Index, 0, FMW19Loadout::NumCustom + FMW19Loadout::NumPresets - 1);
	Kit = FMW19Loadout::FromSettings(ClassIndex);
	const FString Section = FMW19Loadout::GetSection(ClassIndex);
	for (int32 r = 0; r < 2; ++r)
	{
		Loadout[r] = Weapons.IndexOfByKey(r ? Kit.Secondary : Kit.Primary);
		if (Loadout[r] == INDEX_NONE) Loadout[r] = Weapons.Num() ? r % Weapons.Num() : 0;
	}
	for (int32 i = 0; i < Weapons.Num(); ++i)
	{
		FString Line;
		TArray<FString> Names;
		Builds[i].Parts.Reset();
		if (IsPreset() || !GConfig->GetString(*Section, *Weapons[i]->GetName(), Line, GGameUserSettingsIni)) continue;
		Line.ParseIntoArray(Names, TEXT("+"));
		for (const FString& N : Names)
			for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : Weapons[i]->AvailableParts)
				if (Ref.GetAssetName() == N && Ref.Get()) Builds[i].Set(Ref->Slot, Ref.Get());
	}
}

void AMW19Frontend::SaveLoadout() const
{
	if (Weapons.Num() == 0 || IsPreset()) return;
	const FString Section = FMW19Loadout::GetSection(ClassIndex);
	GConfig->SetString(*Section, TEXT("Primaria"), *Weapons[Loadout[0]]->GetName(), GGameUserSettingsIni);
	GConfig->SetString(*Section, TEXT("Secundaria"), *Weapons[Loadout[1]]->GetName(), GGameUserSettingsIni);
	if (Kit.Melee) GConfig->SetString(*Section, TEXT("CuerpoACuerpo"), *Kit.Melee->GetName(), GGameUserSettingsIni);
	if (Kit.Lethal) GConfig->SetString(*Section, TEXT("Letal"), *Kit.Lethal->GetName().RightChop(9), GGameUserSettingsIni);			// sin "DA_Equip_"
	if (Kit.Tactical) GConfig->SetString(*Section, TEXT("Tactica"), *Kit.Tactical->GetName().RightChop(9), GGameUserSettingsIni);
	for (int32 i = 0; i < Weapons.Num(); ++i)
	{
		const FString Line = FString::JoinBy(Builds[i].Parts, TEXT("+"), [](const TObjectPtr<UWeaponPartDataAsset>& P) { return GetNameSafe(P); });
		GConfig->SetString(*Section, *Weapons[i]->GetName(), *Line, GGameUserSettingsIni);
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AMW19Frontend::GiveLoadout()
{
	APlayerController* PC = GetPC();
	AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr;
	LoadoutPawn = C;
	if (!C || Weapons.Num() == 0) return;
	C->SetLoadout(Weapons[Loadout[0]], Builds[Loadout[0]].Parts, Weapons[Loadout[1]], Builds[Loadout[1]].Parts, Kit.Melee);
	C->SetEquipment(Kit.Lethal, Kit.Tactical);
	C->SetOperator(FMW19OperatorPick::FromSettings().For(AMW19PlayerState::NoTeam));
}

void AMW19Frontend::EquipWeapon(int32 Index)
{
	if (IsPreset()) return;
	// La misma arma no va en las dos ranuras: si ya estaba en la otra, se intercambian.
	if (Loadout[1 - EditRow] == Index) Loadout[1 - EditRow] = Loadout[EditRow];
	Loadout[EditRow] = Index;
	SaveLoadout();
}

void AMW19Frontend::ShowClass(int32 Index)
{
	if (Index == ClassIndex) return;
	LoadLoadout(Index);
	SelectTime = 0.f;
	RefreshClassOperator();
}

void AMW19Frontend::RefreshClassOperator()
{
	if (ClassOp && Weapons.IsValidIndex(Loadout[EditRow])) ClassOp->HoldWeapon(Weapons[Loadout[EditRow]], Builds[Loadout[EditRow]].Parts);
}

// ---- Cuchillo y granadas ----

FKitInfo MW19Menu::Describe(const UObject* Item)
{
	FKitInfo I;
	if (const UMW19EquipmentDataAsset* E = Cast<UMW19EquipmentDataAsset>(Item)) I = { E->DisplayName.ToString(), E->Description.ToString(), E->Icon, E->ProjectileMesh };
	else if (const UWeaponReceiverDataAsset* W = Cast<UWeaponReceiverDataAsset>(Item)) I = { W->WeaponName.ToString(), W->Description.ToString(), W->HUDIcon, W->ReceiverMesh };
	return I;
}

UObject* AMW19Frontend::KitObject(int32 Card) const
{
	switch (Card)
	{
	case KitPrimary: case KitSecondary: return Weapons.IsValidIndex(Loadout[Card]) ? Weapons[Loadout[Card]].Get() : nullptr;
	case KitMelee: return Kit.Melee;
	case KitTactical: return Kit.Tactical;
	case KitLethal: return Kit.Lethal;
	default: return Weapons.IsValidIndex(Loadout[EditRow]) ? Weapons[Loadout[EditRow]].Get() : nullptr;
	}
}

void AMW19Frontend::ListItems()
{
	static const TCHAR* const Names[3][3] = { { TEXT("DA_Weapon_Knife"), TEXT("DA_Weapon_Fists"), nullptr }, { TEXT("DA_Equip_Flash"), TEXT("DA_Equip_Stun"), TEXT("DA_Equip_Smoke") }, { TEXT("DA_Equip_Frag"), TEXT("DA_Equip_Semtex"), TEXT("DA_Equip_ThrowingKnife") } };
	Items.Reset();
	for (const TCHAR* N : Names[FMath::Clamp(EditItem - KitMelee, 0, 2)])
		if (UObject* O = N ? LoadObject<UObject>(nullptr, *FString::Printf(TEXT("/Game/_main/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr) Items.Add(O);
	Focus = FMath::Max(Items.IndexOfByKey(KitObject(EditItem)), 0);
	Scroll = 0.f;
}

void AMW19Frontend::RefreshItem()
{
	SelectTime = 0.f;
	const FKitInfo I = Describe(Items.IsValidIndex(Focus) ? Items[Focus].Get() : nullptr);
	if (!ItemMesh)
	{
		ItemMesh = NewObject<USkeletalMeshComponent>(this);
		ItemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ItemMesh->bForceMipStreaming = true;
		ItemMesh->RegisterComponent();
	}
	ItemMesh->SetSkeletalMeshAsset(I.Mesh);
	ItemMesh->SetVisibility(I.Mesh != nullptr);
	const FVector X = I.Mesh ? FVector(I.Mesh->GetBounds().BoxExtent) : FVector::ZeroVector;
	ItemSize = static_cast<float>(X.Size()) * 2.f;
	bItemLong = X.GetMax() > 2.2 * (X.X + X.Y + X.Z - X.GetMax() - X.GetMin());
}

// ---- Estado ----

bool AMW19Frontend::OffersSlot(int32 WeaponIndex, EWeaponPartSlot Slot) const
{
	return Slot != EWeaponPartSlot::Receiver && Weapons.IsValidIndex(WeaponIndex) && Weapons[WeaponIndex]->AvailableParts.ContainsByPredicate([Slot](const TSoftObjectPtr<UWeaponPartDataAsset>& R) { return R.Get() && R->Slot == Slot; });
}

int32 AMW19Frontend::ShownWeapon() const
{
	if (Zone == EMW19FrontendZone::Armeria)
	{
		if (Step == EMW19MenuStep::Arma) return ClassWeapons.IsValidIndex(Focus) ? ClassWeapons[Focus] : INDEX_NONE;
	}
	return Loadout[EditRow];
}

int32 AMW19Frontend::ViewOf(EMW19FrontendZone InZone, EMW19MenuStep InStep) const
{
	switch (InZone)
	{
	case EMW19FrontendZone::Inicio: return ViewInicio;
	case EMW19FrontendZone::Operadores: return InStep == EMW19MenuStep::Aspecto ? ViewAspecto : ViewFacciones;
	case EMW19FrontendZone::Armeria:
		if (InStep == EMW19MenuStep::Ficha) InStep = SheetFrom;
		return InStep == EMW19MenuStep::Equipo ? ViewClase : InStep == EMW19MenuStep::Arma || InStep == EMW19MenuStep::Objeto ? ViewArma : ViewArmero;
	default: return ViewCampo;
	}
}

ACameraActor* AMW19Frontend::ViewCamera() const
{
	const int32 V = ViewOf(Zone, Step);
	return Cameras.IsValidIndex(V) ? Cameras[V] : nullptr;
}

int32 AMW19Frontend::FocusCount() const
{
	switch (Zone)
	{
	case EMW19FrontendZone::Inicio: return InSetup() ? FMW19MatchSetup::RowNum + 1 : InOptions() ? 0 : HomeNum;
	case EMW19FrontendZone::Operadores: return Step == EMW19MenuStep::Aspecto ? Skins.Num() + (Skins.Num() > 1 ? 1 : 0) : 0;
	case EMW19FrontendZone::Armeria:
		switch (Step)
		{
		case EMW19MenuStep::Equipo: return KitClass + (IsPreset() ? FMW19Loadout::NumPresets : FMW19Loadout::NumCustom);
		case EMW19MenuStep::Objeto: return Items.Num();
		case EMW19MenuStep::Ficha: return 0;
		case EMW19MenuStep::Arma: return ClassWeapons.Num();
		case EMW19MenuStep::Armero: return NumCards;
		default: return Options.Num();
		}
	default: return 0;
	}
}

void AMW19Frontend::StatBars(const AMW19WeaponActor& Weapon, float Out[6])
{
	const UWeaponReceiverDataAsset* D = Weapon.GetReceiverData();
	if (!D) return;
	const FWeaponAggregatedStats& A = Weapon.GetAggregatedStats();
	const FWeaponBaseStats& St = A.Full;
	const float Sway = D->Stats.Sway.IdleADSSwayDegPerSec > 0.f ? St.Sway.IdleADSSwayDegPerSec / D->Stats.Sway.IdleADSSwayDegPerSec : 1.f;
	Out[0] = 1.f - St.Spread.StandingDeg * A.SpreadMultiplier * FMath::Sqrt(A.RecoilMultiplier) * FMath::Pow(Sway, 0.35f) / 9.f;
	Out[1] = (St.DamageRanges.Num() ? St.DamageRanges[0].Damage : A.Damage) / 50.f;
	Out[2] = (St.DamageRanges.Num() > 1 ? St.DamageRanges[1].StartMeters : A.EffectiveRange / 100.f) / 65.f;
	Out[3] = A.RoundsPerMinute / 1100.f;
	// Movilidad: velocidad al caminar y lo que tarda en apuntar.
	Out[4] = (St.Mobility.MoveSpeed > 0.f ? (St.Mobility.MoveSpeed * A.MovementSpeedMultiplier - 3.f) / 3.f : 0.5f) - (A.ADSSpeedMultiplier - 1.f) * 0.9f;
	Out[5] = 1.f - St.Recoil.RecoilDegPerSecond * A.RecoilMultiplier / 90.f;
	for (int32 i = 0; i < 6; ++i) Out[i] = FMath::Clamp(Out[i], 0.06f, 1.f);
}

void AMW19Frontend::MeasureBars(UWeaponReceiverDataAsset* Weapon, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, float Out[6]) const
{
	// Las stats se suman al armar el arma: se arma una de prueba, oculta, y se tira.
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	AMW19WeaponActor* A = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), FTransform(FVector(0.f, 0.f, -2000.f)), P);
	if (!A) return;
	A->SetActorHiddenInGame(true);
	A->SetPartOverrides(Parts);
	A->InitializeWorldModel(Weapon);
	StatBars(*A, Out);
	A->Destroy();
}

void AMW19Frontend::RefreshWeapon(bool bSpin)
{
	if (WeaponActor) WeaponActor->Destroy();
	WeaponActor = nullptr;
	const int32 Index = ShownWeapon();
	const bool bVoid = InVoid();
	AActor* Pivot = bVoid ? VoidPivot : BenchPivot;
	if (!Weapons.IsValidIndex(Index) || !Pivot || Zone != EMW19FrontendZone::Armeria || (!bVoid && Step != EMW19MenuStep::Arma)) return;
	FMW19WeaponBuild Build = Builds[Index];
	if (Step == EMW19MenuStep::Pieza && Options.IsValidIndex(Focus)) Build.Set(Cards[SlotCard].Slot, Options[Focus]);
	FActorSpawnParameters P;
	P.Owner = this;
	WeaponActor = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), Pivot->GetActorTransform(), P);
	if (!WeaponActor) return;
	WeaponActor->SetPartOverrides(Build.Parts);
	WeaponActor->InitializeWorldModel(Weapons[Index]);
	WeaponActor->SetVisibleRounds(WeaponActor->GetAggregatedStats().MagazineCapacity);
	WeaponActor->SetOwnerVisibility(false, false);
	// Se centra en lo que se ve, no en el origen (que está en la empuñadura). Al elegir una pieza el arma no se corre: vale el centro
	// que tenía como estaba montada.
	if (Step != EMW19MenuStep::Pieza || bSpin)
	{
		FBox Box(ForceInit);
		const FTransform T = WeaponActor->GetActorTransform();
		WeaponActor->ForEachComponent<USkeletalMeshComponent>(false, [&Box, &T](USkeletalMeshComponent* C)
		{
			if (C->GetSkeletalMeshAsset() && C->IsVisible()) Box += C->CalcBounds(C->GetComponentTransform() * T.Inverse()).GetBox();
		});
		if (Box.IsValid) { WeaponCenter = Box.GetCenter(); WeaponSize = Box.GetSize(); }
	}
	StatBars(*WeaponActor, NowBars);
	if (!bVoid) FMemory::Memcpy(BaseBars, NowBars, sizeof(BaseBars));
	if (bSpin) { WeaponSpin = FRotator(0.f, bVoid ? 14.f : 0.f, 0.f); WeaponSpinTarget = FRotator::ZeroRotator; }
	SelectTime = 0.f;
	PlaceWeapon(0.f);
}

void AMW19Frontend::SetClass(int32 NewClass)
{
	ClassTab = (NewClass % NumClasses + NumClasses) % NumClasses;
	ClassWeapons.Reset();
	for (int32 i = 0; i < Weapons.Num(); ++i) if (static_cast<int32>(Weapons[i]->WeaponClass) == ClassTab) ClassWeapons.Add(i);
	Focus = FMath::Max(ClassWeapons.IndexOfByKey(Loadout[EditRow]), 0);
	Scroll = 0.f;
	RefreshWeapon(true);
}

void AMW19Frontend::SetFocus(int32 NewFocus)
{
	if (NewFocus == Focus || NewFocus < 0 || NewFocus >= FocusCount()) return;
	Focus = NewFocus;
	Play(EMW19MenuSound::Move);
	if (Zone == EMW19FrontendZone::Operadores)
	{
		SelectTime = 0.f;
		if (SkinOp) if (UMW19OperatorDataAsset* O = FocusedOperator()) SkinOp->Wear(O, O->MenuClip);
	}
	if (Zone != EMW19FrontendZone::Armeria) return;
	switch (Step)
	{
	case EMW19MenuStep::Equipo:
		if (Focus >= KitClass) ShowClass(Focus - KitClass + (IsPreset() ? FMW19Loadout::NumCustom : 0));
		else if (Focus <= KitSecondary && Focus != EditRow) { EditRow = Focus; RefreshClassOperator(); }
		break;
	case EMW19MenuStep::Arma: RefreshWeapon(true); break;
	case EMW19MenuStep::Pieza: RefreshWeapon(false); break;
	case EMW19MenuStep::Armero: SlotCard = Focus; break;
	case EMW19MenuStep::Objeto: RefreshItem(); break;
	default: break;
	}
}

void AMW19Frontend::GoTo(EMW19FrontendZone NewZone, EMW19MenuStep NewStep, bool bInstant)
{
	PendingZone = NewZone;
	PendingStep = NewStep;
	APlayerController* PC = GetPC();
	if (bInstant || !PC || !PC->PlayerCameraManager) { Apply(true); return; }
	if (NewZone == Zone && NewStep == Step && EditRow == ShownRow && !bWantRange) return;
	// Dentro del mismo decorado la cámara viaja; entre decorados funde a negro.
	if (!bWantRange && ViewOf(NewZone, NewStep) == ViewOf(Zone, Step)) { Apply(false); return; }
	PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, FadeTime, FLinearColor::Black, false, true);
	FadeOut = FadeTime;
}

void AMW19Frontend::Apply(bool bCut)
{
	const EMW19FrontendZone OldZone = Zone;
	const EMW19MenuStep OldStep = Step;
	Zone = PendingZone;
	Step = PendingStep;
	ShownRow = EditRow;
	ZoneTime = 0.f;
	FadeOut = -1.f;
	APlayerController* PC = GetPC();
	if (!PC) return;
	if (bWantRange)
	{
		bWantRange = false;
		bInMenu = false;
		FMW19MenuInput::SetMenuMode(*PC, false);
		GiveLoadout();
		if (PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
	}
	else
	{
		bInMenu = true;
		FMW19MenuInput::SetMenuMode(*PC, true);
		if (Zone == EMW19FrontendZone::Inicio)
		{
			// Al armar una partida, el foco va a COMENZAR: con lo de la última vez alcanza con apretar dos veces. Al volver, queda en su modo.
			if (InSetup()) Focus = FMW19MatchSetup::RowNum;
			else if (InOptions()) Menu->Page.Open();
			else Focus = OldZone != Zone ? HomeTeams : OldStep == EMW19MenuStep::Opciones ? HomeOptions : OldStep == EMW19MenuStep::Partida && Setup.Mode == EMW19Mode::FreeForAll ? HomeFree : HomeTeams;
		}
		if (Zone == EMW19FrontendZone::Operadores)
		{
			bPreview = false;
			SelectTime = 0.f;
			if (Step == EMW19MenuStep::Aspecto)
			{
				const int32 On = Skins.IndexOfByKey(Pick.Choice[Side]), First = Skins.Num() > 1 ? 1 : 0;
				Focus = On == INDEX_NONE ? First : Pick.RandomSkin[Side] ? 0 : On + First;
				if (SkinOp && Skins.Num())
				{
					UMW19OperatorDataAsset* O = Skins[FMath::Max(On, 0)];
					SkinOp->Spin = SkinOp->SpinTarget = 0.f;
					SkinOp->Wear(O, O->MenuClip);
				}
			}
			else RefreshFactions();
		}
		if (Zone == EMW19FrontendZone::Campo) { Focus = 0; GiveLoadout(); }			// se ve al jugador de espaldas en el puesto
		if (Zone == EMW19FrontendZone::Armeria) ApplyStep(OldZone == Zone, OldStep);
		if (bCut) { bGunCamSet = false; FMemory::Memcpy(ShownBars, NowBars, sizeof(ShownBars)); }
		if (ACameraActor* Cam = ViewCamera())
		{
			if (bCut) PC->SetViewTarget(Cam);
			else if (PC->GetViewTarget() != Cam) PC->SetViewTargetWithBlend(Cam, 0.45f, VTBlend_Cubic);
		}
	}
	for (TActorIterator<AMW19DisplayOperator> It(GetWorld()); It; ++It) It->SetAsleep(!bInMenu);
	if (UMW19LookSubsystem* Look = GetWorld()->GetSubsystem<UMW19LookSubsystem>()) Look->SetMenuBlur(bInMenu && InOptions());
	if (bCut && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.35f, FLinearColor::Black, false, false);
	Menu->In.Reset();
	Menu->Hits.Reset();
	bDragging = false;
}

void AMW19Frontend::ApplyStep(bool bFromArmory, EMW19MenuStep OldStep)
{
	if (Weapons.Num() == 0) return;
	const bool bFromSheet = bFromArmory && OldStep == EMW19MenuStep::Ficha;
	const bool bWasVoid = bFromArmory && (OldStep == EMW19MenuStep::Pieza || OldStep == EMW19MenuStep::Armero || (bFromSheet && SheetFrom == EMW19MenuStep::Armero));
	if (ItemMesh && Step != EMW19MenuStep::Objeto && Step != EMW19MenuStep::Ficha) ItemMesh->SetVisibility(false);
	switch (Step)
	{
	case EMW19MenuStep::Equipo:
		if (!bFromArmory) { LoadLoadout(FMW19Loadout::GetActive()); EditRow = 0; if (ClassOp) ClassOp->Spin = ClassOp->SpinTarget = 0.f; }
		Focus = !bFromArmory ? KitPrimary : bFromSheet ? SheetFocus : OldStep == EMW19MenuStep::Armero ? KitSmith : OldStep == EMW19MenuStep::Objeto ? EditItem : EditRow;
		SelectTime = 0.f;
		RefreshWeapon(true);
		RefreshClassOperator();
		break;
	case EMW19MenuStep::Arma:
		SetClass(bFromSheet ? ClassTab : static_cast<int32>(Weapons[Loadout[EditRow]]->WeaponClass));
		if (bFromSheet && ClassWeapons.IsValidIndex(SheetFocus)) { Focus = SheetFocus; RefreshWeapon(true); }
		break;
	case EMW19MenuStep::Objeto:
		ListItems();
		if (bFromSheet && Items.IsValidIndex(SheetFocus)) Focus = SheetFocus;
		RefreshItem();
		break;
	case EMW19MenuStep::Armero:
		Focus = SlotCard;
		RefreshWeapon(!bWasVoid);
		MeasureBars(Weapons[Loadout[EditRow]], {}, BaseBars);		// verde y rojo: contra el arma de fábrica
		break;
	case EMW19MenuStep::Pieza:
	{
		const int32 W = Loadout[EditRow];
		const UWeaponPartDataAsset* Now = Builds[W].Find(Cards[SlotCard].Slot);
		Options.Reset();
		Options.Add(nullptr);
		Focus = 0;
		for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : Weapons[W]->AvailableParts)
		{
			UWeaponPartDataAsset* D = Ref.Get();
			if (!D || D->Slot != Cards[SlotCard].Slot) continue;
			if (D == Now) Focus = Options.Num();
			Options.Add(D);
		}
		Scroll = static_cast<float>(FMath::Clamp(Focus - 2, 0, FMath::Max(Options.Num() - 4, 0)));
		RefreshWeapon(!bWasVoid);
		FMemory::Memcpy(BaseBars, NowBars, sizeof(BaseBars));		// contra lo que está montado
		break;
	}
	default: break;
	}
}

void AMW19Frontend::EnterRange()
{
	if (!bInMenu || IsBusy() || HasDialog()) return;
	Play(EMW19MenuSound::Select);
	bWantRange = true;
	GoTo(EMW19FrontendZone::Campo, EMW19MenuStep::Equipo);
}

void AMW19Frontend::SetDummies(bool bOn, bool bSave)
{
	bDummies = bOn;
	for (TActorIterator<AMW19TargetDummy> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("FE.Maniqui"))) continue;
		It->SetActorHiddenInGame(!bOn);
		It->SetActorEnableCollision(bOn);
		It->SetActorTickEnabled(bOn);
	}
	if (!bSave || MW19Options::IsIsolated()) return;
	GConfig->SetInt(TEXT("MW19.Campo"), TEXT("Maniquies"), bOn ? 1 : 0, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AMW19Frontend::BackToMenu()
{
	if (bInMenu) return;
	bInMenu = true;
	Play(EMW19MenuSound::Back);
	SetZone(EMW19FrontendZone::Inicio, true);
}

// ---- Partida ----

void AMW19Frontend::OpenSetup(EMW19Mode Mode)
{
	if (!bInMenu || IsBusy()) return;
	Setup.Load(Mode);
	SelectTime = 0.f;
	GoTo(EMW19FrontendZone::Inicio, EMW19MenuStep::Partida);
}

void AMW19Frontend::StepRow(int32 Row, int32 Dir, bool bWrap)
{
	if (Row < 0 || Row >= FMW19MatchSetup::RowNum) return;
	if (!Setup.Step(Row, Dir, bWrap)) return;
	Play(EMW19MenuSound::Adjust);
	if (Row == FMW19MatchSetup::RowMap) SelectTime = 0.f;
}

void AMW19Frontend::StartMatch()
{
	if (!bInMenu || IsBusy() || !InSetup()) return;
	Play(EMW19MenuSound::Equip);
	LeaveTime = 0.f;
}

// ---- Navegación ----

void AMW19Frontend::Move(int32 DX, int32 DY)
{
	if (!bInMenu || IsBusy() || InOptions()) return;
	if (!NoticeTitle.IsEmpty()) return;
	if (bAskQuit)
	{
		const int32 New = FMath::Clamp(QuitFocus + (DX ? DX : DY), 0, 1);
		if (New != QuitFocus) { QuitFocus = New; Play(EMW19MenuSound::Move); }
		return;
	}
	if (InSetup() && DX) { StepRow(Focus, DX, false); return; }
	if (bPreview) { bPreview = false; return; }
	if (Zone == EMW19FrontendZone::Operadores && Step != EMW19MenuStep::Aspecto) { MoveFaction(DX, DY); return; }
	if (Zone != EMW19FrontendZone::Armeria) { SetFocus(Focus + DY); return; }
	if (Step == EMW19MenuStep::Equipo) SetFocus(KitNeighbor(DX, DY));
	else if (Step == EMW19MenuStep::Armero)
	{
		if (DX) SetFocus(Focus < TopCards ? FMath::Clamp(Focus + DX, 0, TopCards - 1) : FMath::Clamp(Focus + DX, TopCards, NumCards - 1));
		else if ((DY > 0) == (Focus < TopCards))
		{
			// A la otra fila: la ficha más cercana en horizontal.
			int32 Best = Focus;
			float D = MAX_flt;
			for (int32 i = DY > 0 ? TopCards : 0; i < (DY > 0 ? NumCards : TopCards); ++i)
			{
				const float E = FMath::Abs(Cards[i].X - Cards[Focus].X);
				if (E < D) { D = E; Best = i; }
			}
			SetFocus(Best);
		}
	}
	else if (DX && Step == EMW19MenuStep::Arma) MoveTab(DX);
	else SetFocus(Focus + DY);
}

int32 AMW19Frontend::KitNeighbor(int32 DX, int32 DY) const
{
	const int32 First = IsPreset() ? FMW19Loadout::NumCustom : 0, Mine = KitClass + ClassIndex - First;
	if (Focus >= KitClass)
	{
		// De la lista a la ficha que está a la misma altura.
		static const int32 Beside[] = { KitPrimary, KitPrimary, KitPrimary, KitSecondary, KitSecondary, KitSecondary, KitMelee, KitMelee, KitTactical, KitTactical };
		return DY ? FMath::Clamp(Focus + DY, static_cast<int32>(KitClass), FocusCount() - 1) : DX > 0 ? Beside[FMath::Min(Focus - KitClass, 9)] : Focus;
	}
	switch (Focus)
	{
	case KitPrimary: return DX > 0 ? KitSmith : DX < 0 ? Mine : DY > 0 ? KitSecondary : Focus;
	case KitSecondary: return DX > 0 ? KitSmith : DX < 0 ? Mine : DY > 0 ? KitMelee : KitPrimary;
	case KitMelee: return DX < 0 ? Mine : DX > 0 ? Focus : DY > 0 ? KitTactical : KitSecondary;
	case KitTactical: return DX < 0 ? Mine : DX > 0 ? KitLethal : DY < 0 ? KitMelee : Focus;
	case KitLethal: return DX < 0 ? KitTactical : DY < 0 ? KitMelee : Focus;
	case KitSmith: return DX < 0 ? EditRow : DY > 0 ? KitSheet : DY < 0 && EditRow == 1 ? KitPrimary : Focus;
	case KitSheet: return DX < 0 ? EditRow : DY < 0 ? KitSmith : DY > 0 ? (EditRow == 0 ? KitSecondary : KitMelee) : Focus;
	default: return Focus;
	}
}

void AMW19Frontend::AcceptKit()
{
	if (Focus >= KitClass)
	{
		FMW19Loadout::SetActive(ClassIndex);
		Play(EMW19MenuSound::Equip);
		return;
	}
	if (Focus == KitSheet) { OpenSheet(); return; }
	if (IsPreset()) { DenyTime = 0.f; Play(EMW19MenuSound::Deny); return; }		// los de fábrica no se cambian
	Play(EMW19MenuSound::Select);
	if (Focus <= KitSecondary) { EditRow = Focus; GoTo(Zone, EMW19MenuStep::Arma); }
	else if (Focus == KitSmith) GoTo(Zone, EMW19MenuStep::Armero);
	else { EditItem = Focus; GoTo(Zone, EMW19MenuStep::Objeto); }
}

void AMW19Frontend::MoveTab(int32 Dir)
{
	if (!bInMenu || IsBusy() || HasDialog()) return;
	if (InSetup())
	{
		// Las pestañas de la página "Partida" son los modos; cada uno recuerda lo suyo.
		Play(EMW19MenuSound::Tab);
		Setup.Load(Setup.Mode == EMW19Mode::TeamDeathmatch ? EMW19Mode::FreeForAll : EMW19Mode::TeamDeathmatch);
		SelectTime = 0.f;
		return;
	}
	if (Zone == EMW19FrontendZone::Armeria && Step == EMW19MenuStep::Arma) { Play(EMW19MenuSound::Tab); SetClass(ClassTab + Dir); return; }
	if (InVoid() || bPreview || Step == EMW19MenuStep::Ficha || Step == EMW19MenuStep::Objeto || Step == EMW19MenuStep::Aspecto) return;
	Play(EMW19MenuSound::Tab);
	SetZone(static_cast<EMW19FrontendZone>((static_cast<int32>(Zone) + Dir + 4) % 4));
}

void AMW19Frontend::Accept()
{
	if (!bInMenu || IsBusy()) return;
	auto Deny = [this]() { DenyTime = 0.f; Play(EMW19MenuSound::Deny); };
	if (!NoticeTitle.IsEmpty()) { NoticeTitle.Reset(); Play(EMW19MenuSound::Select); return; }
	if (bAskQuit)
	{
		if (QuitFocus == 0) { UKismetSystemLibrary::QuitGame(this, GetPC(), EQuitPreference::Quit, false); return; }
		bAskQuit = false;
		Play(EMW19MenuSound::Back);
		return;
	}
	if (InSetup())
	{
		if (Focus >= FMW19MatchSetup::RowNum) StartMatch(); else StepRow(Focus, 1, true);
		return;
	}
	if (Zone == EMW19FrontendZone::Inicio)
	{
		switch (Focus)
		{
		case HomeTeams: Play(EMW19MenuSound::Select); OpenSetup(EMW19Mode::TeamDeathmatch); break;
		case HomeFree: Play(EMW19MenuSound::Select); OpenSetup(EMW19Mode::FreeForAll); break;
		case HomeRange: EnterRange(); break;
		case HomeOptions: Play(EMW19MenuSound::Select); GoTo(Zone, EMW19MenuStep::Opciones); break;
		case HomeQuit: Play(EMW19MenuSound::Select); bAskQuit = true; QuitFocus = 1; break;
		default: break;
		}
		return;
	}
	if (Zone == EMW19FrontendZone::Campo) { EnterRange(); return; }
	if (Zone == EMW19FrontendZone::Operadores) { if (bPreview) bPreview = false; else EquipOperator(); return; }
	if (Zone != EMW19FrontendZone::Armeria) return;
	switch (Step)
	{
	case EMW19MenuStep::Equipo: AcceptKit(); break;
	case EMW19MenuStep::Objeto:
		if (!Items.IsValidIndex(Focus)) { Deny(); break; }
		if (EditItem == KitMelee) Kit.Melee = Cast<UWeaponReceiverDataAsset>(Items[Focus]);
		else (EditItem == KitLethal ? Kit.Lethal : Kit.Tactical) = Cast<UMW19EquipmentDataAsset>(Items[Focus]);
		SaveLoadout();
		Play(EMW19MenuSound::Equip);
		GoTo(Zone, EMW19MenuStep::Equipo);
		break;
	case EMW19MenuStep::Arma:
		if (!ClassWeapons.IsValidIndex(Focus)) { Deny(); break; }
		EquipWeapon(ClassWeapons[Focus]);
		Play(EMW19MenuSound::Equip);
		GoTo(Zone, EMW19MenuStep::Equipo);
		break;
	case EMW19MenuStep::Armero:
		if (!OffersSlot(Loadout[EditRow], Cards[Focus].Slot)) { Deny(); break; }
		Play(EMW19MenuSound::Select);
		GoTo(Zone, EMW19MenuStep::Pieza);
		break;
	case EMW19MenuStep::Pieza:
		if (!Options.IsValidIndex(Focus)) break;
		Builds[Loadout[EditRow]].Set(Cards[SlotCard].Slot, Options[Focus]);
		SaveLoadout();
		Play(EMW19MenuSound::Equip);
		GoTo(Zone, EMW19MenuStep::Armero);
		break;
	default: break;
	}
}

void AMW19Frontend::Back()
{
	if (!bInMenu || IsBusy()) return;
	if (!NoticeTitle.IsEmpty()) { NoticeTitle.Reset(); Play(EMW19MenuSound::Back); return; }
	if (bAskQuit) { bAskQuit = false; Play(EMW19MenuSound::Back); return; }
	if (InSetup()) { Setup.Save(); Play(EMW19MenuSound::Back); SetZone(EMW19FrontendZone::Inicio); return; }
	if (InOptions()) { Play(EMW19MenuSound::Back); SetZone(EMW19FrontendZone::Inicio); return; }
	if (Zone == EMW19FrontendZone::Inicio) { bAskQuit = true; QuitFocus = 1; Play(EMW19MenuSound::Select); return; }		// atrás en la primera página: salir del juego
	Play(EMW19MenuSound::Back);
	if (bPreview) { bPreview = false; return; }
	if (Step != EMW19MenuStep::Equipo) GoTo(Zone, Step == EMW19MenuStep::Pieza ? EMW19MenuStep::Armero : Step == EMW19MenuStep::Ficha ? SheetFrom : EMW19MenuStep::Equipo);
	else SetZone(EMW19FrontendZone::Inicio);
}

void AMW19Frontend::OpenGunsmith()
{
	if (!bInMenu || IsBusy() || Zone != EMW19FrontendZone::Armeria) return;
	if (IsPreset()) { DenyTime = 0.f; Play(EMW19MenuSound::Deny); return; }
	if (Step == EMW19MenuStep::Equipo) {}		// la última arma en foco
	else if (Step == EMW19MenuStep::Arma && ClassWeapons.IsValidIndex(Focus)) EquipWeapon(ClassWeapons[Focus]);
	else return;
	Play(EMW19MenuSound::Select);
	GoTo(Zone, EMW19MenuStep::Armero);
}

void AMW19Frontend::Unequip(bool bAll)
{
	if (!bInMenu || IsBusy() || Zone != EMW19FrontendZone::Armeria || Step != EMW19MenuStep::Armero) return;
	FMW19WeaponBuild& B = Builds[Loadout[EditRow]];
	if (B.Parts.Num() == 0 || (!bAll && !B.Find(Cards[Focus].Slot))) { DenyTime = 0.f; Play(EMW19MenuSound::Deny); return; }
	if (bAll) B.Parts.Reset(); else B.Set(Cards[Focus].Slot, nullptr);
	SaveLoadout();
	Play(EMW19MenuSound::Back);
	RefreshWeapon(false);
}

void AMW19Frontend::PressKey(int32 Key)
{
	switch (static_cast<EMW19MenuKey>(Key))
	{
	case EMW19MenuKey::Accept: Accept(); break;
	case EMW19MenuKey::Back: Back(); break;
	case EMW19MenuKey::Gunsmith: if (Zone == EMW19FrontendZone::Operadores) OpenSkins(); else OpenGunsmith(); break;
	case EMW19MenuKey::Details: OpenSheet(); break;
	case EMW19MenuKey::Preview: if (!IsBusy() && Zone == EMW19FrontendZone::Operadores && Step == EMW19MenuStep::Aspecto) { bPreview = !bPreview; Play(EMW19MenuSound::Select); } break;
	case EMW19MenuKey::Favorite:
		if (IsBusy()) break;
		if (Zone == EMW19FrontendZone::Operadores) SetFavorite(Step == EMW19MenuStep::Aspecto ? Side : 1 - Pick.Favorite);
		else if (Zone == EMW19FrontendZone::Campo) { SetDummies(!bDummies); Play(EMW19MenuSound::Tab); }
		else if (Zone == EMW19FrontendZone::Armeria && Step == EMW19MenuStep::Equipo)
		{
			// Propios o de fábrica; al volver a los propios queda el que se usa.
			const int32 Active = FMW19Loadout::GetActive();
			Play(EMW19MenuSound::Tab);
			ShowClass(IsPreset() ? (Active < FMW19Loadout::NumCustom ? Active : 0) : (Active < FMW19Loadout::NumCustom ? FMW19Loadout::NumCustom : Active));
			Focus = KitClass + ClassIndex - (IsPreset() ? FMW19Loadout::NumCustom : 0);
		}
		break;
	case EMW19MenuKey::Remove: Unequip(false); break;
	case EMW19MenuKey::RemoveAll: Unequip(true); break;
	case EMW19MenuKey::Range: EnterRange(); break;
	default: break;
	}
}

void AMW19Frontend::Command(const TArray<FString>& A)
{
	const FString K = A.Num() ? A[0].ToLower() : FString(TEXT("0"));
	const int32 N = A.Num() > 1 ? FCString::Atoi(*A[1]) : 0;
	if (K.IsNumeric()) { if (!bInMenu) BackToMenu(); SetZone(static_cast<EMW19FrontendZone>(FMath::Clamp(FCString::Atoi(*K), 0, 3))); }
	else if (K == TEXT("equipo")) GoTo(EMW19FrontendZone::Armeria, EMW19MenuStep::Equipo);
	else if (K == TEXT("arma")) { EditRow = FMath::Clamp(N, 0, 1); GoTo(EMW19FrontendZone::Armeria, EMW19MenuStep::Arma); }
	else if (K == TEXT("armero")) { EditRow = FMath::Clamp(N, 0, 1); GoTo(EMW19FrontendZone::Armeria, EMW19MenuStep::Armero); }
	else if (K == TEXT("pieza") && A.Num() > 1)
	{
		for (int32 i = 0; i < Weapons.Num(); ++i)
			for (const TSoftObjectPtr<UWeaponPartDataAsset>& R : Weapons[i]->AvailableParts)
				if (R.Get() && R.GetAssetName() == A[1]) Builds[i].Set(R->Slot, R.Get());
		SaveLoadout();
		RefreshWeapon(false);
	}
	else if (K == TEXT("aspectos")) PressKey(static_cast<int32>(EMW19MenuKey::Gunsmith));
	else if (K == TEXT("ficha")) PressKey(static_cast<int32>(EMW19MenuKey::Details));
	else if (K == TEXT("maniquies")) SetDummies(A.Num() > 1 ? N != 0 : !bDummies);
	else if (K == TEXT("favorita") || K == TEXT("fabrica")) PressKey(static_cast<int32>(EMW19MenuKey::Favorite));
	else if (K == TEXT("previa")) PressKey(static_cast<int32>(EMW19MenuKey::Preview));
	else if (K == TEXT("objeto")) { EditItem = FMath::Clamp(N, static_cast<int32>(KitMelee), static_cast<int32>(KitLethal)); GoTo(EMW19FrontendZone::Armeria, EMW19MenuStep::Objeto); }
	else if (K == TEXT("arriba")) Move(0, -1);
	else if (K == TEXT("abajo")) Move(0, 1);
	else if (K == TEXT("izq") || K == TEXT("prev")) Move(-1, 0);
	else if (K == TEXT("der") || K == TEXT("next")) Move(1, 0);
	else if (K == TEXT("ok")) Accept();
	else if (K == TEXT("atras")) Back();
	else if (K == TEXT("tab")) MoveTab(1);
	else if (K == TEXT("foco")) { if (Zone == EMW19FrontendZone::Operadores && Step != EMW19MenuStep::Aspecto) FocusFaction(N / 64, N % 64); else SetFocus(N); }
	else if (K == TEXT("clase")) SetClass(N);
	else if (K == TEXT("quitar")) Unequip(false);
	else if (K == TEXT("quitartodo")) Unequip(true);
	else if (K == TEXT("jugar")) EnterRange();
	else if (K == TEXT("partida")) OpenSetup(A.Num() > 1 && FMW19MatchSetup::ModeFromKey(A[1]) != EMW19Mode::Practice ? FMW19MatchSetup::ModeFromKey(A[1]) : EMW19Mode::TeamDeathmatch);
	else if (K == TEXT("comenzar")) StartMatch();
	else if (K == TEXT("opciones")) GoTo(EMW19FrontendZone::Inicio, EMW19MenuStep::Opciones);
	else if (K == TEXT("reset"))
	{
		if (!IsPreset()) GConfig->EmptySection(*FMW19Loadout::GetSection(ClassIndex), GGameUserSettingsIni);
		LoadLoadout(ClassIndex);
		RefreshWeapon(false);
	}
}

// ---- Cuadro a cuadro ----

void AMW19Frontend::TickInput(float DeltaSeconds)
{
	APlayerController* PC = GetPC();
	FMW19MenuInput& In = Menu->In;
	const bool bPage = InOptions() && !HasDialog();
	In.Read(*PC, DeltaSeconds, bPage && Menu->Page.WantsRawKeys());
	if (IsBusy()) return;
	if (bPage)
	{
		if (!Menu->Page.Tick(In, *PC, DeltaSeconds)) Back();
		return;
	}

	// ---- Ratón ----
	const FMW19MenuHit* Over = bDragging ? nullptr : In.Over(Menu->Hits);
	const uint8 Kind = Over ? Over->Kind : 255;
	const int32 Arg = Over ? Over->Arg : 0;
	if (In.bMoved || In.bClick)
	{
		if (Kind == HitItem && Zone == EMW19FrontendZone::Operadores && Step != EMW19MenuStep::Aspecto) FocusFaction(Arg / 64, Arg % 64);
		else if (Kind == HitItem || Kind == HitLess || Kind == HitMore) SetFocus(Arg);
		if (Kind == HitDialog && bAskQuit && QuitFocus != Arg) { QuitFocus = Arg; Play(EMW19MenuSound::Move); }
	}
	AMW19DisplayOperator* Model = TurnTarget();
	if (In.bClick)
	{
		switch (Kind)
		{
		case HitStar: SetFavorite(Arg); return;
		case HitZone: if (Arg != static_cast<int32>(Zone)) { Play(EMW19MenuSound::Tab); SetZone(static_cast<EMW19FrontendZone>(Arg)); } return;
		case HitClass:
			if (InSetup()) { if (Arg != (Setup.Mode == EMW19Mode::FreeForAll ? 1 : 0)) MoveTab(1); }
			else if (Step == EMW19MenuStep::Equipo) { if ((Arg == 1) != IsPreset()) PressKey(static_cast<int32>(EMW19MenuKey::Favorite)); }
			else if (Arg != ClassTab) { Play(EMW19MenuSound::Tab); SetClass(Arg); }
			return;
		case HitItem: case HitDialog: Accept(); return;
		case HitLess: StepRow(Arg, -1, false); return;
		case HitMore: StepRow(Arg, 1, false); return;
		case HitKey: PressKey(Arg); return;
		default: bDragging = InVoid() || Model; break;
		}
	}
	if (!In.bDown) bDragging = false;

	// ---- Girar el arma del armero o al operador: arrastrando o con la palanca derecha ----
	FVector2D Turn = bDragging ? In.Drag : FVector2D::ZeroVector;
	if ((InVoid() || Model) && PC->PlayerInput)
	{
		const FVector2D Stick(PC->PlayerInput->GetRawKeyValue(EKeys::Gamepad_RightX), -PC->PlayerInput->GetRawKeyValue(EKeys::Gamepad_RightY));
		if (Stick.Size() > 0.25) Turn += Stick * (700.0 * DeltaSeconds);
	}
	if (Model) Model->SpinTarget -= Turn.X * 0.35f;		// queda como se lo deja
	else if (!Turn.IsZero())
	{
		WeaponSpinTarget.Yaw -= Turn.X * 0.35f;
		WeaponSpinTarget.Pitch = FMath::Clamp(WeaponSpinTarget.Pitch + Turn.Y * 0.25f, -60.f, 60.f);
	}
	if (bDragging || !Turn.IsZero()) DragIdle = 0.f;
	else if ((DragIdle += DeltaSeconds) > 1.2f) WeaponSpinTarget = FRotator::ZeroRotator;		// al soltarla vuelve sola al perfil

	// ---- Teclado y mando ----
	if (In.bBack) { Back(); return; }
	if (In.bAccept) { Accept(); return; }
	if (In.Tab) { MoveTab(In.Tab); return; }
	// Un mismo botón del mando hace cosas distintas según la página: cada una atiende solo las suyas.
	auto Listens = [this](EMW19MenuKey K)
	{
		const bool bOps = Zone == EMW19FrontendZone::Operadores, bArmory = Zone == EMW19FrontendZone::Armeria;
		switch (K)
		{
		case EMW19MenuKey::Gunsmith: return bOps ? Step != EMW19MenuStep::Aspecto : bArmory && (Step == EMW19MenuStep::Equipo || Step == EMW19MenuStep::Arma);
		case EMW19MenuKey::Remove: case EMW19MenuKey::RemoveAll: return bArmory && Step == EMW19MenuStep::Armero;
		case EMW19MenuKey::Preview: return bOps && Step == EMW19MenuStep::Aspecto;
		case EMW19MenuKey::Favorite: return bOps || Zone == EMW19FrontendZone::Campo || (bArmory && Step == EMW19MenuStep::Equipo);
		case EMW19MenuKey::Details: return bArmory && Step != EMW19MenuStep::Ficha && Step != EMW19MenuStep::Pieza;
		default: return true;
		}
	};
	for (const EMW19MenuKey K : { EMW19MenuKey::Gunsmith, EMW19MenuKey::Remove, EMW19MenuKey::RemoveAll, EMW19MenuKey::Range, EMW19MenuKey::Preview, EMW19MenuKey::Details, EMW19MenuKey::Favorite })
		if (Listens(K) && FMW19MenuInput::Pressed(*PC, K)) { PressKey(static_cast<int32>(K)); return; }
	if (In.DX || In.DY || In.Wheel) Move(In.DX, In.DY ? In.DY : -In.Wheel);
}

void AMW19Frontend::PlaceWeapon(float DeltaSeconds)
{
	if (ItemMesh && ItemMesh->IsVisible() && BenchPivot && ItemMesh->GetSkeletalMeshAsset())
	{
		// Granada: parada en el banco, girando despacio para verla entera. Cuchillo o puño (alargado): acostado de costado como las armas, apenas meciéndose.
		const FBoxSphereBounds B = ItemMesh->GetSkeletalMeshAsset()->GetBounds();
		const FVector X = B.BoxExtent;
		const int32 L = X.X >= X.Y && X.X >= X.Z ? 0 : X.Y >= X.Z ? 1 : 2, M = L == 0 ? (X.Y >= X.Z ? 1 : 2) : L == 1 ? (X.X >= X.Z ? 0 : 2) : (X.X >= X.Y ? 0 : 1);
		FQuat Q = FRotator(0.f, IdleTime * 14.f, 0.f).Quaternion();
		float Up = X.Z - 3.f;
		if (bItemLong)
		{
			FVector Long = FVector::ZeroVector, Mid = FVector::ZeroVector;
			Long[L] = B.Origin[L] < 0.0 ? -1.0 : 1.0; Mid[M] = 1.0;
			Q = FQuat(FVector::UpVector, FMath::DegreesToRadians(5.f * FMath::Sin(IdleTime * 0.5f))) * BenchPivot->GetActorQuat() * FRotationMatrix::MakeFromXZ(Long, Mid).ToQuat().Inverse();
			Up = -2.5f;
		}
		ItemMesh->SetWorldLocationAndRotation(BenchPivot->GetActorLocation() + FVector(0.f, 0.f, Up + 3.f * FMath::Exp(-SelectTime * 14.f)) - Q.RotateVector(B.Origin), Q);
	}
	if (!WeaponActor || Zone != EMW19FrontendZone::Armeria) return;
	if (InVoid() && VoidPivot)
	{
		WeaponSpin.Yaw = FMath::FInterpTo(WeaponSpin.Yaw, WeaponSpinTarget.Yaw, DeltaSeconds, 6.f);
		WeaponSpin.Pitch = FMath::FInterpTo(WeaponSpin.Pitch, WeaponSpinTarget.Pitch, DeltaSeconds, 6.f);
		// Flota en el vacío: medio grado y 2 mm, lento. El mouse la gira a los lados sobre la vertical y arriba/abajo sobre el cañón.
		const FQuat Q = FRotator(0.f, WeaponSpin.Yaw + 0.7f * FMath::Sin(IdleTime * 0.35f), 0.f).Quaternion() * VoidPivot->GetActorQuat() * FRotator(0.f, 0.f, WeaponSpin.Pitch + 0.5f * FMath::Sin(IdleTime * 0.45f)).Quaternion();
		WeaponActor->SetActorLocationAndRotation(VoidPivot->GetActorLocation() + FVector(0.f, 0.f, 0.2f * FMath::Sin(IdleTime * 0.8f)) - Q.RotateVector(WeaponCenter), Q);
	}
	else if (!InVoid() && BenchPivot)
	{
		// Acostada sobre las bolsas; al elegirla cae los últimos centímetros.
		const FQuat Q = BenchPivot->GetActorQuat();
		WeaponActor->SetActorLocationAndRotation(BenchPivot->GetActorLocation() + FVector(0.f, 0.f, 3.f * FMath::Exp(-SelectTime * 14.f)) - Q.RotateVector(WeaponCenter), Q);
	}
}

FVector AMW19Frontend::SlotAnchor(int32 Card) const
{
	if (!WeaponActor) return FVector::ZeroVector;
	const UWeaponPartDataAsset* D = WeaponActor->GetEquippedPart(Cards[Card].Slot);
	const UWeaponPartDataAsset* BarrelPart = WeaponActor->GetEquippedPart(EWeaponPartSlot::Barrel);
	FBox Whole(ForceInit), Part(ForceInit), Barrel(ForceInit);
	WeaponActor->ForEachComponent<USkeletalMeshComponent>(false, [&](USkeletalMeshComponent* C)
	{
		if (!C->GetSkeletalMeshAsset() || !C->IsVisible()) return;
		const FBox B = C->Bounds.GetBox();
		Whole += B;
		if (D && C->GetSkeletalMeshAsset() == D->PartMesh) Part += B;
		if (BarrelPart && C->GetSkeletalMeshAsset() == BarrelPart->PartMesh) Barrel += B;
	});
	if (!Whole.IsValid) return WeaponActor->GetActorLocation();
	if (Part.IsValid) return Part.GetCenter();
	const FBox B = Barrel.IsValid ? Barrel : Whole;
	const FVector C = B.GetCenter();
	switch (Card)
	{
	case 0: return FVector(B.Max.X - 2.f, C.Y, C.Z);									// bocacha: la punta (la boca mira a +X)
	case 2: return FVector(FMath::Lerp(B.Min.X, B.Max.X, 0.45f), C.Y, C.Z + 2.f);		// láser: costado del guardamanos
	case 5: return FVector(FMath::Lerp(B.Min.X, B.Max.X, 0.38f), C.Y, B.Min.Z + 1.f);	// acople: debajo del guardamanos
	case 3: return FVector(Whole.GetCenter().X - 6.f, C.Y, Whole.Max.Z - 5.f);			// mira: arriba del cajón
	default: return Whole.GetCenter();
	}
}

void AMW19Frontend::TickCamera(float DeltaSeconds)
{
	ACameraActor* Cam = ViewCamera();
	if (!Cam) return;
	const bool bArmory = Zone == EMW19FrontendZone::Armeria, bVoid = InVoid(), bPlate = Cam == Cameras[ViewFacciones];		// la lámina de las facciones está alineada con los textos: ahí la cámara no se mueve
	// Respiración lenta con tres senos sin relación entre sí, nunca se ve el bucle.
	const float A = CameraSwayDeg * (bPlate ? 0.f : bVoid ? 0.15f : (bArmory ? 0.3f : 1.f));
	const FRotator R(A * FMath::Sin(IdleTime * 0.41f) + A * 0.4f * FMath::Sin(IdleTime * 0.97f), A * 1.3f * FMath::Sin(IdleTime * 0.29f + 1.f), A * 0.35f * FMath::Sin(IdleTime * 0.53f + 2.f));
	if (bVoid && VoidPivot)
	{
		if (!WeaponActor) return;
		// La cámara mira a +Y y la boca queda a la izquierda. El arma ocupa el 69 % del ancho, centrada en (1030, 530), como en MW19.
		const float Tan = FMath::Tan(FMath::DegreesToRadians(Cam->GetCameraComponent()->FieldOfView * 0.5f));
		const float Full = FMath::Max3(static_cast<float>(WeaponSize.X) / 1.38f, static_cast<float>(WeaponSize.Z) / (0.84f * 0.5625f), 62.f / 1.38f) / Tan;
		const FVector Home = VoidPivot->GetActorLocation();
		FVector Goal(70.f / 960.f * Full * Tan, Full, -10.f / 960.f * Full * Tan);
		if (Step == EMW19MenuStep::Pieza)
		{
			// De cerca, con la pieza a la derecha de la lista.
			const FVector P = SlotAnchor(SlotCard) - Home;
			const float D = Full * 0.70f;
			Goal = FVector(P.X * 0.88f + 440.f / 960.f * D * Tan, D, P.Z * 0.7f - 30.f / 960.f * D * Tan);
		}
		GunCam = bGunCamSet ? FMath::VInterpTo(GunCam, Goal, DeltaSeconds, 6.f) : Goal + FVector(0.f, Full * 0.06f, 0.f);
		bGunCamSet = true;
		Cam->SetActorLocationAndRotation(Home + FVector(GunCam.X, -GunCam.Y, GunCam.Z), (FRotator(0.f, 90.f, 0.f).Quaternion() * R.Quaternion()).Rotator());
		return;
	}
	// Entra con un empuje corto hacia adelante que se asienta en 1,2 s.
	const float Push = bPlate ? 0.f : (bArmory ? -5.f : -14.f) * FMath::Exp(-ZoneTime * 3.2f);
	FTransform H = CameraHome[Cameras.IndexOfByKey(Cam)];
	UCameraComponent* Lens = Cam->GetCameraComponent();
	if (Cam == Cameras[ViewArma] && BenchPivot)
	{
		// Un cuchillo o una granada son mucho más chicos que un fusil: la cámara se acerca hasta que ocupen un tercio del alto, a la derecha de la lista.
		const bool bItem = ItemMesh && ItemMesh->IsVisible() && ItemSize > 1.f;
		const FVector To = BenchPivot->GetActorLocation() + FVector(0.f, 0.f, ItemMesh ? ItemMesh->Bounds.BoxExtent.Z : 0.f);
		const float Tan = FMath::Tan(FMath::DegreesToRadians(Lens->FieldOfView * 0.5f)), Far = FVector::DotProduct(To - H.GetLocation(), H.GetRotation().GetForwardVector());
		const float D = bItem ? FMath::Max(ItemSize, 11.f) / ((bItemLong ? (ItemSize > 20.f ? 0.78f : 0.56f) : 0.45f) * 2.f * Tan * 0.5625f) : Far;
		if (bItem) H.SetLocation(To - H.GetRotation().GetForwardVector() * D - H.GetRotation().GetRightVector() * (D * Tan * 0.22f));
		FPostProcessSettings& PP = Lens->PostProcessSettings;
		PP.bOverride_DepthOfFieldFocalDistance = PP.bOverride_DepthOfFieldFstop = PP.bOverride_DepthOfFieldSensorWidth = bItem;
		PP.DepthOfFieldFocalDistance = D;
		PP.DepthOfFieldFstop = 11.f;
		PP.DepthOfFieldSensorWidth = 36.f;
	}
	Cam->SetActorLocationAndRotation(H.TransformPositionNoScale(FVector(Push, 0.f, A * 1.2f * FMath::Sin(IdleTime * 0.37f))), (H.GetRotation() * R.Quaternion()).Rotator());
}

void AMW19Frontend::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* PC = GetPC();
	if (!PC || !PC->IsLocalController()) return;
	MW19Loading::TickHold(GetWorld());
	if (!bStarted)
	{
		if (!PC->GetPawn() || !PC->PlayerCameraManager) return;		// el pawn aparece después que el nivel
		bStarted = true;
		bInMenu = true;
		SetZone(EMW19FrontendZone::Inicio, true);
		NoticeTitle = MoveTemp(GFrontendNotice[0]);
		NoticeBody = MoveTemp(GFrontendNotice[1]);
		GFrontendNotice[0].Reset();
	}
	if (FadeOut >= 0.f && (FadeOut -= DeltaSeconds) < 0.f) Apply(true);
	ZoneTime += DeltaSeconds;
	SelectTime += DeltaSeconds;
	IdleTime += DeltaSeconds;
	DenyTime += DeltaSeconds;
	if (!bInMenu)
	{
		// Al reaparecer en el campo de tiro vuelve el equipo elegido, no el del Blueprint.
		if (PC->GetPawn() && PC->GetPawn() != LoadoutPawn.Get()) GiveLoadout();
		return;
	}
	if (LeaveTime >= 0.f)
	{
		const bool bWas = LeaveTime >= 0.4f;
		LeaveTime += DeltaSeconds;
		if (!bWas && LeaveTime >= 0.4f) { FMW19MenuInput::SetMenuMode(*PC, false); Setup.Open(GetWorld()); }
	}
	else TickInput(DeltaSeconds);
	TickOperators(DeltaSeconds);
	for (int32 i = 0; i < 6; ++i) ShownBars[i] = FMath::FInterpTo(ShownBars[i], NowBars[i], DeltaSeconds, 12.f);
	Scroll = FMath::FInterpTo(Scroll, static_cast<float>(FMath::Clamp(Focus - 2, 0, FMath::Max(FocusCount() - 4, 0))), DeltaSeconds, 14.f);
	PlaceWeapon(DeltaSeconds);
	TickCamera(DeltaSeconds);
}

#undef LOCTEXT_NAMESPACE
