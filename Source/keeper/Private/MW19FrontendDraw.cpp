// MW19FrontendDraw.cpp
// Dibujo del menú del nivel frontend (AMW19Frontend::DrawMenu). Las medidas están en px a 1080p y salen de las capturas de MW19
// (Docs/FRONTEND.md). La tipografía es la DIN del sistema (AMW19HUD::DrawUIText).
#include "MW19Frontend.h"
#include "MW19Equipment.h"
#include "MW19FrontendShared.h"
#include "MW19HUD.h"
#include "MW19Keys.h"
#include "MW19Loadout.h"
#include "MW19MenuPaint.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"

using namespace MW19Menu;

using FPaint = FMW19MenuPaint;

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
		const UTexture2D* Pic = Icon(i);		// granadas y accesorios: dibujos cuadrados, a la derecha para no pisar el nombre
		P.Icon(Icon(i), X + (Pic && Pic->GetSizeX() < Pic->GetSizeY() * 1.5f && Pic->GetSizeX() ? 300.f : 202.f), Y + 66.f, 190.f, 78.f, bOn ? FPaint::Col(240, 244, 246) : FPaint::Col(158, 154, 150));
		P.Text(Name(i), X + 22.f, Y + 24.f, 15.f, bOn ? OnCol : LabelCol, TEXT("Medium"));
		if (Equipped(i)) P.Dot(X + 380.f, Y + 24.f, 27.f, FEAmber);
		if (Edge > 0.5f) P.Hit(X, Y, 404.f, 120.f, HitItem, i);
	}
	P.Alpha = In;
	if (Num) P.Text(FString::Printf(TEXT("%d/%d"), Focus + 1, Num), 313.f, 769.f, 11.f, PartCol, TEXT("Default"), 0.5f);
}

