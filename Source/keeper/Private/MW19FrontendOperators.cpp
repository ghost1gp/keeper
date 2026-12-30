// MW19FrontendOperators.cpp
// Los operadores del menú: el actor de exhibición y las dos páginas donde se eligen (las facciones, como en MWIII, y los aspectos de uno, como
// en MW19). Medidas en px a 1080p sacadas de las capturas; ver Docs/FRONTEND.md.
#include "MW19Frontend.h"
#include "Components/LightComponent.h"
#include "UObject/UObjectIterator.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19FaceMeshComponent.h"
#include "MW19FrontendShared.h"
#include "MW19Keys.h"
#include "MW19MenuPaint.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

using namespace MW19Menu;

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
	HomeYaw = GetActorRotation().Yaw;
	// De cerca y quieto: las texturas van enteras desde el primer cuadro en que se ve.
	Body->bForceMipStreaming = Head->bForceMipStreaming = true;
	Refresh();
	UMW19FaceMeshComponent::LoadFaces();
	Head->SetPerformance(Clip);
	SpawnWeapon({});
}

void AMW19DisplayOperator::SpawnWeapon(const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts)
{
	if (WeaponActor) WeaponActor->Destroy();
	WeaponActor = nullptr;
	HeldParts = Parts;
	if (!Weapon || !Body->DoesSocketExist(WeaponSocket)) return;
	FActorSpawnParameters P;
	P.Owner = this;
	WeaponActor = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), FTransform::Identity, P);
	if (!WeaponActor) return;
	WeaponActor->SetPartOverrides(Parts);
	WeaponActor->InitializeWorldModel(Weapon);
	WeaponActor->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, WeaponSocket);
	WeaponActor->SetOwnerVisibility(false, false);
	WeaponActor->SetActorHiddenInGame(!bShownNow || bAsleep);
}

void AMW19DisplayOperator::HoldWeapon(UWeaponReceiverDataAsset* NewWeapon, const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts)
{
	if (!NewWeapon || (NewWeapon == Weapon && Parts == HeldParts)) return;
	Weapon = NewWeapon;
	SpawnWeapon(Parts);
}

void AMW19DisplayOperator::PlayClip(UAnimSequence* NewClip)
{
	if (!NewClip || NewClip == Clip) return;
	Clip = NewClip;
	Body->PlayAnimation(Clip, true);
	Head->SetPerformance(Clip);
}

void AMW19DisplayOperator::Wear(UMW19OperatorDataAsset* O, const TSoftObjectPtr<UAnimSequence>& NewClip)
{
	if (!O) return;
	Wanted = O;
	WantedClip = NewClip;
	O->Preload();
	if (!NewClip.IsNull() && !NewClip.Get()) ClipLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(NewClip.ToSoftObjectPath());
	TickDress(0.f);
}

void AMW19DisplayOperator::TickDress(float DeltaSeconds)
{
	if (Wanted && Wanted->IsReady() && (WantedClip.IsNull() || WantedClip.Get())) Dress();
	Spin = DeltaSeconds > 0.f ? FMath::FInterpTo(Spin, SpinTarget, DeltaSeconds, 8.f) : Spin;
	SetActorRotation(FRotator(0.f, HomeYaw + Spin, 0.f));
}

void AMW19DisplayOperator::Dress()
{
	if (Wanted != Worn)
	{
		Worn = Wanted;
		BodyMesh = Worn->Body.Get();
		HeadMesh = Worn->Head.Get();
		const float At = Body->GetPosition();
		Body->SetSkeletalMeshAsset(BodyMesh);
		Head->SetSkeletalMeshAsset(HeadMesh);
		Head->Follow(Body);
		// Al cambiar la malla se pierde lo que se estaba reproduciendo: sigue en el mismo segundo.
		if (Clip) { Body->PlayAnimation(Clip, true); Body->SetPosition(At, false); }
		if (WeaponActor) WeaponActor->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, WeaponSocket);
		Head->SetPerformance(Clip);
	}
	PlayClip(WantedClip.Get());
	Wanted = nullptr;
	WantedClip.Reset();
}

