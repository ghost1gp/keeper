// MW19Pause.cpp
#include "MW19Pause.h"
#include "MW19HUDMatch.h"
#include "MW19Equipment.h"
#include "MW19Frontend.h"
#include "MW19FrontendShared.h"
#include "MW19HUD.h"
#include "MW19Keys.h"
#include "MW19Look.h"
#include "MW19Match.h"
#include "MW19MatchSetup.h"
#include "MW19MenuPaint.h"
#include "MW19Minimap.h"
#include "MW19PlayerController.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"

// ---------------- Estado ----------------
const AMW19GameState* FMW19Pause::Match() const
{
	const AMW19GameState* G = AMW19GameState::Get(&H);
	return G && G->IsMatch() ? G : nullptr;
}

bool FMW19Pause::InRange() const { return AMW19Frontend::Get(H.GetWorld()) != nullptr; }
void FMW19Pause::Play(EMW19MenuSound Sound) const { MW19MenuSound::Play(H.GetWorld(), Sound); }

TArray<FMW19Pause::EItem> FMW19Pause::Items() const
{
	const AMW19GameState* G = Match();
	TArray<EItem> L = { EItem::Loadout };
	if (G && G->IsTeamMode()) L.Add(EItem::Team);
	L.Append({ EItem::Options, EItem::Resume, G ? EItem::Leave : EItem::Menu, EItem::Quit });
	return L;
}

const TCHAR* FMW19Pause::NameOf(EItem Item) const
{
	switch (Item)
	{
	case EItem::Loadout: return TEXT("Armamentos");
	case EItem::Team: return TEXT("Cambiar de equipo");
	case EItem::Options: return TEXT("Opciones");
	case EItem::Resume: return TEXT("Volver al juego");
	case EItem::Leave: return TEXT("Abandonar partida");
	case EItem::Menu: return TEXT("Volver al menú");
	default: return TEXT("Salir al escritorio");
	}
}

void FMW19Pause::Open()
{
	APlayerController* PC = H.GetOwningPlayerController();
	In.Reset();
	Hits.Reset();
	bAsk = false;
	MainFocus = 0;
	GoTo(EPage::Main);
	FMW19MenuInput::SetMenuMode(*PC, true);
	if (UMW19LookSubsystem* Look = H.GetWorld()->GetSubsystem<UMW19LookSubsystem>()) Look->SetMenuBlur(true);
	Play(EMW19MenuSound::Open);
}

void FMW19Pause::Close(bool bSound)
{
	if (!IsOpen()) return;
	Page = EPage::Closed;
	bAsk = false;
	Hits.Reset();
	MW19Text::Close();
	MW19Options::Flush();
	if (APlayerController* PC = H.GetOwningPlayerController()) FMW19MenuInput::SetMenuMode(*PC, false);
	if (UMW19LookSubsystem* Look = H.GetWorld()->GetSubsystem<UMW19LookSubsystem>()) Look->SetMenuBlur(false);
	if (bSound) Play(EMW19MenuSound::Back);
}

void FMW19Pause::GoTo(EPage NewPage)
{
	if (Page == EPage::Main) MainFocus = Focus;
	if (Page == EPage::Options) MW19Options::Flush();
	Page = NewPage;
	Focus = Page == EPage::Main ? MainFocus : 0;
	if (Page == EPage::Options) Options.Open();
	if (Page == EPage::Loadout)
	{
		const int32 Active = FMW19Loadout::GetActive();
		ClassTab = Active < FMW19Loadout::NumCustom ? 0 : 1;
		Focus = Active - FirstClass();
		ShowClass(Active);
	}
}

void FMW19Pause::ShowClass(int32 Class)
{
	Shown = FMW19Loadout::FromSettings(Class);
	Keep.Reset();
	auto Hold = [this](UObject* O) { if (O) Keep.Emplace(O); };
	Hold(Shown.Primary); Hold(Shown.Secondary); Hold(Shown.Lethal); Hold(Shown.Tactical);
	for (const TObjectPtr<UWeaponPartDataAsset>& P : Shown.PrimaryParts) Hold(P);
	for (const TObjectPtr<UWeaponPartDataAsset>& P : Shown.SecondaryParts) Hold(P);
}

