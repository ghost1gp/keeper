// MW19Minimap.cpp
#include "MW19Minimap.h"
#include "MW19Match.h"
#include "MW19UIPaint.h"
#include "MW19Character.h"
#include "keeper.h"
#include "Async/ParallelFor.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

static TAutoConsoleVariable<int32> CVarMinimap(TEXT("cg_minimap"), 1, TEXT("1 = minimapa de MW19 arriba a la izquierda; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMinimapScale(TEXT("cg_minimapPxPerM"), 5.2f, TEXT("Escala del minimapa (px a 1080p por metro). Medido en los videos: 37,5 px/s corriendo a 7,2 m/s."), ECVF_Default);

namespace
{
	using MW19UI::Col;
	// Recuadro medido en el video 2026-12-26 21-04-33 (1080p).
	constexpr float BoxX = 26.f, BoxY = 22.f, BoxSize = 217.f;

}

/** Contorno de 2 px y adentro apenas teñida. Se genera a 4x. */
UTexture2D* FMW19Minimap::PlayerArrow()
{
	static TStrongObjectPtr<UTexture2D> T(MW19UI::Make(96, 96, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y)
	{
		static const FVector2D P[8] = { { 0, -10.5 }, { 8.8, 6.5 }, { 7.2, 8.6 }, { 3.5, 8.0 }, { 0, 10.3 }, { -3.5, 8.0 }, { -7.2, 8.6 }, { -8.8, 6.5 } };
		const FVector2D Q((x - 47.5) / 4.0, (y - 47.5) / 4.0);
		double Dist = 1e9;
		bool bIn = false;
		for (int32 i = 0, j = 7; i < 8; j = i++)
		{
			const FVector2D E = P[j] - P[i], V = Q - P[i];
			Dist = FMath::Min(Dist, (V - E * FMath::Clamp(FVector2D::DotProduct(V, E) / E.SizeSquared(), 0.0, 1.0)).Size());
			if ((P[i].Y > Q.Y) != (P[j].Y > Q.Y) && Q.X < (P[j].X - P[i].X) * (Q.Y - P[i].Y) / (P[j].Y - P[i].Y) + P[i].X) bIn = !bIn;
		}
		return FMath::Max(static_cast<float>(FMath::Clamp((1.15 - Dist) * 3.0 + 0.5, 0.0, 1.0)), bIn ? 0.3f : 0.f);
	}));
	return T.Get();
}

UTexture2D* FMW19Minimap::GetBaked(const UWorld& W)
{
	if (World.Get() != &W || !Map.IsValid()) Reset(W, FVector::ZeroVector);
	return bBaked ? Map.Get() : nullptr;
}

FString FMW19Minimap::FileFor(const UWorld& W)
{
	return FPaths::ProjectContentDir() / TEXT("_main/ui/minimap") / FPackageName::GetShortName(UWorld::RemovePIEPrefix(W.GetOutermost()->GetName())) + TEXT(".mm");
}

void FMW19Minimap::MakeTexture()
{
	UTexture2D* T = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	T->Filter = TF_Bilinear;
	T->AddressX = T->AddressY = TA_Clamp;
	T->NeverStream = true;
	FMemory::Memcpy(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE), Pixels.GetData(), Size * Size * 4);
	T->GetPlatformData()->Mips[0].BulkData.Unlock();
	T->UpdateResource();
	Map.Reset(T);
}

bool FMW19Minimap::Load(const FString& File)
{
	TArray<uint8> Raw;
	if (!FFileHelper::LoadFileToArray(Raw, *File, FILEREAD_Silent)) return false;
	FMemoryReader Ar(Raw);
	int32 Version = 0, Packed = 0;
	Ar << Version << Origin << RefZ << Packed;
	if (Version != 1 || Packed <= 0 || Ar.Tell() + Packed > Raw.Num()) return false;
	return FCompression::UncompressMemory(NAME_Zlib, Pixels.GetData(), Size * Size * 4, Raw.GetData() + Ar.Tell(), Packed);
}

