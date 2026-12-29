// MW19BurstFX.cpp
#include "MW19BurstFX.h"
#include "MW19AudioComponent.h"
#include "MW19Equipment.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "DynamicMeshBuilder.h"
#include "Engine/DirectionalLight.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "RenderingThread.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"

static TAutoConsoleVariable<float> CVarBurstLight(TEXT("cg_burstLight"), 1.f, TEXT("Luz de las explosiones y los destellos (0 = apagada)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSmokeSun(TEXT("cg_smokeSun"), 1.f, TEXT("Cuánto se aclara al sol el humo de las granadas (0 = solo la luz volumétrica del motor)."), ECVF_Default);

// ---------------- Niebla ----------------
float FMW19BatchFog::Transmittance(const FVector3f& A, const FVector3f& B) const
{
	if (Radius <= 1.f || Alpha <= 0.f) return 1.f;
	const FVector3f K(1.f, 1.f, Flatten);
	const FVector3f O = (A - Center) * K;
	FVector3f V = (B - A) * K;
	const float Len = V.Size(), Real = (B - A).Size();
	if (Len < 1.f) return 1.f;
	V /= Len;
	const float Tc = -FVector3f::DotProduct(O, V), B2 = O.SizeSquared() - Tc * Tc, H2 = Radius * Radius - B2;
	if (H2 <= 0.f) return 1.f;
	const float H = FMath::Sqrt(H2), T0 = FMath::Max(-H, -Tc), T1 = FMath::Min(H, Len - Tc);
	if (T1 <= T0) return 1.f;
	const float I = (1.f - B2 / (Radius * Radius)) * (T1 - T0) - (T1 * T1 * T1 - T0 * T0 * T0) / (3.f * Radius * Radius);
	return 1.f - Alpha * (1.f - FMath::Exp(-Density * FMath::Max(I, 0.f) * Real / Len));
}

// ---------------- Dibujo ----------------
class FMW19SpriteBatchProxy final : public FPrimitiveSceneProxy
{
public:
	struct FLayer { const FMaterialRenderProxy* Material = nullptr; int32 Cols = 1, Rows = 1; bool bLoop = false; TArray<FMW19BatchSprite> Sprites; };
	struct FData { TArray<FLayer> Layers; FMW19BatchFog Fog; const FMaterialRenderProxy* FogMaterial = nullptr; };

	explicit FMW19SpriteBatchProxy(const UMW19SpriteBatchComponent* C)
		: FPrimitiveSceneProxy(C), Data(Collect(C))
	{
		TArray<UMaterialInterface*> Mats;
		C->GetUsedMaterials(Mats);
		for (const UMaterialInterface* M : Mats) Relevance |= M->GetRelevance_Concurrent(GetScene().GetFeatureLevel());
	}

	static FData Collect(const UMW19SpriteBatchComponent* C)
	{
		FData D;
		D.Layers.Reserve(C->Layers.Num());
		for (const FMW19BatchLayer& L : C->Layers)
		{
			if (L.Material && L.Sprites.Num() > 0) D.Layers.Add({ L.Material->GetRenderProxy(), L.Cols, L.Rows, L.bLoop, L.Sprites });
		}
		D.Fog = C->Fog;
		D.FogMaterial = C->FogMaterial ? C->FogMaterial->GetRenderProxy() : nullptr;
		return D;
	}
	void SetData_RenderThread(FData&& In) { Data = MoveTemp(In); }

	virtual SIZE_T GetTypeHash() const override { static size_t Unique; return reinterpret_cast<size_t>(&Unique); }
	virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + FPrimitiveSceneProxy::GetAllocatedSize(); }

	virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
	{
		FPrimitiveViewRelevance R;
		R.bDrawRelevance = IsShown(View);
		R.bDynamicRelevance = true;
		R.bShadowRelevance = false;
		R.bRenderInMainPass = ShouldRenderInMainPass();
		R.bRenderCustomDepth = false;
		Relevance.SetPrimitiveViewRelevance(R);
		R.bVelocityRelevance = false;
		return R;
	}

	virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
	{
		const FVector Origin = GetLocalToWorld().GetOrigin();
		for (int32 V = 0; V < Views.Num(); ++V)
		{
			if (!(VisibilityMap & (1 << V))) continue;
			const FSceneView& View = *Views[V];
			const FVector3f Cam(View.ViewMatrices.GetViewOrigin() - Origin), Fwd(View.GetViewDirection()), Right(View.GetViewRight()), Up(View.GetViewUp());
			if (Data.FogMaterial && Data.Fog.Alpha > 0.003f && Data.Fog.Radius > 1.f) DrawFog(View, V, Origin, Cam, Fwd, Right, Up, Collector);
			for (const FLayer& L : Data.Layers) DrawLayer(L, View, V, Origin, Cam, Fwd, Right, Collector);
		}
	}

private:
	FMaterialRelevance Relevance;
	FData Data;

	static void Quad(FDynamicMeshBuilder& B, const FVector3f& P, const FVector3f& R, const FVector3f& D, const FVector3f& N, float HalfW, float HalfH,
		const FVector4f& UVA, const FVector4f& UVB, const FVector2f& Params, const FColor& Color)
	{
		int32 Idx[4];
		for (int32 i = 0; i < 4; ++i)
		{
			const float U = (i == 1 || i == 2) ? 1.f : 0.f, W = i >= 2 ? 1.f : 0.f;	// 0 arriba izq, 1 arriba der, 2 abajo der, 3 abajo izq
			FDynamicMeshVertex X;
			X.Position = P + R * ((U * 2.f - 1.f) * HalfW) + D * ((W * 2.f - 1.f) * HalfH);
			X.SetTangents(R, D, N);
			X.Color = Color;
			X.TextureCoordinate[0] = FVector2f(FMath::Lerp(UVA.X, UVA.Z, U), FMath::Lerp(UVA.Y, UVA.W, W));
			X.TextureCoordinate[1] = FVector2f(FMath::Lerp(UVB.X, UVB.Z, U), FMath::Lerp(UVB.Y, UVB.W, W));
			X.TextureCoordinate[2] = Params;
			X.TextureCoordinate[3] = FVector2f(U, W);
			Idx[i] = B.AddVertex(X);
		}
		B.AddTriangle(Idx[0], Idx[1], Idx[2]);
		B.AddTriangle(Idx[0], Idx[2], Idx[3]);
	}

	void DrawFog(const FSceneView& View, int32 V, const FVector& Origin, const FVector3f& Cam, const FVector3f& Fwd, const FVector3f& Right, const FVector3f& Up, FMeshElementCollector& Collector) const
	{
		const FMW19BatchFog& F = Data.Fog;
		const FVector3f To = F.Center - Cam;
		const float D = To.Size(), R = F.Radius;
		FVector3f Dir = Fwd;
		float Dq = 24.f, HalfW, HalfH;
		FVector3f Ax = Right, Ay = -Up;
		if (D > R * 1.15f)
		{
			Dir = To / D;
			Dq = FMath::Max(D - R, 24.f);
			HalfW = HalfH = Dq * R / FMath::Sqrt(D * D - R * R) * 1.06f;
			Ax = (Right - Dir * FVector3f::DotProduct(Right, Dir)).GetSafeNormal();
			Ay = FVector3f::CrossProduct(-Dir, Ax);
		}
		else
		{
			const FMatrix P = View.ViewMatrices.GetProjectionMatrix();
			HalfW = Dq * 1.15f / FMath::Max(static_cast<float>(P.M[0][0]), 0.1f);
			HalfH = Dq * 1.15f / FMath::Max(static_cast<float>(P.M[1][1]), 0.1f);
		}
		FLinearColor C = F.Color; C.A = F.Alpha;
		// La posición del actor que ve el material es el centro de la bola.
		FDynamicMeshBuilder B(View.GetFeatureLevel(), 4, 0, false);
		const FVector4f Shape(R, F.Density, R, F.Density), Flat(F.Flatten, F.Glow, F.Flatten, F.Glow);
		Quad(B, Cam + Dir * Dq - F.Center, Ax, Ay, -Dir, HalfW, HalfH, Shape, Flat, FVector2f::ZeroVector, C.ToFColor(false));
		B.GetMesh(FTranslationMatrix(Origin + FVector(F.Center)), Data.FogMaterial, SDPG_World, true, false, V, Collector);
	}

	void DrawLayer(const FLayer& L, const FSceneView& View, int32 V, const FVector& Origin, const FVector3f& Cam, const FVector3f& Fwd, const FVector3f& Right, FMeshElementCollector& Collector) const
	{
		struct FDraw { float Depth; int32 Index; float Alpha; };
		TArray<FDraw, TInlineAllocator<96>> Order;
		for (int32 i = 0; i < L.Sprites.Num(); ++i)
		{
			const FMW19BatchSprite& S = L.Sprites[i];
			const FVector3f To = S.Pos - Cam;
			const float Depth = FVector3f::DotProduct(To, Fwd);
			if (Depth < -S.Half * FMath::Max(S.Aspect, 1.f)) continue;
			const float A = S.Color.A * FMath::Pow(Data.Fog.Transmittance(Cam, S.Pos), 0.6f);
			if (A < 0.004f) continue;
			Order.Add({ To.SizeSquared(), i, A });
		}
		if (Order.Num() == 0) return;
		Order.Sort([](const FDraw& A, const FDraw& B) { return A.Depth > B.Depth; });

		FDynamicMeshBuilder B(View.GetFeatureLevel(), 4, 0, false);
		B.ReserveVertices(Order.Num() * 4);
		B.ReserveTriangles(Order.Num() * 2);
		const int32 Count = L.Cols * L.Rows;
		auto Cell = [&L, Count](int32 F)
		{
			F = L.bLoop ? ((F % Count) + Count) % Count : FMath::Clamp(F, 0, Count - 1);
			const float U = static_cast<float>(F % L.Cols), W = static_cast<float>(F / L.Cols), E = 0.004f;
			return FVector4f((U + E) / L.Cols, (W + E) / L.Rows, (U + 1.f - E) / L.Cols, (W + 1.f - E) / L.Rows);
		};
		for (const FDraw& O : Order)
		{
			const FMW19BatchSprite& S = L.Sprites[O.Index];
			const FVector3f N = (Cam - S.Pos).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
			FVector3f R, D, Face = N;
			if (S.Mode == FMW19BatchSprite::Along)
			{
				R = FVector3f::CrossProduct(S.Axis, N).GetSafeNormal(UE_SMALL_NUMBER, Right);
				D = -S.Axis;		// la cabeza de la chispa es el borde de arriba de la textura
			}
			else
			{
				if (S.Mode == FMW19BatchSprite::Flat)
				{
					Face = S.Axis;
					R = (FMath::Abs(Face.Z) > 0.9f ? FVector3f::ForwardVector : FVector3f::UpVector);
					R = (R - Face * FVector3f::DotProduct(R, Face)).GetSafeNormal();
				}
				else R = (Right - N * FVector3f::DotProduct(Right, N)).GetSafeNormal(UE_SMALL_NUMBER, Right);
				D = FVector3f::CrossProduct(Face, R);
				float Sn, Cs; FMath::SinCos(&Sn, &Cs, S.Angle);
				const FVector3f R0 = R;
				R = R0 * Cs + D * Sn;
				D = D * Cs - R0 * Sn;
			}
			const int32 F0 = FMath::FloorToInt32(S.Frame);
			const float Mix = FMath::Clamp(S.Frame - F0, 0.f, 1.f);
			FLinearColor C = S.Color; C.A = O.Alpha;
			Quad(B, S.Pos, R, D, Face, S.Half, S.Half * S.Aspect, Cell(F0), Cell(F0 + 1), FVector2f(FMath::FloorToFloat(FMath::Clamp(S.Soft, 1.f, 2000.f)) + 0.001f + Mix * 0.998f, S.Glow)	/* nunca un entero justo: al interpolar bailaba entre dos cuadros */, C.ToFColor(false));
		}
		B.GetMesh(FTranslationMatrix(Origin), L.Material, SDPG_World, true, false, V, Collector);
	}
};

UMW19SpriteBatchComponent::UMW19SpriteBatchComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetMobility(EComponentMobility::Movable);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bReceivesDecals = false;
	bAffectDynamicIndirectLighting = false;
	bAffectDistanceFieldLighting = false;
	bVisibleInRayTracing = false;
	SetCanEverAffectNavigation(false);
}

