// MW19Frontend.cpp
#include "MW19Frontend.h"
#include "Misc/PackageName.h"
#include "MW19FaceMeshComponent.h"
#include "keeper.h"
#include "MW19MatchSetup.h"
#include "MW19FrontendShared.h"
#include "MW19Keys.h"
#include "MW19Look.h"
#include "MW19Character.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "Animation/AnimSequence.h"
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

// ---------------- Operador de exhibición ----------------

AMW19DisplayOperator::AMW19DisplayOperator()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	// Los clips del menú de IW miran a +X, como el actor: el cuerpo va sin girar (a diferencia del maniquí del campo de tiro).
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Head = CreateDefaultSubobject<UMW19FaceMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Body);
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AMW19DisplayOperator::Refresh()
{
	Body->SetSkeletalMeshAsset(BodyMesh);
	Head->SetSkeletalMeshAsset(HeadMesh);
	Head->Follow(Body);
	if (Clip)
	{
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->PlayAnimation(Clip, true);
		Body->SetPosition(StartTime, false);
	}
}

void AMW19DisplayOperator::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Refresh();
}

void AMW19DisplayOperator::BeginPlay()
{
	Super::BeginPlay();
	Refresh();
	UMW19FaceMeshComponent::LoadFaces();
	Head->SetPerformance(Clip);
	if (Weapon && Body->DoesSocketExist(WeaponSocket))
	{
		FActorSpawnParameters P;
		P.Owner = this;
		WeaponActor = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), FTransform::Identity, P);
		if (WeaponActor)
		{
			WeaponActor->InitializeWorldModel(Weapon);
			WeaponActor->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, WeaponSocket);
			WeaponActor->SetOwnerVisibility(false, false);
		}
	}
}

void AMW19DisplayOperator::PlayClip(UAnimSequence* NewClip)
{
	if (!NewClip) return;
	Clip = NewClip;
	Body->PlayAnimation(Clip, true);
	Head->SetPerformance(Clip);
}

// cg_opClip <nombre> [segundo]: prueba, el operador más cercano a la cámara reproduce un clip del cuerpo (anim/frontend o anim/tp).
static FAutoConsoleCommandWithWorldAndArgs GOpClipCommand(TEXT("cg_opClip"),
	TEXT("cg_opClip <clip>: el operador que se está mostrando reproduce ese clip (carpetas anim/frontend y anim/tp)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (A.Num() < 1 || !PC || !PC->PlayerCameraManager) return;
		UAnimSequence* Seq = nullptr;
		for (const TCHAR* Dir : { TEXT("frontend"), TEXT("tp") })
		{
			const FString Path = FString::Printf(TEXT("/Game/_main/placeholder/anim/%s/%s"), Dir, *A[0]);
			if (!Seq && FPackageName::DoesPackageExist(Path)) Seq = LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + A[0]));
		}
		AMW19DisplayOperator* Best = nullptr;
		const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
		for (TActorIterator<AMW19DisplayOperator> It(W); It; ++It)
			if (!It->IsHidden() && (!Best || FVector::Dist(It->GetActorLocation(), Eye) < FVector::Dist(Best->GetActorLocation(), Eye))) Best = *It;
		UE_LOG(LogKeeper, Display, TEXT("[FRONTEND] cg_opClip %s: %s"), *A[0], Seq && Best ? *Best->GetName() : TEXT("no encontrado"));
		if (Best) Best->PlayClip(Seq);
	}));

void AMW19DisplayOperator::SetShown(bool bShown)
{
	SetActorHiddenInGame(!bShown);
	if (WeaponActor) WeaponActor->SetActorHiddenInGame(!bShown);
}

// ---------------- Menú ----------------

using namespace MW19Menu;