void FMW19Minimap::Reset(const UWorld& W, const FVector& Center)
{
	const bool bFirst = World.Get() != &W;
	World = &W;
	Pixels.Reset();
	Pixels.SetNumZeroed(Size * Size);
	Now = FPending();
	Built = 0;
	bBaked = bFirst && Load(FileFor(W));
	Done.Init(bBaked, Chunks * Chunks);
	Grounds.Init(0.f, Chunks * Chunks);
	if (!bBaked)
	{
		Origin = FVector2D(Center) - FVector2D(Size * CellCm * 0.5f);
		RefZ = Center.Z;
	}
	UE_LOG(LogKeeper, Display, TEXT("[MINIMAP] %s: %s"), *W.GetMapName(), bBaked ? TEXT("horneado") : TEXT("se arma al vuelo"));
	MakeTexture();
}

void FMW19Minimap::BuildAround(const UWorld& W, const APawn* Viewer)
{
	const FVector L = Viewer->GetActorLocation();
	const FVector2D P = (FVector2D(L) - Origin) / (CellCm * Chunk);
	// El horneado ya cubre la zona de juego con su margen: solo se deja al salirse del todo.
	const double Edge = bBaked ? 0.0 : 6.0;
	if (P.X < Edge || P.Y < Edge || P.X > Chunks - Edge || P.Y > Chunks - Edge || (!bBaked && FMath::Abs(L.Z - RefZ) > 1500.f)) { Reset(W, L); return; }
	if (bBaked) return;
	// El recuadro alcanza 21 m (30 en las esquinas): se hace un anillo de 36 m, de cerca a lejos. Al entrar se gasta más por cuadro.
	const double End = FPlatformTime::Seconds() + (Built < 60 ? 0.004 : 0.0012);
	do
	{
		if (Now.CX < 0)
		{
			double Best = FMath::Square(5.6);
			for (int32 y = FMath::Max(0, FMath::FloorToInt32(P.Y) - 6); y <= FMath::Min(Chunks - 1, FMath::FloorToInt32(P.Y) + 6); ++y)
			{
				for (int32 x = FMath::Max(0, FMath::FloorToInt32(P.X) - 6); x <= FMath::Min(Chunks - 1, FMath::FloorToInt32(P.X) + 6); ++x)
				{
					const double D = FVector2D::DistSquared(P, FVector2D(x + 0.5, y + 0.5));
					if (D < Best && !Done[y * Chunks + x]) { Best = D; Now.CX = x; Now.CY = y; }
				}
			}
			if (Now.CX < 0) return;
		}
		if (TraceChunk(W, Now, Viewer, (End - FPlatformTime::Seconds()) * 1000.0)) PaintChunk(Now);
	}
	while (FPlatformTime::Seconds() < End);
}

bool FMW19Minimap::TraceChunk(const UWorld& W, FPending& P, const APawn* Viewer, double BudgetMs) const
{
	const double End = FPlatformTime::Seconds() + BudgetMs * 0.001;
	if (P.Row == 0) { P.Cells.Reset(); P.Cells.SetNum(Side * Side); }
	const float From = RefZ + CeilingCm, To = RefZ - 2500.f;
	// Hasta cinco superficies por columna: si entre dos hay más de 1,8 m de aire, ahí abajo se puede estar (techo).
	constexpr int32 Step = 6;
	// Con techo (horneado) van cuatro trazas por celda y queda la más alta: las paredes de madera de un galpón miden 10-15 cm y con una sola se perdían.
	const int32 Sub = CeilingCm < 6000.f ? 4 : 1;
	do
	{
		const int32 Rows = FMath::Min(Step, Side - P.Row);
		ParallelFor(Rows, [&](int32 r)
		{
			const int32 y = P.Row + r;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19Minimap), true, Viewer);
			Q.bReturnFaceIndex = true;
			for (int32 x = 0; x < Side; ++x)
			{
				FCell& Out = P.Cells[y * Side + x];
				for (int32 s = 0; s < Sub; ++s)
				{
					FCell C;
					FVector2D XY = Origin + FVector2D((P.CX * Chunk + x - Pad + 0.5) * CellCm, (P.CY * Chunk + y - Pad + 0.5) * CellCm);
					if (Sub > 1) XY += FVector2D(s & 1 ? 0.25 : -0.25, s & 2 ? 0.25 : -0.25) * CellCm;
					float Z = From;
					for (int32 k = 0; k < 5; ++k)
					{
						FHitResult H;
						if (!W.LineTraceSingleByChannel(H, FVector(XY, Z), FVector(XY, To), ECC_Visibility, Q)) break;
						const float HZ = H.ImpactPoint.Z;
						if (!C.bHit) { C.bHit = true; C.Top = HZ; C.Comp = H.Component; C.Face = H.FaceIndex; }
						else if (C.Low - HZ >= 180.f) C.bCover = true;
						C.Low = HZ;
						Z = HZ - 4.f;
					}
					// Pared hueca (dos tablas con aire en el medio): parece techada, pero a la altura del pecho hay pared. El dintel de una puerta no.
					if (Sub > 1 && C.bCover && W.OverlapAnyTestByChannel(FVector(XY, C.Low + 110.f), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(12.f), Q)) C.bCover = false;
					if (C.bHit && (!Out.bHit || C.Top > Out.Top)) Out = C;
				}
			}
		});
		P.Row += Rows;
	}
	while (P.Row < Side && FPlatformTime::Seconds() < End);
	return P.Row >= Side;
}