void AMW19DisplayOperator::SetShown(bool bShown)
{
	bShownNow = bShown;
	const bool bHide = !bShown || bAsleep;
	SetActorHiddenInGame(bHide);
	Body->SetComponentTickEnabled(!bHide);
	if (WeaponActor) WeaponActor->SetActorHiddenInGame(bHide);
}

// cg_opClip <nombre>: prueba, el operador más cercano a la cámara reproduce un clip del cuerpo (anim/frontend o anim/tp).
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

#if !UE_BUILD_SHIPPING
/** El operador que se está mostrando más cerca de la cámara. */
static AMW19DisplayOperator* NearestShown(UWorld* W)
{
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return nullptr;
	AMW19DisplayOperator* Best = nullptr;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	for (TActorIterator<AMW19DisplayOperator> It(W); It; ++It)
		if (!It->IsHidden() && (!Best || FVector::Dist(It->GetActorLocation(), Eye) < FVector::Dist(Best->GetActorLocation(), Eye))) Best = *It;
	return Best;
}

// cg_portrait <clave>: viste al operador que se está mostrando. cg_portrait tomar <clave>: saca su retrato (sin fondo) a
// Saved/Retratos; portraits.py los recorta y los importa.
static FAutoConsoleCommandWithWorldAndArgs GPortraitCommand(TEXT("cg_portrait"),
	TEXT("cg_portrait <clave> | cg_portrait tomar <clave>: retratos de los operadores para la página de facciones."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		AMW19DisplayOperator* Op = NearestShown(W);
		if (!Op || A.Num() < 1) return;
		if (A[0] != TEXT("tomar")) { Op->Wear(UMW19OperatorDataAsset::Find(A[0])); return; }
		if (A.Num() < 2) return;
		constexpr int32 Px = 1280;
		// El filo rojo de la página de facciones no va en los retratos (los demás no lo tienen).
		TArray<ULightComponent*> Red;
		for (TObjectIterator<ULightComponent> It; It; ++It)
			if (It->GetWorld() == W && It->IsVisible() && It->GetLightColor().R > 4.f * FMath::Max(It->GetLightColor().G, It->GetLightColor().B)) { It->SetVisibility(false); Red.Add(*It); }
		const FVector Eye = Op->Body->GetSocketLocation(TEXT("j_head")) + FVector(0.f, 0.f, 3.f), Dir = Op->GetActorForwardVector();
		auto Shoot = [&](ETextureRenderTargetFormat Format, ESceneCaptureSource Source, int32 Times)
		{
			UTextureRenderTarget2D* T = NewObject<UTextureRenderTarget2D>(Op);
			T->RenderTargetFormat = Format;
			T->ClearColor = FLinearColor::Black;
			T->InitAutoFormat(Px, Px);
			USceneCaptureComponent2D* C = NewObject<USceneCaptureComponent2D>(Op);
			C->bCaptureEveryFrame = C->bCaptureOnMovement = false;
			C->bAlwaysPersistRenderingState = true;
			C->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
			C->ShowOnlyComponents.Add(Op->Body);
			C->ShowOnlyComponents.Add(Op->Head);
			C->CaptureSource = Source;
			C->TextureTarget = T;
			C->FOVAngle = 2.f * FMath::RadiansToDegrees(FMath::Atan(25.f / 150.f));		// 50 cm de alto a 1,5 m
			C->ShowFlags.SetMotionBlur(false);
			C->ShowFlags.SetFog(false);
			C->RegisterComponent();
			C->SetWorldLocationAndRotation(Eye + Dir * 150.f + FVector(0.f, 0.f, 1.f), (-Dir).Rotation());
			for (int32 i = 0; i < Times; ++i) C->CaptureScene();
			return T;
		};
		TArray<FColor> Colour;
		TArray<FLinearColor> Raw;
		Shoot(RTF_RGBA8_SRGB, SCS_FinalColorLDR, 3)->GameThread_GetRenderTargetResource()->ReadPixels(Colour);
		Shoot(RTF_RGBA16f, SCS_SceneColorHDR, 1)->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Raw);
		for (ULightComponent* L : Red) L->SetVisibility(true);
		for (int32 i = 0; i < Colour.Num() && i < Raw.Num(); ++i) Colour[i].A = static_cast<uint8>(FMath::RoundToInt(255.f * FMath::Clamp(1.f - Raw[i].A, 0.f, 1.f)));
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Px, Px, TArrayView64<const FColor>(Colour.GetData(), Colour.Num()), Png);
		const FString File = FPaths::ProjectSavedDir() / TEXT("Retratos") / A[1] + TEXT(".png");
		UE_LOG(LogKeeper, Display, TEXT("[FRONTEND] retrato %s: %s"), *A[1], FFileHelper::SaveArrayToFile(Png, *File) ? *File : TEXT("no se pudo guardar"));
	}));