void FMW19Pause::SetFocus(int32 NewFocus)
{
	const int32 Num = Page == EPage::Main ? Items().Num() : NumClasses();
	if (NewFocus == Focus || NewFocus < 0 || NewFocus >= Num) return;
	Focus = NewFocus;
	Play(EMW19MenuSound::Move);
	if (Page == EPage::Loadout) ShowClass(FirstClass() + Focus);
}

void FMW19Pause::Choose(EItem Item)
{
	Play(EMW19MenuSound::Select);
	switch (Item)
	{
	case EItem::Loadout: GoTo(EPage::Loadout); Play(EMW19MenuSound::Open); break;
	case EItem::Options: GoTo(EPage::Options); Play(EMW19MenuSound::Open); break;
	case EItem::Resume: Close(false); break;
	default: bAsk = true; Asking = Item; AskFocus = 1; break;
	}
}

void FMW19Pause::Confirm(EItem Item)
{
	APlayerController* PC = H.GetOwningPlayerController();
	UWorld* World = H.GetWorld();
	bAsk = false;
	Play(EMW19MenuSound::Select);
	switch (Item)
	{
	case EItem::Team:
		if (AMW19PlayerController* M = Cast<AMW19PlayerController>(PC)) M->Server_ChangeTeam();
		Close(false);
		break;
	case EItem::Leave:
		Close(false);
		FMW19MatchSetup::OpenMenu(World);
		break;
	case EItem::Menu:
		Close(false);
		if (AMW19Frontend* F = AMW19Frontend::Get(World)) F->BackToMenu();
		else FMW19MatchSetup::OpenMenu(World);
		break;
	case EItem::Quit:
		MW19Options::Flush();
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
		break;
	default: break;
	}
}

void FMW19Pause::PickClass()
{
	const int32 Class = FirstClass() + Focus;
	const AMW19GameState* G = Match();
	const bool bNow = !G || G->Phase == EMW19Phase::Prematch;
	Play(EMW19MenuSound::Equip);
	FMW19Loadout::SetActive(Class);
	if (AMW19Frontend* F = AMW19Frontend::Get(H.GetWorld())) F->UseActiveLoadout();
	else if (AMW19PlayerController* PC = Cast<AMW19PlayerController>(H.GetOwningPlayerController())) PC->Server_SetLoadout(Shown);
	NoticeTitle = FMW19Loadout::GetTitle(Class);
	NoticeTime = bNow ? -1.f : 0.f;		// si ya se ve en las manos, no hace falta avisar
	Close(false);
}

void FMW19Pause::Accept()
{
	if (Page == EPage::Loadout) { PickClass(); return; }
	const TArray<EItem> L = Items();
	if (L.IsValidIndex(Focus)) Choose(L[Focus]);
}