void FMW19Minimap::PaintChunk(FPending& P)
{
	TArray<FCell>& Cells = P.Cells;
	const int32 CX = P.CX, CY = P.CY;
	TArray<float> Lows;
	for (const FCell& C : Cells) if (C.bHit) Lows.Add(C.Low);
	Lows.Sort();
	float Ground = Lows.Num() ? Lows[Lows.Num() * 15 / 100] : RefZ;
	// Un bloque entero sobre un techo macizo no ve el piso: vale el de los vecinos ya hechos.
	for (int32 y = FMath::Max(0, CY - 1); y <= FMath::Min(Chunks - 1, CY + 1); ++y)
		for (int32 x = FMath::Max(0, CX - 1); x <= FMath::Min(Chunks - 1, CX + 1); ++x)
			if (Done[y * Chunks + x] && Ground > Grounds[y * Chunks + x] + 220.f) Ground = Grounds[y * Chunks + x];
	// Mapa plano (se horneó con techo): el agua o un foso de al lado no bajan el piso, que en Shipment dejaba todo el patio como macizo.
	if (CeilingCm < 6000.f) Ground = FMath::Max(Ground, RefZ - 110.f);
	Grounds[CY * Chunks + CX] = Ground;
	// Terreno, plantas y alambre no son construcciones: se reconocen por el nombre del material.
	TMap<TPair<const UPrimitiveComponent*, int32>, bool> Natural;
	auto IsNatural = [&](const FCell& C)
	{
		const UPrimitiveComponent* Comp = C.Comp.Get();
		if (!Comp) return false;
		int32 Section = 0;
		const UMaterialInterface* M = C.Face >= 0 ? Comp->GetMaterialFromCollisionFaceIndex(C.Face, Section) : Comp->GetMaterial(0);
		const TPair<const UPrimitiveComponent*, int32> K(Comp, Section);
		if (const bool* B = Natural.Find(K)) return *B;
		FString N = GetNameSafe(M).ToLower() + TEXT("|") + (Comp->GetOwner() ? Comp->GetOwner()->GetName().ToLower() : FString());
		N.ReplaceInline(TEXT("dirty"), TEXT("sucio"));		// madera sucia no es tierra
		N.ReplaceInline(TEXT("street"), TEXT("calle"));		// ni una barrera de calle, un árbol
		static const TCHAR* Words[] = { TEXT("terrain"), TEXT("dirt"), TEXT("grass"), TEXT("mud"), TEXT("ground"), TEXT("gravel"), TEXT("soil"), TEXT("sand_"), TEXT("rock"), TEXT("cliff"), TEXT("asphalt"), TEXT("snow"),
			TEXT("foliage"), TEXT("tree"), TEXT("bush"), TEXT("shrub"), TEXT("leaves"), TEXT("leaf"), TEXT("branch"), TEXT("plant"), TEXT("ivy"), TEXT("weed"), TEXT("twig"), TEXT("bark"), TEXT("barb"), TEXT("razor"), TEXT("wire"), TEXT("cable"), TEXT("decal") };
		bool bIs = false;
		for (const TCHAR* W : Words) bIs |= N.Contains(W, ESearchCase::CaseSensitive);
		Names.FindOrAdd(FName(*(FString(bIs ? TEXT("- ") : TEXT("+ ")) + N)))++;
		return Natural.Add(K, bIs);
	};
	for (FCell& C : Cells)
	{
		const float H = C.Top - Ground;
		C.Class = !C.bHit ? 0 : C.bCover && (CeilingCm >= 6000.f || H >= 170.f) ? 3 : H >= 170.f ? 2 : H >= 45.f ? 1 : 0;
		if (C.Class && IsNatural(C)) C.Class = 0;
	}
	// Lo techado de menos de 60 cm (vigas, el dintel de una puerta) no cuenta: así las puertas cortan la línea de la pared.
	auto At = [&](int32 x, int32 y) -> uint8 { return Cells[FMath::Clamp(y, 0, Side - 1) * Side + FMath::Clamp(x, 0, Side - 1)].Class; };
	TArray<uint8> Kind;
	Kind.SetNum(Side * Side);
	auto Solid3 = [&](int32 x, int32 y) { return At(x, y) == 3 && At(x - 1, y) == 3 && At(x + 1, y) == 3 && At(x, y - 1) == 3 && At(x, y + 1) == 3; };
	for (int32 y = 0; y < Side; ++y)
	{
		for (int32 x = 0; x < Side; ++x)
		{
			uint8 K = At(x, y);
			if (K == 3 && !(Solid3(x, y) || Solid3(x - 1, y) || Solid3(x + 1, y) || Solid3(x, y - 1) || Solid3(x, y + 1))) K = 0;
			// Puntos sueltos (postes, antenas): fuera.
			if (K == 2 && (At(x - 1, y) >= 2) + (At(x + 1, y) >= 2) + (At(x, y - 1) >= 2) + (At(x, y + 1) >= 2) < 1) K = 1;
			Kind[y * Side + x] = K;
		}
	}
	FColor* Px = static_cast<FColor*>(FMemory::Malloc(Chunk * Chunk * 4));
	for (int32 y = 0; y < Chunk; ++y)
	{
		for (int32 x = 0; x < Chunk; ++x)
		{
			const int32 I = (y + Pad) * Side + x + Pad;
			const uint8 K = Kind[I], N[4] = { Kind[I - 1], Kind[I + 1], Kind[I - Side], Kind[I + Side] };
			const uint8 Min = FMath::Min(FMath::Min(N[0], N[1]), FMath::Min(N[2], N[3]));
			const int32 GX = CX * Chunk + x, GY = CY * Chunk + y;
			float V = 0.f, A = 0.f;
			if (K >= 2)
			{
				// Una pared fina (hasta 80 cm) lleva una sola línea: el borde de la derecha y el de abajo solo si hay cuerpo detrás.
				const bool bThickX = Kind[I - 4] >= 2, bThickY = Kind[I - 4 * Side] >= 2;
				const bool bEdge = N[0] < 2 || N[2] < 2 || (N[1] < 2 && bThickX) || (N[3] < 2 && bThickY);
				bool bWall = false;		// techo contra pared maciza: línea tenue
				for (const uint8 M : N) bWall |= M >= 2 && M != K;
				const bool bHatch = (GX + GY) % 6 < 2;
				if (bEdge) { V = 0.89f; A = 0.92f; }
				else if (Min < 2) { V = 0.8f; A = 0.25f; }
				else if (bWall && K == 2) { V = 0.85f; A = 0.45f; }
				else if (K == 3) { V = 0.72f; A = 0.33f; }
				else { V = 0.75f; A = bHatch ? 0.50f : 0.36f; }
			}
			else if (K == 1)
			{
				if (Min < 1) { V = 0.62f; A = 0.38f; }
				else { V = 0.6f; A = 0.08f; }
			}
			else
			{
				// Piso: apenas una textura por la altura y la cuadrícula finita de 12,8 m.
				const FCell& C = Cells[I];
				const float Slope = C.bHit ? FMath::Abs(Cells[I + 1].Top - C.Top) + FMath::Abs(Cells[I + Side].Top - C.Top) : 0.f;
				V = 0.6f;
				A = FMath::Clamp(Slope * 0.004f, 0.f, 0.08f) + (GX % 64 == 0 || GY % 64 == 0 ? 0.05f : 0.f);
			}
			const uint8 G = static_cast<uint8>(V * 255.f);
			Px[y * Chunk + x] = Pixels[GY * Size + GX] = FColor(G, G, G, static_cast<uint8>(FMath::Clamp(A, 0.f, 1.f) * 255.f));
		}
	}
	FUpdateTextureRegion2D* R = new FUpdateTextureRegion2D(CX * Chunk, CY * Chunk, 0, 0, Chunk, Chunk);
	Map->UpdateTextureRegions(0, 1, R, Chunk * 4, 4, reinterpret_cast<uint8*>(Px), [](uint8* Data, const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });
	Done[CY * Chunks + CX] = true;
	++Built;
	P = FPending();
}