static const TCHAR* GViewTag[ViewNum] = { TEXT("FE.Cam.Inicio"), TEXT("FE.Cam.Operadores"), TEXT("FE.Cam.Armeria"), TEXT("FE.Cam.Campo"), TEXT("FE.Cam.Arma"), TEXT("FE.Cam.Armero") };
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
	TEXT("Menú del nivel frontend: cg_menu [0 inicio | 1 operadores | 2 armería | 3 campo] ; equipo|arma|armero [0|1] (paso de la armería) ; arriba|abajo|izq|der|ok|atras|tab ; opciones ; partida [tdm|ffa] ; comenzar ; foco <n> ; clase <n> ; pieza <DA_wp_...> (montarla) ; quitar|quitartodo ; jugar ; reset (equipo de fábrica)."),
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
		if (It->ActorHasTag(TEXT("FE.Operador"))) if (AMW19DisplayOperator* O = Cast<AMW19DisplayOperator>(*It)) Operators.Add(O);
		if (It->ActorHasTag(TEXT("FE.Arma"))) BenchPivot = *It;
		if (It->ActorHasTag(TEXT("FE.Armero"))) VoidPivot = *It;
	}
	Operators.Sort([](const AMW19DisplayOperator& A, const AMW19DisplayOperator& B) { return A.Order < B.Order; });
	Weapons.RemoveAll([](const TObjectPtr<UWeaponReceiverDataAsset>& W) { return !W; });
	Builds.SetNum(Weapons.Num());
	// Las piezas se cargan acá (referencia blanda en el arma): los demás mapas no las pagan.
	for (const UWeaponReceiverDataAsset* W : Weapons)
		for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : W->AvailableParts)
			if (UWeaponPartDataAsset* Part = Ref.LoadSynchronous()) PartCache.Add(Part);
	LoadLoadout();
}

void AMW19Frontend::Play(EMW19MenuSound Sound) const { MW19MenuSound::Play(GetWorld(), Sound); }

// ---- Equipo guardado (GameUserSettings.ini) ----

void AMW19Frontend::LoadLoadout()
{
	// El armero edita el armamento activo. Los de fábrica no se cambian: al tocar uno, lo nuevo queda en el primero propio.
	const FMW19Loadout L = FMW19Loadout::FromSettings();
	const int32 Active = FMW19Loadout::GetActive();
	const FString Section = FMW19Loadout::GetSection(Active);
	for (int32 r = 0; r < 2; ++r)
	{
		Loadout[r] = Weapons.IndexOfByKey(r ? L.Secondary : L.Primary);
		if (Loadout[r] == INDEX_NONE) Loadout[r] = Weapons.Num() ? r % Weapons.Num() : 0;
	}
	for (int32 i = 0; i < Weapons.Num(); ++i)
	{
		FString Line;
		TArray<FString> Names;
		Builds[i].Parts.Reset();
		if (Active >= FMW19Loadout::NumCustom || !GConfig->GetString(*Section, *Weapons[i]->GetName(), Line, GGameUserSettingsIni)) continue;
		Line.ParseIntoArray(Names, TEXT("+"));
		for (const FString& N : Names)
			for (const TSoftObjectPtr<UWeaponPartDataAsset>& Ref : Weapons[i]->AvailableParts)
				if (Ref.GetAssetName() == N && Ref.Get()) Builds[i].Set(Ref->Slot, Ref.Get());
	}
}

void AMW19Frontend::SaveLoadout() const
{
	if (Weapons.Num() == 0) return;
	if (FMW19Loadout::GetActive() >= FMW19Loadout::NumCustom) FMW19Loadout::SetActive(0);
	const FString Section = FMW19Loadout::GetSection(FMW19Loadout::GetActive());
	GConfig->SetString(*Section, TEXT("Primaria"), *Weapons[Loadout[0]]->GetName(), GGameUserSettingsIni);
	GConfig->SetString(*Section, TEXT("Secundaria"), *Weapons[Loadout[1]]->GetName(), GGameUserSettingsIni);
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
	const FMW19Loadout Kit = FMW19Loadout::FromSettings();
	C->SetLoadout(Weapons[Loadout[0]], Builds[Loadout[0]].Parts, Weapons[Loadout[1]], Builds[Loadout[1]].Parts);
	C->SetEquipment(Kit.Lethal, Kit.Tactical);
}