void FMW19Pause::Tick(float DeltaTime)
{
	Time += DeltaTime;
	const AMW19GameState* G = Match();
	if (NoticeTime >= 0.f && !(NoticeTime < 0.05f && G && FMW19MatchHUD::IsBannerUp(*G)) && (NoticeTime += DeltaTime) > 3.f) NoticeTime = -1.f;
	FpsNow = FpsNow <= 0.f ? 1.f / FMath::Max(DeltaTime, 0.001f) : FMath::Lerp(FpsNow, 1.f / FMath::Max(DeltaTime, 0.001f), FMath::Min(DeltaTime * 4.f, 1.f));
	if ((FpsWait -= DeltaTime) <= 0.f) { FpsWait = 0.25f; FpsShown = FpsNow; }

	APlayerController* PC = H.GetOwningPlayerController();
	if (!PC || !PC->IsLocalController()) return;
	const AMW19Frontend* Front = AMW19Frontend::Get(H.GetWorld());
	// En el menú, cargando y al final de la partida mandan esas pantallas.
	if ((Front && Front->IsInMenu()) || (G && G->Phase != EMW19Phase::Prematch && G->Phase != EMW19Phase::Playing)) { Close(false); return; }
	const bool bPauseKey = PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Right);
	if (!IsOpen())
	{
		if (bPauseKey || PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::F3)) Open();
		return;
	}
	const bool bRaw = Page == EPage::Options && Options.WantsRawKeys();
	In.Read(*PC, DeltaTime, bRaw);
	if (bPauseKey && !bRaw) { Close(); return; }
	if (Page == EPage::Options)
	{
		if (!Options.Tick(In, *PC, DeltaTime)) { Play(EMW19MenuSound::Back); GoTo(EPage::Main); }
		return;
	}
	const FMW19MenuHit* Over = In.Over(Hits);
	if (bAsk)
	{
		const int32 Was = AskFocus;
		if (In.DX) AskFocus = In.DX > 0 ? 1 : 0;
		const bool bHover = Over && Over->Kind == HitDialog;
		if (bHover && (In.bMoved || In.bClick)) AskFocus = Over->Arg;
		if (AskFocus != Was) Play(EMW19MenuSound::Move);
		if (In.bBack || ((In.bAccept || (In.bClick && bHover)) && AskFocus == 1)) { bAsk = false; Play(EMW19MenuSound::Back); }
		else if (In.bAccept || (In.bClick && bHover)) Confirm(Asking);
		return;
	}
	if (Over && Over->Kind == HitItem && (In.bMoved || In.bClick)) SetFocus(Over->Arg);
	int32 Tab = In.Tab;
	bool bBack = In.bBack, bAccept = In.bAccept;
	if (In.bClick && Over)
	{
		if (Over->Kind == HitItem) bAccept = true;
		else if (Over->Kind == HitTab && Over->Arg != ClassTab) Tab = 1;
		else if (Over->Kind == HitButton && Over->Arg == ButtonHide) { Close(); return; }
		else if (Over->Kind == HitButton) (Over->Arg == ButtonBack ? bBack : bAccept) = true;
	}
	if (bBack)
	{
		if (Page == EPage::Main) Close();
		else { Play(EMW19MenuSound::Back); GoTo(EPage::Main); }
	}
	else if (Tab && Page == EPage::Loadout)
	{
		ClassTab = 1 - ClassTab;
		const int32 Active = FMW19Loadout::GetActive() - FirstClass();
		Focus = Active >= 0 && Active < NumClasses() ? Active : 0;
		ShowClass(FirstClass() + Focus);
		Play(EMW19MenuSound::Tab);
	}
	else if (bAccept) Accept();
	else if (In.DY || In.Wheel) SetFocus(Focus + (In.DY ? In.DY : -In.Wheel));
}

// ---------------- Dibujo ----------------
void FMW19Pause::Draw(UCanvas& C) const
{
	using FPaint = FMW19MenuPaint;
	const float S = C.ClipY / 1080.f, W = C.ClipX / S;
	FPaint P{ H, C, S, 1.f, &Hits };
	if (Page == EPage::Options) { Options.Draw(P, W); return; }
	Hits.Reset();
	if (Page == EPage::Main) DrawMain(P, W);
	else DrawClasses(P, W);
	if (!bAsk) return;
	Hits.Reset();
	const AMW19GameState* G = Match();
	const AMW19PlayerState* Me = H.GetOwningPlayerController() ? H.GetOwningPlayerController()->GetPlayerState<AMW19PlayerState>() : nullptr;
	FString Body = TEXT("¿Cerrar el juego?");
	const TCHAR* Yes = TEXT("Salir"), * No = TEXT("Cancelar");
	if (Asking == EItem::Team) { Body = FString::Printf(TEXT("¿Pasar a %s? Vas a reaparecer con el otro equipo."), AMW19GameState::TeamName(Me && Me->Team == 0 ? 1 : 0)); Yes = TEXT("Cambiar"); }
	else if (Asking == EItem::Leave) { Body = TEXT("¿Dejar la partida y volver al menú? No se guarda nada de esta partida."); Yes = TEXT("Abandonar"); }
	else if (Asking == EItem::Menu) { Body = TEXT("¿Volver al menú?"); Yes = TEXT("Volver al menú"); }
	else if (G) Body = TEXT("¿Dejar la partida y cerrar el juego?");
	FBox2D B[2];
	P.Dialog(W, MW19Menu::Upper(NameOf(Asking)), Body, Yes, No, AskFocus, B);
	for (int32 i = 0; i < 2; ++i) P.Hit(B[i].Min.X, B[i].Min.Y, B[i].GetSize().X, B[i].GetSize().Y, HitDialog, i);
}

