// MW19FrontendDraw.cpp
// Dibujo del menú del nivel frontend (AMW19Frontend::DrawMenu). Las medidas están en px a 1080p y salen de las capturas de MW19
// (Docs/FRONTEND.md). La tipografía es la DIN del sistema (AMW19HUD::DrawUIText).
#include "MW19Frontend.h"
#include "MW19FrontendShared.h"
#include "MW19HUD.h"
#include "MW19MenuPaint.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"

using namespace MW19Menu;

using FPaint = FMW19MenuPaint;

void AMW19Frontend::AddHit(const FMW19MenuPaint& P, float X, float Y, float W, float H, EHit Kind, int32 Arg) const
{
	FHit T;
	T.Rect = FBox2D(FVector2D(X, Y) * P.S, FVector2D(X + W, Y + H) * P.S);
	T.Kind = Kind;
	T.Arg = Arg;
	Hits.Add(T);
}

void AMW19Frontend::DrawStats(const FMW19MenuPaint& P, float X, float Y, float W, float H, float LabelX, float BarX, float BarW, float FirstRow) const
{
	static const TCHAR* Rows[6] = { TEXT("Precisión"), TEXT("Daño"), TEXT("Alcance"), TEXT("Cadencia"), TEXT("Movilidad"), TEXT("Control") };
	P.Panel(X, Y, W, H, 18.f, FPaint::Col(14, 14, 16, 0.72f));
	for (int32 i = 0; i < 6; ++i)
	{
		const float CY = FirstRow + i * 22.6f, V = ShownBars[i], B = BaseBars[i], Lo = FMath::Min(V, B), Hi = FMath::Max(V, B);
		P.Text(Rows[i], LabelX, CY, 10.8f, BodyCol, TEXT("Medium"), 1.f);
		P.Box(BarX, CY - 2.f, BarW, 4.f, FPaint::Col(62, 58, 58));
		P.Box(BarX, CY - 2.f, BarW * Lo, 4.f, FPaint::Col(176, 170, 161));
		if (Hi - Lo > 0.004f) P.Box(BarX + BarW * Lo, CY - 2.f, BarW * (Hi - Lo), 4.f, V > B ? FEGoodCol : FPaint::Col(196, 62, 44));
	}
}

void AMW19Frontend::DrawTabs(const FMW19MenuPaint& P, const TCHAR* const* Names, int32 Num, int32 On, EHit Kind, uint32 DimMask, float OX, float OY) const
{
	const float Y0 = 105.f + OY, X0 = 135.f + OX;
	const bool bKeys = Kind != HitKey;		// en el armero hay una sola pestaña útil: sin teclas
	if (bKeys) P.Badge(TEXT("Q"), 78.f + OX, Y0 + 8.f, 48.f, 24.f);
	for (int32 i = 0; i < Num; ++i)
	{
		const float X = X0 + i * 160.f;
		if (i == On)
		{
			P.Fade(X, Y0, 154.f, 43.f, bKeys ? FPaint::Col(26, 104, 134) : FPaint::Col(27, 46, 61));
			P.Grid(X, Y0, 154.f, 43.f, 0.12f);
			P.Box(X, Y0 + 43.f, 154.f, 3.f, FPaint::Col(200, 208, 212));
		}
		P.Text(Names[i], X + 77.f, Y0 + 20.f, 9.4f, i == On ? (bKeys ? FPaint::Col(114, 211, 238) : FPaint::Col(150, 206, 240)) : ((DimMask >> i) & 1 ? FPaint::Col(92, 95, 98) : FPaint::Col(163, 167, 170)), TEXT("Bold"), 0.5f);
		if (bKeys) AddHit(P, X, Y0, 154.f, 46.f, Kind, i);
	}
	if (bKeys) P.Badge(TEXT("E"), X0 + Num * 160.f + 8.f, Y0 + 8.f, 48.f, 24.f);
}