int32 UMW19SpriteBatchComponent::AddLayer(UMaterialInterface* Material, int32 Cols, int32 Rows, bool bLoop)
{
	FMW19BatchLayer& L = Layers.AddDefaulted_GetRef();
	L.Material = Material; L.Cols = Cols; L.Rows = Rows; L.bLoop = bLoop;
	Used.Add(Material);
	if (!FogMaterial) FogMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_main/fx/M_FXB_Fog.M_FXB_Fog"));
	MarkRenderStateDirty();
	return Layers.Num() - 1;
}

FPrimitiveSceneProxy* UMW19SpriteBatchComponent::CreateSceneProxy() { return Layers.Num() > 0 ? new FMW19SpriteBatchProxy(this) : nullptr; }
FBoxSphereBounds UMW19SpriteBatchComponent::CalcBounds(const FTransform& T) const { return FBoxSphereBounds(T.GetLocation(), FVector(BoundsRadius), BoundsRadius * 1.7321f); }

void UMW19SpriteBatchComponent::GetUsedMaterials(TArray<UMaterialInterface*>& Out, bool) const
{
	for (UMaterialInterface* M : Used) if (M) Out.AddUnique(M);
	if (FogMaterial) Out.AddUnique(FogMaterial);
}

void UMW19SpriteBatchComponent::SendRenderDynamicData_Concurrent()
{
	Super::SendRenderDynamicData_Concurrent();
	if (!SceneProxy) return;
	FMW19SpriteBatchProxy* Proxy = static_cast<FMW19SpriteBatchProxy*>(SceneProxy);
	ENQUEUE_RENDER_COMMAND(MW19SpriteBatchData)([Proxy, Data = FMW19SpriteBatchProxy::Collect(this)](FRHICommandListImmediate&) mutable { Proxy->SetData_RenderThread(MoveTemp(Data)); });
}