void FMW19Pause::DrawMain(const FMW19MenuPaint& P, float W) const
{
	using namespace MW19Menu;
	using FPaint = FMW19MenuPaint;
	// Oscurecido medido: a la izquierda queda el 24 % de la imagen y a la derecha el 50 %.
	P.Box(0.f, 0.f, W, 1080.f, FPaint::Col(0, 0, 0, 0.5f));
	P.Box(0.f, 0.f, 650.f, 1080.f, FPaint::Col(0, 0, 0, 0.5f));
	P.Tex(MW19UI::GradX(), 650.f, 0.f, W - 650.f, 1080.f, FPaint::Col(0, 0, 0, 0.5f));
	P.Title(TEXT("EN PAUSA"));
	const TArray<EItem> L = Items();
	for (int32 i = 0; i < L.Num(); ++i)
	{
		const float Y = 154.f + i * 60.f;
		P.Plate(96.f, Y, 500.f, 48.f, i == Focus);
		P.Text(NameOf(L[i]), 116.f, Y + 23.f, 13.2f, i == Focus ? FPaint::Col(134, 170, 180) : FPaint::Col(108, 138, 146), TEXT("Default"), 0.f, 0.35f, 1.055f);
		P.Hit(96.f, Y, 500.f, 48.f, HitItem, i);
	}
	P.Text(Match() ? TEXT("PARTIDA EN CURSO") : InRange() ? TEXT("CAMPO DE TIRO") : TEXT("PRÁCTICA"), 1020.f, 69.f, 17.f, FPaint::Col(166, 166, 164), TEXT("Bold"), 0.5f);
	DrawMap(P);
	P.Footer(W);
	const float X = P.Button(112.f, FMW19MenuInput::Label(EMW19MenuKey::Back), TEXT("Volver"), HitButton, ButtonBack);
	P.Button(X, FMW19MenuInput::Label(EMW19MenuKey::Accept), TEXT("Elegir"), HitButton, ButtonAccept);
}

