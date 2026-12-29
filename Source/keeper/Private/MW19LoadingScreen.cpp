// MW19LoadingScreen.cpp
#include "MW19LoadingScreen.h"
#include "UObject/UObjectIterator.h"
#include "Engine/Texture2D.h"
#include "MW19Options.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19HUD.h"
#include "MW19MatchSetup.h"
#include "MW19UIPaint.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "MoviePlayer.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

static TAutoConsoleVariable<int32> CVarLoadWholeMap(TEXT("cg_loadWholeMap"), 1,
	TEXT("1 = en mapas con World Partition se cargan todas las zonas al empezar (sin tirones al llegar a una zona nueva). 0 = streaming normal."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarHoldLoading(TEXT("cg_holdLoading"), 1,
	TEXT("1 = la pantalla de carga espera a las texturas (hasta 6 s); las pruebas automáticas no esperan. 2 = también en las pruebas. 0 = no espera."), ECVF_Default);

namespace MW19Loading
{
	/** Cuándo empezó la carga (reloj de verdad: mientras se carga, el del juego está parado). */
	static double GLoadStart = 0.0;
	static EMW19Mode GNextMode = EMW19Mode::Practice;
	static bool bFirstLoad = true;

	static const TCHAR* const Tips[] = {
		TEXT("Correr y apretar C hace un deslizamiento. El disparo o el salto lo cortan antes."), TEXT("Al empezar a disparar se corta la carrera: el arma tarda en llegar a la cadera."),
		TEXT("Una granada de fragmentación se puede cocinar: mantén G y suéltala antes de los cuatro segundos."), TEXT("El cuchillo arrojadizo mata de un golpe y se puede volver a recoger."),
		TEXT("Los enemigos que disparan aparecen en rojo en el minimapa y sobre la brújula."), TEXT("La vida vuelve sola a los cinco segundos sin recibir daño."),
		TEXT("Con 3 sacas el cuchillo y con 4, los puños: se corre más rápido."), TEXT("Con F puedes reaparecer antes de que termine la cuenta."),
		TEXT("Las balas atraviesan la madera y la chapa, pero pierden daño."), TEXT("Mantén Tab para ver la tabla de la partida.") };

	FInfo For(const FString& MapName, EMW19Mode Mode)
	{
		FInfo I;
		const FMW19MapInfo* M = FMW19MatchSetup::FindMap(MapName);
		if (!M) { I.Map = TEXT("KEEPER"); return I; }		// el menú
		I.Map = FText::FromString(M->Title).ToUpper().ToString();
		I.Mode = FText::FromString(FMW19MatchSetup::ModeName(Mode)).ToUpper().ToString();
		I.Picture.Reset(FMW19MatchSetup::MapPicture(M));
		if (I.Picture.IsValid()) I.PictureSize = FVector2D(I.Picture->GetSizeX(), I.Picture->GetSizeY());
		if (Mode != EMW19Mode::Practice) I.Badge.Reset(FMW19MatchSetup::ModeBadge(Mode));
		return I;
	}

	void Paint(IPainter& P, const FInfo& I, float W, float H)
	{
		const float S = H / 1080.f, T = static_cast<float>(FPlatformTime::Seconds() - GLoadStart), L = 96.f * S;
		const FLinearColor Gold = MW19UI::Col(236, 190, 84), Light = MW19UI::Col(236, 236, 232);
		P.Image(nullptr, 0.f, 0.f, W, H, MW19UI::Col(9, 11, 13));
		if (I.Picture.IsValid())
		{
			// Llena la pantalla sin deformarse y se acerca muy de a poco.
			const float Zoom = 1.03f + 0.0015f * FMath::Min(T, 60.f), K = FMath::Max(W / I.PictureSize.X, H / I.PictureSize.Y) * Zoom, PW = I.PictureSize.X * K, PH = I.PictureSize.Y * K;
			P.Image(I.Picture.Get(), (W - PW) * 0.5f, (H - PH) * 0.5f, PW, PH, FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(T / 0.35f, 0.f, 1.f)));
		}
		P.Image(MW19UI::Grad(false), 0.f, 560.f * S, W, 520.f * S, FLinearColor(0.f, 0.f, 0.f, 0.92f));
		const float TextX = L + (I.Badge.IsValid() ? 140.f * S : 2.f * S);
		if (I.Badge.IsValid()) P.Image(I.Badge.Get(), L, 772.f * S, 118.f * S, 118.f * S, FLinearColor::White);
		if (!I.Mode.IsEmpty()) P.Text(I.Mode, TextX, 802.f * S, 13.5f, Gold, TEXT("Medium"), 1.08f);
		P.Text(I.Map, TextX - 2.f * S, 851.f * S, 42.f, Light, TEXT("Bold"), 1.04f);
		const float Slot = T / 6.f;
		const float TA = FMath::Clamp(FMath::Min(FMath::Frac(Slot), 1.f - FMath::Frac(Slot)) * 6.f / 0.35f, 0.f, 1.f);
		P.Text(Tips[(FMath::FloorToInt(Slot) + FMath::FloorToInt(GLoadStart)) % UE_ARRAY_COUNT(Tips)], L, 934.f * S, 12.5f, Light.CopyWithNewOpacity(0.88f * TA), TEXT("Default"), 1.f);
		// Barra sin fin: no se sabe cuánto falta.
		const float BW = W - 2.f * L, Seg = 0.22f * BW, X0 = L - Seg + (BW + Seg) * FMath::Frac(T / 1.8f), A0 = FMath::Max(X0, L), A1 = FMath::Min(X0 + Seg, L + BW);
		P.Image(nullptr, L, 984.f * S, BW, 3.f * S, FLinearColor(1.f, 1.f, 1.f, 0.16f));
		if (A1 > A0) P.Image(nullptr, A0, 984.f * S, A1 - A0, 3.f * S, Gold);
		P.Text(TEXT("CARGANDO"), L, 1010.f * S, 9.f, Light.CopyWithNewOpacity(0.65f), TEXT("Default"), 1.15f);
	}

	void SetNextMode(EMW19Mode Mode) { GNextMode = Mode; }
}

/** La pantalla de carga mientras el juego está detenido. Se pinta en el hilo de carga de Slate: acá no se toca ningún objeto del motor, las
 *  texturas ya quedaron en pinceles. */
class SMW19Loading : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMW19Loading) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, const MW19Loading::FInfo& In)
	{
		Info = In;
		for (UTexture2D* T : { MW19UI::White(), MW19UI::Grad(false), Info.Picture.Get(), Info.Badge.Get() })
		{
			if (!T) continue;
			FSlateBrush& B = Brushes.Add(T);
			B.SetResourceObject(T);
			B.ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
			B.DrawAs = ESlateBrushDrawType::Image;
		}
		White = MW19UI::White();
		AMW19HUD::UIFont(12.f, 1.f, TEXT("Default"));		// la tipografía se crea en este hilo
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
	{
		struct FPainter : MW19Loading::IPainter
		{
			const SMW19Loading& Owner;
			const FGeometry& G;
			FSlateWindowElementList& Out;
			int32 Layer;
			FPainter(const SMW19Loading& InOwner, const FGeometry& InG, FSlateWindowElementList& InOut, int32 InLayer) : Owner(InOwner), G(InG), Out(InOut), Layer(InLayer) {}
			virtual void Image(UTexture2D* T, float X, float Y, float W, float H, const FLinearColor& K) override
			{
				const FSlateBrush* B = Owner.Brushes.Find(T ? T : Owner.White);
				if (B) FSlateDrawElement::MakeBox(Out, ++Layer, G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), B, ESlateDrawEffect::None, K);
			}
			virtual void Text(const FString& T, float X, float CenterY, float Cap, const FLinearColor& K, FName Face, float Wide) override
			{
				const float S = G.GetLocalSize().Y / 1080.f, Em = Cap * S / 0.7f;
				const FSlateFontInfo Font = AMW19HUD::UIFont(Cap, S, Face);
				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					const float O = Pass == 0 ? FMath::Max(1.f, Cap * 0.06f) * S : 0.f;
					const FPaintGeometry At = G.ToPaintGeometry(G.GetLocalSize(), FSlateLayoutTransform(FVector2f(X + O, CenterY - Em * 0.6f + O)), FSlateRenderTransform(FScale2f(Wide, 1.f)), FVector2f(0.f, 0.f));
					FSlateDrawElement::MakeText(Out, ++Layer, At, T, Font, ESlateDrawEffect::None, Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, 0.5f * K.A) : K);
				}
			}
		};
		FPainter P(*this, Geometry, Out, Layer);
		MW19Loading::Paint(P, Info, Geometry.GetLocalSize().X, Geometry.GetLocalSize().Y);
		return P.Layer;
	}