// ---------------- Efectos ----------------
namespace
{
	float Rnd(float A, float B) { return FMath::FRandRange(A, B); }
	/** Dirección al azar alrededor de N, a no más de MaxDeg grados. */
	FVector3f Cone(const FVector3f& N, float MaxDeg) { return FVector3f(FMath::VRandCone(FVector(N), FMath::DegreesToRadians(MaxDeg))); }

	/** Luminancia de una pared blanca de frente al sol en este punto; 0 si algo le hace sombra o no hay sol. */
	float SunLuminance(const UWorld* World, const FVector& At)
	{
		const UDirectionalLightComponent* Sun = nullptr;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			const UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			if (L && L->IsVisible() && L->bAffectsWorld && (!Sun || L->Intensity > Sun->Intensity)) Sun = L;
		}
		if (!Sun) return 0.f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19SmokeSun), false);
		if (World->LineTraceTestByObjectType(At, At - Sun->GetComponentRotation().Vector() * 30000.f, FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return 0.f;
		return Sun->GetColoredLightBrightness().GetLuminance() / PI;
	}

	struct FBurstDust { FLinearColor Dust; const TCHAR* Chips; int32 Cols, Rows; FLinearColor ChipTint; float Linger; };
	/** Polvo y escombros de cada superficie; Linger = cuánto polvo queda flotando (0 a 1). El humo es casi gris: el piso apenas lo tiñe. */
	FBurstDust BurstDust(EMW19Surface S)
	{
		switch (S)
		{
		case EMW19Surface::Dirt:	return { FLinearColor(0.2f, 0.182f, 0.16f), TEXT("debris_dirt"), 2, 2, FLinearColor(0.9f, 0.75f, 0.6f), 0.45f };
		case EMW19Surface::Grass:	return { FLinearColor(0.19f, 0.183f, 0.165f), TEXT("debris_dirt"), 2, 2, FLinearColor(0.8f, 0.7f, 0.5f), 0.1f };
		case EMW19Surface::Sand:	return { FLinearColor(0.4f, 0.35f, 0.28f), TEXT("debris_dirt"), 2, 2, FLinearColor(3.f, 2.4f, 1.7f), 0.6f };
		case EMW19Surface::Gravel:	return { FLinearColor(0.28f, 0.27f, 0.255f), TEXT("debris_rocks"), 2, 2, FLinearColor::White, 0.45f };
		case EMW19Surface::Wood:	return { FLinearColor(0.3f, 0.28f, 0.25f), TEXT("debris_wood"), 2, 2, FLinearColor::White, 0.3f };
		case EMW19Surface::Metal:
		case EMW19Surface::MetalThin: return { FLinearColor(0.2f, 0.2f, 0.2f), TEXT("debris_metal"), 4, 4, FLinearColor::White, 0.2f };
		case EMW19Surface::Plaster:	return { FLinearColor(0.48f, 0.47f, 0.455f), TEXT("debris_plaster"), 2, 2, FLinearColor::White, 0.7f };
		default:					return { FLinearColor(0.285f, 0.283f, 0.28f), TEXT("debris_concrete"), 2, 2, FLinearColor::White, 0.55f };
		}
	}
}

AMW19BurstFX::AMW19BurstFX()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Batch = CreateDefaultSubobject<UMW19SpriteBatchComponent>(TEXT("Batch"));
	RootComponent = Batch;
	SetCanBeDamaged(false);
}