void AMW19Frontend::DrawList(const FMW19MenuPaint& Base, int32 Num, TFunctionRef<FString(int32)> Name, TFunctionRef<UTexture2D*(int32)> Icon, TFunctionRef<bool(int32)> Equipped) const
{
	// Lista de fichas a la izquierda (armas y piezas): cuatro a la vista, con barra y contador.
	FPaint P = Base;
	const float In = P.Alpha, X = 111.f + (In - 1.f) * 24.f, Track = 532.f, View = FMath::Min(4.f / FMath::Max(Num, 1), 1.f);
	P.Box(90.f, 209.f, 12.f, Track, FPaint::Col(120, 130, 134, 0.14f));
	P.Box(90.f, 209.f + Track * (Num > 4 ? Scroll / Num : 0.f), 12.f, Track * View, FPaint::Col(120, 138, 144, 0.45f));
	for (int32 i = 0; i < Num; ++i)
	{
		const float Y = 209.f + (i - Scroll) * 137.f, Edge = FMath::Clamp(FMath::Min((Y - 150.f) / 59.f, (700.f - Y) / 80.f), 0.f, 1.f);
		if (Edge <= 0.f) continue;
		P.Alpha = In * Edge;
		const bool bOn = i == Focus;
		P.Card(X, Y, 404.f, 120.f, bOn, FPaint::LookList());
		P.Icon(Icon(i), X + 202.f, Y + 66.f, 190.f, 78.f, bOn ? FPaint::Col(240, 244, 246) : FPaint::Col(158, 154, 150));
		P.Text(Name(i), X + 22.f, Y + 24.f, 15.f, bOn ? OnCol : LabelCol, TEXT("Medium"));
		if (Equipped(i)) P.Dot(X + 380.f, Y + 24.f, 27.f, FEAmber);
		if (Edge > 0.5f) AddHit(P, X, Y, 404.f, 120.f, HitItem, i);
	}
	P.Alpha = In;
	if (Num) P.Text(FString::Printf(TEXT("%d/%d"), Focus + 1, Num), 313.f, 769.f, 11.f, PartCol, TEXT("Default"), 0.5f);
}

void AMW19Frontend::DrawHints(const FMW19MenuPaint& P, float X, float Y, std::initializer_list<FKeyHint> List) const
{
	// Ayudas de abajo, con la tecla en un botón claro; también se pueden cliquear.
	for (const FKeyHint& K : List)
	{
		const float KW = FMath::Max(24.f, P.Width(K.Key, 9.6f, TEXT("Bold")) + 14.f), X0 = X, A = K.bOff ? 0.35f : 1.f;
		P.Badge(K.Key, X, Y - 12.f, KW, 24.f, A);
		X += KW + 9.f;
		if (*K.Text) X += P.Text(K.Text, X, Y, 11.5f, FPaint::Col(190, 190, 192, A), TEXT("Medium")) + 34.f;
		if (K.Command >= 0 && !K.bOff) AddHit(P, X0, Y - 16.f, X - X0 - 20.f, 32.f, HitKey, K.Command);
	}
}