bool FMW19Minimap::Bake(const APawn* Viewer, float RadiusM, float Ceiling)
{
	CeilingCm = Ceiling;
	const UWorld* W = Viewer ? Viewer->GetWorld() : nullptr;
	if (!W) return false;
	World = W;		// que Reset no vuelva a cargar el archivo viejo
	Reset(*W, Viewer->GetActorLocation());
	Names.Reset();
	const double T0 = FPlatformTime::Seconds(), R = FMath::Min(RadiusM * 100.0 / (CellCm * Chunk), Chunks * 0.5);
	for (int32 y = 0; y < Chunks; ++y)
	{
		for (int32 x = 0; x < Chunks; ++x)
		{
			if (FMath::Max(FMath::Abs(x + 0.5 - Chunks * 0.5), FMath::Abs(y + 0.5 - Chunks * 0.5)) > R) continue;
			FPending P;
			P.CX = x;
			P.CY = y;
			TraceChunk(*W, P, Viewer, 1e9);
			PaintChunk(P);
		}
	}
	int32 Packed = FCompression::CompressMemoryBound(NAME_Zlib, Size * Size * 4);
	TArray<uint8> Raw, Zip;
	Zip.SetNumUninitialized(Packed);
	if (!FCompression::CompressMemory(NAME_Zlib, Zip.GetData(), Packed, Pixels.GetData(), Size * Size * 4)) return false;
	FMemoryWriter Ar(Raw);
	int32 Version = 1;
	Ar << Version << Origin << RefZ << Packed;
	Raw.Append(Zip.GetData(), Packed);
	const bool bOk = FFileHelper::SaveArrayToFile(Raw, *FileFor(*W));
	Names.ValueSort([](int32 A, int32 B) { return A > B; });
	int32 n = 0;
	for (const TPair<FName, int32>& P : Names) if (++n <= 60) UE_LOG(LogKeeper, Display, TEXT("[MINIMAP] %4d %s"), P.Value, *P.Key.ToString());
	UE_LOG(LogKeeper, Display, TEXT("[MINIMAP] horneado en %.1f s, %d bloques, %d KB: %s (%d)"), FPlatformTime::Seconds() - T0, Built, Raw.Num() / 1024, *FileFor(*W), bOk);
	return bOk;
}