int32 AMW19BurstFX::Sheet(const TCHAR* Name, int32 Cols, int32 Rows, bool bLoop)
{
	return Batch->AddLayer(LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/_main/fx/sheet/MI_fx_%s.MI_fx_%s"), Name, Name)), Cols, Rows, bLoop);
}

void AMW19BurstFX::SetLight(const FLinearColor& Color, float Peak, float Radius, float Seconds)
{
	Light = NewObject<UPointLightComponent>(this);
	Light->SetLightingChannels(true, true, false); // el 1 es el de las piernas en primera persona (UpdateFPBodySun)
	Light->SetupAttachment(RootComponent);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightColor(Color);
	Light->SetIntensity(Peak * CVarBurstLight.GetValueOnGameThread());
	Light->SetCastShadows(true);
	Light->SetSourceRadius(20.f);
	Light->SetVolumetricScatteringIntensity(0.f);
	Light->RegisterComponent();
	LightPeak = Peak; LightLife = Seconds;
}

// Medido en MW19 (video 2026-12-26 22-41-39, semtex a 7 m, a 60 cuadros): fuego naranja hasta 0,08 s; a 0,1 s ya es una nube gris oscura de ~7 m;
// a 0,2 s se abre y se aclara, a 0,4 s queda un velo y a 0,5 s se ve a través. Sobre piso duro (MWII) queda polvo flotando un rato más: Linger.
void AMW19BurstFX::BuildBlast(const FVector& Normal, EMW19Surface Surface, bool bSemtex)
{
	const FVector3f N(Normal), Z = FVector3f::UpVector, Up = (N + Z * 0.6f).GetSafeNormal();
	const FBurstDust G = BurstDust(Surface);
	const FLinearColor Dust = G.Dust, Soot(0.062f, 0.061f, 0.06f);
	const FLinearColor Mix = Dust * 0.6f + Soot * 0.4f;
	const float Lit = 0.42f * SunGlow;

	const int32 LRing = Sheet(TEXT("radial"), 8, 8), LDust = Sheet(TEXT("dust_ball"), 8, 4), LWisp = Sheet(TEXT("wispy"), 8, 8), LBill = Sheet(TEXT("billow"), 8, 8),
		LFlack = Sheet(TEXT("flack"), 8, 4), LFire = Sheet(TEXT("fireball"), 8, 8), LTend = Sheet(TEXT("tendril"), 8, 4), LChip = Sheet(G.Chips, G.Cols, G.Rows),
		LFireE = Sheet(TEXT("fireball_e"), 8, 8), LBright = Sheet(TEXT("bright"), 2, 2), LFlash = Sheet(TEXT("flash"), 4, 2), LBurst = Sheet(TEXT("spark_burst"), 4, 2), LLong = Sheet(TEXT("spark_long"), 8, 2);
	const float K = bSemtex ? 1.15f : 1.f;

	// Destello: uno o dos cuadros.
	{
		FPuff& P = Add(LFlash); P.Pos = N * 60.f; P.Life = bSemtex ? 0.055f : 0.05f; P.Size0 = 110.f * K; P.Size1 = 190.f * K; P.Frame0 = FMath::RandRange(0, 7); P.Glow = bSemtex ? 24.f : 20.f; P.GlowTime = 0.f;
		P.Color0 = P.Color1 = bSemtex ? FLinearColor(1.f, 0.72f, 0.4f) : FLinearColor(1.f, 0.68f, 0.38f); P.Angle = Rnd(0.f, 6.28f); P.Soft = 90.f; P.FadeIn = 0.f; P.FadeOut = 0.4f;
	}
	for (int32 i = 0; i < 2; ++i)
	{
		FPuff& P = Add(LBright); P.Pos = N * 70.f + Cone(N, 80.f) * 35.f; P.Life = 0.08f; P.Size0 = 100.f * K; P.Size1 = 160.f * K; P.Frame0 = FMath::RandRange(0, 3); P.Glow = 7.f; P.GlowTime = 0.f;
		P.Color0 = P.Color1 = FLinearColor(1.f, 0.62f, 0.3f); P.Angle = Rnd(0.f, 6.28f); P.Soft = 80.f; P.FadeIn = 0.f; P.FadeOut = 0.35f;
	}
	// Bola de fuego que se vuelve humo.
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector3f At = N * 75.f + Cone(N, 85.f) * (i * 70.f);
		const float A = Rnd(0.f, 6.28f);
		FPuff& P = Add(LFire); P.Pos = At; P.Vel = Up * 420.f; P.Drag = 6.f; P.Life = Rnd(0.46f, 0.6f); P.Size0 = 150.f * K; P.Size1 = 290.f * K; P.SizeEase = 0.3f; P.Frame0 = 6.f; P.Frames = 57.f; P.FrameEase = 0.75f;
		P.Color0 = Soot; P.Color1 = Mix; P.Sun = Lit; P.Alpha = 0.95f; P.FadeIn = 0.f; P.FadeOut = 0.35f; P.Angle = A; P.Soft = 90.f;
		FPuff& E = Add(LFireE); E.Pos = At; E.Vel = Up * 420.f; E.Drag = 6.f; E.Life = 0.13f; E.Size0 = 150.f * K; E.Size1 = 215.f * K; E.Frame0 = 6.f; E.Frames = 20.f; E.Glow = 6.5f; E.GlowTime = 0.f; E.Color0 = E.Color1 = FLinearColor(1.f, 0.8f, 0.6f); E.Angle = A; E.Soft = 60.f; E.FadeIn = 0.f; E.FadeOut = 0.45f;
	}
	// Estallido de polvo en puntas.
	for (int32 i = 0; i < 2; ++i)
	{
		FPuff& P = Add(LFlack); P.Pos = N * (60.f + 50.f * i); P.Vel = Up * 200.f; P.Drag = 5.f; P.Life = i ? 0.5f : 0.38f; P.Size0 = 290.f * K; P.Size1 = 420.f * K; P.SizeEase = 0.35f; P.Frames = 31.f; P.FrameEase = 0.65f;
		P.Color0 = Mix; P.Color1 = Dust; P.Sun = Lit; P.Alpha = 0.85f; P.Angle = Rnd(0.f, 6.28f); P.Soft = 120.f; P.FadeIn = 0.f; P.FadeOut = 0.3f;
	}
	{
		FPuff& P = Add(LTend); P.Pos = N * 60.f; P.Vel = Up * 160.f; P.Drag = 4.f; P.Life = 0.55f; P.Size0 = 330.f * K; P.Size1 = 440.f * K; P.SizeEase = 0.35f; P.Frames = 31.f; P.FrameEase = 0.6f; P.Color0 = Mix; P.Color1 = Dust; P.Sun = Lit; P.Alpha = 0.7f;
		P.Angle = PI + Rnd(-0.35f, 0.35f); P.Soft = 40.f; P.FadeIn = 0.f; P.FadeOut = 0.35f;
	}
	// Onda de polvo al ras del piso: es lo último que queda.
	{
		FPuff& P = Add(LRing); P.Pos = N * 14.f; P.Axis = N; P.Mode = FMW19BatchSprite::Flat; P.Life = 0.85f + 0.4f * G.Linger; P.Size0 = 420.f * K; P.Size1 = 640.f * K; P.Frames = 60.f; P.FrameEase = 0.5f; P.Color0 = P.Color1 = Dust; P.Sun = Lit; P.Alpha = 0.5f; P.Soft = 14.f; P.FadeIn = 0.f; P.FadeOut = 0.35f; P.Angle = Rnd(0.f, 6.28f);
	}
	// Nube: llega de golpe hasta donde va a estar (en ~0,1 s) y después sube despacio mientras se abre.
	for (int32 i = 0; i < 11; ++i)
	{
		const FVector3f Dir = Cone(Up, 66.f);
		const float Reach = Rnd(110.f, 330.f) * K, Drag = Rnd(13.f, 18.f);
		FPuff& P = Add(i % 2 ? LBill : LWisp); P.Pos = N * 40.f + Dir * 40.f; P.Vel = Dir * Reach * Drag; P.Drag = Drag; P.Gravity = -Rnd(900.f, 2000.f); P.Life = Rnd(0.42f, 0.8f); P.Size0 = Rnd(70.f, 100.f); P.Size1 = Rnd(150.f, 235.f) * K; P.SizeEase = 0.32f;
		P.Frame0 = i % 2 ? 14.f : 4.f; P.Frames = i % 2 ? 48.f : 58.f; P.Color0 = Mix; P.Color1 = Dust; P.Sun = Lit; P.Alpha = 0.85f; P.FadeIn = 0.02f; P.FadeOut = 0.3f; P.Angle = Rnd(0.f, 6.28f); P.Spin = Rnd(-0.4f, 0.4f); P.Soft = 90.f; P.Glow = 1.2f; P.GlowTime = 0.1f;
	}
	// Lo que queda flotando: un velo, más o menos según el piso.
	for (int32 i = 0; i < 7; ++i)
	{
		const FVector3f Dir = (Cone(N, 86.f) + Z * 0.15f).GetSafeNormal();
		const float Drag = Rnd(7.f, 10.f);
		FPuff& P = Add(i % 2 ? LDust : LWisp); P.Pos = N * 40.f + Dir * 60.f; P.Vel = Dir * Rnd(130.f, 340.f) * K * Drag; P.Drag = Drag; P.Gravity = -Rnd(60.f, 260.f); P.Life = Rnd(0.8f, 1.15f) * (1.f + 1.1f * G.Linger); P.FrameEase = 1.2f; P.Size0 = 110.f; P.Size1 = Rnd(260.f, 370.f) * K; P.SizeEase = 0.35f;
		P.Frames = i % 2 ? 27.f : 60.f; P.Color0 = P.Color1 = Dust; P.Alpha = 0.14f + 0.24f * G.Linger; P.Sun = Lit; P.FadeIn = 0.1f; P.FadeOut = 0.25f; P.Angle = Rnd(0.f, 6.28f); P.Spin = Rnd(-0.15f, 0.15f); P.Soft = 130.f;
	}
	// Chispas: muchas finas y unas pocas largas que se ven volar hasta ~0,3 s.
	for (int32 i = 0; i < 2; ++i)
	{
		FPuff& P = Add(LBurst); P.Pos = N * 70.f; P.Delay = i * 0.035f; P.Life = bSemtex ? 0.2f : 0.12f; P.Size0 = 130.f * K; P.Size1 = 300.f * K; P.SizeEase = 0.6f; P.Gravity = bSemtex ? 900.f : 0.f; P.Frame0 = FMath::RandRange(0, 7); P.Color0 = P.Color1 = FLinearColor(1.f, 0.78f, 0.5f); P.Glow = 5.5f; P.GlowTime = 0.f; P.Angle = Rnd(0.f, 6.28f); P.FadeIn = 0.f; P.FadeOut = 0.3f;
	}
	for (int32 i = 0; i < (bSemtex ? 46 : 26); ++i)
	{
		const bool bBig = i % 6 == 0;
		const FVector3f Dir = Cone(Up, 82.f);
		FPuff& P = Add(LLong); P.Pos = N * 30.f; P.Vel = Dir * Rnd(bBig ? 1900.f : 1100.f, bBig ? 3600.f : 2900.f); P.Drag = 3.f; P.Gravity = 1100.f; P.Life = bBig ? Rnd(0.2f, 0.36f) : Rnd(0.14f, bSemtex ? 0.42f : 0.34f); P.Mode = FMW19BatchSprite::Along; P.Size0 = P.Size1 = bBig ? Rnd(4.5f, 7.f) : Rnd(2.2f, 4.5f); P.Stretch = bBig ? 0.042f : Rnd(0.02f, 0.034f);
		P.Color0 = P.Color1 = FLinearColor(1.f, 0.78f, 0.5f); P.Frame0 = FMath::RandRange(0, 15); P.Glow = Rnd(8.f, 18.f); P.GlowTime = 0.f; P.FadeIn = 0.f; P.FadeOut = 0.6f; P.Soft = 6.f;
	}
	// Escombros: pasan volando más de un segundo después de que se fue el humo.
	for (int32 i = 0; i < 34; ++i)
	{
		const FVector3f Dir = Cone(Up, 62.f);
		FPuff& P = Add(LChip); P.Pos = N * 15.f + Dir * 15.f; P.Vel = Dir * Rnd(420.f, 1350.f); P.Gravity = 980.f; P.Drag = 0.25f; P.Life = Rnd(1.6f, 2.8f); P.Size0 = P.Size1 = FMath::Pow(FMath::FRand(), 2.f) * 6.5f + 1.4f; P.Frame0 = FMath::RandRange(0, G.Cols * G.Rows - 1);
		P.Color0 = P.Color1 = G.ChipTint; P.Angle = Rnd(0.f, 6.28f); P.Spin = Rnd(-14.f, 14.f); P.Soft = 1.f; P.FadeIn = 0.f; P.FadeOut = 0.85f; P.bBounce = true;
	}
	SetLight(bSemtex ? FLinearColor(1.f, 0.66f, 0.36f) : FLinearColor(1.f, 0.6f, 0.3f), bSemtex ? 1700.f : 1400.f, bSemtex ? 1700.f : 1500.f, 0.13f);
	Life = 3.2f;
}

