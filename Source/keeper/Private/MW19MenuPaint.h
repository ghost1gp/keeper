// MW19MenuPaint.h
// Pinceles que comparten el menú del frontend, la pausa y las opciones: fichas con cuadraditos, filas de ajuste, teclas, carteles. Todo va en
// px a 1080p (S los pasa a la pantalla) y sale de las capturas de MW19 (Docs/FRONTEND.md).
#pragma once

#include "CoreMinimal.h"
#include "MW19MenuInput.h"
#include "MW19HUD.h"
#include "MW19UIPaint.h"

namespace MW19Menu
{
	inline const FLinearColor TitleCol = MW19UI::Col(112, 148, 160), LabelCol = MW19UI::Col(113, 144, 156), OnCol = MW19UI::Col(123, 209, 234), BodyCol = MW19UI::Col(150, 148, 146), PartCol = MW19UI::Col(190, 190, 190);
	inline const FLinearColor FENameCol = MW19UI::Col(204, 192, 185), FEAmber = MW19UI::Col(255, 184, 66), FEGoodCol = MW19UI::Col(143, 205, 120), FEBadCol = MW19UI::Col(214, 84, 64);

	/** Mayúsculas con acentos y eñe (FString::ToUpper solo sabe de ASCII). */
	inline FString Upper(const FString& T) { return FText::FromString(T).ToUpper().ToString(); }
}

/** Pinceles del menú: rectángulos, degradés, trama de puntos, aros y texto, en px a 1080p. */
struct FMW19MenuPaint
{
	const AMW19HUD& HUD;
	UCanvas& C;
	float S;
	float Alpha;
	/** Dónde se anota lo que se puede tocar con el ratón (nulo: nada). */
	TArray<FMW19MenuHit>* Hits = nullptr;