#endif

// ---------------- Elegir ----------------

UMW19OperatorDataAsset* AMW19Frontend::FocusedOperator() const
{
	if (Zone != EMW19FrontendZone::Operadores) return nullptr;
	if (Step != EMW19MenuStep::Aspecto) return Roster[Side].IsValidIndex(FocusOf[Side]) ? Roster[Side][FocusOf[Side]] : nullptr;
	// Con más de un aspecto, el primer renglón es "Aleatorio".
	const int32 i = Focus - (Skins.Num() > 1 ? 1 : 0);
	return Skins.IsValidIndex(i) ? Skins[i].Get() : nullptr;
}

AMW19DisplayOperator* AMW19Frontend::TurnTarget() const
{
	if (Zone == EMW19FrontendZone::Operadores && Step == EMW19MenuStep::Aspecto) return SkinOp;
	if (Zone == EMW19FrontendZone::Armeria && Step == EMW19MenuStep::Equipo) return ClassOp;
	return nullptr;
}

/** El renglón de un operador en su facción (los aspectos del mismo van juntos). */
static int32 RosterIndex(const TArray<UMW19OperatorDataAsset*>& L, const UMW19OperatorDataAsset* O)
{
	return O ? L.IndexOfByPredicate([O](const UMW19OperatorDataAsset* X) { return X->OperatorName.EqualTo(O->OperatorName); }) : INDEX_NONE;
}

void AMW19Frontend::RefreshFactions()
{
	const int32 Fav = Pick.Favorite;
	UMW19OperatorDataAsset* Mine = Pick.Choice[Fav];
	// La escuadra: el elegido de la facción favorita en el medio y a los costados otros dos de los suyos.
	TArray<UMW19OperatorDataAsset*> Mates;
	for (UMW19OperatorDataAsset* O : Roster[Fav]) if (!Mine || !O->OperatorName.EqualTo(Mine->OperatorName)) Mates.Add(O);
	for (UMW19OperatorDataAsset* O : UMW19OperatorDataAsset::All()) if (static_cast<int32>(O->Faction) == Fav && (!Mine || !O->OperatorName.EqualTo(Mine->OperatorName))) Mates.AddUnique(O);
	int32 Next = 0;
	for (AMW19DisplayOperator* D : Squad)
	{
		if (!D) continue;
		if (D->Order == 1) D->Wear(Mine);
		else if (Mates.Num()) D->Wear(Mates[Next++ % Mates.Num()]);
	}
	for (int32 i = 0; i < 2; ++i)
	{
		UMW19OperatorDataAsset* O = i == Side && Roster[i].IsValidIndex(FocusOf[i]) ? Roster[i][FocusOf[i]] : Pick.Choice[i].Get();
		if (O && Pick.Choice[i] && O->OperatorName.EqualTo(Pick.Choice[i]->OperatorName)) O = Pick.Choice[i];		// con el aspecto que usa
		if (O && FactionOps.IsValidIndex(i) && FactionOps[i]) FactionOps[i]->Wear(O, O->FactionClip);
	}
	if (ClassOp && Mine) ClassOp->Wear(Mine);
}