private:
	MW19Loading::FInfo Info;
	UTexture2D* White = nullptr;
	TMap<UTexture2D*, FSlateBrush> Brushes;
};

namespace MW19Loading
{
	static void OnPreLoadMap(const FWorldContext& Context, const FString& MapName)
	{
		GLoadStart = FPlatformTime::Seconds();
		EMW19Mode Mode = GNextMode;
		GNextMode = EMW19Mode::Practice;
		if (bFirstLoad)
		{
			// El primer mapa puede venir con la partida armada en la línea de comandos (así corren las pruebas).
			bFirstLoad = false;
			const TCHAR* Cmd = FCommandLine::Get();
			FString Url;
			if (FParse::Token(Cmd, Url, false) && Url.Contains(TEXT("?"))) Mode = FMW19MatchSetup::ModeFromKey(UGameplayStatics::ParseOption(Url.RightChop(Url.Find(TEXT("?"))), TEXT("mode")));
		}
		if (Context.WorldType != EWorldType::Game || !IsMoviePlayerEnabled()) return;
		FLoadingScreenAttributes A;
		A.bAutoCompleteWhenLoadingCompletes = true;
		A.MinimumLoadingScreenDisplayTime = -1.f;
		A.WidgetLoadingScreen = SNew(SMW19Loading, For(MapName, Mode));
		GetMoviePlayer()->SetupLoadingScreen(A);
	}