void AMW19Frontend::DrawMenu(AMW19HUD& HUD, UCanvas& Canvas) const
{
	Hits.Reset();
	const float S = Canvas.ClipY / 1080.f, W = Canvas.ClipX / S;
	FPaint P{ HUD, Canvas, S, 1.f };
	const bool bArmory = Zone == EMW19FrontendZone::Armeria, bVoid = InVoid();
	const float In = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(ZoneTime / 0.22f, 0.f, 1.f), 2.f), Sel = FMath::Clamp(SelectTime / 0.16f, 0.f, 1.f);
	const FString Gun = Weapons.IsValidIndex(Loadout[EditRow]) ? Upper(Weapons[Loadout[EditRow]]->WeaponName.ToString()) : FString();

	// Oscurecido suave arriba y franja abajo (el armero no: su fondo es negro).
	if (!bVoid)
	{
		P.Fade(0.f, 0.f, W, 170.f, FPaint::Col(0, 0, 0, 0.5f), true);
		// Armando la partida manda la foto del mapa: el decorado queda atrás, apagado.
		if (InSetup()) P.Box(0.f, 0.f, W, 1080.f, FPaint::Col(3, 5, 7, 0.72f * In));
		P.Box(0.f, 1018.f, W, 62.f, FPaint::Col(12, 14, 16, 0.62f));
	}
	else if (Step == EMW19MenuStep::Pieza)
	{
		// Eligiendo una pieza el arma pasa por detrás de la lista: se apaga hacia la izquierda para que se lea.
		P.Box(0.f, 0.f, 740.f, 1080.f, FPaint::Col(0, 0, 0, 0.94f * In));
		P.Tex(MW19UI::GradX(), 740.f, 0.f, 440.f, 1080.f, FPaint::Col(0, 0, 0, 0.94f * In));
	}

	// Título fino con su filete, y pestañas.
	const float OX = bVoid ? 19.f : 0.f, OY = bVoid ? 11.f : 0.f;
	FString Title = TEXT("KEEPER");
	if (Zone == EMW19FrontendZone::Operadores) Title = TEXT("OPERADORES");
	else if (Zone == EMW19FrontendZone::Campo) Title = TEXT("CAMPO DE TIRO");
	else if (InSetup()) Title = TEXT("PARTIDA CON BOTS");
	else if (bArmory && Step == EMW19MenuStep::Equipo) Title = TEXT("EQUIPO");
	else if (bArmory && Step == EMW19MenuStep::Arma) Title = EditRow ? TEXT("ELEGIR ARMA SECUNDARIA") : TEXT("ELEGIR ARMA PRINCIPAL");
	else if (bArmory) Title = (Step == EMW19MenuStep::Armero ? FString(TEXT("ARMERO")) : Upper(Cards[SlotCard].Name)) + TEXT(" ") + Gun;
	const float TitleW = P.Text(Title, 75.f + OX, 60.f + OY, 35.f, TitleCol, TEXT("Light"), 0.f, 0.f);
	P.Box(0.f, 85.f + OY, (75.f + OX + TitleW) * In, 1.6f, FPaint::Col(89, 106, 114));
	if (bVoid)
	{
		static const TCHAR* const VoidTabs[] = { TEXT("ACCESORIOS"), TEXT("PERSONALIZAR") };		// camuflajes y planos: más adelante
		DrawTabs(P, VoidTabs, 2, 0, HitKey, 2, OX, OY);
	}
	else if (bArmory && Step == EMW19MenuStep::Arma)
	{
		uint32 Dim = (1u << NumClasses) - 1;
		for (const UWeaponReceiverDataAsset* A : Weapons) Dim &= ~(1u << static_cast<int32>(A->WeaponClass));
		DrawTabs(P, MW19Menu::ClassTab, NumClasses, ClassTab, HitClass, Dim, OX, OY);
	}
	else if (InSetup())
	{
		static const TCHAR* const ModeTabs[] = { TEXT("POR EQUIPOS"), TEXT("CONTRA TODOS") };
		DrawTabs(P, ModeTabs, 2, Setup.Mode == EMW19Mode::FreeForAll ? 1 : 0, HitClass, 0, OX, OY);
	}
	else DrawTabs(P, ZoneTab, 4, static_cast<int32>(Zone), HitZone, 0, OX, OY);

	const float HintX = bVoid ? 117.f : 97.f, HintY = bVoid ? 1044.f : 1049.f;
	const FKeyHint HBack{ TEXT("ESC"), TEXT("VOLVER"), KeyBack };
	P.Alpha = In;
	if (bArmory)
	{
		switch (Step)
		{
		case EMW19MenuStep::Equipo:
			DrawLoadout(P);
			DrawHints(P, HintX, HintY, { HBack, { TEXT("ENTER"), TEXT("SELECCIONAR"), KeyAccept }, { TEXT("G"), TEXT("ARMERO"), KeyGunsmith }, { TEXT("T"), TEXT("CAMPO DE TIRO"), KeyRange } });
			break;
		case EMW19MenuStep::Arma:
		{
			DrawList(P, ClassWeapons.Num(), [this](int32 i) { return Weapons[ClassWeapons[i]]->WeaponName.ToString(); }, [this](int32 i) { return Weapons[ClassWeapons[i]]->HUDIcon.Get(); }, [this](int32 i) { return ClassWeapons[i] == Loadout[EditRow]; });
			const bool bAny = ClassWeapons.IsValidIndex(Focus);
			P.Alpha = Sel;
			if (bAny) DrawWeaponInfo(P);
			else P.Text(TEXT("Todavía no hay armas de esta clase"), 111.f, 240.f, 12.f, BodyCol);
			P.Alpha = 1.f;
			DrawHints(P, HintX, HintY, { HBack, { TEXT("ENTER"), TEXT("EQUIPAR"), KeyAccept, !bAny }, { TEXT("G"), TEXT("EQUIPAR Y ABRIR EL ARMERO"), KeyGunsmith, !bAny }, { TEXT("V"), TEXT("VARIANTES (NO DISPONIBLE)"), -1, true } });
			break;
		}
		case EMW19MenuStep::Armero:
			DrawGunsmith(P);
			DrawHints(P, HintX, HintY, { { TEXT("ESC"), TEXT("Volver"), KeyBack }, { TEXT("ENTER"), TEXT("Elegir"), KeyAccept }, { TEXT("X"), TEXT("Quitar"), KeyRemove, !Builds[Loadout[EditRow]].Find(Cards[Focus].Slot) },
				{ TEXT("C"), TEXT("Quitar todos"), KeyRemoveAll, Builds[Loadout[EditRow]].Parts.Num() == 0 }, { TEXT("T"), TEXT("Probar en el campo"), KeyRange }, { TEXT("CLIC"), TEXT("Arrastrar para girar"), -1 } });
			break;
		case EMW19MenuStep::Pieza:
			DrawPartList(P, Sel);
			P.Alpha = 1.f;
			DrawHints(P, HintX, HintY, { { TEXT("ESC"), TEXT("Volver"), KeyBack }, { TEXT("ENTER"), TEXT("Equipar"), KeyAccept }, { TEXT("CLIC"), TEXT("Arrastrar para girar"), -1 } });
			break;
		}
		return;
	}
	if (Zone == EMW19FrontendZone::Inicio)
	{
		if (InSetup())
		{
			DrawSetup(P, W);
			DrawHints(P, HintX, HintY, { HBack, { TEXT("ENTER"), Focus < FMW19MatchSetup::RowNum ? TEXT("CAMBIAR") : TEXT("COMENZAR"), KeyAccept }, { TEXT("A"), TEXT(""), -1 }, { TEXT("D"), TEXT("VALOR"), -1, Focus >= FMW19MatchSetup::RowNum } });
		}
		else
		{
			DrawHome(P);
			DrawHints(P, HintX, HintY, { { TEXT("ENTER"), TEXT("SELECCIONAR"), KeyAccept }, { TEXT("ESC"), TEXT("SALIR"), KeyBack } });
		}
		if (bAskQuit)
		{
			Hits.Reset();		// lo de atrás no se puede tocar
			P.Alpha = 1.f;
			FBox2D B[2];
			P.Dialog(W, TEXT("SALIR DEL JUEGO"), TEXT("¿Volver al escritorio?"), TEXT("Salir"), TEXT("Quedarse"), QuitFocus, B);
			for (int32 i = 0; i < 2; ++i) AddHit(P, B[i].Min.X, B[i].Min.Y, B[i].GetSize().X, B[i].GetSize().Y, HitDialog, i);
		}
		if (LeaveTime >= 0.f) { P.Alpha = 1.f; P.Box(0.f, 0.f, W, 1080.f, FPaint::Col(0, 0, 0, FMath::Clamp(LeaveTime / 0.3f, 0.f, 1.f))); }
	}
	else if (Zone == EMW19FrontendZone::Operadores && Operators.IsValidIndex(OperatorIndex) && Operators[OperatorIndex])
	{
		const AMW19DisplayOperator* O = Operators[OperatorIndex];
		const float X = 111.f + (Sel - 1.f) * 18.f;
		P.Alpha = Sel;
		P.Text(Upper(O->DisplayName.ToString()), X, 244.f, 26.f, FENameCol, TEXT("Bold"));
		P.Text(Upper(O->Faction.ToString()), X, 284.f, 11.f, LabelCol);
		P.Text(FString::Printf(TEXT("%d/%d"), OperatorIndex + 1, Operators.Num()), X, 318.f, 11.f, PartCol);
		P.Alpha = 1.f;
		DrawHints(P, HintX, HintY, { HBack, { TEXT("A"), TEXT(""), -1 }, { TEXT("D"), TEXT("CAMBIAR OPERADOR"), -1 } });
	}
	else if (Zone == EMW19FrontendZone::Campo)
	{
		for (int32 r = 0; r < 2; ++r)
		{
			if (!Weapons.IsValidIndex(Loadout[r])) continue;
			const float Y = 209.f + r * 137.f;
			P.Card(111.f, Y, 404.f, 120.f, false, FPaint::LookList());
			P.Icon(Weapons[Loadout[r]]->HUDIcon, 313.f, Y + 66.f, 190.f, 78.f, FPaint::Col(190, 186, 182));
			P.Text(Weapons[Loadout[r]]->WeaponName.ToString(), 133.f, Y + 24.f, 13.f, LabelCol);
			for (int32 k = 0; k < Builds[Loadout[r]].Parts.Num(); ++k) P.Dot(491.f - k * 21.f, Y + 24.f, 20.f, FEAmber);
		}
		DrawHints(P, HintX, HintY, { HBack, { TEXT("ENTER"), TEXT("ENTRAR AL CAMPO"), KeyAccept } });
	}
}