// Aturdidora y cegadora: un destello blanco y un poco de humo.
void AMW19BurstFX::BuildPop(const FVector& Normal, bool bStun)
{
	const FVector3f N(Normal), Z = FVector3f::UpVector;
	const int32 LWisp = Sheet(TEXT("wispy"), 8, 8), LFlack = Sheet(TEXT("flack"), 8, 4), LFlash = Sheet(TEXT("flash"), 4, 2), LBurst = Sheet(TEXT("spark_burst"), 4, 2), LLong = Sheet(TEXT("spark_long"), 8, 2);
	const FLinearColor Grey(0.62f, 0.63f, 0.65f);
	for (int32 i = 0; i < 2; ++i)
	{
		FPuff& P = Add(LFlash); P.Pos = N * 25.f; P.Life = bStun ? 0.05f : 0.07f; P.Size0 = bStun ? 230.f : 120.f; P.Size1 = P.Size0 * 1.5f; P.Frame0 = FMath::RandRange(0, 7); P.Glow = bStun ? 55.f : 70.f; P.GlowTime = 0.f; P.Color0 = P.Color1 = FLinearColor(1.f, 0.97f, 0.88f); P.Angle = Rnd(0.f, 6.28f); P.Soft = 60.f; P.FadeIn = 0.f; P.FadeOut = 0.5f;
	}
	{
		FPuff& P = Add(LFlack); P.Pos = N * 20.f; P.Life = bStun ? 0.5f : 0.7f; P.Size0 = bStun ? 150.f : 110.f; P.Size1 = P.Size0 * 1.3f; P.Frames = 31.f; P.FrameEase = 0.6f; P.Color0 = P.Color1 = Grey; P.Alpha = 0.5f; P.Angle = Rnd(0.f, 6.28f); P.Soft = 50.f; P.FadeIn = 0.f; P.FadeOut = 0.3f;
	}
	for (int32 i = 0; i < (bStun ? 3 : 7); ++i)
	{
		const FVector3f Dir = (Cone(N, 85.f) + Z * 0.3f).GetSafeNormal();
		FPuff& P = Add(LWisp); P.Pos = N * 20.f + Dir * 20.f; P.Vel = Dir * Rnd(120.f, 330.f) + Z * 25.f; P.Drag = 2.8f; P.Life = bStun ? Rnd(0.5f, 0.9f) : Rnd(2.3f, 3.4f); P.FrameEase = 1.4f; P.Size0 = 35.f; P.Size1 = Rnd(130.f, 210.f); P.SizeEase = 0.45f; P.Frames = 60.f; P.Color0 = P.Color1 = Grey; P.Alpha = bStun ? 0.4f : 0.65f; P.Sun = 0.4f * SunGlow; P.FadeIn = 0.04f; P.FadeOut = 0.3f; P.Angle = Rnd(0.f, 6.28f); P.Spin = Rnd(-0.3f, 0.3f); P.Soft = 60.f;
	}
	{
		FPuff& P = Add(LBurst); P.Pos = N * 25.f; P.Life = 0.1f; P.Size0 = 60.f; P.Size1 = 170.f; P.Frame0 = FMath::RandRange(0, 7); P.Glow = 12.f; P.GlowTime = 0.f; P.Color0 = P.Color1 = FLinearColor(1.f, 0.95f, 0.85f); P.Angle = Rnd(0.f, 6.28f); P.FadeIn = 0.f;
	}
	for (int32 i = 0; i < 18; ++i)
	{
		const FVector3f Dir = Cone(N, 85.f);
		FPuff& P = Add(LLong); P.Pos = N * 12.f; P.Vel = Dir * Rnd(600.f, 1700.f); P.Drag = 4.f; P.Gravity = 980.f; P.Life = Rnd(0.12f, 0.34f); P.Mode = FMW19BatchSprite::Along; P.Size0 = P.Size1 = Rnd(1.5f, 3.2f); P.Stretch = 0.022f; P.Frame0 = FMath::RandRange(0, 15); P.Glow = 14.f; P.GlowTime = 0.f; P.Color0 = P.Color1 = FLinearColor(1.f, 0.93f, 0.8f); P.FadeIn = 0.f; P.Soft = 5.f;
	}
	SetLight(FLinearColor(1.f, 0.96f, 0.88f), bStun ? 5000.f : 9000.f, 1800.f, 0.09f);
	Life = 3.5f;
}