void FMW19Pause::DrawMap(const FMW19MenuPaint& P) const
{
	using namespace MW19Menu;
	using FPaint = FMW19MenuPaint;
	UWorld* World = H.GetWorld();
	const AMW19GameState* G = Match();
	const FMW19MapInfo* Map = FMW19MatchSetup::FindMap(World->GetOutermost()->GetName());
	const APawn* Pawn = H.GetOwningPawn();
	const float X0 = 720.f, Y0 = 158.f, N = 598.f;
	float TextY = 800.f;
	if (Map && Map->ViewSize > 0.f)
	{
		const AMW19PlayerState* Me = H.GetOwningPlayerController()->GetPlayerState<AMW19PlayerState>();
		P.Text(Map->Title, 716.f, 129.f, 11.8f, FPaint::Col(224, 224, 222));
		if (G && G->IsTeamMode() && Me) P.Text(Me->Team == 0 ? TEXT("Coalición") : TEXT("Lealtad"), 1324.f, 129.f, 11.8f, FPaint::Col(224, 224, 222), TEXT("Default"), 1.f);
		P.Box(716.f, 148.f, 608.f, 1.f, FPaint::Col(170, 170, 168));
		// Marco doble y la foto aérea.
		auto Frame = [&P](float X, float Y, float W, float HH, const FLinearColor& K) { P.Box(X, Y, W, 1.f, K); P.Box(X, Y + HH - 1.f, W, 1.f, K); P.Box(X, Y + 1.f, 1.f, HH - 2.f, K); P.Box(X + W - 1.f, Y + 1.f, 1.f, HH - 2.f, K); };
		P.Box(716.f, 154.f, 608.f, 608.f, FPaint::Col(0, 0, 0, 0.35f));
		Frame(716.f, 154.f, 608.f, 608.f, FPaint::Col(104, 104, 102, 0.9f));
		P.Tex(MW19UI::Load(*FString::Printf(TEXT("/Game/_main/ui/match/aerial_%s"), Map->Id)), X0, Y0, N, N, FLinearColor::White);
		Frame(X0 - 1.f, Y0 - 1.f, N + 2.f, N + 2.f, FPaint::Col(60, 60, 58, 0.9f));
		const float K = N / Map->ViewSize;
		auto At = [&](const FVector& L) { return FVector2D(X0 + N * 0.5f + (L.X - Map->ViewCenter.X) * K, Y0 + N * 0.5f + (L.Y - Map->ViewCenter.Y) * K); };
		if (G && G->AreaMax.X > G->AreaMin.X)
		{
			// Adentro de la zona, el plano en claro sobre gris; el borde rojo se deshace hacia afuera.
			const FVector2D A = At(G->AreaMin), B = At(G->AreaMax), D = B - A;
			const int32 M = FMath::RoundToInt(55.f * P.S);
			P.Tex(MW19UI::Halo(FMath::RoundToInt(D.X * P.S), FMath::RoundToInt(D.Y * P.S), M, MW19UI::CellPx(P.S), true), A.X - M / P.S, A.Y - M / P.S, D.X + 2.f * M / P.S, D.Y + 2.f * M / P.S, FPaint::Col(168, 32, 22, 0.28f));
			P.Box(A.X, A.Y, D.X, D.Y, FPaint::Col(31, 31, 30, 0.84f));
			if (!H.Minimap.IsValid()) H.Minimap = MakeShared<FMW19Minimap>();
			if (UTexture2D* Plan = H.Minimap->GetBaked(*World))
			{
				const FVector2D O = H.Minimap->GetOrigin();
				const FVector2D U0((G->AreaMin.X - O.X) / FMW19Minimap::SizeCm, (G->AreaMin.Y - O.Y) / FMW19Minimap::SizeCm), U1((G->AreaMax.X - O.X) / FMW19Minimap::SizeCm, (G->AreaMax.Y - O.Y) / FMW19Minimap::SizeCm);
				for (int32 i = 0; i < 2; ++i) P.Tex(Plan, A.X, A.Y, D.X, D.Y, FLinearColor::White, U0, U1);		// dos manos: acá el plano va bien claro
			}
			Frame(A.X, A.Y, D.X, D.Y, FPaint::Col(178, 45, 32));
		}
		if (Pawn)
		{
			const FVector2D L = At(Pawn->GetActorLocation());
			const float T = FMath::Fmod(Time, 0.467f) / 0.467f, R = 41.f * (1.f - T * T * T);
			P.Tex(MW19UI::Disc(), L.X - R, L.Y - R, 2.f * R, 2.f * R, FPaint::Col(190, 190, 188, 0.45f));
			FVector2D Last = (L + FVector2D(R, 0.0)) * P.S;
			for (int32 i = 1; i <= 40; ++i)
			{
				const float Q = i * UE_TWO_PI / 40.f;
				const FVector2D Next = (L + FVector2D(FMath::Cos(Q), FMath::Sin(Q)) * R) * P.S;
				P.Line(Last, Next, FPaint::Col(240, 240, 238));
				Last = Next;
			}
			FCanvasTileItem I(FVector2D(L.X - 17.f, L.Y - 17.f) * P.S, FMW19Minimap::PlayerArrow()->GetResource(), FVector2D(34.f * P.S), FPaint::Col(240, 205, 90));
			I.BlendMode = SE_BLEND_Translucent;
			I.PivotPoint = FVector2D(0.5, 0.5);
			I.Rotation = FRotator(0.f, Pawn->GetViewRotation().Yaw + 90.f, 0.f);
			P.C.DrawItem(I);
		}
	}
	else TextY = 180.f;
	// Modo, con sus dos renglones.
	const EMW19Mode Mode = G ? G->Mode : EMW19Mode::Practice;
	const float TX = G ? 828.f : 720.f;
	if (G) P.Tex(FMW19MatchSetup::ModeBadge(Mode), 722.f, TextY - 18.f, 88.f, 88.f, FLinearColor::White);
	FString Line1 = TEXT("Recorre el lugar sin límite de tiempo ni puntos."), Line2 = TEXT("Las armas y el equipo se cambian en el momento.");
	if (G) Line1 = TEXT("Obtén puntos eliminando a los enemigos.");
	if (G && G->ScoreLimit > 0) Line2 = G->IsTeamMode() ? FString::Printf(TEXT("Gana el primer equipo en llegar a %d puntos."), G->ScoreLimit) : FString::Printf(TEXT("Gana el primero en llegar a %d bajas."), G->ScoreLimit);
	else if (G) Line2 = TEXT("Gana quien vaya arriba cuando se termine el tiempo.");
	P.Text(G ? FString(FMW19MatchSetup::ModeName(Mode)) : FString(InRange() ? TEXT("Campo de tiro") : TEXT("Práctica")), TX, TextY, 20.4f, FPaint::Col(236, 236, 234), TEXT("Bold"), 0.f, 0.8f);
	P.Text(Line1, TX, TextY + 38.f, 13.6f, FPaint::Col(196, 196, 194));
	P.Text(Line2, TX, TextY + 62.f, 13.6f, FPaint::Col(196, 196, 194));
}

