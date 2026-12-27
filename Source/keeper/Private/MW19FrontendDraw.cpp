// MW19FrontendDraw.cpp
// Dibujo del menú del nivel frontend (AMW19Frontend::DrawMenu). Las medidas están en px a 1080p y salen de las capturas de MW19
// (Docs/FRONTEND.md). La tipografía es la DIN del sistema (AMW19HUD::DrawUIText).
#include "MW19Frontend.h"
#include "MW19FrontendShared.h"
#include "MW19HUD.h"
#include "MW19UIPaint.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"

using namespace MW19Menu;

/** Pinceles del menú: rectángulos, degradés, trama de puntos, aros y texto, en px a 1080p. */
struct FMW19MenuPaint
{
	const AMW19HUD& HUD;
	UCanvas& C;
	float S;
	float Alpha;

	static FLinearColor Col(int32 R, int32 G, int32 B, float A = 1.f) { return MW19UI::Col(R, G, B, A); }

	void Tex(UTexture2D* T, float X, float Y, float W, float H, FLinearColor K, FVector2D UV0 = FVector2D(0, 0), FVector2D UV1 = FVector2D(1, 1)) const
	{
		if (!T || !T->GetResource()) return;
		K.A *= Alpha;
		FCanvasTileItem I(FVector2D(X * S, Y * S), T->GetResource(), FVector2D(W * S, H * S), UV0, UV1, K);
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	}
	/** Suma luz (color de pantalla) con una de las texturas de brillo. */
	void Light(UTexture2D* T, float X, float Y, float W, float H, int32 R, int32 G, int32 B, bool bFlip = false) const
	{
		if (!T || !T->GetResource()) return;
		FCanvasTileItem I(FVector2D(X * S, Y * S), T->GetResource(), FVector2D(W * S, H * S), FVector2D(0, bFlip ? 1 : 0), FVector2D(1, bFlip ? 0 : 1), Col(FMath::RoundToInt(R * Alpha), FMath::RoundToInt(G * Alpha), FMath::RoundToInt(B * Alpha)));
		I.BlendMode = SE_BLEND_Additive;
		C.DrawItem(I);
	}
	void Box(float X, float Y, float W, float H, const FLinearColor& K) const { Tex(MW19UI::White(), X, Y, W, H, K); }
	/** De transparente arriba a K abajo (bFlip: al revés). */
	void Fade(float X, float Y, float W, float H, const FLinearColor& K, bool bFlip = false, bool bEase = false) const { Tex(MW19UI::Grad(bEase), X, Y, W, H, K, FVector2D(0, bFlip ? 1 : 0), FVector2D(1, bFlip ? 0 : 1)); }
	/** Rejilla de cuadraditos de 3 px, pareja con los píxeles de la pantalla. */
	void Grid(float X, float Y, float W, float H, float A) const
	{
		const int32 Cell = MW19UI::CellPx(S);
		Tex(MW19UI::Grid(Cell), X, Y, W, H, FLinearColor(0.f, 0.f, 0.f, A), FVector2D(0, 0), FVector2D(W * S / Cell, H * S / Cell));
	}
	void Dot(float CX, float CY, float D, const FLinearColor& K) const { Tex(MW19UI::Ring(), CX - D * 0.5f, CY - D * 0.5f, D, D, K); }
	/** Silueta que entra en W x H, centrada. */
	void Icon(UTexture2D* T, float CX, float CY, float W, float H, const FLinearColor& K) const
	{
		if (!T) return;
		const float R = static_cast<float>(T->GetSizeX()) / FMath::Max(T->GetSizeY(), 1), IW = FMath::Min(W, H * R), IH = IW / R;
		Tex(T, CX - IW * 0.5f, CY - IH * 0.5f, IW, IH, K);
	}
	float Text(const FString& T, float X, float CY, float Cap, FLinearColor K, FName Face = TEXT("Default"), float Align = 0.f, float Shadow = 0.35f) const
	{
		K.A *= Alpha;
		return HUD.DrawUIText(T, X * S, CY * S, Cap, K, S, Face, Align, Shadow) / S;
	}
	float Width(const FString& T, float Cap, FName Face = TEXT("Default")) const { return AMW19HUD::MeasureUIText(T, Cap, S, Face) / S; }
	/** Párrafo con corte de línea; devuelve dónde sigue. */
	float Paragraph(const FString& T, float X, float Y, float MaxW, const FLinearColor& K) const
	{
		TArray<FString> Words;
		T.ParseIntoArray(Words, TEXT(" "));
		FString L;
		for (const FString& Word : Words)
		{
			const FString N = L.IsEmpty() ? Word : L + TEXT(" ") + Word;
			if (!L.IsEmpty() && Width(N, 10.8f, TEXT("Medium")) > MaxW) { Text(L, X, Y, 10.8f, K, TEXT("Medium")); Y += 22.f; L = Word; }
			else L = N;
		}
		Text(L, X, Y, 10.8f, K, TEXT("Medium"));
		return Y + 22.f;
	}
	/** Panel con dos esquinas cortadas (arriba a la izquierda y abajo a la derecha). */
	void Panel(float X, float Y, float W, float H, float Cut, FLinearColor K) const
	{
		K.A *= Alpha;
		const FVector2D P[6] = { { X + Cut, Y }, { X + W, Y }, { X + W, Y + H - Cut }, { X + W - Cut, Y + H }, { X, Y + H }, { X, Y + Cut } };
		for (int32 i = 1; i < 5; ++i)
		{
			FCanvasTriangleItem T(P[0] * S, P[i] * S, P[i + 1] * S, MW19UI::White()->GetResource());
			T.SetColor(K);
			T.BlendMode = SE_BLEND_Translucent;
			C.DrawItem(T);
		}
	}
	void Line(const FVector2D& A, const FVector2D& B, FLinearColor K) const
	{
		K.A *= Alpha;
		FCanvasLineItem L(A, B);
		L.SetColor(K);
		L.LineThickness = FMath::Max(1.f, S);
		L.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(L);
	}
	/** Fondo de una ficha. Elegida: degradé de abajo hacia arriba, óvalo de luz en el medio hecho de cuadraditos y dos filetes que brillan
	 *  más en el centro y derraman un poco de luz afuera. Los colores son los medidos en cada pantalla de MW19. */
	struct FLook { FIntVector Top, Bottom, Glow; float GlowLow; FIntVector Line, LineGlow; float LineH; bool bEase; FIntVector Off; float OffAlpha; };
	static const FLook& LookList() { static const FLook L{ { 38, 42, 47 }, { 46, 106, 134 }, { 8, 46, 62 }, 0.35f, { 0, 112, 152 }, { 26, 62, 68 }, 3.f, true, { 48, 43, 47 }, 0.62f }; return L; }
	static const FLook& LookLoadout() { static const FLook L{ { 15, 19, 20 }, { 15, 64, 72 }, { 0, 28, 35 }, 1.f, { 22, 54, 58 }, { 6, 68, 84 }, 3.f, false, { 26, 27, 27 }, 0.7f }; return L; }
	static const FLook& LookSmith() { static const FLook L{ { 18, 18, 20 }, { 37, 59, 77 }, { 20, 33, 42 }, 1.f, { 44, 68, 84 }, { 46, 78, 102 }, 2.f, false, { 20, 20, 21 }, 1.f }; return L; }
	void Card(float X, float Y, float W, float H, bool bOn, const FLook& L) const
	{
		// Al píxel: si no, la rejilla parpadea entre fichas.
		X = FMath::RoundToInt(X * S) / S; Y = FMath::RoundToInt(Y * S) / S;
		if (!bOn)
		{
			Box(X, Y, W, H, Col(L.Off.X, L.Off.Y, L.Off.Z, L.OffAlpha));
			Grid(X, Y, W, H, 0.42f * L.OffAlpha);
			return;
		}
		const int32 Cell = MW19UI::CellPx(S);
		Box(X, Y, W, H, Col(L.Top.X, L.Top.Y, L.Top.Z, 0.96f));
		Fade(X, Y, W, H, Col(L.Bottom.X, L.Bottom.Y, L.Bottom.Z), false, L.bEase);
		Light(MW19UI::Glow(FMath::RoundToInt(W * S), FMath::RoundToInt(H * S), Cell, 0.45f, true, 1.f, L.GlowLow, true), X, Y, W, H, L.Glow.X, L.Glow.Y, L.Glow.Z);
		Grid(X, Y, W, H, 0.2f);
		for (int32 i = 0; i < 2; ++i)
		{
			const float LY = i ? Y + H - L.LineH : Y;
			Box(X, LY, W, L.LineH, Col(L.Line.X, L.Line.Y, L.Line.Z));
			Light(MW19UI::LineGlow(false), X, LY, W, L.LineH, L.LineGlow.X, L.LineGlow.Y, L.LineGlow.Z);
			Light(MW19UI::LineGlow(true), X, i ? Y + H : Y - 7.f, W, 7.f, L.Line.X / 2 + L.LineGlow.X, L.Line.Y / 2 + L.LineGlow.Y, L.Line.Z / 2 + L.LineGlow.Z, i == 1);
		}
	}
	void Badge(const FString& K, float X, float Y, float BW, float BH, float A = 1.f) const
	{
		Panel(X, Y, BW, BH, 5.f, Col(172, 178, 180, A));
		Text(K, X + BW * 0.5f, Y + BH * 0.5f, BH * 0.4f, Col(16, 18, 20), TEXT("Bold"), 0.5f, 0.f);
	}
};