static FAutoConsoleCommandWithWorldAndArgs CmdMinimapBake(TEXT("cg_minimapBake"), TEXT("Hornea el minimapa del nivel alrededor del jugador: cg_minimapBake [radio en metros=100] [techo en cm sobre el jugador=6000: en un galpón, por debajo de las vigas]. Queda en Content/_main/ui/minimap."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		if (PC) FMW19Minimap().Bake(PC->GetPawn(), A.Num() ? FCString::Atof(*A[0]) : 100.f, A.Num() > 1 ? FCString::Atof(*A[1]) : 6000.f);
	}));

// Lo que queda fuera de la zona de juego: raya roja en el límite y una trama roja que se apaga al alejarse (video 2026-12-26 21-04-33, 145 s: raya de
// 2 px (225, 85, 50); trama de puntos de 2 px en filas alternadas que llega hasta unos 95 px de la raya).
static void DrawOutside(UCanvas& C, const FVector2D& AreaMin, const FVector2D& AreaMax, const FVector2D& Me, const FVector2D& Fwd, const FVector2D& Right, const FBox2D& Box, double PxPerCm, double S)
{
	static TStrongObjectPtr<UTexture2D> Weave(MW19UI::Make(4, 4, TF_Nearest, TA_Wrap, false, [](int32 x, int32 y) { return (y == 0 && x < 2) || (y == 2 && x >= 2) ? 1.f : 0.16f; }));
	if (!Weave.IsValid() || !Weave->GetResource()) return;
	const FVector2D Mid = Box.GetCenter();
	auto ToMap = [&](const FVector2D& World) { const FVector2D D = World - Me; return Mid + FVector2D(FVector2D::DotProduct(D, Right), -FVector2D::DotProduct(D, Fwd)) * PxPerCm; };
	const FVector2D Corner[4] = { ToMap(AreaMin), ToMap(FVector2D(AreaMax.X, AreaMin.Y)), ToMap(AreaMax), ToMap(FVector2D(AreaMin.X, AreaMax.Y)) };
	const FVector2D Center = ToMap((AreaMin + AreaMax) * 0.5);
	const double Reach = 95.0 * S;
	auto Tri = [&](const FTexture* T, const FVector2D& A, const FVector2D& B, const FVector2D& D, const FLinearColor& KA, const FLinearColor& KB, const FLinearColor& KD)
	{
		const double Tile = 4.0 * FMath::Max(1.0, FMath::RoundToDouble(S));
		FCanvasUVTri V;
		V.V0_Pos = A; V.V1_Pos = B; V.V2_Pos = D;
		V.V0_UV = (A - Box.Min) / Tile; V.V1_UV = (B - Box.Min) / Tile; V.V2_UV = (D - Box.Min) / Tile;
		V.V0_Color = KA; V.V1_Color = KB; V.V2_Color = KD;
		FCanvasTriangleItem I(TArray<FCanvasUVTri>{ V }, T);
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	};
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const FVector2D A = Corner[Side], B = Corner[(Side + 1) % 4], Along = (B - A).GetSafeNormal();
		FVector2D Out(-Along.Y, Along.X);
		if (FVector2D::DotProduct(Center - A, Out) > 0.0) Out = -Out;
		auto Dist = [&](const FVector2D& P) { return FVector2D::DotProduct(P - A, Out); };
		// El recuadro recortado entre el límite y donde la trama se apaga.
		TArray<FVector2D, TInlineAllocator<8>> Poly = { Box.Min, FVector2D(Box.Max.X, Box.Min.Y), Box.Max, FVector2D(Box.Min.X, Box.Max.Y) };
		auto Clip = [&](double Sign, double At)
		{
			TArray<FVector2D, TInlineAllocator<8>> Kept;
			for (int32 i = 0; i < Poly.Num(); ++i)
			{
				const FVector2D P = Poly[i], Q = Poly[(i + 1) % Poly.Num()];
				const double DP = Sign * (Dist(P) - At), DQ = Sign * (Dist(Q) - At);
				if (DP >= 0.0) Kept.Add(P);
				if ((DP >= 0.0) != (DQ >= 0.0)) Kept.Add(FMath::Lerp(P, Q, DP / (DP - DQ)));
			}
			Poly = MoveTemp(Kept);
		};
		Clip(1.0, 0.0);
		Clip(-1.0, Reach);
		auto Shade = [&](const FVector2D& P) { return MW19UI::Col(205, 58, 42, 0.62f * static_cast<float>(1.0 - FMath::Clamp(Dist(P) / Reach, 0.0, 1.0))); };
		for (int32 i = 2; i < Poly.Num(); ++i) Tri(Weave->GetResource(), Poly[0], Poly[i - 1], Poly[i], Shade(Poly[0]), Shade(Poly[i - 1]), Shade(Poly[i]));
		// La raya, recortada al recuadro.
		double T0 = 0.0, T1 = (B - A).Size();
		bool bIn = true;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const double From = A[Axis], Step = Along[Axis];
			if (FMath::Abs(Step) < 1e-6) { bIn &= From >= Box.Min[Axis] && From <= Box.Max[Axis]; continue; }
			double E = (Box.Min[Axis] - From) / Step, L = (Box.Max[Axis] - From) / Step;
			if (E > L) Swap(E, L);
			T0 = FMath::Max(T0, E);
			T1 = FMath::Min(T1, L);
		}
		if (!bIn || T1 <= T0) continue;
		const FVector2D P = A + Along * T0, Q = A + Along * T1;
		for (int32 Pass = 0; Pass < 2; ++Pass)		// borde suave por fuera
		{
			const FVector2D W = Out * (Pass == 0 ? 1.7 : 0.9) * S;
			const FLinearColor K = MW19UI::Col(225, 85, 50, Pass == 0 ? 0.35f : 0.9f);
			Tri(MW19UI::White()->GetResource(), P - W, Q - W, Q + W, K, K, K);
			Tri(MW19UI::White()->GetResource(), P - W, Q + W, P + W, K, K, K);
		}
	}
}

