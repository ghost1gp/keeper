// MW19OptionsPage.cpp
#include "MW19OptionsPage.h"
#include "MW19HUD.h"
#include "MW19Keys.h"
#include "MW19Match.h"
#include "MW19MenuPaint.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace MW19OptPage
{
	// Lista y ficha de la derecha, en px a 1080p (página de opciones de MWII, corrida a los márgenes de las pantallas de MW19).
	static constexpr float ListX = 88.f, ListW = 864.f, ListY = 209.f, ListH = 776.f, ValueW = 372.f, RowH = 48.f, Pitch = 56.f, HeadH = 34.f, HeadGap = 16.f, AboutX = 1013.f, AboutW = 819.f;
	static constexpr float BarX = ListX + ListW - 262.f, BarW = 214.f;

	static float BarOf(const MW19Options::FDef& D, float V) { return FMath::Pow((V - D.Min) / FMath::Max(D.Max - D.Min, 0.001f), 1.f / D.Curve); }
	static bool HasTwoKeys(EMW19OptTab Tab) { return Tab == EMW19OptTab::Keyboard; }

	static int32 CardIndex() { return FMath::Max(AMW19PlayerState::AllCards().Find(AMW19PlayerState::GetLocalCard()), 0); }
	static void SaveProfile(const APlayerController& PC, const FString& Name, int16 Card)
	{
		AMW19PlayerState::SetLocalProfile(Name, Card);
		if (AMW19PlayerState* S = PC.GetPlayerState<AMW19PlayerState>()) S->SendProfile();
	}
}

void FMW19OptionsPage::SelectTab(EMW19OptTab InTab)
{
	using namespace MW19OptPage;
	Tab = InTab;
	Rows.Reset();
	Total = 0.f;
	const TCHAR* Section = nullptr;
	auto Add = [&](const TCHAR* InSection, ERow Kind, int32 Id, const TCHAR* Name)
	{
		if (!Section || FCString::Strcmp(Section, InSection) != 0)
		{
			Section = InSection;
			if (Rows.Num()) Total += HeadGap;
			Rows.Add({ ERow::Section, 0, InSection, Total, HeadH });
			Total += HeadH + 10.f;
		}
		Rows.Add({ Kind, Id, Name, Total, RowH });
		Total += Pitch;
	};
	for (const MW19Options::FDef& D : MW19Options::All()) if (D.Tab == Tab) Add(D.Section, ERow::Option, static_cast<int32>(D.Id), D.Name);
	if (Tab == EMW19OptTab::General)
	{
		Add(TEXT("PERFIL"), ERow::Name, 0, TEXT("Nombre en la partida"));
		Add(TEXT("PERFIL"), ERow::Card, 0, TEXT("Tarjeta de jugador"));
	}
	for (const MW19Keys::FDef& D : MW19Keys::All())
	{
		if (Tab == EMW19OptTab::Keyboard) Add(D.Section, ERow::Key, static_cast<int32>(D.Id), D.Name);
		else if (Tab == EMW19OptTab::Pad && D.PadName) Add(TEXT("BOTONES"), ERow::PadKey, static_cast<int32>(D.Id), D.PadName);
	}
	Total -= Pitch - RowH;
	PendingOpt = EMW19Opt::Num;
	DragRow = -1;
	Slot = 0;
	Focus = 1;
	Scroll = ScrollTo = 0.f;
	bAskReset = bCapture = false;
	Notice.Reset();
	MW19Text::Close();
}

void FMW19OptionsPage::SetFocus(int32 R, bool bShow)
{
	using namespace MW19OptPage;
	if (!Rows.IsValidIndex(R) || Rows[R].Kind == ERow::Section) return;
	if (R != Focus) { PendingOpt = EMW19Opt::Num; NoticeTime = 0.f; }		// lo que no se aplicó se descarta
	Focus = R;
	if (Rows[R].Kind != ERow::Key) Slot = 0;
	if (!bShow) return;
	const float Top = Rows[R].Y - (Rows[R - 1].Kind == ERow::Section ? HeadH + 10.f : Pitch * 0.5f), Bottom = Rows[R].Y + RowH + (R + 1 < Rows.Num() ? Pitch * 0.5f : 0.f);
	ScrollTo = FMath::Clamp(FMath::Clamp(ScrollTo, Bottom - ListH, Top), 0.f, FMath::Max(Total - ListH, 0.f));
}