void AMW19Frontend::DrawMenu(AMW19HUD& HUD, UCanvas& Canvas) const
{
	TArray<FMW19MenuHit>& Hits = Menu->Hits;
	Hits.Reset();
	const float S = Canvas.ClipY / 1080.f, W = Canvas.ClipX / S;
	FPaint P{ HUD, Canvas, S, 1.f, &Hits };
	// Cartel adelante de todo: lo de atrás no se puede tocar.
	auto Ask = [&](const TCHAR* Title, const FString& Body, const TCHAR* Yes, const TCHAR* No, int32 On)
	{
		Hits.Reset();
		P.Alpha = 1.f;
		FBox2D B[2];
		P.Dialog(W, Title, Body, Yes, No, On, B);
		for (int32 i = Yes ? 0 : 1; i < 2; ++i) P.Hit(B[i].Min.X, B[i].Min.Y, B[i].GetSize().X, B[i].GetSize().Y, HitDialog, i);
	};
	if (InOptions())
	{
		Menu->Page.Draw(P, W);
		return;
	}
	const bool bArmory = Zone == EMW19FrontendZone::Armeria, bVoid = InVoid();
	const float In = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(ZoneTime / 0.22f, 0.f, 1.f), 2.f), Sel = FMath::Clamp(SelectTime / 0.16f, 0.f, 1.f);
	const FString Gun = Weapons.IsValidIndex(Loadout[EditRow]) ? Upper(Weapons[Loadout[EditRow]]->WeaponName.ToString()) : FString();

	// Oscurecido suave arriba y franja abajo (el armero no: su fondo es negro).
	const bool bSheet = bArmory && Step == EMW19MenuStep::Ficha, bSkins = Zone == EMW19FrontendZone::Operadores && Step == EMW19MenuStep::Aspecto;
	if (bPreview)
	{
		P.Alpha = In;
		P.Hints(97.f, 1049.f, HitKey, { { FMW19MenuInput::Label(EMW19MenuKey::Preview), TEXT("VOLVER A LA LISTA"), static_cast<int32>(EMW19MenuKey::Preview) } });
		return;
	}
	if (bSheet) P.Box(0.f, 0.f, W, 1080.f, FPaint::Col(4, 5, 8, 0.86f * In));
	if (!bVoid)
	{
		P.Fade(0.f, 0.f, W, 170.f, FPaint::Col(0, 0, 0, 0.5f), true);
		if (bSkins) P.Box(0.f, 0.f, W, 159.f, FPaint::Col(8, 9, 10, 0.62f));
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
	if (Zone == EMW19FrontendZone::Operadores) Title = Step == EMW19MenuStep::Aspecto && Skins.Num() ? TEXT("PERSONALIZAR ") + Upper(Skins[0]->OperatorName.ToString()) : FString(TEXT("OPERADORES"));
	else if (Zone == EMW19FrontendZone::Campo) Title = TEXT("CAMPO DE TIRO");
	else if (InSetup()) Title = TEXT("PARTIDA CON BOTS");
	else if (bArmory && Step == EMW19MenuStep::Equipo) Title = Upper(FMW19Loadout::GetTitle(ClassIndex));
	else if (bArmory && Step == EMW19MenuStep::Ficha) Title = TEXT("FICHA");
	else if (bArmory && Step == EMW19MenuStep::Objeto) Title = EditItem == KitMelee ? TEXT("ELEGIR CUERPO A CUERPO") : EditItem == KitLethal ? TEXT("ELEGIR LETAL") : TEXT("ELEGIR TÁCTICA");
	else if (bArmory && Step == EMW19MenuStep::Arma) Title = EditRow ? TEXT("ELEGIR ARMA SECUNDARIA") : TEXT("ELEGIR ARMA PRINCIPAL");
	else if (bArmory) Title = (Step == EMW19MenuStep::Armero ? FString(TEXT("ARMERO")) : Upper(Cards[SlotCard].Name)) + TEXT(" ") + Gun;
	const float TitleW = P.Text(Title, 75.f + OX, 60.f + OY, 35.f, TitleCol, TEXT("Light"), 0.f, 0.f);
	P.Box(0.f, 85.f + OY, (75.f + OX + TitleW) * In, 1.6f, FPaint::Col(89, 106, 114));
	if (bSheet) {}
	else if (bSkins)
	{
		static const TCHAR* const SkinTabs[] = { TEXT("ASPECTOS") };
		P.Tabs(SkinTabs, 0, HitKey, 0, OX, OY, false);
		P.Box(130.f, 166.f, 420.f * In, 1.f, FPaint::Col(120, 130, 134, 0.7f));
	}
	else if (bArmory && Step == EMW19MenuStep::Objeto) {}
	else if (bVoid)
	{
		static const TCHAR* const VoidTabs[] = { TEXT("ACCESORIOS"), TEXT("PERSONALIZAR") };		// camuflajes y planos: más adelante
		P.Tabs(VoidTabs, 0, HitKey, 2, OX, OY, false);		// una sola pestaña útil: sin teclas
	}
	else if (bArmory && Step == EMW19MenuStep::Arma)
	{
		uint32 Dim = (1u << NumClasses) - 1;
		for (const UWeaponReceiverDataAsset* A : Weapons) Dim &= ~(1u << static_cast<int32>(A->WeaponClass));
		P.Tabs(MW19Menu::ClassTab, ClassTab, HitClass, Dim, OX, OY);
	}
	else if (InSetup())
	{
		static const TCHAR* const ModeTabs[] = { TEXT("POR EQUIPOS"), TEXT("CONTRA TODOS") };
		P.Tabs(ModeTabs, Setup.Mode == EMW19Mode::FreeForAll ? 1 : 0, HitClass, 0, OX, OY);
	}
	else P.Tabs(ZoneTab, static_cast<int32>(Zone), HitZone, 0, OX, OY);

	const float HintX = bVoid ? 117.f : 97.f, HintY = bVoid ? 1044.f : 1049.f;
	// Cada ayuda lleva la tecla o el botón según con qué se esté jugando.
	auto Hint = [](EMW19MenuKey K, const TCHAR* Text, bool bOff = false) { return FPaint::FHint{ FMW19MenuInput::Label(K), Text, static_cast<int32>(K), bOff }; };
	const bool bPad = MW19Keys::UsingPad();
	const FPaint::FHint HBack = Hint(EMW19MenuKey::Back, TEXT("VOLVER")), HLeft{ bPad ? TEXT("<") : TEXT("A") }, HTurn{ bPad ? TEXT("R") : TEXT("CLIC"), bPad ? TEXT("Girar") : TEXT("Arrastrar para girar") };
	auto HRight = [bPad](const TCHAR* Text, bool bOff = false) { return FPaint::FHint{ bPad ? TEXT(">") : TEXT("D"), Text, -1, bOff }; };
	P.Alpha = In;
	if (bArmory)
	{
		switch (Step)
		{
		case EMW19MenuStep::Equipo:
			DrawLoadout(P);
			P.Hints(HintX, HintY, HitKey, { HBack, Hint(EMW19MenuKey::Accept, Focus >= KitClass ? TEXT("USAR") : TEXT("SELECCIONAR"), Focus < KitSheet && IsPreset()), Hint(EMW19MenuKey::Gunsmith, TEXT("ARMERO"), IsPreset()), Hint(EMW19MenuKey::Details, TEXT("FICHA")),
				Hint(EMW19MenuKey::Favorite, IsPreset() ? TEXT("PROPIOS") : TEXT("DE FÁBRICA")), Hint(EMW19MenuKey::Range, TEXT("CAMPO DE TIRO")), HTurn });
			break;
		case EMW19MenuStep::Objeto:
		{
			DrawList(P, Items.Num(), [this](int32 i) { return Describe(Items[i]).Name; }, [this](int32 i) { return Describe(Items[i]).Icon; }, [this](int32 i) { return Items[i] == KitObject(EditItem); });
			P.Alpha = Sel;
			if (Items.IsValidIndex(Focus))
			{
				const FKitInfo I = Describe(Items[Focus]);
				P.Text(I.Name, 640.f, 244.f, 27.f, FENameCol, TEXT("Bold"));
				const float Y = P.Paragraph(I.About, 640.f, 281.f, 470.f, BodyCol) + 16.f;
				if (Items[Focus] == KitObject(EditItem)) P.Worn(656.f, Y, TEXT("Equipado"));
			}
			P.Alpha = 1.f;
			P.Hints(HintX, HintY, HitKey, { HBack, Hint(EMW19MenuKey::Accept, TEXT("EQUIPAR")), Hint(EMW19MenuKey::Details, TEXT("FICHA")) });
			break;
		}
		case EMW19MenuStep::Ficha:
			DrawSheet(P, W);
			P.Hints(HintX, HintY, HitKey, { HBack });
			break;
		case EMW19MenuStep::Arma:
		{
			DrawList(P, ClassWeapons.Num(), [this](int32 i) { return Weapons[ClassWeapons[i]]->WeaponName.ToString(); }, [this](int32 i) { return Weapons[ClassWeapons[i]]->HUDIcon.Get(); }, [this](int32 i) { return ClassWeapons[i] == Loadout[EditRow]; });
			const bool bAny = ClassWeapons.IsValidIndex(Focus);
			P.Alpha = Sel;
			if (bAny) DrawWeaponInfo(P);
			else P.Text(TEXT("Todavía no hay armas de esta clase"), 111.f, 240.f, 12.f, BodyCol);
			P.Alpha = 1.f;
			P.Hints(HintX, HintY, HitKey, { HBack, Hint(EMW19MenuKey::Accept, TEXT("EQUIPAR"), !bAny), Hint(EMW19MenuKey::Gunsmith, TEXT("EQUIPAR Y ABRIR EL ARMERO"), !bAny), Hint(EMW19MenuKey::Details, TEXT("FICHA"), !bAny), { TEXT("V"), TEXT("VARIANTES (NO DISPONIBLE)"), -1, true } });
			break;
		}
		case EMW19MenuStep::Armero:
			DrawGunsmith(P);
			P.Hints(HintX, HintY, HitKey, { Hint(EMW19MenuKey::Back, TEXT("Volver")), Hint(EMW19MenuKey::Accept, TEXT("Elegir")), Hint(EMW19MenuKey::Remove, TEXT("Quitar"), !Builds[Loadout[EditRow]].Find(Cards[Focus].Slot)),
				Hint(EMW19MenuKey::RemoveAll, TEXT("Quitar todos"), Builds[Loadout[EditRow]].Parts.Num() == 0), Hint(EMW19MenuKey::Details, TEXT("Ficha")), Hint(EMW19MenuKey::Range, TEXT("Probar en el campo")), HTurn });
			break;
		case EMW19MenuStep::Pieza:
			DrawPartList(P, Sel);
			P.Alpha = 1.f;
			P.Hints(HintX, HintY, HitKey, { Hint(EMW19MenuKey::Back, TEXT("Volver")), Hint(EMW19MenuKey::Accept, TEXT("Equipar")), HTurn });
			break;
		default: break;
		}
		return;
	}
	if (Zone == EMW19FrontendZone::Inicio)
	{
		if (InSetup())
		{
			DrawSetup(P, W);
			P.Hints(HintX, HintY, HitKey, { HBack, Hint(EMW19MenuKey::Accept, Focus < FMW19MatchSetup::RowNum ? TEXT("CAMBIAR") : TEXT("COMENZAR")), HLeft, HRight(TEXT("VALOR"), Focus >= FMW19MatchSetup::RowNum) });
		}
		else
		{
			DrawHome(P);
			P.Hints(HintX, HintY, HitKey, { Hint(EMW19MenuKey::Accept, TEXT("SELECCIONAR")), Hint(EMW19MenuKey::Back, TEXT("SALIR")) });
		}
		if (!NoticeTitle.IsEmpty()) Ask(*NoticeTitle, NoticeBody, nullptr, TEXT("Aceptar"), 1);
		else if (bAskQuit) Ask(TEXT("SALIR DEL JUEGO"), TEXT("¿Volver al escritorio?"), TEXT("Salir"), TEXT("Quedarse"), QuitFocus);
		if (LeaveTime >= 0.f) { P.Alpha = 1.f; P.Box(0.f, 0.f, W, 1080.f, FPaint::Col(0, 0, 0, FMath::Clamp(LeaveTime / 0.3f, 0.f, 1.f))); }
	}
	else if (bSkins)
	{
		DrawSkins(P);
		P.Hints(HintX, HintY, HitKey, { HBack, Hint(EMW19MenuKey::Accept, TEXT("EQUIPAR")), Hint(EMW19MenuKey::Preview, TEXT("VISTA PREVIA")), HTurn });
	}
	else if (Zone == EMW19FrontendZone::Operadores)
	{
		DrawFactions(P, W);
		const UMW19OperatorDataAsset *O = FocusedOperator(), *Now = Pick.Choice[Side];
		const bool bWorn = O && Now && O->OperatorName.EqualTo(Now->OperatorName);
		P.Hints(HintX, HintY, HitKey, { HBack, Hint(EMW19MenuKey::Accept, bWorn ? TEXT("PERSONALIZAR") : TEXT("EQUIPAR")), Hint(EMW19MenuKey::Gunsmith, TEXT("ASPECTOS")), Hint(EMW19MenuKey::Favorite, TEXT("FACCIÓN FAVORITA")) });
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
		P.Hints(HintX, HintY, HitKey, { HBack, Hint(EMW19MenuKey::Accept, TEXT("ENTRAR AL CAMPO")), Hint(EMW19MenuKey::Favorite, bDummies ? TEXT("MANIQUÍES: SÍ") : TEXT("MANIQUÍES: NO")) });
	}
}