// Humo (MWII): tapa todo en 0,3 s, pared pareja gris claro de ~8 m; empieza a irse a los ~10 s y a los 12,5 casi no queda.
void AMW19BurstFX::BuildSmoke()
{
	const int32 LSoft = Sheet(TEXT("soft_billow"), 8, 4, true), LBill = Sheet(TEXT("billow"), 8, 8);
	const FLinearColor Grey(0.74f, 0.77f, 0.81f);
	// Hasta dónde llega hacia cada lado: las paredes la cortan.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19SmokeRoom), false, this);
	const FVector From = GetActorLocation() + FVector(0, 0, 60);
	auto Free = [&](const FVector3f& Dir, float Max) -> float
	{
		FHitResult H;
		return GetWorld()->LineTraceSingleByObjectType(H, From, From + FVector(Dir) * Max, FCollisionObjectQueryParams(ECC_WorldStatic), Q) ? FMath::Max(H.Distance - 40.f, 30.f) : Max;
	};
	const int32 Count = 64;
	float Sum = 0.f;
	FVector3f Mean = FVector3f::ZeroVector;
	for (int32 i = 0; i < Count; ++i)
	{
		// Medio domo en espiral: parejo, sin apilar al azar.
		const float H = (i + 0.5f) / Count, Az = i * 2.39996f + Rnd(-0.2f, 0.2f), Flat = FMath::Sqrt(1.f - H * H);
		const FVector3f Dir(Flat * FMath::Cos(Az), Flat * FMath::Sin(Az), H * 0.62f);
		const float Max = SmokeRadius * Rnd(0.62f, 0.9f), D = Free(Dir.GetSafeNormal(), Max * Dir.Size());
		Sum += D / Dir.Size();
		Mean += Dir * D;
		const bool bDetail = i % 3 == 2;
		FPuff& P = Add(bDetail ? LBill : LSoft);
		P.Pos = FVector3f(0, 0, 60); P.Drag = Rnd(11.f, 15.f); P.Vel = Dir.GetSafeNormal() * D * P.Drag;	// llega con el frenado justo donde tiene que quedar
		P.Life = SmokeLife - Rnd(0.f, 1.6f); P.Size0 = 60.f; P.Size1 = Rnd(210.f, 330.f) * FMath::Clamp(D / 380.f, 0.45f, 1.f); P.SizeEase = 0.1f;
		P.Color0 = P.Color1 = Grey * (bDetail ? Rnd(1.04f, 1.14f) : Rnd(0.94f, 1.06f)); P.Color0.A = P.Color1.A = 1.f; P.Alpha = bDetail ? 0.45f : 0.95f; P.FadeIn = 0.05f; P.FadeOut = SmokeFadeStart / SmokeLife * Rnd(0.92f, 1.04f);
		P.Sun = 0.45f * SunGlow; P.Angle = Rnd(0.f, 6.28f); P.Spin = Rnd(-0.06f, 0.06f); P.Soft = 160.f; P.Frame0 = bDetail ? Rnd(8.f, 16.f) : Rnd(0.f, 31.f); P.Frames = bDetail ? 30.f : Rnd(60.f, 100.f);
	}
	bHasFog = true;
	FogRadius = FMath::Clamp(Sum / Count * 1.12f, 260.f, SmokeRadius * 0.96f);
	FogDensity = 0.0085f;
	Mean /= Count;
	Batch->Fog.Center = FVector3f(Mean.X * 0.8f, Mean.Y * 0.8f, 90.f);
	Batch->Fog.Color = Grey;
	Batch->Fog.Flatten = 1.55f;
	Batch->Fog.Glow = 0.45f * SunGlow;
	Life = SmokeLife + 0.2f;
}