void AMW19Frontend::DrawHome(const FMW19MenuPaint& P) const
{
	FMW19MatchSetup Teams, Free;
	Teams.Load(EMW19Mode::TeamDeathmatch);
	Free.Load(EMW19Mode::FreeForAll);
	auto Sub = [](const FMW19MatchSetup& M) { return FString::Printf(TEXT("%s  ·  %s"), M.GetMap().Title, M.Mode == EMW19Mode::FreeForAll ? *FString::Printf(TEXT("%d jugadores"), M.Players) : *M.RowValue(FMW19MatchSetup::RowPlayers)); };
	const FString Name[HomeNum] = { FMW19MatchSetup::ModeName(EMW19Mode::TeamDeathmatch), FMW19MatchSetup::ModeName(EMW19Mode::FreeForAll), TEXT("Campo de tiro"), TEXT("Salir del juego") };
	const FString Under[HomeNum] = { Sub(Teams), Sub(Free), TEXT("Blancos, maniquíes y todas las armas"), FString() };
	static const TCHAR* About[HomeNum] = { TEXT("Dos equipos, un límite de bajas. Los lugares que faltan los ocupan bots."), TEXT("Cada uno por su cuenta. Los tres primeros ganan la partida."),
		TEXT("Tu equipo contra blancos a 10, 15, 25 y 35 m y maniquíes en todas las posturas."), TEXT("Vuelve al escritorio.") };
	for (int32 i = 0; i < HomeNum; ++i)
	{
		const bool bOn = i == Focus, bMode = i <= HomeFree;
		const float X = 97.f + (P.Alpha - 1.f) * 24.f, Y = 209.f + i * 104.f, NameX = X + (bMode ? 92.f : 24.f);
		P.Card(X, Y, 403.f, 90.f, bOn, FPaint::LookLoadout());
		if (bMode) P.Tex(FMW19MatchSetup::ModeBadge(i == HomeTeams ? EMW19Mode::TeamDeathmatch : EMW19Mode::FreeForAll), X + 17.f, Y + 15.f, 60.f, 60.f, FLinearColor(1.f, 1.f, 1.f, bOn ? 1.f : 0.6f));
		P.Text(Name[i], NameX, Y + (Under[i].IsEmpty() ? 45.f : 36.f), 15.f, bOn ? OnCol : LabelCol, TEXT("Medium"));
		if (!Under[i].IsEmpty()) P.Text(Under[i], NameX, Y + 62.f, 9.5f, bOn ? FPaint::Col(190, 208, 214) : BodyCol);
		AddHit(P, X, Y, 403.f, 90.f, HitItem, i);
	}
	P.Paragraph(About[FMath::Clamp(Focus, 0, HomeNum - 1)], 121.f, 209.f + HomeNum * 104.f + 22.f, 370.f, BodyCol);
}