void AMW19Frontend::DrawHome(const FMW19MenuPaint& P) const
{
	FMW19MatchSetup Teams, Free;
	Teams.Load(EMW19Mode::TeamDeathmatch);
	Free.Load(EMW19Mode::FreeForAll);
	auto Sub = [](const FMW19MatchSetup& M) { return FString::Printf(TEXT("%s  ·  %s"), M.GetMap().Title, M.Mode == EMW19Mode::FreeForAll ? *FString::Printf(TEXT("%d jugadores"), M.Players) : *M.RowValue(FMW19MatchSetup::RowPlayers)); };
	const FString Name[HomeNum] = { FMW19MatchSetup::ModeName(EMW19Mode::TeamDeathmatch), FMW19MatchSetup::ModeName(EMW19Mode::FreeForAll), TEXT("Campo de tiro"), TEXT("Opciones"), TEXT("Salir del juego") };
	const FString Under[HomeNum] = { Sub(Teams), Sub(Free), TEXT("Blancos, maniquíes y todas las armas"), TEXT("Controles, imagen, sonido y perfil"), FString() };
	static const TCHAR* About[HomeNum] = { TEXT("Dos equipos, un límite de bajas. Los lugares que faltan los ocupan bots."), TEXT("Cada uno por su cuenta. Los tres primeros ganan la partida."),
		TEXT("Tres blancos sobre rieles a 10, 25 y 50 m. Los maniquíes en todas las posturas se activan desde su página."), TEXT("Sensibilidad, teclas, mando, campo de visión, gráficos, volúmenes, tu nombre y tu tarjeta."), TEXT("Vuelve al escritorio.") };
	for (int32 i = 0; i < HomeNum; ++i)
	{
		const bool bOn = i == Focus, bMode = i <= HomeFree;
		const float X = 97.f + (P.Alpha - 1.f) * 24.f, Y = 209.f + i * 104.f, NameX = X + (bMode ? 92.f : 24.f);
		P.Card(X, Y, 403.f, 90.f, bOn, FPaint::LookLoadout());
		if (bMode) P.Tex(FMW19MatchSetup::ModeBadge(i == HomeTeams ? EMW19Mode::TeamDeathmatch : EMW19Mode::FreeForAll), X + 17.f, Y + 15.f, 60.f, 60.f, FLinearColor(1.f, 1.f, 1.f, bOn ? 1.f : 0.6f));
		P.Text(Name[i], NameX, Y + (Under[i].IsEmpty() ? 45.f : 36.f), 15.f, bOn ? OnCol : LabelCol, TEXT("Medium"));
		if (!Under[i].IsEmpty()) P.Text(Under[i], NameX, Y + 62.f, 9.5f, bOn ? FPaint::Col(190, 208, 214) : BodyCol);
		P.Hit(X, Y, 403.f, 90.f, HitItem, i);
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
		P.Hit(X, Y, RowW, RowH, HitItem, i);
		P.Hit(X + RowW - 280.f, Y, 44.f, RowH, HitLess, i);
		P.Hit(X + RowW - 44.f, Y, 44.f, RowH, HitMore, i);
	}
	const float SY = 209.f + FMW19MatchSetup::RowNum * Pitch + 14.f;
	const bool bStart = Focus == FMW19MatchSetup::RowNum;
	P.Card(X, SY, RowW, 84.f, bStart, FPaint::LookLoadout());
	P.Text(TEXT("COMENZAR"), X + RowW * 0.5f, SY + 42.f, 19.f, bStart ? FPaint::Col(214, 238, 246) : LabelCol, TEXT("Bold"), 0.5f);
	P.Hit(X, SY, RowW, 84.f, HitItem, FMW19MatchSetup::RowNum);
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

void AMW19Frontend::DrawLoadout(const FMW19MenuPaint& Base) const
{
	FPaint P = Base;
	const float In = P.Alpha, Slide = (In - 1.f) * 24.f;
	const bool bPreset = IsPreset();
	const float Pulse = DenyTime < 0.5f ? FMath::Abs(FMath::Sin(DenyTime * 18.f)) * (1.f - DenyTime / 0.5f) : 0.f;

	// ---- Propios o de fábrica, arriba en el medio ----
	for (int32 i = 0; i < 2; ++i)
	{
		const float X = 846.f + i * 120.f;
		const bool bOn = (i == 1) == bPreset;
		P.Box(X, 48.f, 114.f, 38.f, bOn ? FPaint::Col(226, 230, 232) : FPaint::Col(26, 28, 30, 0.62f));
		P.Text(i ? TEXT("DE FÁBRICA") : TEXT("PROPIOS"), X + 57.f, 67.f, 11.f, bOn ? FPaint::Col(14, 16, 18) : FPaint::Col(168, 172, 175), TEXT("Bold"), 0.5f, 0.f);
		P.Hit(X, 48.f, 114.f, 38.f, HitClass, i);
	}

	// ---- Los armamentos: el que se mira en grande y con luz, la estrella es con el que se aparece ----
	const int32 First = bPreset ? FMW19Loadout::NumCustom : 0, Num = bPreset ? FMW19Loadout::NumPresets : FMW19Loadout::NumCustom, Active = FMW19Loadout::GetActive();
	for (int32 i = 0; i < Num; ++i)
	{
		const float X = 97.f + Slide, Y = 190.f + i * 52.f;
		const bool bShown = First + i == ClassIndex, bOn = Focus == KitClass + i;
		if (bShown)
		{
			P.Tex(MW19UI::GradX(), X, Y, 165.f, 46.f, FPaint::Col(26, 128, 146, bOn ? 0.62f : 0.34f), FVector2D(1, 0), FVector2D(0, 1));
			P.Grid(X, Y, 165.f, 46.f, 0.16f);
		}
		if (bOn) P.Frame(X, Y, 165.f, 46.f, 1.5f, FPaint::Col(130, 214, 226));
		P.Text(FString::Printf(TEXT("%02d"), i + 1), X + 20.f, Y + 23.f, bShown ? 21.f : 13.f, bShown ? FPaint::Col(208, 240, 246) : FPaint::Col(86, 122, 130), TEXT("Default"));
		if (First + i == Active) P.Star(X + 84.f, Y + 22.f, 18.f, FPaint::Col(238, 222, 150));
		P.Hit(X, Y, 165.f, 46.f, HitItem, KitClass + i);
	}

	// ---- Fichas ----
	auto Slot = [&](int32 Item, float X, float Y, float W, float H, const TCHAR* Title, const FString& Name, const FString& Kind, UTexture2D* Icon, float IconW, float IconH)
	{
		X += Slide;
		const bool bOn = Focus == Item;
		P.Card(X, Y, W, H, bOn, FPaint::LookLoadout());
		if (bOn && Pulse > 0.f) P.Box(X, Y, W, H, FPaint::Col(190, 50, 36, 0.5f * Pulse));
		P.Text(Title, X + 16.f, Y + 21.f, 10.5f, bOn ? FPaint::Col(206, 226, 230) : LabelCol, TEXT("Medium"));
		P.Icon(Icon, X + W * 0.56f, Y + H * 0.5f, IconW, IconH, bOn ? FPaint::Col(236, 241, 243) : FPaint::Col(178, 174, 170));
		if (!Kind.IsEmpty()) P.Text(Kind, X + 16.f, Y + H - 46.f, 9.5f, bOn ? FPaint::Col(150, 200, 210) : BodyCol);
		const FString Big = Upper(Name);		// los nombres largos se achican hasta entrar en la ficha
		P.Text(Big, X + 16.f, Y + H - 21.f, 12.f * FMath::Min(1.f, (W - 28.f) / FMath::Max(P.Width(Big, 12.f, TEXT("Medium")), 1.f)), bOn ? OnCol : FPaint::Col(170, 176, 178), TEXT("Medium"));
		P.Hit(X, Y, W, H, HitItem, Item);
	};
	for (int32 r = 0; r < 2; ++r)
	{
		if (!Weapons.IsValidIndex(Loadout[r])) continue;
		const UWeaponReceiverDataAsset* G = Weapons[Loadout[r]];
		const float Y = 190.f + r * 150.f;
		Slot(r, 288.f, Y, 416.f, 142.f, r ? TEXT("SECUNDARIA") : TEXT("PRINCIPAL"), G->WeaponName.ToString(), ClassName[static_cast<int32>(G->WeaponClass)], G->HUDIcon, 236.f, 84.f);
		for (int32 k = 0; k < MaxParts; ++k)
		{
			const float CX = 288.f + Slide + 416.f - 20.f - (MaxParts - 1 - k) * 20.f;
			if (k < Builds[Loadout[r]].Parts.Num()) P.Dot(CX, Y + 21.f, 17.f, FEAmber);
			else P.Tex(MW19UI::Hoop(), CX - 8.f, Y + 13.f, 16.f, 16.f, FPaint::Col(112, 118, 120, 0.8f));
		}
	}
	auto Small = [&](int32 Item, float X, float Y, float W, float H, const TCHAR* Title, const UObject* O, float IconW, float IconH)
	{
		const FKitInfo I = Describe(O);
		Slot(Item, X, Y, W, H, Title, I.Name, FString(), I.Icon, IconW, IconH);
	};
	Small(KitMelee, 288.f, 490.f, 416.f, 104.f, TEXT("CUERPO A CUERPO"), Kit.Melee, 190.f, 58.f);
	Small(KitTactical, 288.f, 602.f, 204.f, 142.f, TEXT("TÁCTICA"), Kit.Tactical.Get(), 74.f, 66.f);
	Small(KitLethal, 500.f, 602.f, 204.f, 142.f, TEXT("LETAL"), Kit.Lethal.Get(), 74.f, 66.f);
	if (bPreset) P.Paragraph(TEXT("Armamento de fábrica: se puede usar pero no cambiar."), 290.f + Slide, 772.f, 410.f, BodyCol);

	// ---- Armero y ficha, al costado del arma en foco ----
	if (Focus <= KitSecondary || Focus == KitSmith || Focus == KitSheet)
	{
		static const TCHAR* const Label[2] = { TEXT("ARMERO"), TEXT("FICHA") };
		for (int32 i = 0; i < 2; ++i)
		{
			const float X = 738.f + Slide, Y = 194.f + EditRow * 150.f + i * 66.f;
			const bool bOn = Focus == KitSmith + i, bOff = i == 0 && bPreset;
			P.Tex(MW19UI::GradX(), X, Y, 237.f, 57.f, bOn ? FPaint::Col(20, 96, 112, 0.9f) : FPaint::Col(14, 18, 20, 0.78f), FVector2D(1, 0), FVector2D(0, 1));
			P.Grid(X, Y, 237.f, 57.f, 0.14f);
			P.Tex(MW19UI::GradX(), X, Y + 55.f, 237.f, 2.f, bOn ? FPaint::Col(140, 222, 234) : FPaint::Col(90, 140, 148, 0.8f), FVector2D(1, 0), FVector2D(0, 1));
			const FString KeyName = FMW19MenuInput::Label(i ? EMW19MenuKey::Details : EMW19MenuKey::Gunsmith);
			P.Key(KeyName, X + 16.f, Y + 28.f, 24.f, bOff ? 0.3f : 1.f);
			P.Text(Label[i], X + 62.f, Y + 28.f, 13.5f, bOff ? FPaint::Col(80, 90, 94) : bOn ? OnCol : FPaint::Col(164, 190, 196), TEXT("Medium"));
			P.Hit(X, Y, 237.f, 57.f, HitItem, KitSmith + i);
		}
	}
}

void AMW19Frontend::DrawWeaponInfo(const FMW19MenuPaint& P) const
{
	const UWeaponReceiverDataAsset* G = Weapons[ClassWeapons[Focus]];
	P.Text(G->WeaponName.ToString(), 710.f, 244.f, 27.f, FENameCol, TEXT("Bold"));
	const float Y = P.Paragraph(G->Description.ToString(), 710.f, 281.f, 470.f, BodyCol) + 16.f;
	if (ClassWeapons[Focus] == Loadout[EditRow])
	{
		P.Worn(726.f, Y, TEXT("Equipada"));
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
		P.Hit(K.X, K.Y, CW, CH, HitItem, i);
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