void AMW19Frontend::EquipWeapon(int32 Index)
{
	// La misma arma no va en las dos ranuras: si ya estaba en la otra, se intercambian.
	if (Loadout[1 - EditRow] == Index) Loadout[1 - EditRow] = Loadout[EditRow];
	Loadout[EditRow] = Index;
	SaveLoadout();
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
		if (Step == EMW19MenuStep::Equipo) return Loadout[FMath::Clamp(Focus / 2, 0, 1)];
		if (Step == EMW19MenuStep::Arma) return ClassWeapons.IsValidIndex(Focus) ? ClassWeapons[Focus] : INDEX_NONE;
	}
	return Loadout[EditRow];
}

ACameraActor* AMW19Frontend::ViewCamera() const
{
	int32 V = static_cast<int32>(Zone);
	if (Zone == EMW19FrontendZone::Armeria) V = Step == EMW19MenuStep::Equipo ? ViewEquipo : (Step == EMW19MenuStep::Arma ? ViewArma : ViewArmero);
	return Cameras.IsValidIndex(V) ? Cameras[V] : nullptr;
}

int32 AMW19Frontend::FocusCount() const
{
	switch (Zone)
	{
	case EMW19FrontendZone::Inicio: return InSetup() ? FMW19MatchSetup::RowNum + 1 : InOptions() ? 0 : HomeNum;
	case EMW19FrontendZone::Operadores: return Operators.Num();
	case EMW19FrontendZone::Armeria:
		switch (Step)
		{
		case EMW19MenuStep::Equipo: return 4;
		case EMW19MenuStep::Arma: return ClassWeapons.Num();
		case EMW19MenuStep::Armero: return NumCards;
		default: return Options.Num();
		}
	default: return 0;
	}
}

void AMW19Frontend::ShowOperator(int32 Index)
{
	if (Operators.Num() == 0) return;
	OperatorIndex = (Index % Operators.Num() + Operators.Num()) % Operators.Num();
	for (int32 i = 0; i < Operators.Num(); ++i) if (Operators[i]) Operators[i]->SetShown(i == OperatorIndex);
	SelectTime = 0.f;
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
	if (!Weapons.IsValidIndex(Index) || !Pivot || Zone != EMW19FrontendZone::Armeria) return;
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
	const int32 OldRow = Focus / 2;
	Focus = NewFocus;
	Play(EMW19MenuSound::Move);
	if (Zone == EMW19FrontendZone::Operadores) ShowOperator(Focus);
	if (Zone != EMW19FrontendZone::Armeria) return;
	if (Step == EMW19MenuStep::Equipo && Focus / 2 != OldRow) RefreshWeapon(true);
	else if (Step == EMW19MenuStep::Arma) RefreshWeapon(true);
	else if (Step == EMW19MenuStep::Pieza) RefreshWeapon(false);
	else if (Step == EMW19MenuStep::Armero) SlotCard = Focus;
}

void AMW19Frontend::GoTo(EMW19FrontendZone NewZone, EMW19MenuStep NewStep, bool bInstant)
{
	PendingZone = NewZone;
	PendingStep = NewStep;
	APlayerController* PC = GetPC();
	if (bInstant || !PC || !PC->PlayerCameraManager) { Apply(true); return; }
	if (NewZone == Zone && NewStep == Step && EditRow == ShownRow && !bWantRange) return;
	if (!bWantRange && NewZone == EMW19FrontendZone::Inicio && Zone == NewZone) { Apply(false); return; }
	auto Bench = [](EMW19MenuStep S) { return S == EMW19MenuStep::Equipo || S == EMW19MenuStep::Arma; };
	// Dentro del mismo decorado la cámara viaja; entre decorados funde a negro.
	if (!bWantRange && NewZone == EMW19FrontendZone::Armeria && Zone == NewZone && Bench(NewStep) == Bench(Step)) { Apply(false); return; }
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
		if (Zone == EMW19FrontendZone::Operadores) { Focus = OperatorIndex; ShowOperator(OperatorIndex); }
		if (Zone == EMW19FrontendZone::Campo) { Focus = 0; GiveLoadout(); }			// se ve al jugador de espaldas en el puesto
		if (Zone == EMW19FrontendZone::Armeria) ApplyStep(OldZone == Zone, OldStep);
		if (bCut) { bGunCamSet = false; FMemory::Memcpy(ShownBars, NowBars, sizeof(ShownBars)); }
		if (ACameraActor* Cam = ViewCamera())
		{
			if (bCut) PC->SetViewTarget(Cam);
			else if (PC->GetViewTarget() != Cam) PC->SetViewTargetWithBlend(Cam, 0.45f, VTBlend_Cubic);
		}
	}
	if (UMW19LookSubsystem* Look = GetWorld()->GetSubsystem<UMW19LookSubsystem>()) Look->SetMenuBlur(bInMenu && InOptions());
	if (bCut && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.35f, FLinearColor::Black, false, false);
	Menu->In.Reset();
	Menu->Hits.Reset();
	bDragging = false;
}