void FMW19Pause::DrawClasses(const FMW19MenuPaint& P, float W) const
{
	using namespace MW19Menu;
	using FPaint = FMW19MenuPaint;
	// Más oscuro que la primera página, y de los dos lados.
	P.Box(0.f, 0.f, W, 1080.f, FPaint::Col(0, 0, 0, 0.6f));
	P.Box(0.f, 0.f, 480.f, 1080.f, FPaint::Col(0, 0, 0, 0.75f));
	P.Tex(MW19UI::GradX(), 480.f, 0.f, 860.f, 1080.f, FPaint::Col(0, 0, 0, 0.75f));
	P.Tex(MW19UI::GradX(), W - 470.f, 0.f, 470.f, 1080.f, FPaint::Col(0, 0, 0, 0.64f), FVector2D(1, 0), FVector2D(0, 1));
	P.Box(0.f, 0.f, W, 160.f, FPaint::Col(26, 26, 26, 0.7f));
	P.Title(TEXT("ELEGIR ARMAMENTO"));
	P.Text(Match() ? TEXT("PARTIDA EN CURSO") : InRange() ? TEXT("CAMPO DE TIRO") : TEXT("PRÁCTICA"), W * 0.5f, 69.f, 17.f, FPaint::Col(166, 166, 164), TEXT("Bold"), 0.5f);
	static const TCHAR* const Tabs[] = { TEXT("PERSONALIZADA"), TEXT("PREDETERMINADO") };
	P.Tabs(Tabs, ClassTab, HitTab, 0, 3.f, 9.f, true, 11.4f);

	const int32 Active = FMW19Loadout::GetActive() - FirstClass();
	for (int32 i = 0; i < NumClasses(); ++i)
	{
		const float Y = 216.f + i * 68.f;
		const bool bOn = i == Focus;
		if (bOn) P.Card(96.f, Y, 370.f, 60.f, true, FPaint::LookClass());
		else P.Plate(96.f, Y, 370.f, 60.f, false);
		P.Text(FMW19Loadout::GetTitle(FirstClass() + i), 116.f, Y + 30.f, 17.3f, bOn ? OnCol : FPaint::Col(100, 132, 140), TEXT("Default"));
		if (i == Active) P.Dot(451.f, Y + 30.f, 21.f, FEAmber);
		P.Hit(96.f, Y, 370.f, 60.f, HitItem, i);
	}

	const FLinearColor Plate = FPaint::Col(34, 34, 34, 0.82f), Head = FPaint::Col(176, 176, 172), Sub = FPaint::Col(116, 116, 114);
	const UWeaponReceiverDataAsset* Guns[2] = { Shown.Primary, Shown.Secondary };
	const TArray<TObjectPtr<UWeaponPartDataAsset>>* Parts[2] = { &Shown.PrimaryParts, &Shown.SecondaryParts };
	for (int32 r = 0; r < 2; ++r)
	{
		const float Y = 216.f + r * 202.f;
		P.Panel(680.f, Y, 404.f, 190.f, 18.f, Plate);
		P.Text(r ? TEXT("Arma secundaria") : TEXT("Arma principal"), 704.f, Y + 23.f, 14.1f, Head, TEXT("Default"));
		if (!Guns[r]) continue;
		P.Text(Guns[r]->WeaponName.ToString(), 704.f, Y + 47.f, 11.f, Sub);
		for (int32 k = 0; k < MaxParts; ++k) 
		{
			if (k < Parts[r]->Num()) P.Dot(969.f + k * 21.7f, Y + 23.f, 18.f, FEAmber);
			else P.Tex(MW19UI::Hoop(), 960.f + k * 21.7f, Y + 14.f, 18.f, 18.f, FPaint::Col(112, 110, 107));
		}
		P.Icon(Guns[r]->HUDIcon, 885.f, Y + 108.f, 230.f, 122.f, FPaint::Col(196, 194, 190));
		P.Text(ClassName[static_cast<int32>(Guns[r]->WeaponClass)], 704.f, Y + 160.f, 10.f, Sub);
	}
	const UWeaponReceiverDataAsset* Knife = Shown.Melee ? Shown.Melee.Get() : LoadObject<UWeaponReceiverDataAsset>(nullptr, TEXT("/Game/_main/DA_Weapon_Knife.DA_Weapon_Knife"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	auto Small = [&](float Y, const TCHAR* Title, const FString& Name, UTexture2D* Icon)
	{
		P.Panel(680.f, Y, 404.f, 86.f, 18.f, Plate);
		P.Text(Title, 704.f, Y + 22.f, 14.1f, Head, TEXT("Default"));
		P.Text(Name, 704.f, Y + 52.f, 11.f, FPaint::Col(140, 140, 138));
		P.Icon(Icon, 1013.f, Y + 43.f, 96.f, 64.f, FPaint::Col(186, 184, 180));
	};
	if (Knife) Small(620.f, TEXT("Cuerpo a cuerpo"), Knife->WeaponName.ToString(), Knife->HUDIcon);
	if (Shown.Lethal) Small(718.f, TEXT("Letal"), Shown.Lethal->DisplayName.ToString(), Shown.Lethal->Icon);
	if (Shown.Tactical) Small(816.f, TEXT("Táctico"), Shown.Tactical->DisplayName.ToString(), Shown.Tactical->Icon);

	P.Footer(W);
	float X = P.Button(112.f, FMW19MenuInput::Label(EMW19MenuKey::Back), TEXT("Volver"), HitButton, ButtonBack);
	X = P.Button(X, FMW19MenuInput::Label(EMW19MenuKey::Accept), TEXT("Elegir"), HitButton, ButtonAccept);
	if (MW19Keys::UsingPad()) P.Button(X, MW19Keys::KeyLabel(EKeys::Gamepad_Special_Right), TEXT("Ocultar menú"), HitButton, ButtonHide);
}

void FMW19Pause::DrawNotice(UCanvas& C) const
{
	// Entra a los 0,08 s: la cinta de golpe y el renglón achicándose de 1,93 a 1 en cinco cuadros; se apaga entre 2,6 y 2,7 s.
	if (NoticeTime < 0.083f || NoticeTime > 2.78f) return;
	using FPaint = FMW19MenuPaint;
	const float S = C.ClipY / 1080.f, CX = C.ClipX / S * 0.5f, T = NoticeTime - 0.083f, A = 1.f - FMath::Clamp((T - 2.6f) / 0.1f, 0.f, 1.f);
	FPaint P{ H, C, S, A };
	const FLinearColor Orange = FPaint::Col(255, 160, 54, T < 0.017f ? 1.f : 0.78f);
	P.Tex(MW19UI::GradX(), CX, 175.f, 250.f, 28.f, Orange);
	P.Tex(MW19UI::GradX(), CX - 250.f, 175.f, 250.f, 28.f, Orange, FVector2D(1, 0), FVector2D(0, 1));
	if (T < 0.017f) return;
	P.Text(NoticeTitle, CX, 189.f, 17.f, FLinearColor::White, TEXT("Bold"), 0.5f, 0.3f);
	static const FVector2f Zoom[] = { { 0.017f, 1.93f }, { 0.033f, 1.87f }, { 0.05f, 1.65f }, { 0.067f, 1.43f }, { 0.083f, 1.11f }, { 0.1f, 1.f } };
	P.Text(TEXT("Tu armamento cambiará en la próxima aparición."), CX, 216.f, 13.f * MW19UI::Curve(Zoom, T), FLinearColor::White, TEXT("Default"), 0.5f, 0.8f);
}

void FMW19Pause::DrawTelemetry(UCanvas& C) const
{
	using FPaint = FMW19MenuPaint;
	const bool bFps = MW19Options::On(EMW19Opt::ShowFps), bPing = MW19Options::On(EMW19Opt::ShowPing), bLoss = MW19Options::On(EMW19Opt::ShowLoss);
	if (!bFps && !bPing && !bLoss) return;
	FPaint P{ H, C, C.ClipY / 1080.f, 1.f };
	const APlayerController* PC = H.GetOwningPlayerController();
	const UNetConnection* Net = PC ? PC->GetNetConnection() : nullptr;
	if (!Net && H.GetNetMode() == NM_Client) Net = H.GetWorld()->GetNetDriver() ? H.GetWorld()->GetNetDriver()->ServerConnection.Get() : nullptr;
	float X = 4.f;
	auto Draw = [&](const TCHAR* Label, const FString& Value, float W)
	{
		P.Box(X, 0.f, W, 20.f, FPaint::Col(0, 0, 0, 0.62f));
		const float LW = P.Text(Label, X + 7.f, 10.f, 9.2f, FPaint::Col(206, 206, 204), TEXT("Bold"), 0.f, 0.f);
		P.Text(Value, X + 12.f + LW, 10.f, 9.2f, FPaint::Col(150, 150, 148), TEXT("Default"), 0.f, 0.f);
		X += W + 4.f;
	};
	if (bFps) Draw(TEXT("FPS:"), FString::Printf(TEXT("%.0f"), FpsShown), 85.f);
	if (bPing) Draw(TEXT("Latencia:"), FString::Printf(TEXT("%.0f ms"), PC && PC->PlayerState ? PC->PlayerState->GetPingInMilliseconds() : 0.f), 147.f);
	if (bLoss) Draw(TEXT("Pérdida de datos"), FString::Printf(TEXT("%.0f %%"), Net ? Net->GetInLossPercentage().GetAvgLossPercentage() * 100.f : 0.f), 185.f);
}