void AMW19Frontend::DrawSetup(const FMW19MenuPaint& P, float ScreenW) const
{
	// Izquierda: una fila por ajuste y COMENZAR. Derecha: la foto del mapa con el modo encima.
	const float X = 97.f + (P.Alpha - 1.f) * 24.f, RowW = 590.f, RowH = 54.f, Pitch = 62.f;
	for (int32 i = 0; i < FMW19MatchSetup::RowNum; ++i)
	{
		const float Y = 209.f + i * Pitch;
		P.Row(X, Y, RowW, RowH, i == Focus, Setup.RowName(i), Setup.RowValue(i), Setup.CanStep(i, -1), Setup.CanStep(i, 1));
		AddHit(P, X, Y, RowW, RowH, HitItem, i);
		AddHit(P, X + RowW - 280.f, Y, 44.f, RowH, HitLess, i);
		AddHit(P, X + RowW - 44.f, Y, 44.f, RowH, HitMore, i);
	}
	const float SY = 209.f + FMW19MatchSetup::RowNum * Pitch + 14.f;
	const bool bStart = Focus == FMW19MatchSetup::RowNum;
	P.Card(X, SY, RowW, 84.f, bStart, FPaint::LookLoadout());
	P.Text(TEXT("COMENZAR"), X + RowW * 0.5f, SY + 42.f, 19.f, bStart ? FPaint::Col(214, 238, 246) : LabelCol, TEXT("Bold"), 0.5f);
	AddHit(P, X, SY, RowW, 84.f, HitItem, FMW19MatchSetup::RowNum);
	P.Paragraph(bStart ? TEXT("El arma y los accesorios salen de tu equipo en la armería.") : Setup.RowAbout(Focus), X + 24.f, SY + 124.f, RowW - 60.f, BodyCol);

	const float PX = 727.f, PW = FMath::Min(ScreenW, 1920.f) - PX - 97.f, PH = PW * 9.f / 16.f, PY = 209.f, Sel = FMath::Clamp(SelectTime / 0.25f, 0.f, 1.f);
	const FMW19MapInfo& M = Setup.GetMap();
	P.Box(PX, PY, PW, PH, FPaint::Col(9, 11, 13));
	P.Photo(FMW19MatchSetup::MapPicture(&M), PX, PY, PW, PH, FLinearColor(1.f, 1.f, 1.f, Sel));
	P.Fade(PX, PY + PH - 230.f, PW, 230.f, FPaint::Col(0, 0, 0, 0.86f));
	P.Grid(PX, PY, PW, PH, 0.1f);
	for (const float LY : { PY, PY + PH - 3.f })
	{
		P.Box(PX, LY, PW, 3.f, FPaint::Col(22, 54, 58));
		P.Light(MW19UI::LineGlow(false), PX, LY, PW, 3.f, 6, 68, 84);
	}
	P.Tex(FMW19MatchSetup::ModeBadge(Setup.Mode), PX + 34.f, PY + PH - 132.f, 96.f, 96.f, FLinearColor::White);
	P.Text(Upper(FMW19MatchSetup::ModeName(Setup.Mode)), PX + 148.f, PY + PH - 108.f, 12.f, FEAmber, TEXT("Medium"));
	P.Text(Upper(M.Title), PX + 146.f, PY + PH - 68.f, 34.f, FPaint::Col(236, 236, 232), TEXT("Bold"));
	P.Paragraph(M.About, PX + 4.f, PY + PH + 34.f, PW - 40.f, BodyCol);
}