void AMW19Frontend::FocusFaction(int32 NewSide, int32 Index)
{
	NewSide = FMath::Clamp(NewSide, 0, 1);
	if (!Roster[NewSide].IsValidIndex(Index) || (NewSide == Side && Index == FocusOf[Side])) return;
	// La facción que se deja vuelve a mostrar al que está puesto.
	if (NewSide != Side) FocusOf[Side] = FMath::Max(RosterIndex(Roster[Side], Pick.Choice[Side]), 0);
	Side = NewSide;
	FocusOf[Side] = Index;
	SelectTime = 0.f;
	Play(EMW19MenuSound::Move);
	RefreshFactions();
}

void AMW19Frontend::MoveFaction(int32 DX, int32 DY)
{
	const int32 Num = Roster[Side].Num(), Now = FocusOf[Side], Col = Now % FactionCols, Row = Now / FactionCols;
	if (DX)
	{
		// Al pasarse del borde de adentro se cruza a la otra facción, al mismo renglón.
		const int32 New = Now + DX, Other = 1 - Side, First = FMath::Min(Row * FactionCols, FMath::Max((Roster[Other].Num() - 1) / FactionCols, 0) * FactionCols);
		if (DX > 0 && (Col == FactionCols - 1 || New >= Num)) { if (Side == 0) FocusFaction(1, First); }
		else if (DX < 0 && Col == 0) { if (Side == 1) FocusFaction(0, FMath::Min(First + FactionCols - 1, Roster[0].Num() - 1)); }
		else FocusFaction(Side, New);
	}
	else if (DY)
	{
		const int32 Rows = (Num + FactionCols - 1) / FactionCols, NewRow = FMath::Clamp(Row + DY, 0, Rows - 1);
		if (NewRow != Row) FocusFaction(Side, FMath::Min(NewRow * FactionCols + Col, Num - 1));
	}
}

void AMW19Frontend::EquipOperator()
{
	if (Step == EMW19MenuStep::Aspecto)
	{
		const bool bRandom = Skins.Num() > 1 && Focus == 0;
		UMW19OperatorDataAsset* O = bRandom ? (Skins.Contains(Pick.Choice[Side]) ? Pick.Choice[Side].Get() : Skins[0].Get()) : FocusedOperator();
		if (!O) return;
		Pick.Choice[Side] = O;
		Pick.RandomSkin[Side] = bRandom ? 1 : 0;
	}
	else
	{
		UMW19OperatorDataAsset* O = FocusedOperator();
		if (!O) return;
		if (Pick.Choice[Side] && O->OperatorName.EqualTo(Pick.Choice[Side]->OperatorName)) { OpenSkins(); return; }		// ya está puesto: a sus aspectos
		Pick.Choice[Side] = O;
		Pick.RandomSkin[Side] = 0;
	}
	Pick.Save();
	Play(EMW19MenuSound::Equip);
	SelectTime = 0.f;
	RefreshFactions();
}

void AMW19Frontend::SetFavorite(int32 NewSide)
{
	if (Pick.Favorite == NewSide) return;
	Pick.Favorite = static_cast<uint8>(FMath::Clamp(NewSide, 0, 1));
	Pick.Save();
	Play(EMW19MenuSound::Equip);
	RefreshFactions();
}

void AMW19Frontend::OpenSkins()
{
	const UMW19OperatorDataAsset* O = FocusedOperator();
	if (!O || Step == EMW19MenuStep::Aspecto) return;
	Skins.Reset();
	for (UMW19OperatorDataAsset* S : UMW19OperatorDataAsset::SkinsOf(O)) Skins.Add(S);
	Play(EMW19MenuSound::Select);
	GoTo(Zone, EMW19MenuStep::Aspecto);
}

void AMW19Frontend::TickOperators(float DeltaSeconds)
{
	auto Dress = [DeltaSeconds](AMW19DisplayOperator* D) { if (D) D->TickDress(DeltaSeconds); };
	for (AMW19DisplayOperator* D : Squad) Dress(D);
	for (AMW19DisplayOperator* D : FactionOps) Dress(D);
	Dress(SkinOp);
	Dress(ClassOp);
	// El resto se trae de a uno mientras se mira el menú, para que al recorrer la grilla ya estén.
	const TArray<UMW19OperatorDataAsset*>& L = UMW19OperatorDataAsset::All();
	if (IdleTime > 2.f && WarmNext < L.Num() && (WarmNext == 0 || L[WarmNext - 1]->IsReady())) L[WarmNext++]->Preload();
}