	void Hit(float X, float Y, float W, float H, uint8 Kind, int32 Arg) const { if (Hits) Hits->Add({ FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)), Kind, Arg }); }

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
	/** Marco de T px por dentro del rectángulo. */
	void Frame(float X, float Y, float W, float H, float T, const FLinearColor& K) const
	{
		Box(X, Y, W, T, K); Box(X, Y + H - T, W, T, K);
		Box(X, Y + T, T, H - 2.f * T, K); Box(X + W - T, Y + T, T, H - 2.f * T, K);
	}
	void Star(float CX, float CY, float D, const FLinearColor& K) const { Tex(MW19UI::Star(), CX - D * 0.5f, CY - D * 0.5f, D, D, K); }
	void Check(float CX, float CY, float D, const FLinearColor& K) const { Tex(MW19UI::Check(), CX - D * 0.5f, CY - D * 0.5f, D, D, K); }
	/** Cartel naranja de "equipado", con el punto montado en el borde. */
	void Worn(float X, float Y, const TCHAR* Label) const
	{
		Box(X, Y, 124.f, 32.f, Col(170, 116, 30));
		Fade(X, Y, 124.f, 32.f, Col(206, 146, 44, 0.8f));
		Tex(MW19UI::Disc(), X - 18.f, Y - 2.f, 36.f, 36.f, Col(8, 7, 6));
		Dot(X, Y + 16.f, 34.f, Col(255, 199, 54));
		Text(Label, X + 26.f, Y + 16.f, 12.f, Col(244, 228, 206), TEXT("Medium"));
	}
	void Dot(float CX, float CY, float D, const FLinearColor& K) const { Tex(MW19UI::Ring(), CX - D * 0.5f, CY - D * 0.5f, D, D, K); }
	/** Silueta que entra en W x H, centrada. */
	void Icon(UTexture2D* T, float CX, float CY, float W, float H, const FLinearColor& K) const
	{
		if (!T) return;
		const float R = static_cast<float>(T->GetSizeX()) / FMath::Max(T->GetSizeY(), 1), IW = FMath::Min(W, H * R), IH = IW / R;
		Tex(T, CX - IW * 0.5f, CY - IH * 0.5f, IW, IH, K);
	}
	float Text(const FString& T, float X, float CY, float Cap, FLinearColor K, FName Face = TEXT("Default"), float Align = 0.f, float Shadow = 0.35f, float Wide = 1.f) const
	{
		K.A *= Alpha;
		return HUD.DrawUIText(T, X * S, CY * S, Cap, K, S, Face, Align, Shadow, Wide) / S;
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
	/** Lista de armamentos de adentro de la partida (22-41-39, 144 s): más azul y más oscura que la de la armería. */
	static const FLook& LookClass() { static const FLook L{ { 20, 24, 26 }, { 36, 62, 82 }, { 24, 36, 46 }, 0.7f, { 17, 93, 141 }, { 64, 75, 87 }, 2.f, false, { 26, 27, 27 }, 0.7f }; return L; }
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
	/** Tecla o botón del mando con su letra; devuelve el ancho. */
	float Key(const FString& Label, float X, float CY, float H, float A = 1.f, float Align = 0.f) const { return HUD.DrawKey(Label, X * S, CY * S, H, S, A * Alpha, Align) / S; }
	float KeyWidth(const FString& Label, float H) const { return AMW19HUD::MeasureKey(Label, H, S) / S; }

	// ---- Lo que comparten las páginas ----
	/** Título fino con el filete que llega desde el borde de la pantalla. */
	void Title(const FString& T, float X = 82.f, float CY = 69.f, float LineY = 96.f) const
	{
		const float W = Text(T, X - 1.f, CY - 2.f, 29.2f, MW19Menu::TitleCol, TEXT("Light"), 0.f, 0.f);
		Box(0.f, LineY, X + W + 6.f, 1.f, Col(96, 126, 136));
	}
	/** Pestañas de 160 px (o al ancho de su texto: FitCap = alto de la letra), con sus teclas a los costados (bKeys) y la elegida en azul.
	 *  DimMask: las que todavía no tienen nada. */
	void Tabs(TConstArrayView<const TCHAR*> Names, int32 On, uint8 Kind, uint32 DimMask = 0, float OX = 0.f, float OY = 0.f, bool bKeys = true, float FitCap = 0.f) const
	{
		const float Y0 = 105.f + OY, Cap = FitCap > 0.f ? FitCap : 9.4f;
		float X = 135.f + OX;
		if (bKeys) Badge(FMW19MenuInput::TabLabel(-1), 78.f + OX, Y0 + 8.f, 48.f, 24.f);
		for (int32 i = 0; i < Names.Num(); ++i)
		{
			const float W = FitCap > 0.f ? Width(Names[i], Cap, TEXT("Bold")) + 26.f : 154.f;
			if (i == On)
			{
				Fade(X, Y0, W, 43.f, bKeys ? Col(26, 104, 134) : Col(27, 46, 61));
				Grid(X, Y0, W, 43.f, 0.12f);
				Box(X, Y0 + 43.f, W, 3.f, Col(200, 208, 212));
			}
			Text(Names[i], X + W * 0.5f, Y0 + 20.f, Cap, i == On ? (bKeys ? Col(114, 211, 238) : Col(150, 206, 240)) : ((DimMask >> i) & 1 ? Col(92, 95, 98) : Col(163, 167, 170)), TEXT("Bold"), 0.5f);
			if (bKeys) Hit(X, Y0, W, 46.f, Kind, i);
			X += W + (FitCap > 0.f ? 0.f : 6.f);
		}
		if (bKeys) Badge(FMW19MenuInput::TabLabel(1), X + 8.f, Y0 + 8.f, 48.f, 24.f);
	}
	/** Ayudas de abajo, con la tecla en un botón claro; también se pueden tocar (Command < 0: no). */
	struct FHint { FString Key, Text; int32 Command = -1; bool bOff = false; };
	void Hints(float X, float Y, uint8 Kind, std::initializer_list<FHint> List) const
	{
		for (const FHint& K : List)
		{
			const bool bRound = AMW19HUD::IsRoundKey(K.Key);
			const float KW = bRound ? 24.f : FMath::Max(24.f, Width(K.Key, 9.6f, TEXT("Bold")) + 14.f), X0 = X, A = K.bOff ? 0.35f : 1.f;
			if (bRound) Key(K.Key, X, Y, 24.f, A);
			else Badge(K.Key, X, Y - 12.f, KW, 24.f, A);
			X += KW + 9.f;
			if (!K.Text.IsEmpty()) X += Text(K.Text, X, Y, 11.5f, Col(190, 190, 192, A), TEXT("Medium")) + 34.f;
			if (K.Command >= 0 && !K.bOff) Hit(X0, Y - 16.f, X - X0 - 20.f, 32.f, Kind, K.Command);
		}
	}
	/** Ficha de la pausa de MW19 (video 2026-12-26 22-41-39, 143 s): negra con la franja de cuadraditos; elegida, un filete celeste arriba y luz alrededor. */
	void Plate(float X, float Y, float W, float H, bool bOn) const
	{
		X = FMath::RoundToInt(X * S) / S; Y = FMath::RoundToInt(Y * S) / S;
		const int32 Cell = MW19UI::CellPx(S), PW = FMath::RoundToInt(W * S), PH = FMath::RoundToInt(H * S);
		if (!bOn)
		{
			Box(X, Y, W, H, Col(0, 0, 0, 0.4f));
			Tex(MW19UI::Strip(PW, PH, Cell), X, Y, W, H, Col(120, 150, 170, 0.11f));
			return;
		}
		const int32 M = FMath::RoundToInt(25.f * S);
		Light(MW19UI::Halo(PW, PH, M, Cell), X - M / S, Y - M / S, W + 2.f * M / S, H + 2.f * M / S, 18, 40, 58);
		Box(X, Y, W, H, Col(17, 17, 17, 0.94f));
		Tex(MW19UI::GradX(), X, Y, W, H, Col(13, 19, 23));
		Tex(MW19UI::Strip(PW, PH, Cell), X, Y, W, H, Col(120, 132, 135, 0.2f));
		Box(X, Y, W, 1.f, Col(128, 179, 208));
		Box(X, Y + 1.f, W, 1.f, Col(2, 40, 70));
	}
	/** Franja de abajo y sus botones ("< Volver"): devuelve dónde va el siguiente. */
	void Footer(float ScreenW) const { Box(0.f, 1010.f, ScreenW, 70.f, Col(10, 9, 6, 0.6f)); }
	float Button(float X, const FString& KeyName, const FString& Label, uint8 Kind, int32 Arg, bool bOff = false) const
	{
		constexpr float Cap = 12.5f, CY = 1043.f, H = 32.f;
		const float A = bOff ? 0.35f : 1.f, KW = KeyWidth(KeyName, 20.f), W = 10.f + KW + 9.f + Width(Label, Cap, TEXT("Medium")) + 14.f;
		Box(X, CY - H * 0.5f, W, H, Col(54, 54, 51, A));
		Grid(X, CY - H * 0.5f, W, H, 0.55f * A);
		Key(KeyName, X + 10.f, CY, 20.f, 0.9f * A);
		Text(Label, X + 19.f + KW, CY, Cap, Col(214, 214, 210, A), TEXT("Medium"));
		if (!bOff) Hit(X, CY - H * 0.5f, W, H, Kind, Arg);
		return X + W + 18.f;
	}
	/** Foto que llena W x H sin deformarse. */
	void Photo(UTexture2D* T, float X, float Y, float W, float H, const FLinearColor& K) const
	{
		if (!T) return;
		const float A = W / H * T->GetSizeY() / FMath::Max(T->GetSizeX(), 1), U = FMath::Min(A, 1.f) * 0.5f, V = FMath::Min(1.f / A, 1.f) * 0.5f;
		Tex(T, X, Y, W, H, K, FVector2D(0.5f - U, 0.5f - V), FVector2D(0.5f + U, 0.5f + V));
	}
	/** Flecha de cambiar un valor. */
	void Arrow(float CX, float CY, float D, bool bLeft, const FLinearColor& K) const { Tex(MW19UI::Chevron(), CX - D * 0.5f, CY - D * 0.5f, D, D, K, FVector2D(bLeft ? 1 : 0, 0), FVector2D(bLeft ? 0 : 1, 1)); }
	/** Fila de ajuste: nombre a la izquierda y valor entre flechas en los ValueW px de la derecha. bLess, bMore: queda algo de ese lado. */
	void Row(float X, float Y, float W, float H, bool bOn, const FString& Name, const FString& Value, bool bLess, bool bMore, float ValueW = 280.f) const
	{
		using namespace MW19Menu;
		Card(X, Y, W, H, bOn, LookLoadout());
		const float CY = Y + H * 0.5f, V0 = X + W - ValueW;
		const FLinearColor K = bOn ? Col(225, 236, 240) : Col(190, 186, 182);
		Text(Name, X + 24.f, CY, 12.5f, bOn ? OnCol : LabelCol, TEXT("Medium"));
		Arrow(V0 + 18.f, CY, 22.f, true, K.CopyWithNewOpacity(bLess ? 0.9f : 0.18f));
		Text(Value, V0 + ValueW * 0.5f, CY, 12.f, K, TEXT("Medium"), 0.5f);
		Arrow(V0 + ValueW - 18.f, CY, 22.f, false, K.CopyWithNewOpacity(bMore ? 0.9f : 0.18f));
	}
	/** Pregunta en el medio de la pantalla, con dos botones (Yes nulo: uno solo, el segundo). Hit: dónde quedaron (px a 1080p). */
	void Dialog(float ScreenW, const FString& Title, const FString& Body, const TCHAR* Yes, const TCHAR* No, int32 Focus, FBox2D (&Hit)[2]) const
	{
		using namespace MW19Menu;
		const float Y = 405.f, H = 252.f, CX = ScreenW * 0.5f;
		Box(0.f, 0.f, ScreenW, 1080.f, Col(0, 0, 0, 0.62f));
		Box(0.f, Y, ScreenW, H, Col(13, 17, 20, 0.97f));
		Grid(0.f, Y, ScreenW, H, 0.22f);
		for (int32 i = 0; i < 2; ++i)
		{
			const float LY = i ? Y + H - 2.f : Y;
			Box(0.f, LY, ScreenW, 2.f, Col(22, 54, 58));
			Light(MW19UI::LineGlow(false), 0.f, LY, ScreenW, 2.f, 30, 92, 108);
		}
		Text(Title, CX, Y + 52.f, 25.f, TitleCol, TEXT("Light"), 0.5f, 0.f);
		Text(Body, CX, Y + 104.f, 12.f, BodyCol, TEXT("Medium"), 0.5f);
		for (int32 i = Yes ? 0 : 1; i < 2; ++i)
		{
			const float BX = !Yes ? CX - 140.f : CX + (i ? 10.f : -290.f), BY = Y + 150.f;
			Card(BX, BY, 280.f, 58.f, i == Focus, LookLoadout());
			Text(i ? No : Yes, BX + 140.f, BY + 29.f, 13.f, i == Focus ? OnCol : LabelCol, TEXT("Medium"), 0.5f);
			Hit[i] = FBox2D(FVector2D(BX, BY), FVector2D(BX + 280.f, BY + 58.f));
		}
	}
};