void AMW19Frontend::DrawLoadout(const FMW19MenuPaint& P) const
{
	for (int32 r = 0; r < 2; ++r)
	{
		if (!Weapons.IsValidIndex(Loadout[r])) continue;
		const UWeaponReceiverDataAsset* G = Weapons[Loadout[r]];
		const float X = 97.f + (P.Alpha - 1.f) * 24.f, Y = 169.f + r * 202.f;
		const bool bOn = Focus == r * 2, bSmith = Focus == r * 2 + 1;
		P.Card(X, Y, 403.f, 191.f, bOn, FPaint::LookLoadout());
		P.Text(r ? TEXT("Arma secundaria") : TEXT("Arma principal"), X + 24.f, Y + 24.f, 14.5f, bOn ? OnCol : LabelCol, TEXT("Medium"));
		P.Text(G->WeaponName.ToString(), X + 24.f, Y + 48.f, 10.f, bOn ? FPaint::Col(205, 220, 224) : BodyCol);
		P.Icon(G->HUDIcon, X + 190.f, Y + 106.f, 230.f, 88.f, bOn ? FPaint::Col(232, 238, 240) : FPaint::Col(170, 166, 162));
		P.Text(ClassName[static_cast<int32>(G->WeaponClass)], X + 24.f, Y + 164.f, 9.f, bOn ? FPaint::Col(180, 205, 212) : BodyCol);
		for (int32 k = 0; k < Builds[Loadout[r]].Parts.Num(); ++k) P.Dot(X + 372.f - k * 20.f, Y + 24.f, 19.f, FEAmber);
		AddHit(P, X, Y, 403.f, 191.f, HitItem, r * 2);
		// Ficha del armero, al costado.
		P.Card(X + 413.f, Y + 3.f, 130.f, 117.f, bSmith, FPaint::LookLoadout());
		P.Text(TEXT("Armero"), X + 428.f, Y + 24.f, 14.f, bSmith ? OnCol : LabelCol, TEXT("Medium"));
		P.Icon(G->HUDIcon, X + 478.f, Y + 74.f, 92.f, 40.f, bSmith ? FPaint::Col(232, 238, 240) : FPaint::Col(150, 147, 143));
		AddHit(P, X + 413.f, Y + 3.f, 130.f, 117.f, HitItem, r * 2 + 1);
	}
}