// ---------------- Dibujo ----------------

void AMW19Frontend::DrawFactions(const FMW19MenuPaint& Base, float ScreenW) const
{
	using FPaint = FMW19MenuPaint;
	FPaint P = Base;
	const float In = P.Alpha, Tile = 116.f, Pitch = 132.f;
	const FLinearColor Label = FPaint::Col(150, 186, 196), Name = FPaint::Col(236, 235, 233), Orange = FPaint::Col(226, 142, 52);
	for (int32 i = 0; i < 2; ++i)
	{
		const bool bRight = i == 1, bOn = i == Side, bFav = Pick.Favorite == i;
		// La derecha es el espejo de la izquierda, pegada al borde de la pantalla.
		const float EdgeX = bRight ? ScreenW - 122.f : 123.f, Dir = bRight ? -1.f : 1.f, Align = bRight ? 1.f : 0.f;
		P.Alpha = In * (bOn ? 1.f : 0.72f);
		P.Tex(MW19UI::GradX(), bRight ? EdgeX - 230.f : EdgeX, 335.f, 230.f, 50.f, FPaint::Col(96, 150, 160, 0.26f), FVector2D(bRight ? 1 : 0, 0), FVector2D(bRight ? 0 : 1, 1));
		P.Box(bRight ? EdgeX : EdgeX - 1.f, 335.f, 2.f, 50.f, FPaint::Col(160, 214, 222));
		P.Fade(EdgeX, 385.f, 1.f, 230.f, FPaint::Col(150, 190, 200, 0.4f), true);
		if (bFav) { P.Star(EdgeX + Dir * 23.f, 360.f, 27.f, FPaint::Col(126, 214, 232)); }
		else P.Star(EdgeX + Dir * 23.f, 360.f, 27.f, FPaint::Col(126, 170, 180, 0.35f));
		P.Hit(bRight ? EdgeX - 46.f : EdgeX, 335.f, 46.f, 50.f, HitStar, i);
		P.Text(UMW19OperatorDataAsset::FactionName(static_cast<EMW19Faction>(i)), EdgeX + Dir * 51.f, 361.f, 25.5f, Label, TEXT("Light"), Align);

		const UMW19OperatorDataAsset* Worn = Pick.Choice[i];
		const UMW19OperatorDataAsset* Shown = bOn && Roster[i].IsValidIndex(FocusOf[i]) ? Roster[i][FocusOf[i]] : Worn;
		if (Shown)
		{
			const bool bWorn = Worn && Shown->OperatorName.EqualTo(Worn->OperatorName);
			const float Sel = bOn ? FMath::Clamp(SelectTime / 0.16f, 0.f, 1.f) : 1.f, X = EdgeX + Dir * (55.f - (1.f - Sel) * 14.f);
			P.Alpha = In * Sel * (bOn ? 1.f : 0.72f);
			P.Text(Upper(Shown->OperatorName.ToString()), X, 434.f, 38.4f, Name, TEXT("Bold"), Align);
			const FString Skin = bWorn ? (Pick.RandomSkin[i] ? FString(TEXT("Aspecto aleatorio")) : Worn->SkinName.ToString()) : Shown->SkinName.ToString();
			P.Text(Skin, X, 480.f, 12.5f, FPaint::Col(176, 196, 202), TEXT("Medium"), Align);
		}

		// Retratos: seis por renglón, apoyados abajo.
		const int32 Num = Roster[i].Num(), Rows = FMath::Max((Num + FactionCols - 1) / FactionCols, 1);
		const float X0 = bRight ? ScreenW - 864.f : 88.f, Y0 = 976.f - Rows * Pitch;
		P.Alpha = In;
		for (int32 k = 0; k < Num; ++k)
		{
			const UMW19OperatorDataAsset* O = Roster[i][k];
			const bool bWorn = Worn && O->OperatorName.EqualTo(Worn->OperatorName), bHere = bOn && k == FocusOf[i];
			const float X = X0 + (k % FactionCols) * Pitch, Y = Y0 + (k / FactionCols) * Pitch;
			P.Box(X, Y, Tile, Tile, FPaint::Col(22, 23, 26, 0.72f));
			P.Fade(X, Y, Tile, Tile, FPaint::Col(58, 60, 66, 0.5f), true);
			P.Tex((bWorn ? Worn : O)->Portrait, X, Y, Tile, Tile, FLinearColor(1.f, 1.f, 1.f, bHere || bWorn ? 1.f : 0.82f));
			P.Fade(X, Y + Tile - 34.f, Tile, 34.f, FPaint::Col(0, 0, 0, 0.45f));
			P.Frame(X, Y, Tile, Tile, 1.f, bWorn ? Orange : FPaint::Col(120, 124, 130, 0.5f));
			if (bHere) P.Frame(X - 3.f, Y - 3.f, Tile + 6.f, Tile + 6.f, 2.f, FPaint::Col(222, 236, 240));
			if (bWorn) P.Check(X + 15.f, Y + 15.f, 19.f, FPaint::Col(255, 170, 64));
			const int32 NumSkins = UMW19OperatorDataAsset::SkinsOf(O).Num();
			P.Text(FString::FromInt(NumSkins), X + Tile - 9.f, Y + 14.f, 11.5f, FPaint::Col(210, 212, 214), TEXT("Medium"), 1.f, 0.6f);
			P.Hit(X, Y, Tile, Tile, HitItem, i * 64 + k);
		}
	}
	P.Alpha = In;
}