	/** Último paso de la carga, todavía con la pantalla puesta. */
	static void OnMapLoaded(UWorld* World)
	{
		if (!World || !World->IsGameWorld()) return;
		if (CVarLoadWholeMap.GetValueOnGameThread() != 0 && World->GetWorldPartition())
		{
			const double T0 = FPlatformTime::Seconds();
			World->BlockTillLevelStreamingCompleted();
			UE_LOG(LogKeeper, Display, TEXT("[PRELOAD] zonas del mapa en %.2f s"), FPlatformTime::Seconds() - T0);
		}
		// Un cliente tarda un momento en recibir a su jugador: hasta entonces, negro (si no, se ve el mapa desde el origen).
		APlayerController* PC = World->GetNetMode() == NM_Client ? World->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
	}

	static void OnWorldReady(const FActorsInitializedParams& Params)
	{
		if (!Params.World || !Params.World->IsGameWorld()) return;
		// Lo que el juego pide por ruta se trae mientras la pantalla de carga se sigue moviendo, también en un cliente.
		AMW19Character::PreloadGameplayAssets();
		// Mapas con World Partition (proto): todas las zonas cargadas desde el principio. Si no, cada zona nueva frenaba el juego 120-550 ms
		// esperando sus texturas (grabación de Ghost 2026-11-29).
		if (CVarLoadWholeMap.GetValueOnGameThread() != 0 && Params.World->GetWorldPartition() && GEngine)
			GEngine->Exec(Params.World, TEXT("wp.Runtime.OverrideRuntimeSpatialHashLoadingRange -grid=0 -range=200000"));
		// Recién ahora: los avisos se atienden del último al primero, y este tiene que ir antes que el que cierra la pantalla (se anotó al empezar a cargar).
		static FDelegateHandle Handle;
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(Handle);
		Handle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddStatic(&OnMapLoaded);
	}

	static TWeakObjectPtr<const UWorld> GHoldWorld;
	static double GHoldStart = 0.0, GHoldBusy = 0.0;
	static bool bHoldDone = true;
	static int32 GHoldFrames = 0, GHoldQuiet = 0;

	bool IsHolding(const UWorld* World)
	{
		if (!World || World->WorldType != EWorldType::Game || World->GetNetMode() == NM_DedicatedServer) return false;
		if (GHoldWorld != World)
		{
			GHoldWorld = World;
			GHoldStart = 0.0;
			GHoldFrames = GHoldQuiet = 0;
			const int32 Mode = CVarHoldLoading.GetValueOnGameThread();
			bHoldDone = Mode == 0 || (Mode == 1 && MW19Options::IsIsolated());
		}
		return !bHoldDone;
	}

	bool TickHold(const UWorld* World)
	{
		if (!IsHolding(World)) return false;
		const double Now = FPlatformTime::Seconds();
		if (GHoldStart == 0.0) GHoldStart = GHoldBusy = Now;
		int32 Pending = 0;
		for (TObjectIterator<UTexture2D> It; It; ++It) if (It->HasPendingInitOrStreaming()) ++Pending;
		++GHoldFrames;
		++GHoldQuiet;
		if (Pending > 2) { GHoldBusy = Now; GHoldQuiet = 0; }
		// El motor tarda unos cuadros en pedir lo que falta: al menos 0,6 s y 20 cuadros, y un cuarto de segundo (8 cuadros) sin nada en camino.
		const bool bLate = Now - GHoldStart > 6.0;
		if (!bLate && (Now - GHoldStart < 0.6 || GHoldFrames < 20 || Now - GHoldBusy < 0.25 || GHoldQuiet < 8)) return false;
		bHoldDone = true;
		UE_LOG(LogKeeper, Display, TEXT("[NITIDEZ] pantalla de carga: %.2f s y %d cuadros más hasta tener las texturas%s"), Now - GHoldStart, GHoldFrames, bLate ? *FString::Printf(TEXT(" (faltan %d)"), Pending) : TEXT(""));
		return true;
	}

	void Register()
	{
		FCoreUObjectDelegates::PreLoadMapWithContext.AddStatic(&OnPreLoadMap);
		FWorldDelegates::OnWorldInitializedActors.AddStatic(&OnWorldReady);
	}
}