void AMW19Frontend::ApplyStep(bool bFromArmory, EMW19MenuStep OldStep)
{
	if (Weapons.Num() == 0) return;
	const bool bWasVoid = bFromArmory && (OldStep == EMW19MenuStep::Pieza || OldStep == EMW19MenuStep::Armero);
	switch (Step)
	{
	case EMW19MenuStep::Equipo:
		Focus = bFromArmory ? EditRow * 2 + (OldStep == EMW19MenuStep::Armero ? 1 : 0) : 0;
		RefreshWeapon(true);
		break;
	case EMW19MenuStep::Arma:
		SetClass(static_cast<int32>(Weapons[Loadout[EditRow]]->WeaponClass));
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
	}
}

void AMW19Frontend::EnterRange()
{
	if (!bInMenu || IsBusy() || HasDialog()) return;
	Play(EMW19MenuSound::Select);
	bWantRange = true;
	GoTo(EMW19FrontendZone::Campo, EMW19MenuStep::Equipo);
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
	if (Zone == EMW19FrontendZone::Operadores) { if (DX && Operators.Num()) SetFocus((OperatorIndex + DX + Operators.Num()) % Operators.Num()); return; }
	if (Zone != EMW19FrontendZone::Armeria) { SetFocus(Focus + DY); return; }
	if (Step == EMW19MenuStep::Equipo) SetFocus(DY ? Focus + 2 * DY : (DX > 0 ? (Focus | 1) : (Focus & ~1)));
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
	if (InVoid()) return;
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
	if (Zone != EMW19FrontendZone::Armeria) return;
	switch (Step)
	{
	case EMW19MenuStep::Equipo:
		EditRow = Focus / 2;
		Play(EMW19MenuSound::Select);
		GoTo(Zone, Focus & 1 ? EMW19MenuStep::Armero : EMW19MenuStep::Arma);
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
	if (Zone == EMW19FrontendZone::Armeria && Step != EMW19MenuStep::Equipo) GoTo(Zone, Step == EMW19MenuStep::Pieza ? EMW19MenuStep::Armero : EMW19MenuStep::Equipo);
	else SetZone(EMW19FrontendZone::Inicio);
}

void AMW19Frontend::OpenGunsmith()
{
	if (!bInMenu || IsBusy() || Zone != EMW19FrontendZone::Armeria) return;
	if (Step == EMW19MenuStep::Equipo) EditRow = Focus / 2;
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
	case EMW19MenuKey::Gunsmith: OpenGunsmith(); break;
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
	else if (K == TEXT("arriba")) Move(0, -1);
	else if (K == TEXT("abajo")) Move(0, 1);
	else if (K == TEXT("izq") || K == TEXT("prev")) Move(-1, 0);
	else if (K == TEXT("der") || K == TEXT("next")) Move(1, 0);
	else if (K == TEXT("ok")) Accept();
	else if (K == TEXT("atras")) Back();
	else if (K == TEXT("tab")) MoveTab(1);
	else if (K == TEXT("foco")) SetFocus(N);
	else if (K == TEXT("clase")) SetClass(N);
	else if (K == TEXT("quitar")) Unequip(false);
	else if (K == TEXT("quitartodo")) Unequip(true);
	else if (K == TEXT("jugar")) EnterRange();
	else if (K == TEXT("partida")) OpenSetup(A.Num() > 1 && FMW19MatchSetup::ModeFromKey(A[1]) != EMW19Mode::Practice ? FMW19MatchSetup::ModeFromKey(A[1]) : EMW19Mode::TeamDeathmatch);
	else if (K == TEXT("comenzar")) StartMatch();
	else if (K == TEXT("opciones")) GoTo(EMW19FrontendZone::Inicio, EMW19MenuStep::Opciones);
	else if (K == TEXT("reset"))
	{
		GConfig->EmptySection(*FMW19Loadout::GetSection(FMath::Min(FMW19Loadout::GetActive(), FMW19Loadout::NumCustom - 1)), GGameUserSettingsIni);
		LoadLoadout();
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
		if (Kind == HitItem || Kind == HitLess || Kind == HitMore) SetFocus(Arg);
		if (Kind == HitDialog && bAskQuit && QuitFocus != Arg) { QuitFocus = Arg; Play(EMW19MenuSound::Move); }
	}
	if (In.bClick)
	{
		switch (Kind)
		{
		case HitZone: if (Arg != static_cast<int32>(Zone)) { Play(EMW19MenuSound::Tab); SetZone(static_cast<EMW19FrontendZone>(Arg)); } return;
		case HitClass:
			if (InSetup()) { if (Arg != (Setup.Mode == EMW19Mode::FreeForAll ? 1 : 0)) MoveTab(1); }
			else if (Arg != ClassTab) { Play(EMW19MenuSound::Tab); SetClass(Arg); }
			return;
		case HitItem: case HitDialog: Accept(); return;
		case HitLess: StepRow(Arg, -1, false); return;
		case HitMore: StepRow(Arg, 1, false); return;
		case HitKey: PressKey(Arg); return;
		default: bDragging = InVoid(); break;
		}
	}
	if (!In.bDown) bDragging = false;

	// ---- Girar el arma del armero: arrastrando o con la palanca derecha ----
	FVector2D Turn = bDragging ? In.Drag : FVector2D::ZeroVector;
	if (InVoid() && PC->PlayerInput)
	{
		const FVector2D Stick(PC->PlayerInput->GetRawKeyValue(EKeys::Gamepad_RightX), -PC->PlayerInput->GetRawKeyValue(EKeys::Gamepad_RightY));
		if (Stick.Size() > 0.25) Turn += Stick * (700.0 * DeltaSeconds);
	}
	if (!Turn.IsZero())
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
	for (const EMW19MenuKey K : { EMW19MenuKey::Gunsmith, EMW19MenuKey::Remove, EMW19MenuKey::RemoveAll, EMW19MenuKey::Range })
		if (FMW19MenuInput::Pressed(*PC, K)) { PressKey(static_cast<int32>(K)); return; }
	if (In.DX || In.DY || In.Wheel) Move(In.DX, In.DY ? In.DY : -In.Wheel);
}

void AMW19Frontend::PlaceWeapon(float DeltaSeconds)
{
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
	const bool bArmory = Zone == EMW19FrontendZone::Armeria, bVoid = InVoid();
	// Respiración lenta con tres senos sin relación entre sí, nunca se ve el bucle.
	const float A = CameraSwayDeg * (bVoid ? 0.15f : (bArmory ? 0.3f : 1.f));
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
	const float Push = (bArmory ? -5.f : -14.f) * FMath::Exp(-ZoneTime * 3.2f);
	const FTransform& H = CameraHome[Cameras.IndexOfByKey(Cam)];
	Cam->SetActorLocationAndRotation(H.TransformPositionNoScale(FVector(Push, 0.f, A * 1.2f * FMath::Sin(IdleTime * 0.37f))), (H.GetRotation() * R.Quaternion()).Rotator());
}

void AMW19Frontend::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* PC = GetPC();
	if (!PC || !PC->IsLocalController()) return;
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
	for (int32 i = 0; i < 6; ++i) ShownBars[i] = FMath::FInterpTo(ShownBars[i], NowBars[i], DeltaSeconds, 12.f);
	Scroll = FMath::FInterpTo(Scroll, static_cast<float>(FMath::Clamp(Focus - 2, 0, FMath::Max(FocusCount() - 4, 0))), DeltaSeconds, 14.f);
	PlaceWeapon(DeltaSeconds);
	TickCamera(DeltaSeconds);
}

#undef LOCTEXT_NAMESPACE