void FMW19OptionsPage::MoveFocus(int32 Dir)
{
	int32 R = Focus;
	do R += Dir; while (Rows.IsValidIndex(R) && Rows[R].Kind == ERow::Section);
	SetFocus(R, true);
}

void FMW19OptionsPage::Step(APlayerController& PC, int32 Dir, float Big)
{
	using namespace MW19OptPage;
	const FRow* R = Row();
	if (!R) return;
	bool bChanged = false;
	if (R->Kind == ERow::Key)
	{
		const int32 To = FMath::Clamp(Slot + Dir, 0, 1);
		if (To != Slot) MW19MenuSound::Play(PC.GetWorld(), EMW19MenuSound::Move);
		Slot = To;
		return;
	}
	if (R->Kind == ERow::Card)
	{
		const int32 Num = AMW19PlayerState::AllCards().Num();
		SaveProfile(PC, AMW19PlayerState::GetLocalName(), AMW19PlayerState::AllCards()[(CardIndex() + Dir + Num) % Num]);
		bChanged = true;
	}
	else if (const EMW19Opt O = OptOf(R); O != EMW19Opt::Num)
	{
		const float From = Shown(O), To = MW19Options::Next(O, From, Dir, Big);
		bChanged = To != From && MW19Options::IsAvailable(O);
		if (bChanged && MW19Options::Def(O).bOnAccept) { PendingOpt = O; Pending = To; }
		else if (bChanged) MW19Options::Set(O, To);
	}
	if (bChanged) MW19MenuSound::Play(PC.GetWorld(), EMW19MenuSound::Adjust);
}

void FMW19OptionsPage::Accept(APlayerController& PC, bool bWrap)
{
	const FRow* R = Row();
	if (!R) return;
	EMW19MenuSound Sound = EMW19MenuSound::Select;
	switch (R->Kind)
	{
	case ERow::Key:
	case ERow::PadKey:
		bCapture = true;
		bCaptureReady = false;
		break;
	case ERow::Name:
		MW19Text::Open(AMW19PlayerState::GetLocalName(), 16, false);
		break;
	case ERow::Card:
		Step(PC, 1, 1.f);
		return;
	case ERow::Option:
	{
		const EMW19Opt O = OptOf(R);
		const MW19Options::FDef& D = MW19Options::Def(O);
		if (!MW19Options::IsAvailable(O)) Sound = EMW19MenuSound::Deny;
		else if (D.Choices.Num() == 0) MW19Text::Open(MW19Options::Text(O).Replace(D.Unit, TEXT("")).Replace(D.MaxText ? D.MaxText : TEXT("\n"), *FString::Printf(TEXT("%.0f"), D.Max)), 6, true);
		else if (D.bOnAccept)
		{
			if (PendingOpt == O) { MW19Options::Set(O, Pending); PendingOpt = EMW19Opt::Num; Sound = EMW19MenuSound::Equip; }
			else Step(PC, 1, 1.f);
		}
		else
		{
			const float From = MW19Options::Get(O), To = MW19Options::Next(O, From, 1);
			MW19Options::Set(O, To == From && bWrap ? 0.f : To);
		}
		break;
	}
	default: return;
	}
	MW19MenuSound::Play(PC.GetWorld(), Sound);
}

void FMW19OptionsPage::Clear(APlayerController& PC)
{
	const FRow* R = Row();
	if (!R) return;
	if (R->Kind == ERow::Key) MW19Keys::Set(static_cast<EMW19Key>(R->Id), Slot, FKey());
	else if (const EMW19Opt O = OptOf(R); O != EMW19Opt::Num && !MW19Options::Def(O).bOnAccept) MW19Options::Set(O, MW19Options::Def(O).Default);
	else { MW19MenuSound::Play(PC.GetWorld(), EMW19MenuSound::Deny); return; }
	MW19MenuSound::Play(PC.GetWorld(), EMW19MenuSound::Select);
}