void AMW19Frontend::DrawWeaponInfo(const FMW19MenuPaint& P) const
{
	const UWeaponReceiverDataAsset* G = Weapons[ClassWeapons[Focus]];
	P.Text(G->WeaponName.ToString(), 710.f, 244.f, 27.f, FENameCol, TEXT("Bold"));
	const float Y = P.Paragraph(G->Description.ToString(), 710.f, 281.f, 470.f, BodyCol) + 16.f;
	if (ClassWeapons[Focus] == Loadout[EditRow])
	{
		P.Box(726.f, Y, 124.f, 32.f, FPaint::Col(170, 116, 30));
		P.Fade(726.f, Y, 124.f, 32.f, FPaint::Col(206, 146, 44, 0.8f));
		P.Tex(MW19UI::Disc(), 708.f, Y - 2.f, 36.f, 36.f, FPaint::Col(8, 7, 6));
		P.Dot(726.f, Y + 16.f, 34.f, FPaint::Col(255, 199, 54));
		P.Text(TEXT("Equipada"), 752.f, Y + 16.f, 12.f, FPaint::Col(244, 228, 206), TEXT("Medium"));
	}
	DrawStats(P, 676.f, 857.f, 443.f, 142.f, 767.f, 780.f, 313.f, 874.f);
}

void AMW19Frontend::DrawGunsmith(const FMW19MenuPaint& P) const
{
	const int32 W = Loadout[EditRow];
	if (!Weapons.IsValidIndex(W)) return;
	const FMW19WeaponBuild& B = Builds[W];
	const float Pulse = DenyTime < 0.5f ? FMath::Abs(FMath::Sin(DenyTime * 18.f)) * (1.f - DenyTime / 0.5f) : 0.f;
	for (int32 i = 0; i < NumCards; ++i)
	{
		const FSlotCard& K = Cards[i];
		const UWeaponPartDataAsset* Part = K.Slot == EWeaponPartSlot::Receiver ? nullptr : B.Find(K.Slot);
		const bool bOn = i == Focus, bHas = OffersSlot(W, K.Slot), bTop = i < TopCards;
		const float CW = Part ? 300.f : 260.f, CH = Part ? 64.f : 44.f;
		if (bOn)
		{
			// Filete fino hasta la parte del arma.
			const FVector Scr = P.C.Project(SlotAnchor(i));
			if (Scr.Z > 0.f) P.Line(FVector2D(K.X + CW * 0.5f + 10.f, bTop ? K.Y + CH : K.Y) * P.S, FVector2D(Scr.X, Scr.Y), FPaint::Col(140, 146, 150, 0.55f));
		}
		P.Card(K.X, K.Y, CW, CH, bOn, FPaint::LookSmith());
		if (bOn && Pulse > 0.f) P.Box(K.X, K.Y, CW, CH, FPaint::Col(190, 50, 36, 0.5f * Pulse));
		const FLinearColor Title = bOn ? OnCol : (bHas ? LabelCol : FPaint::Col(74, 86, 92));
		if (Part)
		{
			P.Icon(Part->Icon, K.X + 26.f, K.Y + 32.f, 46.f, 46.f, FPaint::Col(215, 215, 215));
			P.Text(K.Name, K.X + 53.f, K.Y + 22.f, 12.5f, Title);
			P.Text(Part->DisplayName.ToString(), K.X + 53.f, K.Y + 46.f, 10.5f, bOn ? FPaint::Col(190, 214, 228) : PartCol);
			P.Dot(K.X + CW - 12.f, K.Y + 22.f, 18.f, FEAmber);
		}
		else P.Text(K.Name, K.X + 8.f, K.Y + 22.f, 12.5f, Title);
		if (bOn && !bHas) P.Text(TEXT("Sin accesorios para esta arma"), K.X + 8.f, bTop ? K.Y - 16.f : K.Y + CH + 16.f, 9.f, FPaint::Col(150, 100, 90));
		AddHit(P, K.X, K.Y, CW, CH, HitItem, i);
	}
	const float EW = P.Text(FString::Printf(TEXT("Equipados %d/%d:"), B.Parts.Num(), MaxParts), 135.f, 797.f, 13.f, FPaint::Col(92, 100, 120));
	for (int32 k = 0; k < MaxParts; ++k) P.Dot(135.f + EW + 30.f + k * 34.f, 797.f, 26.f, k < B.Parts.Num() ? FEAmber : FPaint::Col(70, 72, 76, 0.7f));
	DrawStats(P, 95.f, 817.f, 412.f, 160.f, 190.f, 200.f, 284.f, 842.f);
}

