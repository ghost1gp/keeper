// MW19UIPaint.h
// Texturas chicas hechas por código que comparten el menú y el HUD: la rejilla de cuadraditos de MW19 (celda de 3 px a 1080p: cuadrado de
// 2 x 2 y una línea oscura de 1 px), el resplandor en óvalo (coseno al cuadrado en los dos ejes), degradés y el punto de "equipado".
// Medidas: capturas del armero y video 2026-12-26 21-04-33 (Docs/FRONTEND.md).
#pragma once

#include "CoreMinimal.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

namespace MW19UI
{
	/** Color de pantalla (sRGB) con alfa. */
	inline FLinearColor Col(int32 R, int32 G, int32 B, float A = 1.f) { FLinearColor L(FColor(R, G, B)); L.A = A; return L; }

	/** bLight: el valor va también en el color, para mezclar sumando (SE_BLEND_Additive ignora el alfa). */
	inline UTexture2D* Make(int32 W, int32 H, TextureFilter Filter, TextureAddress Address, bool bLight, TFunctionRef<float(int32, int32)> Value)
	{
		UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		T->Filter = Filter;
		T->AddressX = T->AddressY = Address;
		T->NeverStream = true;
		FColor* D = static_cast<FColor*>(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		for (int32 y = 0; y < H; ++y)
		{
			for (int32 x = 0; x < W; ++x)
			{
				const uint8 V = static_cast<uint8>(FMath::Clamp(Value(x, y), 0.f, 1.f) * 255.f + 0.5f), C = bLight ? V : 255;
				D[y * W + x] = FColor(C, C, C, V);
			}
		}
		T->GetPlatformData()->Mips[0].BulkData.Unlock();
		T->UpdateResource();
		return T;
	}

	inline float Cos2(float T) { return FMath::Abs(T) >= 1.f ? 0.f : FMath::Square(FMath::Cos(T * UE_HALF_PI)); }
	/** Lado de la celda de la rejilla en px de pantalla. */
	inline int32 CellPx(float UIScale) { return FMath::Max(2, FMath::RoundToInt(3.f * UIScale)); }
	inline bool OnGridLine(int32 X, int32 Y, int32 Cell) { const int32 L = FMath::Max(1, Cell / 3); return X % Cell >= Cell - L || Y % Cell >= Cell - L; }

	/** Rejilla: solo las líneas oscuras (se dibuja en negro encima de la ficha). */
	inline UTexture2D* Grid(int32 Cell)
	{
		static TMap<int32, TStrongObjectPtr<UTexture2D>> Cache;
		TStrongObjectPtr<UTexture2D>& T = Cache.FindOrAdd(Cell);
		if (!T.IsValid()) T.Reset(Make(Cell, Cell, TF_Nearest, TA_Wrap, false, [Cell](int32 x, int32 y) { return OnGridLine(x, y, Cell) ? 1.f : 0.f; }));
		return T.Get();
	}

	/** Óvalo de luz de W x H px hecho de cuadraditos: Depth = cuánto se apagan las líneas. Top/Bottom: fuerza arriba y abajo cuando bColumn
	 *  (resplandor de ficha: óvalo solo a lo ancho). Se dibuja 1:1, por eso se guarda por tamaño. */
	inline UTexture2D* Glow(int32 W, int32 H, int32 Cell, float Depth, bool bColumn, float Top, float Bottom, bool bLight)
	{
		static TMap<FString, TStrongObjectPtr<UTexture2D>> Cache;
		W = FMath::Clamp(W, 4, 4096);
		H = FMath::Clamp(H, 4, 4096);
		TStrongObjectPtr<UTexture2D>& T = Cache.FindOrAdd(FString::Printf(TEXT("%d_%d_%d_%.2f_%d_%.2f_%.2f_%d"), W, H, Cell, Depth, bColumn, Top, Bottom, bLight));
		if (!T.IsValid())
		{
			T.Reset(Make(W, H, TF_Nearest, TA_Clamp, bLight, [=](int32 x, int32 y)
			{
				const float V = (y + 0.5f) / H;
				const float A = Cos2((x + 0.5f) / W * 2.f - 1.f) * (bColumn ? FMath::Lerp(Top, Bottom, V) : Cos2(V * 2.f - 1.f));
				return A * (OnGridLine(x, y, Cell) ? 1.f - Depth : 1.f);
			}));
		}
		return T.Get();
	}

	inline UTexture2D* White() { static TStrongObjectPtr<UTexture2D> T(Make(2, 2, TF_Nearest, TA_Clamp, false, [](int32, int32) { return 1.f; })); return T.Get(); }
	/** Alfa 0 arriba, 1 abajo. bEase: sube rápido y se aplana (el de la lista de armas). */
	inline UTexture2D* Grad(bool bEase)
	{
		static TStrongObjectPtr<UTexture2D> A(Make(2, 64, TF_Bilinear, TA_Clamp, false, [](int32, int32 y) { return y / 63.f; }));
		static TStrongObjectPtr<UTexture2D> B(Make(2, 64, TF_Bilinear, TA_Clamp, false, [](int32, int32 y) { return 1.f - FMath::Pow(1.f - y / 63.f, 1.4f); }));
		return bEase ? B.Get() : A.Get();
	}
	/** Alfa 1 a la izquierda, 0 a la derecha, con entrada y salida suaves. */
	inline UTexture2D* GradX() { static TStrongObjectPtr<UTexture2D> T(Make(128, 2, TF_Bilinear, TA_Clamp, false, [](int32 x, int32) { return 1.f - FMath::SmoothStep(0.f, 1.f, x / 127.f); })); return T.Get(); }
	/** Brillo de un filete: más fuerte en el medio. bHalo: además se apaga hacia arriba (para afuera de la ficha). */
	inline UTexture2D* LineGlow(bool bHalo)
	{
		static TStrongObjectPtr<UTexture2D> A(Make(128, 2, TF_Bilinear, TA_Clamp, true, [](int32 x, int32) { return Cos2((x + 0.5f) / 64.f - 1.f); }));
		static TStrongObjectPtr<UTexture2D> B(Make(128, 16, TF_Bilinear, TA_Clamp, true, [](int32 x, int32 y) { return Cos2((x + 0.5f) / 64.f - 1.f) * FMath::Square((y + 0.5f) / 16.f); }));
		return bHalo ? B.Get() : A.Get();
	}
	inline UTexture2D* Disc() { static TStrongObjectPtr<UTexture2D> T(Make(64, 64, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y) { return 31.f - FVector2D(x - 31.5f, y - 31.5f).Size(); })); return T.Get(); }
	/** Punto lleno con un aro fino alrededor: "equipado" en MW19. */
	inline UTexture2D* Ring()
	{
		static TStrongObjectPtr<UTexture2D> T(Make(64, 64, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y)
		{
			const float R = FVector2D(x - 31.5f, y - 31.5f).Size();
			return FMath::Max(FMath::Clamp(18.f - R, 0.f, 1.f), FMath::Clamp(4.f - 2.f * FMath::Abs(R - 27.f), 0.f, 1.f));
		}));
		return T.Get();
	}
	/** Aro fino vacío: sin accesorio. */
	inline UTexture2D* Hoop() { static TStrongObjectPtr<UTexture2D> T(Make(64, 64, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y) { return 3.2f - FMath::Abs(FVector2D(x - 31.5f, y - 31.5f).Size() - 27.5f); })); return T.Get(); }
	/** Flecha ">" de los valores que se pueden cambiar. */
	inline UTexture2D* Chevron()
	{
		static TStrongObjectPtr<UTexture2D> T(Make(64, 64, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y)
		{
			// Distancia al trazo que va de (24, 12) a (44, 32); el de abajo es su espejo.
			const FVector2D A(24.0, 12.0), B(44.0, 32.0), P(x + 0.5, 32.0 - FMath::Abs(y + 0.5 - 32.0));
			return static_cast<float>(4.f + 0.5f - FMath::PointDistToSegment(FVector(P, 0.0), FVector(A, 0.0), FVector(B, 0.0)));
		}));
		return T.Get();
	}
	/** Distancia de P al segmento AB, en px de la textura. */
	inline double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B) { return FMath::PointDistToSegment(FVector(P, 0.0), FVector(A, 0.0), FVector(B, 0.0)); }
	/** Estrella de cinco puntas: la facción favorita y el armamento con el que se aparece. */
	inline UTexture2D* Star()
	{
		static TStrongObjectPtr<UTexture2D> T(Make(64, 64, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y)
		{
			auto At = [](int32 k) { const double R = k & 1 ? 12.4 : 30.0, A = UE_DOUBLE_PI * (k * 0.2 - 0.5); return FVector2D(R * FMath::Cos(A), R * FMath::Sin(A)); };
			const FVector2D P(x - 31.5, y - 34.0);
			bool bIn = false;
			double D = 1e9;
			for (int32 i = 0, j = 9; i < 10; j = i++)
			{
				const FVector2D A = At(i), B = At(j);
				if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X) bIn = !bIn;
				D = FMath::Min(D, SegDist(P, A, B));
			}
			return static_cast<float>(0.5 + (bIn ? D : -D));
		}));
		return T.Get();
	}
	/** Tilde: lo que está puesto. */
	inline UTexture2D* Check()
	{
		static TStrongObjectPtr<UTexture2D> T(Make(64, 64, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y)
		{
			const FVector2D P(x + 0.5, y + 0.5);
			return static_cast<float>(5.0 - FMath::Min(SegDist(P, FVector2D(9, 36), FVector2D(24, 51)), SegDist(P, FVector2D(24, 51), FVector2D(55, 14))));
		}));
		return T.Get();
	}
	/** Valor de una curva dada por puntos (x, y) en orden. */
	inline float Curve(TConstArrayView<FVector2f> K, float X)
	{
		if (X <= K[0].X) return K[0].Y;
		for (int32 i = 1; i < K.Num(); ++i) if (X < K[i].X) return FMath::Lerp(K[i - 1].Y, K[i].Y, (X - K[i - 1].X) / (K[i].X - K[i - 1].X));
		return K.Last().Y;
	}
	/** Franja de cuadraditos de las fichas de la pausa: más fuerte a un tercio del ancho y apagada a la derecha (medida en 2026-12-26 22-41-39, 143 s). */
	inline UTexture2D* Strip(int32 W, int32 H, int32 Cell)
	{
		static TMap<FIntVector, TStrongObjectPtr<UTexture2D>> Cache;
		W = FMath::Clamp(W, 4, 4096);
		H = FMath::Clamp(H, 4, 1024);
		TStrongObjectPtr<UTexture2D>& T = Cache.FindOrAdd(FIntVector(W, H, Cell));
		if (!T.IsValid())
		{
			static const FVector2f K[] = { { .002f, .57f }, { .03f, .6f }, { .33f, 1.f }, { .41f, .93f }, { .49f, .85f }, { .57f, .8f }, { .69f, .63f }, { .77f, .59f }, { .81f, .5f }, { .85f, .35f }, { .89f, .24f }, { .93f, .1f }, { .97f, 0.f } };
			T.Reset(Make(W, H, TF_Nearest, TA_Clamp, false, [=](int32 x, int32 y) { return OnGridLine(x, y, Cell) ? 0.f : Curve(K, (x + 0.5f) / W); }));
		}
		return T.Get();
	}
	/** Luz que la ficha elegida derrama alrededor, en cuadraditos: Margin px por fuera de una ficha de W x H. Para sumar.
	 *  bFlat: pareja en todo el contorno y para teñir (el borde de la zona de juego en el mapa de la pausa). */
	inline UTexture2D* Halo(int32 W, int32 H, int32 Margin, int32 Cell, bool bFlat = false)
	{
		static TMap<FIntVector4, TStrongObjectPtr<UTexture2D>> Caches[2];
		TMap<FIntVector4, TStrongObjectPtr<UTexture2D>>& Cache = Caches[bFlat ? 1 : 0];
		W = FMath::Clamp(W, 4, 4000);
		H = FMath::Clamp(H, 4, 1024);
		TStrongObjectPtr<UTexture2D>& T = Cache.FindOrAdd(FIntVector4(W, H, Margin, Cell));
		if (!T.IsValid())
		{
			static const FVector2f K[] = { { 0.f, .72f }, { .07f, 1.f }, { .33f, 1.f }, { .5f, .19f }, { .72f, .1f }, { 1.f, 0.f } };
			T.Reset(Make(W + 2 * Margin, H + 2 * Margin, TF_Nearest, TA_Clamp, !bFlat, [=](int32 x, int32 y)
			{
				const float X = x - Margin + 0.5f, Y = y - Margin + 0.5f, DX = FMath::Max3(-X, X - W, 0.f), DY = FMath::Max3(-Y, Y - H, 0.f), D = FMath::Sqrt(DX * DX + DY * DY);
				return D <= 0.f || D >= Margin ? 0.f : (bFlat ? 1.f : Curve(K, X / W)) * FMath::Square(1.f - D / Margin) * (OnGridLine(x, y, Cell) ? 0.55f : 1.f);
			}));
		}
		return T.Get();
	}
	/** Rombo lleno (marca de los enemigos). */
	inline UTexture2D* Diamond() { static TStrongObjectPtr<UTexture2D> T(Make(48, 48, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y) { return 22.f - FMath::Abs(x - 23.5f) - FMath::Abs(y - 23.5f); })); return T.Get(); }
	/** Textura del proyecto por ruta de paquete ("/Game/_main/ui/..."); se queda cargada. Nulo si no está. */
	inline UTexture2D* Load(const TCHAR* Package)
	{
		static TMap<FString, TStrongObjectPtr<UTexture2D>> Cache;
		if (const TStrongObjectPtr<UTexture2D>* Found = Cache.Find(Package)) return Found->Get();
		const FString P(Package);
		return Cache.Add(P, TStrongObjectPtr<UTexture2D>(LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s.%s"), *P, *FPaths::GetCleanFilename(P)), nullptr, LOAD_NoWarn | LOAD_Quiet))).Get();
	}

	inline void Tile(UCanvas& C, UTexture2D* T, float X, float Y, float W, float H, const FLinearColor& K, ESimpleElementBlendMode Blend = SE_BLEND_Translucent)
	{
		if (!T || !T->GetResource() || K.A <= 0.003f) return;
		FCanvasTileItem I(FVector2D(X, Y), T->GetResource(), FVector2D(W, H), K);
		I.BlendMode = Blend;
		C.DrawItem(I);
	}
	/** Recuadro liso. */
	inline void Rect(UCanvas& C, float X, float Y, float W, float H, const FLinearColor& K) { Tile(C, White(), X, Y, W, H, K); }
	/** Rectángulo con su sombra fina, como todo el HUD de MW19. */
	inline void Bar(UCanvas& C, float X, float Y, float W, float H, const FLinearColor& K, float S)
	{
		const float O = FMath::Max(1.f, S);
		Tile(C, White(), X + O, Y + O, W, H, FLinearColor(0.f, 0.f, 0.f, 0.45f * K.A));
		Tile(C, White(), X, Y, W, H, K);
	}
	/** Rejilla de cuadraditos encima de un recuadro. */
	inline void Dots(UCanvas& C, float X, float Y, float W, float H, float UIScale, float A)
	{
		const int32 Cell = CellPx(UIScale);
		UTexture2D* T = Grid(Cell);
		if (!T->GetResource() || A <= 0.003f) return;
		FCanvasTileItem I(FVector2D(X, Y), T->GetResource(), FVector2D(W, H), FVector2D(0.f, 0.f), FVector2D(W / Cell, H / Cell), FLinearColor(0.f, 0.f, 0.f, A));
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	}
	/** Triángulo liso (sin suavizar). */
	inline void Tri(UCanvas& C, const FVector2D& P0, const FVector2D& P1, const FVector2D& P2, const FLinearColor& K)
	{
		FCanvasTriangleItem T(P0, P1, P2, White()->GetResource());
		T.SetColor(K);
		T.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(T);
	}
	/** Tecla: recuadro blanco de puntas redondeadas con la letra en negro. */
	inline UTexture2D* KeyCap()
	{
		static TStrongObjectPtr<UTexture2D> T(Make(54, 48, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y)
		{
			const float R = 9.f, DX = FMath::Max(FMath::Abs(x - 26.5f) - (27.f - R), 0.f), DY = FMath::Max(FMath::Abs(y - 23.5f) - (24.f - R), 0.f);
			return R + 0.5f - FMath::Sqrt(DX * DX + DY * DY);
		}));
		return T.Get();
	}
	/** Tecla de cualquier ancho: los costados de KeyCap y el medio estirado. */
	inline void Cap(UCanvas& C, float X, float Y, float W, float H, const FLinearColor& K)
	{
		UTexture2D* T = KeyCap();
		if (!T || !T->GetResource() || K.A <= 0.003f) return;
		const float X0 = FMath::RoundToFloat(X), X3 = FMath::RoundToFloat(X + W), Edge = FMath::RoundToFloat(FMath::Min(H * 0.42f, (X3 - X0) * 0.5f));
		const float Xs[] = { X0, X0 + Edge, X3 - Edge, X3 }, Us[] = { 0.f, 0.37f, 0.63f, 1.f };
		for (int32 i = 0; i < 3; ++i)
		{
			if (Xs[i + 1] <= Xs[i]) continue;
			FCanvasTileItem I(FVector2D(Xs[i], Y), T->GetResource(), FVector2D(Xs[i + 1] - Xs[i], H), FVector2D(Us[i], 0.f), FVector2D(Us[i + 1], 1.f), K);
			I.BlendMode = SE_BLEND_Translucent;
			C.DrawItem(I);
		}
	}
}