AMW19BurstFX* AMW19BurstFX::Spawn(UWorld* World, const FVector& Location, EMW19Burst InKind, const FVector& Normal, EMW19Surface Surface, float Skip)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) return nullptr;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	AMW19BurstFX* FX = World->SpawnActor<AMW19BurstFX>(Location, FRotator::ZeroRotator, SP);
	if (!FX) return nullptr;
	FX->Kind = InKind;
	FX->Age = Skip;
	FHitResult Floor;
	if (World->LineTraceSingleByObjectType(Floor, Location + Normal * 10.f, Location + Normal * 10.f - FVector(0, 0, 900), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(MW19BurstFloor), false))) FX->FloorZ = Floor.ImpactPoint.Z - Location.Z;
	FX->SunGlow = SunLuminance(World, Location + Normal * 150.f) * CVarSmokeSun.GetValueOnGameThread();
	switch (InKind)
	{
	case EMW19Burst::Frag: case EMW19Burst::Semtex: FX->BuildBlast(Normal, Surface, InKind == EMW19Burst::Semtex); break;
	case EMW19Burst::Flash: case EMW19Burst::Stun: FX->BuildPop(Normal, InKind == EMW19Burst::Stun); break;
	default: FX->BuildSmoke(); break;
	}
	if (FX->Light) FX->Light->SetRelativeLocation(Normal * 90.f);
	FX->Evaluate(0.f);
	return FX;
}

void AMW19BurstFX::Warmup(UWorld* World)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager || World->GetNetMode() == NM_DedicatedServer) return;
	const FVector At = PC->PlayerCameraManager->GetCameraLocation() + PC->PlayerCameraManager->GetCameraRotation().Vector() * 200.f;
	for (EMW19Burst K : { EMW19Burst::Frag, EMW19Burst::Smoke })
	{
		AMW19BurstFX* FX = World->SpawnActor<AMW19BurstFX>(At, FRotator::ZeroRotator);
		if (!FX) continue;
		if (K == EMW19Burst::Frag) for (const TCHAR* Name : { TEXT("radial"), TEXT("debris_concrete"), TEXT("bright") }) FX->Sheet(Name, 2, 2);
		else { FX->Sheet(TEXT("soft_billow"), 8, 4); FX->bHasFog = true; }
		for (int32 L = 0; L < FX->Batch->Layers.Num(); ++L) { FPuff& P = FX->Add(L); P.Life = 1.f; P.Size0 = P.Size1 = 4.f; P.Alpha = 0.005f; P.FadeIn = 0.f; P.FadeOut = 1.f; }
		FX->FogRadius = 10.f; FX->FogDensity = 0.0005f;
		FX->WarmFrames = 4;
		FX->Evaluate(0.f);
	}
}

void AMW19BurstFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age >= Life || (WarmFrames > 0 && --WarmFrames == 0)) { Destroy(); return; }
	Evaluate(DeltaSeconds);
}