using FPaint = FMW19MenuPaint;

/** Mayúsculas con acentos y eñe (FString::ToUpper solo sabe de ASCII). */
static FString Upper(const FString& T) { return FText::FromString(T).ToUpper().ToString(); }

static const FLinearColor TitleCol = FPaint::Col(112, 148, 160), LabelCol = FPaint::Col(113, 144, 156), OnCol = FPaint::Col(123, 209, 234), BodyCol = FPaint::Col(150, 148, 146), PartCol = FPaint::Col(190, 190, 190);
static const FLinearColor FENameCol = FPaint::Col(204, 192, 185), FEAmber = FPaint::Col(255, 184, 66), FEGoodCol = FPaint::Col(143, 205, 120), FEBadCol = FPaint::Col(214, 84, 64);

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
		P.Box(0.f, 1018.f, W, 62.f, FPaint::Col(12, 14, 16, 0.62f));
	}
	else if (Step == EMW19ArmoryStep::Pieza)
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
	else if (bArmory && Step == EMW19ArmoryStep::Equipo) Title = TEXT("EQUIPO");
	else if (bArmory && Step == EMW19ArmoryStep::Arma) Title = EditRow ? TEXT("ELEGIR ARMA SECUNDARIA") : TEXT("ELEGIR ARMA PRINCIPAL");
	else if (bArmory) Title = (Step == EMW19ArmoryStep::Armero ? FString(TEXT("ARMERO")) : Upper(Cards[SlotCard].Name)) + TEXT(" ") + Gun;
	const float TitleW = P.Text(Title, 75.f + OX, 60.f + OY, 35.f, TitleCol, TEXT("Light"), 0.f, 0.f);
	P.Box(0.f, 85.f + OY, (75.f + OX + TitleW) * In, 1.6f, FPaint::Col(89, 106, 114));
	if (bVoid)
	{
		static const TCHAR* const VoidTabs[] = { TEXT("ACCESORIOS"), TEXT("PERSONALIZAR") };		// camuflajes y planos: más adelante
		DrawTabs(P, VoidTabs, 2, 0, HitKey, 2, OX, OY);
	}
	else if (bArmory && Step == EMW19ArmoryStep::Arma)
	{
		uint32 Dim = (1u << NumClasses) - 1;
		for (const UWeaponReceiverDataAsset* A : Weapons) Dim &= ~(1u << static_cast<int32>(A->WeaponClass));
		DrawTabs(P, MW19Menu::ClassTab, NumClasses, ClassTab, HitClass, Dim, OX, OY);
	}
	else DrawTabs(P, ZoneTab, 4, static_cast<int32>(Zone), HitZone, 0, OX, OY);

	const float HintX = bVoid ? 117.f : 97.f, HintY = bVoid ? 1044.f : 1049.f;
	const FKeyHint HBack{ TEXT("ESC"), TEXT("VOLVER"), KeyBack };
	P.Alpha = In;
	if (bArmory)
	{
		switch (Step)
		{
		case EMW19ArmoryStep::Equipo:
			DrawLoadout(P);
			DrawHints(P, HintX, HintY, { HBack, { TEXT("ENTER"), TEXT("SELECCIONAR"), KeyAccept }, { TEXT("G"), TEXT("ARMERO"), KeyGunsmith }, { TEXT("T"), TEXT("CAMPO DE TIRO"), KeyRange } });
			break;
		case EMW19ArmoryStep::Arma:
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
		case EMW19ArmoryStep::Armero:
			DrawGunsmith(P);
			DrawHints(P, HintX, HintY, { { TEXT("ESC"), TEXT("Volver"), KeyBack }, { TEXT("ENTER"), TEXT("Elegir"), KeyAccept }, { TEXT("X"), TEXT("Quitar"), KeyRemove, !Builds[Loadout[EditRow]].Find(Cards[Focus].Slot) },
				{ TEXT("C"), TEXT("Quitar todos"), KeyRemoveAll, Builds[Loadout[EditRow]].Parts.Num() == 0 }, { TEXT("T"), TEXT("Probar en el campo"), KeyRange }, { TEXT("CLIC"), TEXT("Arrastrar para girar"), -1 } });
			break;
		case EMW19ArmoryStep::Pieza:
			DrawPartList(P, Sel);
			P.Alpha = 1.f;
			DrawHints(P, HintX, HintY, { { TEXT("ESC"), TEXT("Volver"), KeyBack }, { TEXT("ENTER"), TEXT("Equipar"), KeyAccept }, { TEXT("CLIC"), TEXT("Arrastrar para girar"), -1 } });
			break;
		}
		return;
	}
	if (Zone == EMW19FrontendZone::Inicio)
	{
		static const TCHAR* Items[3][2] = { { TEXT("Campo de tiro"), TEXT("Tu equipo contra blancos a 10, 15, 25 y 35 m y maniquíes en todas las posturas.") }, { TEXT("Armería"), TEXT("Arma principal, secundaria y sus accesorios en el armero.") }, { TEXT("Operadores"), TEXT("Ghost y los maniquíes, en el estudio.") } };
		for (int32 i = 0; i < 3; ++i)
		{
			const float X = 97.f + (In - 1.f) * 24.f, Y = 209.f + i * 104.f;
			P.Card(X, Y, 403.f, 90.f, i == Focus, FPaint::LookLoadout());
			P.Text(Items[i][0], X + 24.f, Y + 45.f, 16.f, i == Focus ? OnCol : LabelCol);
			AddHit(P, X, Y, 403.f, 90.f, HitItem, i);
		}
		P.Paragraph(Items[FMath::Clamp(Focus, 0, 2)][1], 121.f, 544.f, 370.f, BodyCol);
		DrawHints(P, HintX, HintY, { { TEXT("ENTER"), TEXT("SELECCIONAR"), KeyAccept } });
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