void FMW19Minimap::Draw(UCanvas& C, const APawn* Viewer, float Yaw, float S)
{
	const UWorld* W = Viewer ? Viewer->GetWorld() : nullptr;
	if (CVarMinimap.GetValueOnGameThread() == 0 || !W || !C.Canvas) return;
	if (World.Get() != W || !Map.IsValid()) Reset(*W, Viewer->GetActorLocation());
	BuildAround(*W, Viewer);
	if (!Map->GetResource()) return;

	const float X = FMath::RoundToInt(BoxX * S), Y = FMath::RoundToInt(BoxY * S), N = FMath::RoundToInt(BoxSize * S), PxPerCm = FMath::Max(CVarMinimapScale.GetValueOnGameThread(), 0.5f) * 0.01f * S;
	const FVector2D Mid(X + N * 0.5f, Y + N * 0.5f), Me(Viewer->GetActorLocation());
	const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))), Right(-Fwd.Y, Fwd.X);
	auto Tri = [&](const FTexture* T, const FVector2D* P, const FVector2D* UV, const FLinearColor* K)
	{
		FCanvasUVTri V;
		V.V0_Pos = P[0]; V.V1_Pos = P[1]; V.V2_Pos = P[2];
		V.V0_UV = UV[0]; V.V1_UV = UV[1]; V.V2_UV = UV[2];
		V.V0_Color = K[0]; V.V1_Color = K[1]; V.V2_Color = K[2];
		FCanvasTriangleItem I(TArray<FCanvasUVTri>{ V }, T);
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	};
	const FTexture* White = MW19UI::White()->GetResource();
	{
		FCanvasTileItem Back(FVector2D(X, Y), White, FVector2D(N, N), Col(30, 29, 30, 0.84f));
		Back.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(Back);
	}
	// El plano: el recuadro queda quieto y giran las coordenadas de textura.
	{
		FVector2D P[4], UV[4];
		for (int32 i = 0; i < 4; ++i)
		{
			P[i] = FVector2D(X + ((i == 1 || i == 2) ? N : 0.f), Y + (i >= 2 ? N : 0.f));
			const FVector2D D = (P[i] - Mid) / PxPerCm, At = Me + Right * D.X - Fwd * D.Y;
			UV[i] = (At - Origin) / (Size * CellCm);
		}
		const FLinearColor K[3] = { FLinearColor::White, FLinearColor::White, FLinearColor::White };
		const FVector2D PA[3] = { P[0], P[1], P[2] }, UA[3] = { UV[0], UV[1], UV[2] }, PB[3] = { P[0], P[2], P[3] }, UB[3] = { UV[0], UV[2], UV[3] };
		Tri(Map->GetResource(), PA, UA, K);
		Tri(Map->GetResource(), PB, UB, K);
	}
	if (const AMW19GameState* G = AMW19GameState::Get(Viewer); G && G->IsMatch() && G->AreaMax.X > G->AreaMin.X) DrawOutside(C, FVector2D(G->AreaMin), FVector2D(G->AreaMax), Me, Fwd, Right, FBox2D(FVector2D(X, Y), FVector2D(X + N, Y + N)), PxPerCm, S);
	// Cono de vista: 90 grados, se apaga a los 60 px.
	{
		const FVector2D UV[3] = { { 0.5, 0.5 }, { 0.5, 0.5 }, { 0.5, 0.5 } };
		const FLinearColor K[3] = { Col(235, 235, 235, 0.26f), Col(235, 235, 235, 0.f), Col(235, 235, 235, 0.f) };
		for (int32 i = 0; i < 6; ++i)
		{
			const double A0 = FMath::DegreesToRadians(-45.0 + i * 15.0), A1 = FMath::DegreesToRadians(-30.0 + i * 15.0), R = 66.0 * S;
			const FVector2D P[3] = { Mid, Mid + FVector2D(FMath::Sin(A0), -FMath::Cos(A0)) * R, Mid + FVector2D(FMath::Sin(A1), -FMath::Cos(A1)) * R };
			Tri(White, P, UV, K);
		}
	}
	// Enemigos que dispararon: punto rojo donde estaban, un par de segundos.
	const double Time = W->GetTimeSeconds();
	for (FMW19Characters It(W); It; ++It)
	{
		const AMW19Character* E = *It;
		if (E == Viewer || E->IsDead()) continue;
		if (!AMW19GameState::AreEnemies(Viewer, E))
		{
			// Compañeros: siempre, en celeste, con su rumbo; al disparar llevan una raya a cada lado. Fuera del recuadro quedan en el borde.
			const FVector2D D = FVector2D(E->GetActorLocation()) - Me;
			FVector2D P = FVector2D(FVector2D::DotProduct(D, Right), -FVector2D::DotProduct(D, Fwd)) * PxPerCm;
			const double Edge = N * 0.5 - 7.0 * S, Far = FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y));
			if (Far > Edge) P *= Edge / Far;
			P += Mid;
			FBlip& B = Blips.FindOrAdd(E);
			if (B.Fire != E->GetTPAnimState().FireCount) { B.Fire = E->GetTPAnimState().FireCount; B.Time = Time; }
			UTexture2D* T = MW19UI::Load(Time - B.Time < 0.25 ? TEXT("/Game/_main/ui/match/icon_minimap_ally_shooting") : TEXT("/Game/_main/ui/match/icon_minimap_ally"));
			if (!T || !T->GetResource()) continue;
			FCanvasTileItem I(P - FVector2D(15.f * S), T->GetResource(), FVector2D(30.f * S), Col(104, 190, 250, Far > Edge ? 0.7f : 1.f));
			I.BlendMode = SE_BLEND_Translucent;
			I.PivotPoint = FVector2D(0.5, 0.5);
			I.Rotation = FRotator(0.f, FMath::FindDeltaAngleDegrees(Yaw, static_cast<float>(E->GetActorRotation().Yaw)), 0.f);
			C.DrawItem(I);
			continue;
		}
		FBlip* B = Blips.Find(E);
		if (!B) { B = &Blips.Add(E); B->Fire = E->GetTPAnimState().FireCount; }
		if (B->Fire != E->GetTPAnimState().FireCount) { B->Fire = E->GetTPAnimState().FireCount; B->At = E->GetActorLocation(); B->Time = Time; }
		const float A = 1.f - FMath::Clamp(static_cast<float>(Time - B->Time - 1.2) / 0.8f, 0.f, 1.f);
		if (A <= 0.f) continue;
		const FVector2D D = FVector2D(B->At) - Me;
		FVector2D P = FVector2D(FVector2D::DotProduct(D, Right), -FVector2D::DotProduct(D, Fwd)) * PxPerCm;
		const double Edge = N * 0.5 - 6.0 * S;
		if (FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y)) > Edge) continue;
		P += Mid;
		FCanvasTileItem I(P - FVector2D(5.f * S), MW19UI::Disc()->GetResource(), FVector2D(10.f * S), Col(222, 44, 36, A));
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	}
	{
		FCanvasTileItem I(Mid - FVector2D(12.f * S), PlayerArrow()->GetResource(), FVector2D(24.f * S), Col(240, 205, 90));
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	}
}