void FMW19OptionsPage::TickCapture(APlayerController& PC)
{
	// La tecla con que se aceptó sigue como recién apretada en este cuadro.
	if (!bCaptureReady) { bCaptureReady = true; return; }
	const FRow* R = Row();
	if (!R || PC.WasInputKeyJustPressed(EKeys::Escape) || PC.WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
	{
		bCapture = false;
		MW19MenuSound::Play(PC.GetWorld(), EMW19MenuSound::Back);
		return;
	}
	const bool bPad = R->Kind == ERow::PadKey;
	const int32 To = bPad ? static_cast<int32>(MW19Keys::SlotPad) : Slot;
	const EMW19Key Id = static_cast<EMW19Key>(R->Id);
	TArray<FKey> All;
	EKeys::GetAllKeys(All);
	for (const FKey& K : All)
	{
		if (K == EKeys::AnyKey || !PC.WasInputKeyJustPressed(K)) continue;		// AnyKey: la que el motor marca con cualquier otra
		if (!MW19Keys::CanAssign(K, To)) { if (K.IsGamepadKey() == bPad && !K.IsAxis1D() && !K.IsAxis2D()) Say(MW19Keys::KeyLabel(K) + TEXT(" no se puede asignar.")); continue; }
		bCapture = false;
		// A quién se le sacó la tecla: si no se avisa, aparece después como una acción que no anda.
		for (const MW19Keys::FDef& D : MW19Keys::All())
		{
			if (D.Id == Id || (bPad && (!D.PadName || MW19Keys::SharesPad(D.Id)))) continue;
			for (int32 s = bPad ? To : 0; s <= (bPad ? To : 1); ++s)
			{
				if (MW19Keys::Get(D.Id, s) != K) continue;
				const FString Label = MW19Keys::KeyLabel(K);
				Say(bPad ? FString::Printf(TEXT("%s era de «%s»: se cambiaron los botones."), *Label, D.PadName) : FString::Printf(TEXT("%s era de «%s», que se quedó sin esa tecla."), *Label, D.Name));
			}
		}
		MW19Keys::Set(Id, To, K);
		MW19MenuSound::Play(PC.GetWorld(), EMW19MenuSound::Equip);
		return;
	}
}

void FMW19OptionsPage::EndTyping(APlayerController& PC, bool bKeep)
{
	const FRow* R = Row();
	const FString Line = MW19Text::Get().TrimStartAndEnd();
	MW19Text::Close();
	bKeep &= R && !Line.IsEmpty();
	if (bKeep && R->Kind == ERow::Name) MW19OptPage::SaveProfile(PC, Line, AMW19PlayerState::GetLocalCard());
	else if (const EMW19Opt O = OptOf(R); bKeep && O != EMW19Opt::Num) MW19Options::Set(O, FCString::Atof(*Line.Replace(TEXT(","), TEXT("."))));
	MW19MenuSound::Play(PC.GetWorld(), bKeep ? EMW19MenuSound::Select : EMW19MenuSound::Back);
}

void FMW19OptionsPage::DragBar(float MouseX)
{
	using namespace MW19OptPage;
	const EMW19Opt O = OptOf(Rows.IsValidIndex(DragRow) ? &Rows[DragRow] : nullptr);
	if (O == EMW19Opt::Num) return;
	const MW19Options::FDef& D = MW19Options::Def(O);
	const float V = D.Min + (D.Max - D.Min) * FMath::Pow(FMath::Clamp((MouseX - BarX) / BarW, 0.f, 1.f), D.Curve);
	MW19Options::Set(O, V >= D.Max ? D.Max : FMath::RoundToFloat(V / D.Step) * D.Step);
}

bool FMW19OptionsPage::Tick(const FMW19MenuInput& In, APlayerController& PC, float DeltaTime)
{
	using namespace MW19OptPage;
	const UWorld* World = PC.GetWorld();
	Time += DeltaTime;
	NoticeTime = FMath::Max(NoticeTime - DeltaTime, 0.f);
	ScrollTo = FMath::Clamp(ScrollTo, 0.f, FMath::Max(Total - ListH, 0.f));
	Scroll = FMath::Abs(ScrollTo - Scroll) < 0.5f ? ScrollTo : FMath::FInterpTo(Scroll, ScrollTo, DeltaTime, 20.f);
	const FMW19MenuHit* Over = In.Over(Hits);

	// ---- Preguntas ----
	const bool bVideo = IsVideoAsk();
	if (bVideo || bAskReset)
	{
		if (!bAskShown) AskFocus = 1;
		bAskShown = true;
		if (In.DX) AskFocus = In.DX > 0 ? 1 : 0;
		const bool bHover = Over && Over->Kind == HitDialog;
		if (bHover && (In.bMoved || In.bClick)) AskFocus = Over->Arg;
		if (!In.bBack && !In.bAccept && !(In.bClick && bHover)) return true;
		const bool bYes = !In.bBack && AskFocus == 0;
		if (bVideo) MW19Options::ConfirmVideo(bYes);
		else if (bYes) MW19Options::Reset(Tab);
		bAskReset = bAskShown = false;
		MW19MenuSound::Play(World, bYes ? EMW19MenuSound::Select : EMW19MenuSound::Back);
		return true;
	}
	bAskShown = false;
	if (bCapture) { TickCapture(PC); return true; }
	if (MW19Text::IsOpen())
	{
		if (In.bBack || (In.bClick && Over && Over->Kind == HitButton && Over->Arg == ButtonBack)) EndTyping(PC, false);
		else if (In.bAccept || In.bClick) EndTyping(PC, true);
		return true;
	}

	// ---- Ratón ----
	if (DragRow >= 0)
	{
		if (In.bDown) DragBar(In.Mouse.X);
		else DragRow = -1;
		return true;
	}
	if (In.Wheel) ScrollTo -= In.Wheel * Pitch * 2.f;
	if (Over && (In.bMoved || In.bClick) && Over->Kind >= HitRow && Over->Kind <= HitSlot)
	{
		const int32 R = Over->Kind == HitSlot ? Over->Arg / 2 : Over->Arg;
		if (R != Focus) MW19MenuSound::Play(World, EMW19MenuSound::Move);
		SetFocus(R, false);
		if (Over->Kind == HitSlot) Slot = Over->Arg % 2;
	}
	if (In.bClick && Over)
	{
		const EMW19Opt O = OptOf(Row());
		switch (Over->Kind)
		{
		case HitTab: MW19MenuSound::Play(World, EMW19MenuSound::Tab); SelectTab(static_cast<EMW19OptTab>(Over->Arg)); return true;
		case HitLess: Step(PC, -1, 1.f); return true;
		case HitMore: Step(PC, 1, 1.f); return true;
		case HitBar: if (MW19Options::IsAvailable(O)) { DragRow = Over->Arg; DragBar(In.Mouse.X); } return true;
		case HitRow: if (O == EMW19Opt::Num || MW19Options::Def(O).Choices.Num()) Accept(PC); return true;
		case HitNumber: case HitSlot: Accept(PC); return true;
		case HitButton:
			if (Over->Arg == ButtonBack) return false;
			if (Over->Arg == ButtonAccept) Accept(PC);
			else if (Over->Arg == ButtonClear) Clear(PC);
			else bAskReset = true;
			return true;
		}
	}

	// ---- Teclado y mando ----
	if (In.bBack) return false;
	if (In.Tab)
	{
		constexpr int32 Num = static_cast<int32>(EMW19OptTab::Num);
		MW19MenuSound::Play(World, EMW19MenuSound::Tab);
		SelectTab(static_cast<EMW19OptTab>((static_cast<int32>(Tab) + In.Tab + Num) % Num));
		return true;
	}
	if (In.DY)
	{
		const int32 Was = Focus;
		MoveFocus(In.DY);
		if (Focus != Was) MW19MenuSound::Play(World, EMW19MenuSound::Move);
	}
	else if (In.DX) Step(PC, In.DX, In.HeldX > 1.5f ? 5.f : 1.f);
	else if (In.bAccept) Accept(PC);
	else if (FMW19MenuInput::Pressed(PC, EMW19MenuKey::Remove)) Clear(PC);
	else if (FMW19MenuInput::Pressed(PC, EMW19MenuKey::Reset)) bAskReset = true;
	return true;
}

// ---------------- Dibujo ----------------
void FMW19OptionsPage::DrawRow(const FMW19MenuPaint& P, int32 i, float Y) const
{
	using namespace MW19Menu;
	using namespace MW19OptPage;
	using FPaint = FMW19MenuPaint;
	const FRow& R = Rows[i];
	if (R.Kind == ERow::Section)
	{
		const float W = P.Width(R.Name, 11.5f, TEXT("Bold")) + 28.f;
		P.Box(ListX, Y, W, HeadH, FPaint::Col(112, 148, 160, 0.16f));
		P.Text(R.Name, ListX + 14.f, Y + HeadH * 0.5f, 11.5f, FPaint::Col(168, 190, 198), TEXT("Bold"));
		P.Box(ListX, Y + HeadH, ListW, 1.f, FPaint::Col(112, 148, 160, 0.4f));
		return;
	}
	const bool bOn = i == Focus;
	const EMW19Opt O = OptOf(&R);
	const MW19Options::FDef* D = O != EMW19Opt::Num ? &MW19Options::Def(O) : nullptr;
	const bool bLive = !D || MW19Options::IsAvailable(O);
	const float X = ListX, W = ListW, CY = Y + RowH * 0.5f, V0 = X + W - ValueW, VC = V0 + ValueW * 0.5f, Dim = bLive ? 1.f : 0.4f;
	const FLinearColor K = (bOn ? FPaint::Col(228, 238, 242) : FPaint::Col(186, 186, 184)).CopyWithNewOpacity(Dim);
	P.Plate(X, Y, W, RowH, bOn);
	P.Hit(X, Y, W, RowH, HitRow, i);
	P.Text(R.Name, X + 24.f, CY, 12.5f, (bOn ? OnCol : FPaint::Col(112, 145, 152)).CopyWithNewOpacity(Dim), TEXT("Medium"));
	P.Box(V0, Y + 8.f, 1.f, RowH - 16.f, FPaint::Col(140, 160, 168, 0.25f));
	const bool bTyping = bOn && MW19Text::IsOpen();
	const TCHAR* Caret = FMath::Fmod(Time, 1.f) < 0.55f ? TEXT("|") : TEXT("");
	auto Arrows = [&](bool bLess, bool bMore)
	{
		P.Arrow(V0 + 24.f, CY, 22.f, true, K.CopyWithNewOpacity((bLess ? 0.9f : 0.18f) * Dim));
		P.Arrow(X + W - 24.f, CY, 22.f, false, K.CopyWithNewOpacity((bMore ? 0.9f : 0.18f) * Dim));
		P.Hit(V0, Y, 48.f, RowH, HitLess, i);
		P.Hit(X + W - 48.f, Y, 48.f, RowH, HitMore, i);
	};
	if (R.Kind == ERow::Key || R.Kind == ERow::PadKey)
	{
		const int32 Num = R.Kind == ERow::Key ? 2 : 1;
		const float SW = ValueW / Num;
		for (int32 s = 0; s < Num; ++s)
		{
			const FKey Bound = MW19Keys::Get(static_cast<EMW19Key>(R.Id), Num == 1 ? static_cast<int32>(MW19Keys::SlotPad) : s);
			const float SX = V0 + s * SW, SC = SX + SW * 0.5f;
			const bool bPick = bOn && s == Slot;
			if (s) P.Box(SX, Y + 8.f, 1.f, RowH - 16.f, FPaint::Col(140, 160, 168, 0.25f));
			if (bPick) P.Box(SX + 6.f, Y + 6.f, SW - 12.f, RowH - 12.f, bCapture ? FPaint::Col(255, 184, 66, 0.22f) : FPaint::Col(123, 209, 234, 0.13f));
			if (bPick && bCapture) P.Text(Num == 1 ? TEXT("PULSA UN BOTÓN") : TEXT("PULSA UNA TECLA"), SC, CY, 10.5f, FEAmber.CopyWithNewOpacity(FMath::Fmod(Time, 0.8f) < 0.5f ? 1.f : 0.45f), TEXT("Medium"), 0.5f);
			else if (!Bound.IsValid()) P.Text(TEXT("—"), SC, CY, 11.f, FPaint::Col(120, 120, 120, 0.6f), TEXT("Medium"), 0.5f);
			else P.Key(MW19Keys::KeyLabel(Bound), SC, CY, 26.f, bPick ? 1.f : 0.78f, 0.5f);
			P.Hit(SX, Y, SW, RowH, HitSlot, i * 2 + s);
		}
		return;
	}
	if (R.Kind == ERow::Name)
	{
		P.Text(bTyping ? MW19Text::Get() + Caret : AMW19PlayerState::GetLocalName(), VC, CY, 12.5f, bTyping ? FEAmber : K, TEXT("Medium"), 0.5f);
		return;
	}
	if (R.Kind == ERow::Card)
	{
		Arrows(true, true);
		P.Text(FString::Printf(TEXT("%d / %d"), CardIndex() + 1, AMW19PlayerState::AllCards().Num()), VC, CY, 12.f, K, TEXT("Medium"), 0.5f);
		return;
	}
	const float V = Shown(O);
	const FString Value = MW19Options::Text(O, V);
	if (D->Choices.Num())
	{
		Arrows(MW19Options::Next(O, V, -1) != V, MW19Options::Next(O, V, 1) != V);
		P.Text(Value, VC, CY, 12.f, O == PendingOpt ? FEAmber : K, TEXT("Medium"), 0.5f);
		return;
	}
	// Deslizador: el número (se puede escribir) y la barra.
	const float NX = V0 + 8.f, NW = BarX - NX - 14.f, Fill = BarW * FMath::Clamp(BarOf(*D, V), 0.f, 1.f);
	if (bTyping && MW19Text::IsFresh()) P.Box(NX + 6.f, CY - 12.f, NW - 12.f, 24.f, FPaint::Col(255, 184, 66, 0.2f));
	P.Text(bTyping ? MW19Text::Get() + Caret : Value, NX + NW * 0.5f, CY, 12.f, bTyping ? FEAmber : K, TEXT("Medium"), 0.5f);
	P.Hit(NX, Y, NW, RowH, HitNumber, i);
	P.Box(BarX, CY - 3.f, BarW, 6.f, FPaint::Col(120, 130, 134, 0.3f * Dim));
	P.Box(BarX, CY - 3.f, Fill, 6.f, (bOn ? OnCol : FPaint::Col(150, 160, 164)).CopyWithNewOpacity(0.9f * Dim));
	P.Box(BarX + Fill - 3.f, CY - 9.f, 6.f, 18.f, K);
	const float DefX = BarX + BarW * FMath::Clamp(BarOf(*D, D->Default), 0.f, 1.f);		// la marca del valor de fábrica
	P.Box(DefX - 1.f, CY + 7.f, 2.f, 5.f, FPaint::Col(190, 200, 204, 0.5f * Dim));
	P.Hit(BarX - 10.f, Y, BarW + 20.f, RowH, HitBar, i);
}

void FMW19OptionsPage::DrawAbout(const FMW19MenuPaint& P, float X, float W) const
{
	using namespace MW19Menu;
	using namespace MW19OptPage;
	using FPaint = FMW19MenuPaint;
	const FRow* R = Row();
	if (!R) return;
	const EMW19Opt O = OptOf(R);
	const FLinearColor Info = FPaint::Col(196, 200, 202);
	P.Text(R->Name, X, ListY + 14.f, 19.f, FPaint::Col(222, 226, 228), TEXT("Medium"));
	P.Box(X, ListY + 38.f, W, 1.f, FPaint::Col(112, 148, 160, 0.4f));
	float Y = ListY + 68.f;
	auto Line = [&](const FString& T, const FLinearColor& K) { Y = P.Paragraph(T, X, Y, W, K) + 6.f; };
	if (R->Kind == ERow::Key) Line(TEXT("Cada acción puede tener dos teclas. Si la que elijas ya es de otra acción, se la saca."), BodyCol);
	else if (R->Kind == ERow::PadKey) Line(TEXT("Si el botón que elijas ya es de otra acción, las dos los intercambian."), BodyCol);
	else if (R->Kind == ERow::Name) Line(TEXT("El que ven los demás en la tabla y en los avisos de bajas. Hasta 16 letras."), BodyCol);
	else if (R->Kind == ERow::Card)
	{
		Line(TEXT("La que aparece cuando eliminas a alguien."), BodyCol);
		P.HUD.DrawEmblemAndCard(AMW19PlayerState::GetLocalCard(), X * P.S, (Y + 14.f) * P.S, P.S * 1.15f, P.Alpha);
		Y += 140.f;
	}
	if (O != EMW19Opt::Num)
	{
		const MW19Options::FDef& D = MW19Options::Def(O);
		Line(D.About, BodyCol);
		Y += 8.f;
		if (D.bOnAccept) { if (O == PendingOpt) Line(FString::Printf(TEXT("Pulsa %s para aplicar: %s."), *FMW19MenuInput::Label(EMW19MenuKey::Accept), *MW19Options::Text(O, Pending)), FEAmber); }
		else if (O != EMW19Opt::Quality) Line(FString::Printf(TEXT("Valor de fábrica: %s"), *MW19Options::Text(O, D.Default)), Info);
		if (!MW19Options::IsAvailable(O))
			Line(D.bGameOnly && GIsEditor ? TEXT("Dentro del editor valen los ajustes del editor.") : O == EMW19Opt::Resolution ? TEXT("Sin bordes usa la resolución del escritorio.") : TEXT("Solo cuenta con el escalado relativo."), FEAmber);
		if (O == EMW19Opt::MouseSens || O == EMW19Opt::MouseAds)
		{
			// 0,0066 grados por punto y por unidad de sensibilidad (Docs/OPTIONS.md).
			const float Cm = 360.f / (0.0066f * FMath::Max(MW19Options::Get(EMW19Opt::MouseSens), 0.01f)) / 800.f * 2.54f;
			Line(FString::Printf(TEXT("Una vuelta entera: %.1f cm de ratón a 800 ppp, %.1f cm a 1600."), Cm, Cm * 0.5f).Replace(TEXT("."), TEXT(",")).Replace(TEXT("1600,"), TEXT("1600.")), Info);
		}
		if (O == EMW19Opt::Brightness && GEngine)
		{
			// Lo que pinta el menú no pasa por el brillo del juego: se le aplica la misma cuenta.
			Line(TEXT("Ajústalo hasta que la primera franja casi no se vea y la segunda se distinga."), Info);
			Y += 10.f;
			P.Box(X, Y, 420.f, 96.f, FPaint::Col(0, 0, 0));
			const float V[] = { 0.022f, 0.055f, 0.11f, 0.2f };
			for (int32 i = 0; i < 4; ++i)
			{
				const int32 G = FMath::RoundToInt(255.f * FMath::Pow(V[i], 2.2f / FMath::Max(GEngine->DisplayGamma, 1.f)));
				P.Box(X + 14.f + i * 100.f, Y + 14.f, 92.f, 68.f, FPaint::Col(G, G, G));
			}
			Y += 110.f;
		}
	}
	if (NoticeTime > 0.f) Line(Notice, FEAmber.CopyWithNewOpacity(FMath::Min(NoticeTime * 2.f, 1.f)));
}

void FMW19OptionsPage::Draw(const FMW19MenuPaint& Base, float ScreenW) const
{
	using namespace MW19Menu;
	using namespace MW19OptPage;
	using FPaint = FMW19MenuPaint;
	Hits.Reset();
	FPaint P = Base;
	P.Hits = &Hits;
	P.Box(0.f, 0.f, ScreenW, 1080.f, FPaint::Col(0, 0, 0, 0.55f));
	P.Fade(0.f, 0.f, ScreenW, 170.f, FPaint::Col(0, 0, 0, 0.5f), true);

	// La lista: lo que entra o sale por arriba y por abajo se desvanece.
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const float Y = ListY + Rows[i].Y - Scroll, H = Rows[i].H;
		P.Alpha = FMath::Clamp(FMath::Min((Y - ListY + 34.f) / 34.f, (ListY + ListH + 26.f - Y - H) / 26.f), 0.f, 1.f);
		if (P.Alpha <= 0.02f) continue;
		P.Hits = P.Alpha > 0.5f ? &Hits : nullptr;
		DrawRow(P, i, Y);
	}
	P.Alpha = 1.f;
	P.Hits = &Hits;
	if (Total > ListH)
	{
		const float BX = ListX + ListW + 12.f;
		P.Box(BX, ListY, 6.f, ListH, FPaint::Col(120, 130, 134, 0.16f));
		P.Box(BX, ListY + ListH * Scroll / Total, 6.f, ListH * ListH / Total, FPaint::Col(120, 138, 144, 0.6f));
	}
	DrawAbout(P, AboutX, FMath::Min(ScreenW - 88.f - AboutX, AboutW));

	P.Title(TEXT("OPCIONES"), 82.f, 60.f, 85.f);
	const TCHAR* Names[static_cast<int32>(EMW19OptTab::Num)];
	for (int32 i = 0; i < static_cast<int32>(EMW19OptTab::Num); ++i) Names[i] = MW19Options::TabName(static_cast<EMW19OptTab>(i));
	P.Tabs(Names, static_cast<int32>(Tab), HitTab);

	P.Footer(ScreenW);
	const FRow* R = Row();
	const EMW19Opt O = OptOf(R);
	const bool bKey = R && R->Kind == ERow::Key, bPadKey = R && R->Kind == ERow::PadKey, bText = MW19Text::IsOpen();
	float X = 88.f;
	if (bCapture) P.Button(X, bPadKey ? MW19Keys::KeyLabel(EKeys::Gamepad_Special_Right) : MW19Keys::KeyLabel(EKeys::Escape), TEXT("Cancelar"), HitButton, ButtonBack, true);
	else
	{
		X = P.Button(X, FMW19MenuInput::Label(EMW19MenuKey::Back), bText ? TEXT("Cancelar") : TEXT("Volver"), HitButton, ButtonBack);
		const bool bSlider = O != EMW19Opt::Num && MW19Options::Def(O).Choices.Num() == 0;
		X = P.Button(X, FMW19MenuInput::Label(EMW19MenuKey::Accept), bText ? TEXT("Aceptar") : bKey || bPadKey ? TEXT("Asignar") : bSlider ? TEXT("Escribir el número") : O != EMW19Opt::Num && O == PendingOpt ? TEXT("Aplicar") : R && R->Kind == ERow::Name ? TEXT("Escribir") : TEXT("Cambiar"), HitButton, ButtonAccept);
		if (!bText)
		{
			if (bKey) X = P.Button(X, FMW19MenuInput::Label(EMW19MenuKey::Remove), TEXT("Borrar"), HitButton, ButtonClear);
			else if (O != EMW19Opt::Num && !MW19Options::Def(O).bOnAccept) X = P.Button(X, FMW19MenuInput::Label(EMW19MenuKey::Remove), TEXT("Valor de fábrica"), HitButton, ButtonClear);
			P.Button(X, FMW19MenuInput::Label(EMW19MenuKey::Reset), TEXT("Restablecer la pestaña"), HitButton, ButtonReset);
		}
	}

	if (!IsVideoAsk() && !bAskReset) return;
	Hits.Reset();		// lo de atrás no se puede tocar
	FBox2D B[2];
	if (IsVideoAsk()) P.Dialog(ScreenW, TEXT("CONFIRMAR LA PANTALLA"), FString::Printf(TEXT("¿Dejar esta configuración? Si no, vuelve a la anterior en %d s."), FMath::CeilToInt(MW19Options::VideoConfirmLeft())), TEXT("Dejar"), TEXT("Volver a la anterior"), AskFocus, B);
	else P.Dialog(ScreenW, TEXT("RESTABLECER"), FString::Printf(TEXT("¿Volver a los valores de fábrica en %s?"), MW19Options::TabName(Tab)), TEXT("Restablecer"), TEXT("Cancelar"), AskFocus, B);
	for (int32 i = 0; i < 2; ++i) P.Hit(B[i].Min.X, B[i].Min.Y, B[i].GetSize().X, B[i].GetSize().Y, HitDialog, i);
}