void AMW19Frontend::DrawPartList(const FMW19MenuPaint& Base, float Sel) const
{
	const int32 W = Loadout[EditRow];
	if (!Weapons.IsValidIndex(W) || !Options.IsValidIndex(Focus)) return;
	FPaint P = Base;
	const EWeaponPartSlot Slot = Cards[SlotCard].Slot;
	const TObjectPtr<UWeaponPartDataAsset>* Def = Weapons[W]->DefaultParts.Find(Slot);
	const UWeaponPartDataAsset* Factory = Def ? Def->Get() : nullptr;
	const UWeaponPartDataAsset* Now = Builds[W].Find(Slot);
	auto Name = [this, Factory](int32 i) { return Options[i] ? Options[i]->DisplayName.ToString() : (Factory ? Factory->DisplayName.ToString() : FString(TEXT("Sin accesorio"))); };
	DrawList(P, Options.Num(), Name, [this, Factory](int32 i) -> UTexture2D* { const UWeaponPartDataAsset* D = Options[i] ? Options[i].Get() : Factory; return D ? D->Icon.Get() : nullptr; }, [this, Now](int32 i) { return Options[i].Get() == Now; });
	P.Alpha = Sel;
	P.Text(Name(Focus), 640.f, 244.f, 20.f, FENameCol, TEXT("Bold"));
	float Y = 284.f;
	if (const UWeaponPartDataAsset* D = Options[Focus])
	{
		// A favor en verde y en contra en rojo, sacado de los mismos multiplicadores que usa el juego.
		const struct { const TCHAR* Name; float V; bool bMoreIsBetter; } Rows[] = {
			{ TEXT("Control del retroceso"), D->RecoilMultiplier, false }, { TEXT("Recuperación del retroceso"), D->RecoilControlMultiplier, true }, { TEXT("Precisión sin apuntar"), D->SpreadMultiplier, false },
			{ TEXT("Estabilidad al apuntar"), D->IdleSwayMultiplier, false }, { TEXT("Rapidez al apuntar"), D->ADSSpeedMultiplier, false }, { TEXT("Rapidez al salir del sprint"), D->ActionToFireMultiplier, false },
			{ TEXT("Alcance del daño"), D->DamageRangeMultiplier, true }, { TEXT("Velocidad de la bala"), D->BulletVelocityMultiplier, true }, { TEXT("Velocidad de movimiento"), D->MovementSpeedMultiplier, true }, { TEXT("Movimiento al apuntar"), D->ADSMoveSpeedMultiplier, true } };
		if (D->MagazineCapacityBonus)
		{
			P.Text(FString::Printf(TEXT("%+d balas"), D->MagazineCapacityBonus), 640.f, Y, 11.f, D->MagazineCapacityBonus > 0 ? FEGoodCol : FEBadCol);
			Y += 24.f;
		}
		for (int32 Pass = 0; Pass < 2; ++Pass)
			for (const auto& R : Rows)
			{
				const float Diff = (R.bMoreIsBetter ? R.V - 1.f : 1.f - R.V) * 100.f;
				if (FMath::Abs(Diff) < 0.5f || (Diff > 0.f) != (Pass == 0)) continue;
				P.Text(FString::Printf(TEXT("%s %s"), Pass == 0 ? TEXT("+") : TEXT("-"), R.Name), 640.f, Y, 10.5f, Pass == 0 ? FEGoodCol : FEBadCol);
				Y += 24.f;
			}
	}
	else P.Text(TEXT("Pieza de fábrica"), 640.f, Y, 10.5f, BodyCol);
	P.Alpha = 1.f;
	DrawStats(P, 95.f, 817.f, 412.f, 160.f, 190.f, 200.f, 284.f, 842.f);
}