void AMW19BurstFX::Evaluate(float Dt)
{
	for (FMW19BatchLayer& L : Batch->Layers) L.Sprites.Reset();
	for (FPuff& P : Puffs)
	{
		const float T = Age - P.Delay;
		if (T < 0.f || T >= P.Life || !Batch->Layers.IsValidIndex(P.Layer)) continue;
		const float K = T / P.Life;
		FMW19BatchSprite& S = Batch->Layers[P.Layer].Sprites.AddDefaulted_GetRef();
		FVector3f V = P.Vel;
		if (P.bBounce)
		{
			if (!P.bAtRest && Dt > 0.f)
			{
				P.Vel *= FMath::Exp(-P.Drag * Dt);
				P.Vel.Z -= P.Gravity * Dt;
				P.Pos += P.Vel * Dt;
				P.Angle += P.Spin * Dt;
				const float Ground = FloorZ + P.Size0 * 0.6f;
				if (P.Pos.Z < Ground && P.Vel.Z < 0.f)
				{
					P.Pos.Z = Ground;
					P.Vel = FVector3f(P.Vel.X * 0.55f, P.Vel.Y * 0.55f, -P.Vel.Z * 0.32f);
					P.Spin *= 0.5f;
					P.bAtRest = P.Vel.Z < 45.f;
				}
			}
			S.Pos = P.Pos; S.Angle = P.Angle;
		}
		else
		{
			// Posición exacta para su edad: velocidad que se frena y caída con el mismo aire.
			const float E = P.Drag > 0.01f ? (1.f - FMath::Exp(-P.Drag * T)) / P.Drag : T;
			const float Fall = P.Drag > 0.01f ? (T - E) / P.Drag : 0.5f * T * T;
			S.Pos = P.Pos + P.Vel * E - FVector3f(0, 0, P.Gravity * Fall);
			V = P.Vel * FMath::Exp(-P.Drag * T) - FVector3f(0, 0, P.Gravity * E);
			S.Angle = P.Angle + P.Spin * T;
		}
		S.Mode = P.Mode;
		S.Half = FMath::Lerp(P.Size0, P.Size1, FMath::Pow(K, P.SizeEase));
		S.Aspect = P.Aspect;
		S.Axis = P.Axis;
		if (P.Mode == FMW19BatchSprite::Along)
		{
			const float Speed = V.Size();
			S.Axis = Speed > 1.f ? V / Speed : FVector3f::UpVector;
			S.Aspect = FMath::Max(Speed * P.Stretch / FMath::Max(S.Half, 0.1f), 1.5f);
		}
		S.Color = FMath::Lerp(P.Color0, P.Color1, K);
		S.Color.A = P.Alpha * (P.FadeIn > 0.f ? FMath::Min(T / P.FadeIn, 1.f) : 1.f) * (P.FadeOut < 1.f ? 1.f - FMath::SmoothStep(P.FadeOut, 1.f, K) : 1.f);
		S.Frame = P.Frame0 + P.Frames * FMath::Pow(K, P.FrameEase);
		S.Glow = P.Sun + (P.GlowTime > 0.f ? P.Glow * FMath::Square(FMath::Max(1.f - T / P.GlowTime, 0.f)) : P.Glow);
		S.Soft = P.Soft;
	}
	if (bHasFog)
	{
		const float Grow = 1.f - FMath::Exp(-Age * 13.f), Fade = 1.f - FMath::SmoothStep(SmokeFadeStart, SmokeLife, Age);
		Batch->Fog.Radius = FMath::Max(FogRadius * Grow, 5.f);
		Batch->Fog.Density = FogDensity * (0.25f + 0.75f * Fade);
		Batch->Fog.Alpha = WarmFrames > 0 ? 0.005f : FMath::Min(Age / 0.08f, 1.f) * Fade;
	}
	if (Light)
	{
		const float A = FMath::Square(FMath::Max(1.f - Age / LightLife, 0.f));
		Light->SetIntensity(LightPeak * A * CVarBurstLight.GetValueOnGameThread());
		if (A <= 0.f) { Light->DestroyComponent(); Light = nullptr; }
	}
	Batch->Commit();
}

// cg_fx <frag|semtex|flash|stun|smoke> [distancia cm]: el efecto solo, donde se está mirando.
static FAutoConsoleCommandWithWorldAndArgs GBurstCommand(TEXT("cg_fx"), TEXT("Prueba un efecto donde se mira: cg_fx <frag|semtex|flash|stun|smoke> [distancia máxima cm]."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC || !PC->PlayerCameraManager || Args.Num() == 0) return;
		static const TCHAR* Names[] = { TEXT("frag"), TEXT("semtex"), TEXT("flash"), TEXT("stun"), TEXT("smoke") };
		int32 K = 0;
		while (K < 4 && !Args[0].Equals(Names[K], ESearchCase::IgnoreCase)) ++K;
		const FVector From = PC->PlayerCameraManager->GetCameraLocation(), Dir = PC->PlayerCameraManager->GetCameraRotation().Vector();
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19FxTest), false, PC->GetPawn());
		FHitResult H;
		if (!World->LineTraceSingleByChannel(H, From, From + Dir * (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 5000.f), ECC_Visibility, Q))
		{
			// Nada enfrente a esa distancia: al piso de ahí.
			World->LineTraceSingleByChannel(H, H.TraceEnd, H.TraceEnd - FVector(0, 0, 3000), ECC_Visibility, Q);
			if (!H.bBlockingHit) return;
		}
		AMW19BurstFX::Spawn(World, H.ImpactPoint, static_cast<EMW19Burst>(K), H.ImpactNormal, MW19Effects::GetSurface(H));
		static const EMW19EquipmentKind Kinds[] = { EMW19EquipmentKind::Frag, EMW19EquipmentKind::Semtex, EMW19EquipmentKind::Flash, EMW19EquipmentKind::Stun, EMW19EquipmentKind::Smoke };
		if (UMW19AudioComponent* A = UMW19AudioComponent::Local(World)) A->PlayExplosion(Kinds[K], H.ImpactPoint, MW19Effects::GetSurface(H), 0.f);
		UE_LOG(LogTemp, Display, TEXT("[FX] %s en %s a %.1f m, sol %.2f"), Names[K], *H.ImpactPoint.ToCompactString(), FVector::Dist(H.ImpactPoint, From) / 100.f, SunLuminance(World, H.ImpactPoint + H.ImpactNormal * 150.f));
	}));