void AMW19Frontend::DrawSkins(const FMW19MenuPaint& Base) const
{
	using FPaint = FMW19MenuPaint;
	FPaint P = Base;
	if (!Skins.Num()) return;
	const float In = P.Alpha, X = 130.f + (In - 1.f) * 24.f;
	const int32 First = Skins.Num() > 1 ? 1 : 0;
	const bool bMine = Skins.Contains(Pick.Choice[Side]), bRandom = Pick.RandomSkin[Side] != 0;
	auto IsWorn = [&](int32 Row) { return bMine && (Row < First ? bRandom : !bRandom && Skins[Row - First] == Pick.Choice[Side]); };
	for (int32 i = 0; i < Skins.Num() + First; ++i)
	{
		const float Y = 216.f + i * 56.f;
		const bool bOn = i == Focus;
		P.Card(X, Y, 461.f, 48.f, bOn, FPaint::LookList());
		P.Text(i < First ? FString(TEXT("Aleatorio")) : Skins[i - First]->SkinName.ToString(), X + 22.f, Y + 24.f, 13.5f, bOn ? OnCol : LabelCol, TEXT("Medium"));
		if (IsWorn(i)) P.Dot(X + 439.f, Y + 24.f, 25.f, FEAmber);
		P.Hit(X, Y, 461.f, 48.f, HitItem, i);
	}

	const float Sel = FMath::Clamp(SelectTime / 0.16f, 0.f, 1.f), TX = 654.f + (Sel - 1.f) * 14.f;
	const UMW19OperatorDataAsset* O = FocusedOperator();
	P.Alpha = In * Sel;
	P.Text(O ? Upper(O->SkinName.ToString()) : FString(TEXT("ALEATORIO")), TX, 262.f, 29.f, FENameCol, TEXT("Bold"));
	float Y = 314.f;
	if (IsWorn(Focus)) { P.Worn(TX + 18.f, Y - 16.f, TEXT("Equipado")); Y += 43.f; }
	P.Tex(MW19UI::Diamond(), TX, Y - 9.f, 18.f, 18.f, FPaint::Col(186, 190, 192));
	P.Text(O && O->SkinName.ToString() != TEXT("Predeterminado") ? TEXT("Aspecto") : O ? TEXT("Básico") : TEXT("Uno distinto en cada aparición"), TX + 28.f, Y, 12.f, FPaint::Col(186, 190, 192), TEXT("Medium"));
	if (O && !O->Description.IsEmpty()) P.Paragraph(O->Description.ToString(), TX, Y + 42.f, 400.f, BodyCol);
	P.Alpha = In;
}
