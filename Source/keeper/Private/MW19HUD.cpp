// MW19HUD.cpp
#include "MW19HUD.h"
#include "MW19LoadingScreen.h"
#include "MW19Pause.h"
#include "MW19Options.h"
#include "MW19Keys.h"
#include "MW19Match.h"
#include "MW19HUDMatch.h"
#include "Misc/ScopeExit.h"
#include "MW19UIPaint.h"
#include "MW19Minimap.h"
#include "Camera/PlayerCameraManager.h"
#include "MW19Character.h"
#include "MW19Frontend.h"
#include "MW19CameraComponent.h"
#include "MW19WeaponComponent.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19MovementComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/SlateFontInfo.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "HAL/FileManager.h"
#include "Engine/Texture2D.h"
#include "MW19WeaponPickup.h"
#include "WeaponReceiverDataAsset.h"
#include "HAL/IConsoleManager.h"

// El HUD se crea por código (AMW19HUD::StaticClass), así que además de la propiedad bDebugSpread
// se puede prender desde la consola: cg_debugSpread 1.
static TAutoConsoleVariable<int32> CVarDebugSpread(
	TEXT("cg_debugSpread"), 0,
	TEXT("1 = muestra bajo la retícula la dispersión actual en grados, el máximo de la postura, el bloom y la separación en px."),
	ECVF_Default);

// ---- Hitmarker (estilo MW19) ----
static TAutoConsoleVariable<int32> CVarScoreFeed(TEXT("cg_scoreFeed"), 1, TEXT("1 = aviso de puntaje de MW19 al costado de la mira al dar de baja; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<float> CVarScoreKill(TEXT("cg_scoreKill"), 125.f, TEXT("Puntos por baja del aviso (en el video, todos contra todos: +125)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCrosshair(TEXT("cg_crosshair"), 1, TEXT("1 = las cuatro rayas de la retícula en cadera; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCenterDot(TEXT("cg_centerDot"), 1, TEXT("1 = punto en el centro de la pantalla en cadera; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarHitMarkers(TEXT("cg_hitmarkers"), 1, TEXT("1 = dibuja el hitmarker al pegarle a un jugador o al dummy; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerSize(TEXT("cg_hitmarkerSize"), 1.f, TEXT("Escala global del hitmarker (1 = medidas de 1080p)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerTime(TEXT("cg_hitmarkerTime"), 0.42f, TEXT("Hitmarker normal: vida total (s): golpe, contracción y cola tenue (medido: ~0,42 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerHeadTime(TEXT("cg_hitmarkerHeadTime"), 0.48f, TEXT("Hitmarker de cabeza: vida total (s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerKillTime(TEXT("cg_hitmarkerKillTime"), 0.6f, TEXT("Hitmarker de baja: vida total (s) (medido: ~0,6 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerGapStart(TEXT("cg_hitmarkerGapStart"), 25.f, TEXT("Hitmarker: radio del hueco al golpe (px a 1080p; medido ~25)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerGapEnd(TEXT("cg_hitmarkerGapEnd"), 8.f, TEXT("Hitmarker: radio del hueco limpio ya contraído (px a 1080p; medido ~8)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerLen(TEXT("cg_hitmarkerLen"), 16.f, TEXT("Hitmarker: largo de cada trazo diagonal (px a 1080p; medido ~16-17)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerThick(TEXT("cg_hitmarkerThick"), 3.f, TEXT("Hitmarker: ancho máximo del trazo en huso (px a 1080p; promedio ~2)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerExpandMs(TEXT("cg_hitmarkerExpandMs"), 30.f, TEXT("Hitmarker: ms de la micro-expansión del golpe (100 % de opacidad desde el cuadro 0)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerExpandPx(TEXT("cg_hitmarkerExpandPx"), 1.5f, TEXT("Hitmarker: px que se abre el hueco en la micro-expansión (a 1080p)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerHoldMs(TEXT("cg_hitmarkerHoldMs"), 67.f, TEXT("Hitmarker: ms que queda grande antes de contraerse (medido: 4 cuadros a 60 fps)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerKillHoldMs(TEXT("cg_hitmarkerKillHoldMs"), 83.f, TEXT("Hitmarker de baja: ms que queda grande (medido: 5 cuadros)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerContractMs(TEXT("cg_hitmarkerContractMs"), 55.f, TEXT("Hitmarker: ms de la contracción al hueco chico."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerDimAlpha(TEXT("cg_hitmarkerDimAlpha"), 0.55f, TEXT("Hitmarker: opacidad de la cola ya contraída."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerKillPulse(TEXT("cg_hitmarkerKillPulse"), 1.25f, TEXT("Hitmarker de baja: escala inicial del trazo (vuelve a 1)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerKillPulseMs(TEXT("cg_hitmarkerKillPulseMs"), 60.f, TEXT("Hitmarker de baja: ms del pulso de escala."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerHeadCore(TEXT("cg_hitmarkerHeadCore"), 0.4f, TEXT("Hitmarker de cabeza: ancho del núcleo claro sobre el eje del trazo ámbar, fracción del grosor (0 = cruz ámbar lisa)."), ECVF_Default);

// Estilo MW19 (2026-12-27), medido cuadro a cuadro en Videos/2026-12-26 21-04-33.mp4 (1080p, 60 fps; cuadros 2999-3031 y 4451-4502):
//  - trazo romo por dentro y en punta por fuera, 13,3 px de largo; en el cuadro 0 es más grande (baja 22 px y el doble de grueso);
//  - el hueco no es fijo: 11,8 px en ADS + 0,18 x el hueco de la cruz, más un "pop" que decae (baja 17 px en 58 ms, normal 14,5 en 95);
//  - en cadera, una cola de 1 px sale de la punta entre los ~20 y los ~150 ms;
//  - la baja cae a 0,6 de opacidad en 2 cuadros, se sostiene hasta 0,22 s y se apaga a los 0,35 s; el normal 0,2 / 0,3 s.
static TAutoConsoleVariable<int32> CVarHitMarkerStyle(TEXT("cg_hitmarkerStyle"), 0, TEXT("Hitmarker: 0 = MW19 (sigue la dispersión de la cruz), 1 = MWII (el de 2026-12-09)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHM19Rest(TEXT("cg_hm19Rest"), 11.8f, TEXT("Hitmarker MW19: radio del hueco en ADS (px a 1080p)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHM19Spread(TEXT("cg_hm19Spread"), 0.18f, TEXT("Hitmarker MW19: cuánto del hueco de la cruz se suma al del hitmarker."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHM19Len(TEXT("cg_hm19Len"), 13.3f, TEXT("Hitmarker MW19: largo del trazo ya asentado (px a 1080p)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHM19Tail(TEXT("cg_hm19Tail"), 0.2f, TEXT("Hitmarker MW19: largo de la cola fina en cadera, fracción del hueco de la cruz (0 = sin cola)."), ECVF_Default);

void AMW19HUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Pause.IsValid()) Pause->Tick(DeltaSeconds);
	const AMW19Frontend* Frontend = AMW19Frontend::Get(GetWorld());
	MW19Options::TickFrameLimit(Frontend && Frontend->IsInMenu());
}

void AMW19HUD::BeginPlay()
{
	Super::BeginPlay();
	MW19Options::ApplyToWorld(GetWorld());
	Pause = MakeShared<FMW19Pause>(*this);
	if (!CrossHalfHorizontal)
	{
		CrossHalfHorizontal = LoadObject<UTexture2D>(nullptr, TEXT("/Game/_main/ui/hud/hud_icon_cross_half.hud_icon_cross_half"));
	}
	if (!CrossHalfVertical)
	{
		CrossHalfVertical = LoadObject<UTexture2D>(nullptr, TEXT("/Game/_main/ui/hud/hud_icon_cross_half_vertical.hud_icon_cross_half_vertical"));
	}
}

bool AMW19HUD::IsMenuOpen() const
{
	const AMW19Frontend* Frontend = AMW19Frontend::Get(GetWorld());
	return (Frontend && Frontend->IsInMenu()) || (Pause.IsValid() && Pause->IsOpen());
}

void AMW19HUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}

	ON_SCOPE_EXIT { if (Pause.IsValid()) Pause->DrawTelemetry(*Canvas); };

	if (MW19Loading::IsHolding(GetWorld()))
	{
		const AMW19GameState* Coming = AMW19GameState::Get(this);
		FMW19MatchHUD::DrawLoading(*this, *Canvas, Coming ? Coming->Mode : EMW19Mode::Practice);
		return;
	}
	// En el menú del nivel frontend solo va el menú.
	if (const AMW19Frontend* Frontend = AMW19Frontend::Get(GetWorld()))
	{
		if (Frontend->IsInMenu())
		{
			Frontend->DrawMenu(*this, *Canvas);
			return;
		}
	}

	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.5f;
	const float UIScale = Canvas->ClipY / 1080.f;

	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	const AMW19GameState* Game = AMW19GameState::Get(this);
	if (GetNetMode() == NM_Client && (!Game || (!Game->IsMatch() && !Character)))
	{
		// Recién conectado: hasta que llegan la partida y el cuerpo sigue la pantalla de carga.
		FMW19MatchHUD::DrawLoading(*this, *Canvas, Game ? Game->Mode : EMW19Mode::Practice);
		return;
	}
	if (Game && Game->IsMatch())
	{
		if (!Match.IsValid()) Match = MakeShared<FMW19MatchHUD>(*this);
		// Cargando y al final no hay nada más que lo de la partida.
		if (!Match->Begin(*Game)) return;
	}
	if (Pause.IsValid() && Pause->IsOpen())
	{
		Pause->Draw(*Canvas);
		return;
	}
	if (Character && Character->IsDead())
	{
		DrawDeath(CenterX, CenterY, UIScale);		// muerto no hay mira, munición ni brújula
		if (Match.IsValid())
		{
			Match->Draw(false);
			DrawScoreFeed(CenterX, CenterY, UIScale);
		}
		DrawSpawnFade();
		if (Match.IsValid()) Match->DrawBoard();
		return;
	}
	ON_SCOPE_EXIT		// encima de todo el HUD
	{
		if (Pause.IsValid()) Pause->DrawNotice(*Canvas);
		DrawSpawnFade();
		if (Match.IsValid()) Match->DrawBoard();
	};
	DrawPain();		// debajo de todo el HUD
	if (Character && Character->IsHudBlinded()) return;		// cegado no hay HUD (flash.gsc lo esconde hasta medio segundo antes de volver a ver)
	const UMW19WeaponComponent* Weapon = Character ? Character->WeaponComponent.Get() : nullptr;
	const UMW19CameraComponent* Camera = Character ? Character->FirstPersonCamera.Get() : nullptr;
	const float ADSAlpha = Camera ? Camera->GetADSAlpha() : 0.f;

	// Gap = radio en pantalla del cono de dispersión real (el mismo ángulo que usa el disparo).
	float GapPx = MinGap * UIScale;
	if (Weapon && Camera)
	{
		const float SpreadRad = FMath::DegreesToRadians(Weapon->GetCurrentSpreadDeg());
		const float HalfFovRad = FMath::DegreesToRadians(FMath::Clamp(Camera->FieldOfView, 1.f, 170.f) * 0.5f);
		GapPx = FMath::Max(GapPx, FMath::Tan(SpreadRad) / FMath::Tan(HalfFovRad) * CenterX);
	}

	// Como en CoD: la retícula de cadera desaparece al apuntar y no se ve durante la recarga.
	// También durante el inspect (video kastov-hip-spread-in-movmnt.mp4: se esconde todo el inspect y toda la recarga).
	const UMW19WeaponAnimInstance* ArmsAnim = Character ? Character->GetArmsAnimInstance() : nullptr;
	// Con el cuchillo o los puños (y durante un culatazo) queda solo el punto.
	// Con una granada en las manos no hay retícula ni punto; vuelve con el arma (video 2026-12-26 22-41-39, 145,4-146,4 s).
	const bool bEquip = Character && Character->IsUsingEquipment() && !Character->IsGunComingBack();
	const bool bReloading = (Weapon && Weapon->IsReloading()) || bEquip || (Character && (Character->IsHoldingMelee() || Character->IsMeleeing())) || (ArmsAnim && ArmsAnim->CurrentAction == EMW19WeaponAction::Inspect);
	// Corriendo y en el slide MW19 esconde las rayas y deja solo el punto (Call of Duty 2026-11-27 00-10-11, 4,5-5,3 s).
	const UMW19MovementComponent* Move = Character ? Character->GetMW19Movement() : nullptr;
	const bool bSprintOrSlide = Move && (Move->GetMovementState() == EMW19MovementState::Sprinting || Move->GetMovementState() == EMW19MovementState::Sliding);
	const bool bBoard = Match.IsValid() && Match->IsBoardOpen();
	const float CrosshairAlpha = (bReloading || bSprintOrSlide || bBoard) ? 0.f : FMath::Clamp(1.f - ADSAlpha * 2.f, 0.f, 1.f);
	if (CrosshairAlpha > 0.f && CVarCrosshair.GetValueOnGameThread() != 0)
	{
		DrawCrosshair(CenterX, CenterY, UIScale, GapPx, CrosshairAlpha);
	}

	// Punto central: solo en cadera (Ghost 2026-11-29: en ADS no); se desvanece al apuntar, como la cruz.
	const float DotAlpha = bEquip || bBoard ? 0.f : FMath::Clamp(1.f - ADSAlpha * 2.f, 0.f, 1.f);
	if (bShowCenterDot && DotAlpha > 0.f && CVarCenterDot.GetValueOnGameThread() != 0)
	{
		const float S = FMath::Max(CenterDotSize * UIScale, 1.f);
		FLinearColor DotColor = CrosshairColor;
		DotColor.A *= 0.8f * DotAlpha;
		DrawRect(DotColor, CenterX - S * 0.5f, CenterY - S * 0.5f, S, S);
	}

	if (bShowAmmo && Weapon)
	{
		DrawAmmo(UIScale);
	}
	DrawEquipment(UIScale);
	DrawCook(CenterX, CenterY, UIScale);
	DrawGrenadeWarning(CenterX, CenterY, UIScale);
	DrawCompass(CenterX, UIScale);
	DrawCompassShots(CenterX, UIScale);
	DrawDamageArcs(CenterX, CenterY, UIScale);
	if (!Minimap.IsValid()) Minimap = MakeShared<FMW19Minimap>();
	if (Character && GetOwningPlayerController() && GetOwningPlayerController()->PlayerCameraManager) Minimap->Draw(*Canvas, Character, GetOwningPlayerController()->PlayerCameraManager->GetCameraRotation().Yaw, UIScale);
	DrawEnemyName(CenterX, CenterY, UIScale);
	if (Match.IsValid()) Match->Draw(true);

	DrawWeaponPickupPrompt(CenterX, CenterY, UIScale);

	if (CVarHitMarkers.GetValueOnGameThread() != 0)
	{
		if (CVarHitMarkerStyle.GetValueOnGameThread() == 0) DrawHitMarkerMW19(CenterX, CenterY, UIScale, GapPx * DotAlpha);
		else DrawHitMarker(CenterX, CenterY, UIScale);
	}
	DrawScoreFeed(CenterX, CenterY, UIScale);

	if ((bDebugSpread || CVarDebugSpread.GetValueOnGameThread() != 0) && Weapon)
	{
		DrawSpreadDebug(CenterX, CenterY, UIScale, GapPx);
	}
}

void AMW19HUD::DrawSpreadDebug(float CenterX, float CenterY, float UIScale, float GapPx)
{
	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	const UMW19WeaponComponent* Weapon = Character ? Character->WeaponComponent.Get() : nullptr;
	const UMW19CameraComponent* Camera = Character ? Character->FirstPersonCamera.Get() : nullptr;
	if (!Weapon || !GEngine)
	{
		return;
	}

	const FString Text = FString::Printf(TEXT("spread %.2f°  |  postura %.2f°  |  bloom x%.2f  |  ADS %.2f  |  gap %.0f px"),
		Weapon->GetCurrentSpreadDeg(), Weapon->GetCurrentHipMaxSpreadDeg(), Weapon->GetCurrentBloomMultiplier(),
		Camera ? Camera->GetADSAlpha() : 0.f, GapPx);

	UFont* Font = GEngine->GetSmallFont();
	const float Scale = 1.2f * UIScale;
	float W, H;
	GetTextSize(Text, W, H, Font, Scale);
	const float X = CenterX - W * 0.5f;
	const float Y = CenterY + FMath::Max(GapPx, 40.f * UIScale) + 30.f * UIScale;
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, 0.6f), X + 1.f, Y + 1.f, Font, Scale);
	DrawText(Text, FLinearColor(0.4f, 1.f, 0.4f, 1.f), X, Y, Font, Scale);
}

void AMW19HUD::DrawCrosshair(float CenterX, float CenterY, float UIScale, float GapPx, float Alpha)
{
	FLinearColor Color = CrosshairColor;
	Color.A *= Alpha;

	// Con las texturas del usuario: segmento izquierdo del PNG horizontal (px 8-18 x 30-33 de 64)
	// y segmento superior del vertical (px 30-33 x 8-18). Incluyen su propio borde oscuro.
	if (CrossHalfHorizontal && CrossHalfVertical)
	{
		const float SegLong = 11.f * TextureSegmentScale * UIScale;
		const float SegShort = 4.f * UIScale;		// sin escalar: en MW19 la raya es de 2 px (más su borde oscuro)
		const float U0 = 8.f / 64.f, ULen = 11.f / 64.f;  // largo del segmento
		const float V0 = 30.f / 64.f, VLen = 4.f / 64.f;  // grosor del segmento
		FLinearColor Tint = FLinearColor(1.f, 1.f, 1.f, Color.A);

		// Izquierda y derecha (la derecha es la misma pieza espejada con UL negativo).
		DrawTexture(CrossHalfHorizontal, CenterX - GapPx - SegLong, CenterY - SegShort * 0.5f, SegLong, SegShort, U0, V0, ULen, VLen, Tint);
		DrawTexture(CrossHalfHorizontal, CenterX + GapPx, CenterY - SegShort * 0.5f, SegLong, SegShort, U0 + ULen, V0, -ULen, VLen, Tint);
		// Arriba y abajo.
		DrawTexture(CrossHalfVertical, CenterX - SegShort * 0.5f, CenterY - GapPx - SegLong, SegShort, SegLong, V0, U0, VLen, ULen, Tint);
		DrawTexture(CrossHalfVertical, CenterX - SegShort * 0.5f, CenterY + GapPx, SegShort, SegLong, V0, U0 + ULen, VLen, -ULen, Tint);
		return;
	}

	const float Len = LineLength * UIScale;
	const float Thick = FMath::Max(LineThickness * UIScale, 1.f);
	FLinearColor Shadow(0.f, 0.f, 0.f, 0.5f * Alpha);

	auto Line = [&](float X, float Y, float W, float H)
	{
		DrawRect(Shadow, X + 1.f, Y + 1.f, W, H);
		DrawRect(Color, X, Y, W, H);
	};

	Line(CenterX - Thick * 0.5f, CenterY - GapPx - Len, Thick, Len); // arriba
	Line(CenterX - Thick * 0.5f, CenterY + GapPx, Thick, Len);       // abajo
	Line(CenterX - GapPx - Len, CenterY - Thick * 0.5f, Len, Thick); // izquierda
	Line(CenterX + GapPx, CenterY - Thick * 0.5f, Len, Thick);       // derecha
}

void AMW19HUD::DrawWeaponPickupPrompt(float CenterX, float CenterY, float UIScale)
{
	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	const AMW19WeaponPickup* Pickup = Character ? Character->GetFocusedPickup() : nullptr;
	if (!Pickup || !Pickup->WeaponData || !GEngine || Character->IsSwitchingWeapon())
	{
		return;
	}
	const UWeaponReceiverDataAsset* Data = Pickup->WeaponData;

	// Silueta del arma (hud_icon_weapon_*), centrada debajo de la retícula.
	float Y = CenterY + 105.f * UIScale;
	if (UTexture2D* Icon = Data->HUDIcon.Get())
	{
		const float W = 260.f * UIScale;
		const float H = W * Icon->GetSizeY() / FMath::Max(Icon->GetSizeX(), 1);
		DrawTexture(Icon, CenterX - W * 0.5f, Y, W, H, 0.f, 0.f, 1.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.92f));
		Y += H + 4.f * UIScale;
	}

	// "Mantén [F] para cambiar por M4" (o "para recoger" si hay un slot libre), con la misma tecla blanca del resto del HUD.
	const FString Before = TEXT("Mantén"), After = FString::Printf(TEXT("%s %s"), Character->HasEmptyWeaponSlot() ? TEXT("para recoger") : TEXT("para cambiar por"), *Data->WeaponName.ToString());
	constexpr float Cap = 14.f;
	const float Gap = 9.f * UIScale, KeyW = MeasureKey(EMW19Key::Use, 24.f, UIScale), BW = MeasureUIText(Before, Cap, UIScale), AW = MeasureUIText(After, Cap, UIScale);
	float X = CenterX - (BW + AW + KeyW + 2.f * Gap) * 0.5f;
	Y += 12.f * UIScale;
	const FLinearColor White = MW19UI::Col(238, 238, 236);
	DrawUIText(Before, X, Y, Cap, White, UIScale);
	X += BW + Gap;
	DrawKey(EMW19Key::Use, X, Y, 24.f, UIScale);
	DrawUIText(After, X + KeyW + Gap, Y, Cap, White, UIScale);
}

void AMW19HUD::DrawHitMarker(float CenterX, float CenterY, float UIScale)
{
	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	if (!Character || Character->HitMarkerType == EMW19HitMarker::None || !GetWorld() || !Canvas)
	{
		return;
	}
	const EMW19HitMarker Type = Character->HitMarkerType;
	const bool bKill = Type == EMW19HitMarker::Kill || Type == EMW19HitMarker::KillHeadshot;
	const bool bHead = Type == EMW19HitMarker::Headshot || Type == EMW19HitMarker::KillHeadshot;
	const float Duration = FMath::Max(bKill ? CVarHitMarkerKillTime.GetValueOnGameThread()
		: bHead ? CVarHitMarkerHeadTime.GetValueOnGameThread() : CVarHitMarkerTime.GetValueOnGameThread(), 0.05f);
	const float Age = GetWorld()->GetTimeSeconds() - Character->HitMarkerTime;
	if (Age < 0.f || Age >= Duration)
	{
		return;
	}
	// Ciclo medido cuadro a cuadro en el video de referencia (MWII, 1080p, 60 fps):
	//  - golpe: 100 % de opacidad en el cuadro 0, hueco grande (~25 px, trazos de ~17 px) con una micro-expansión en 30 ms;
	//  - se queda grande ~67 ms (la baja ~83 ms) y en ~55 ms se contrae a un hueco de ~8 px mientras baja a ~55 %;
	//  - queda chico y tenue, y se apaga al final de la duración (normal ~0,42 s; baja ~0,6 s). Cada impacto lo reinicia.
	const float Ms = Age * 1000.f;
	const float ExpandMs = FMath::Max(CVarHitMarkerExpandMs.GetValueOnGameThread(), 1.f);
	const float HoldMs = FMath::Max(bKill ? CVarHitMarkerKillHoldMs.GetValueOnGameThread() : CVarHitMarkerHoldMs.GetValueOnGameThread(), ExpandMs);
	const float ContractMs = FMath::Max(CVarHitMarkerContractMs.GetValueOnGameThread(), 1.f);
	const float GapStart = CVarHitMarkerGapStart.GetValueOnGameThread();
	const float GapEnd = CVarHitMarkerGapEnd.GetValueOnGameThread();
	const float DimAlpha = FMath::Clamp(CVarHitMarkerDimAlpha.GetValueOnGameThread(), 0.f, 1.f);
	float GapPx, Alpha;
	if (Ms < HoldMs)
	{
		const float E = Ms < ExpandMs ? 1.f - FMath::Square(1.f - Ms / ExpandMs) : 1.f - FMath::SmoothStep(ExpandMs, HoldMs, Ms);
		GapPx = GapStart + CVarHitMarkerExpandPx.GetValueOnGameThread() * E;
		Alpha = 1.f;
	}
	else
	{
		const float C = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Ms - HoldMs) / ContractMs, 0.f, 1.f));
		GapPx = FMath::Lerp(GapStart, GapEnd, C);
		const float FadeStart = (HoldMs + ContractMs) / 1000.f;
		const float F = FMath::Clamp((Age - FadeStart) / FMath::Max(Duration - FadeStart, 0.01f), 0.f, 1.f);
		Alpha = FMath::Lerp(1.f, DimAlpha, C) * (1.f - F * F); // el apagado final se acelera al terminar
	}
	// Baja: pulso de escala rápido del trazo (1,25 -> 1 en cg_hitmarkerKillPulseMs).
	const float PulseU = FMath::Clamp(Ms / FMath::Max(CVarHitMarkerKillPulseMs.GetValueOnGameThread(), 1.f), 0.f, 1.f);
	const float Pulse = bKill ? FMath::Lerp(CVarHitMarkerKillPulse.GetValueOnGameThread(), 1.f, 1.f - FMath::Square(1.f - PulseU)) : 1.f;
	const float S = UIScale * FMath::Max(CVarHitMarkerSize.GetValueOnGameThread(), 0.1f);
	const float Gap = GapPx * S;
	const float Len = CVarHitMarkerLen.GetValueOnGameThread() * S * Pulse;
	const float Thick = FMath::Max(CVarHitMarkerThick.GetValueOnGameThread() * S * Pulse, 1.f);
	const float Border = FMath::Max(UIScale, 1.f); // 1 px de borde a 1080p
	// Cabeza: la misma cruz a 45° en ámbar cálido, con un núcleo fino claro sobre el mismo eje (nada se abre hacia afuera).
	// Baja por la cabeza: cruz roja con el núcleo ámbar.
	const FLinearColor Red = FLinearColor(FColor(0xE6, 0x22, 0x22));
	const FLinearColor Amber = FLinearColor(FColor(0xFF, 0xB3, 0x30));
	const FLinearColor Main = bKill ? Red : bHead ? Amber : FLinearColor::White;
	const FLinearColor Core = bKill ? Amber : FLinearColor(FColor(0xFF, 0xF2, 0xD0));
	const FLinearColor Edge(0.f, 0.f, 0.f, 0.6f * Alpha);
	const FVector2D C(CenterX, CenterY);
	// Trazo en huso (puntas finas, ancho entero en el 30-70 % del largo, como el de MW) con un borde oscuro de 1 px
	// alrededor: no se pierde sobre el fogonazo ni paredes claras.
	auto Tri = [this](const FVector2D& P0, const FVector2D& P1, const FVector2D& P2, const FLinearColor& Col)
	{
		FCanvasTriangleItem T(P0, P1, P2, GWhiteTexture);
		T.SetColor(Col);
		T.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(T);
	};
	auto Spindle = [&](const FVector2D& A, const FVector2D& B, float HalfW, const FLinearColor& Col)
	{
		const FVector2D D = (B - A).GetSafeNormal(), P(-D.Y, D.X);
		const FVector2D M1 = FMath::Lerp(A, B, 0.3f), M2 = FMath::Lerp(A, B, 0.7f);
		const FVector2D L1 = M1 + P * HalfW, R1 = M1 - P * HalfW, L2 = M2 + P * HalfW, R2 = M2 - P * HalfW;
		Tri(A, L1, R1, Col);
		Tri(L1, L2, R2, Col);
		Tri(L1, R2, R1, Col);
		Tri(B, R2, L2, Col);
	};
	auto Stroke = [&](const FVector2D& A, const FVector2D& B, float W, FLinearColor Col)
	{
		const FVector2D D = (B - A).GetSafeNormal();
		Spindle(A - D * (Border * 1.5f), B + D * (Border * 1.5f), W * 0.5f + Border, Edge);
		Col.A = Alpha;
		Spindle(A, B, W * 0.5f, Col);
	};
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector2D N = FVector2D(i % 2 == 0 ? 1.f : -1.f, i < 2 ? 1.f : -1.f) * UE_INV_SQRT_2;
		Stroke(C + N * Gap, C + N * (Gap + Len), Thick, Main);
	}
	if (bHead && CVarHitMarkerHeadCore.GetValueOnGameThread() > 0.f)
	{
		// Segundo trazo fino paralelo exactamente sobre el eje de 45° de cada brazo (sin borde: va encima del trazo).
		const float CoreW = Thick * FMath::Clamp(CVarHitMarkerHeadCore.GetValueOnGameThread(), 0.f, 1.f);
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector2D N = FVector2D(i % 2 == 0 ? 1.f : -1.f, i < 2 ? 1.f : -1.f) * UE_INV_SQRT_2;
			FLinearColor Col = Core;
			Col.A = Alpha;
			Spindle(C + N * (Gap + Len * 0.12f), C + N * (Gap + Len * 0.88f), CoreW * 0.5f, Col);
		}
	}
}

// Polígono convexo con borde suavizado (~1 px): el canvas no tiene antialiasing y un trazo de 2 px a 45° salía dentado.
static void AddSmoothPoly(TArray<FCanvasUVTri>& Out, TConstArrayView<FVector2D> P, const FLinearColor& Col)
{
	const int32 N = P.Num();
	double Area = 0.;
	for (int32 i = 0; i < N; ++i) Area += FVector2D::CrossProduct(P[i], P[(i + 1) % N]);
	const double Sign = Area >= 0. ? 1. : -1.;
	TArray<FVector2D, TInlineAllocator<12>> In, Ex;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D D0 = (P[i] - P[(i + N - 1) % N]).GetSafeNormal(), D1 = (P[(i + 1) % N] - P[i]).GetSafeNormal();
		const FVector2D N0 = FVector2D(D0.Y, -D0.X) * Sign, N1 = FVector2D(D1.Y, -D1.X) * Sign;
		const FVector2D M = (N0 + N1) / FMath::Max(1. + (N0 | N1), 0.35); // inglete con tope en las puntas
		In.Add(P[i] - M * 0.5);
		Ex.Add(P[i] + M * 0.5);
	}
	FLinearColor Zero = Col;
	Zero.A = 0.f;
	auto Tri = [&Out](const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& CA, const FLinearColor& CB, const FLinearColor& CC)
	{
		FCanvasUVTri T;
		T.V0_Pos = A; T.V1_Pos = B; T.V2_Pos = C;
		T.V0_UV = T.V1_UV = T.V2_UV = FVector2D::ZeroVector;
		T.V0_Color = CA; T.V1_Color = CB; T.V2_Color = CC;
		Out.Add(T);
	};
	for (int32 i = 1; i + 1 < N; ++i) Tri(In[0], In[i], In[i + 1], Col, Col, Col);
	for (int32 i = 0; i < N; ++i)
	{
		const int32 j = (i + 1) % N;
		Tri(In[i], Ex[i], Ex[j], Col, Zero, Zero);
		Tri(In[i], Ex[j], In[j], Col, Zero, Col);
	}
}

// ---------------- Aviso de puntaje (MW19, medido en 2026-12-26 21-04-33, cuadros 3011-3120 y 4480-4570) ----------------
// Número: a +65 px de la mira y 58 px arriba; entra a x3,2 y en 6 cuadros baja a 17 px de alto; al asentarse le pasa un destello amarillo
// de ~130 px que se apaga en 0,25 s. Líneas: a +198 px, 14 px de alto, golpe de x1,45 en 7 cuadros; la segunda entra 0,5 s después, 24 px
// más abajo. Todo dura 1,25 s y se va en 0,15 s; cuando se va la primera línea, la de abajo sube a su lugar.
static UFont* FeedFont()
{
	static TStrongObjectPtr<UFont> Font;
	if (!Font.IsValid())
	{
		// DIN del sistema (Bahnschrift), la más parecida a la de MW19 sin incluir ninguna tipografía ajena en el proyecto.
		const FString Win = TEXT("C:/Windows/Fonts/bahnschrift.ttf"), Fallback = FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Bold.ttf");
		UFont* F = NewObject<UFont>(GetTransientPackage(), TEXT("MW19FeedFont"));
		F->FontCacheType = EFontCacheType::Runtime;
		const bool bWin = FPaths::FileExists(Win);
		F->CompositeFont.DefaultTypeface.AppendFont(TEXT("Default"), bWin ? Win : Fallback, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		// Bahnschrift es una fuente variable: FreeType elige la instancia con nombre en los 16 bits altos del índice (1 = Light, 5 = Bold).
		// Las del menú van sin ajuste a píxeles: con él, la letra chica queda desparramada.
		auto Named = [F, bWin, &Win](const TCHAR* Name, int32 Instance, const TCHAR* Roboto)
		{
			FTypefaceEntry& E = F->CompositeFont.DefaultTypeface.Fonts.AddDefaulted_GetRef();
			E.Name = Name;
			E.Font = FFontData(bWin ? Win : FPaths::EngineContentDir() / Roboto, EFontHinting::None, EFontLoadingPolicy::LazyLoad, bWin ? Instance << 16 : 0);
		};
		Named(TEXT("Light"), 1, TEXT("Slate/Fonts/Roboto-Light.ttf"));
		Named(TEXT("Regular"), 3, TEXT("Slate/Fonts/Roboto-Regular.ttf"));
		Named(TEXT("Medium"), 4, TEXT("Slate/Fonts/Roboto-Medium.ttf"));
		Named(TEXT("Bold"), 5, TEXT("Slate/Fonts/Roboto-Bold.ttf"));
		F->LegacyFontSize = 14;
		F->LegacyFontName = TEXT("Default");
		Font.Reset(F);
	}
	return Font.Get();
}

FSlateFontInfo AMW19HUD::UIFont(float CapPx, float UIScale, FName Face)
{
	FSlateFontInfo Font(FeedFont(), FMath::Max(CapPx * UIScale / 0.7f * 0.75f, 4.f), Face == TEXT("Default") ? FName(TEXT("Regular")) : Face);
	Font.LetterSpacing = CapPx > 18.f ? 40 : 14;
	return Font;
}

float AMW19HUD::MeasureUIText(const FString& Text, float CapPx, float UIScale, FName Face)
{
	return FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, UIFont(CapPx, UIScale, Face)).X : CapPx * UIScale * 0.86f * Text.Len();
}

float AMW19HUD::DrawUIText(const FString& Text, float X, float CenterY, float CapPx, const FLinearColor& Color, float UIScale, FName Face, float Align, float Shadow, float Wide) const
{
	if (!Canvas || Text.IsEmpty()) return 0.f;
	const float Em = CapPx * UIScale / 0.7f, Width = MeasureUIText(Text, CapPx, UIScale, Face) * Wide;
	const FSlateFontInfo Font = UIFont(CapPx, UIScale, Face);
	X -= Width * Align;
	for (int32 Pass = Shadow > 0.f ? 0 : 1; Pass < 2; ++Pass)
	{
		const float O = Pass == 0 ? FMath::Max(1.f, CapPx * 0.06f) * UIScale : 0.f;
		FCanvasTextItem Item(FVector2D(X + O, CenterY - Em * 0.6f + O), FText::FromString(Text), FeedFont(), Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, Shadow * Color.A) : Color);
		Item.SlateFontInfo = Font;
		Item.Scale = FVector2D(Wide, 1.f);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}
	return Width;
}

void AMW19HUD::DrawFeedText(const FString& Text, float X, float CenterY, float CapPx, float Alpha, float UIScale) const
{
	if (Alpha <= 0.01f || !Canvas) return;
	const float Em = CapPx * UIScale / 0.7f;   // alto de mayúscula de Bahnschrift = 0,7 em
	FSlateFontInfo Font(FeedFont(), FMath::Max(Em * 0.75f, 4.f), TEXT("Default")); // px -> puntos (96 ppp)
	Font.LetterSpacing = 35;
	const bool bNumber = Text.StartsWith(TEXT("+"));
	const FLinearColor Gold(bNumber ? FColor(232, 191, 52) : FColor(211, 176, 42));	// medianas del video: el número es más claro que las líneas
	const FVector2D Pos(X, CenterY - Em * 0.6f);
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		// sombra + dos pasadas corridas 0,5 px: engrosa el trazo (la de MW19 es seminegra)
		const FLinearColor Col = Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, 0.55f * Alpha) : Gold.CopyWithNewOpacity(Alpha);
		const FVector2D Off = Pass == 0 ? FVector2D(1.2f, 1.2f) * UIScale : FVector2D(Pass == 1 ? 0.f : 0.6f * UIScale, 0.f);
		FCanvasTextItem Item(Pos + Off, FText::FromString(Text), FeedFont(), Col);
		Item.SlateFontInfo = Font;
		Item.Scale = FVector2D(bNumber ? 1.24f : 1.13f, 1.f); // la de MW19 es más ancha
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}
}

void AMW19HUD::DrawScoreFeed(float CenterX, float CenterY, float UIScale)
{
	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	if (!Character || !GetWorld() || !Canvas || CVarScoreFeed.GetValueOnGameThread() == 0) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bHead = Character->HitMarkerType == EMW19HitMarker::KillHeadshot;
	constexpr float LineLife = 1.25f, Fade = 0.15f, SecondDelay = 0.5f, Late = 0.2f;
	if ((bHead || Character->HitMarkerType == EMW19HitMarker::Kill) && Character->HitMarkerTime > 0.f && Character->HitMarkerTime != FeedSeenKill)
	{
		FeedSeenKill = Character->HitMarkerTime;
		// En una partida los puntos y las medallas llegan con el aviso de la baja (MW19HUDMatch.cpp).
		if (!Match.IsValid())
		{
			FPendingScore& P = PendingScores.AddDefaulted_GetRef();
			P.At = Character->HitMarkerTime + Late;
			P.Points = FMath::RoundToInt(CVarScoreKill.GetValueOnGameThread());
			if (bHead) P.Lines.Add(TEXT("DISPARO A LA CABEZA"));
			P.Lines.Add(TEXT("ELIMINACIÓN"));
		}
	}
	while (PendingScores.Num() && PendingScores[0].At <= Now)
	{
		if (Now - FeedScoreTime > LineLife) { FeedScore = 0; FeedLines.Reset(); }
		FeedScore += PendingScores[0].Points;
		FeedScoreTime = Now;
		// Cada línea espera medio segundo detrás de la anterior.
		float At = Now;
		for (const FFeedLine& L : FeedLines) At = FMath::Max(At, L.Start + SecondDelay);
		for (const FString& L : PendingScores[0].Lines) { FeedLines.Add({ L, At }); At += SecondDelay; }
		PendingScores.RemoveAt(0);
	}
	const float X0 = CenterX + 65.f * UIScale, Y0 = CenterY - 57.5f * UIScale;
	const float T = Now - FeedScoreTime;
	if (FeedScore > 0 && T >= 0.f && T < LineLife + Fade)
	{
		const float A = FMath::Clamp(T / 0.1f, 0.f, 1.f);
		const float Scale = FMath::Lerp(3.2f, 1.f, FMath::Pow(A, 1.6f));
		const float Alpha = FMath::Lerp(0.5f, 1.f, FMath::Clamp(T / 0.067f, 0.f, 1.f)) * (1.f - FMath::Clamp((T - LineLife) / Fade, 0.f, 1.f));
		// Óvalo de luz detrás del número (medido cuadro a cuadro): 250 x 24 px con caída cos² en los dos ejes, aparece en 2 cuadros cuando
		// el número se asienta, aguanta 2 y se va en 12 (1 - t²). Está hecho de los mismos cuadraditos de 3 px que las fichas del menú.
		const float Up = FMath::Clamp((T - 0.083f) / 0.033f, 0.f, 1.f), Down = FMath::Clamp((T - 0.15f) / 0.2f, 0.f, 1.f), G = Up * (1.f - Down * Down);
		if (G > 0.01f)
		{
			const int32 GW = FMath::RoundToInt(250.f * UIScale), GH = FMath::RoundToInt(25.f * UIScale);
			UTexture2D* Tex = MW19UI::Glow(GW, GH, MW19UI::CellPx(UIScale), 0.38f, false, 1.f, 1.f, false);
			FCanvasTileItem Glow(FVector2D(FMath::RoundToInt(X0 + 38.f * UIScale - GW * 0.5f), FMath::RoundToInt(Y0 - GH * 0.5f)), Tex->GetResource(), FVector2D(GW, GH), MW19UI::Col(255, 220, 0, G));
			Glow.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Glow);
		}
		DrawFeedText(FString::Printf(TEXT("+%d"), FeedScore), X0 - 11.f * (Scale - 1.f) * UIScale, Y0, 17.f * Scale, Alpha, UIScale);
	}
	float Row = 0.f;
	for (int32 i = 0; i < FeedLines.Num(); ++i)
	{
		const float L = Now - FeedLines[i].Start;
		if (L < 0.f) continue;
		const float Gone = FMath::Clamp((L - LineLife) / Fade, 0.f, 1.f);
		if (Gone < 1.f)
		{
			const float P = L < 0.05f ? L / 0.05f : 1.f - FMath::Clamp((L - 0.067f) / 0.05f, 0.f, 1.f);
			DrawFeedText(FeedLines[i].Text, CenterX + 198.f * UIScale, Y0 - 1.5f * UIScale + Row * 24.f * UIScale, 14.f * (1.f + 0.45f * P), FMath::Clamp(L / 0.033f, 0.35f, 1.f) * (1.f - Gone), UIScale);
		}
		Row += 1.f - FMath::SmoothStep(LineLife + Fade, LineLife + Fade + 0.2f, L);
	}
	FeedLines.RemoveAll([Now](const FFeedLine& L) { return Now - L.Start > LineLife + Fade + 0.25f; });
}

void AMW19HUD::DrawHitMarkerMW19(float CenterX, float CenterY, float UIScale, float CrossGapPx)
{
	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	if (!Character || Character->HitMarkerType == EMW19HitMarker::None || !GetWorld() || !Canvas) return;
	const EMW19HitMarker Type = Character->HitMarkerType;
	const bool bKill = Type == EMW19HitMarker::Kill || Type == EMW19HitMarker::KillHeadshot;
	const bool bHead = Type == EMW19HitMarker::Headshot || Type == EMW19HitMarker::KillHeadshot;
	const float Age = GetWorld()->GetTimeSeconds() - Character->HitMarkerTime;
	const float Life = bKill ? 0.35f : 0.30f, FadeAt = bKill ? 0.22f : 0.20f;
	if (Age < 0.f || Age >= Life) return;
	const float Ms = Age * 1000.f;
	const float Size = UIScale * FMath::Max(CVarHitMarkerSize.GetValueOnGameThread(), 0.1f);
	const float CrossGap = FMath::Min(CrossGapPx / FMath::Max(UIScale, 0.01f), 60.f); // px a 1080p; 0 en ADS

	const float Pop = bKill ? 17.f * FMath::Exp(-Ms / 58.f) : 14.5f * FMath::Exp(-Ms / 95.f);
	const float Grow = FMath::Exp(-Ms / 21.f); // tamaño extra del golpe: se va en 3 cuadros
	const float Gap = (CVarHM19Rest.GetValueOnGameThread() + CVarHM19Spread.GetValueOnGameThread() * CrossGap + Pop) * Size;
	const float Len = (CVarHM19Len.GetValueOnGameThread() + (bKill ? 8.7f : 4.f) * Grow) * Size;
	const float Wide = FMath::Max((bKill ? 3.2f + 1.5f * Grow : bHead ? 2.7f + 1.2f * Grow : 2.2f + 1.2f * Grow) * Size, 1.2f);
	const float Hold = bKill ? 0.62f : 0.8f;
	const float Alpha = FMath::Lerp(Hold, 1.f, Grow) * (1.f - FMath::Clamp((Age - FadeAt) / (Life - FadeAt), 0.f, 1.f));
	const float TailW = FMath::Clamp((Ms - 15.f) / 35.f, 0.f, 1.f) * (1.f - FMath::Clamp((Ms - 100.f) / 50.f, 0.f, 1.f));
	const float Tail = FMath::Max(CVarHM19Tail.GetValueOnGameThread(), 0.f) * CrossGap * TailW * Size;

	const FLinearColor Red(FColor(0xE8, 0x40, 0x28)), Amber(FColor(0xFF, 0xB3, 0x30));
	FLinearColor Main = bKill ? Red : bHead ? Amber : FLinearColor(FColor(0xF2, 0xF0, 0xEE));
	Main.A = Alpha;
	TArray<FCanvasUVTri> Tris;
	const FVector2D C(CenterX, CenterY);
	// Trazo a lo largo de N: romo adentro (esquinas apenas matadas) y en punta afuera.
	auto Arm = [&](const FVector2D& N, float R0, float R1, float HalfW, const FLinearColor& Col)
	{
		const FVector2D P(-N.Y, N.X);
		const float L = R1 - R0;
		const FVector2D Pts[] = { C + N * R0 - P * HalfW * 0.7f, C + N * (R0 + L * 0.06f) - P * HalfW, C + N * (R0 + L * 0.72f) - P * HalfW, C + N * R1,
			C + N * (R0 + L * 0.72f) + P * HalfW, C + N * (R0 + L * 0.06f) + P * HalfW, C + N * R0 + P * HalfW * 0.7f };
		AddSmoothPoly(Tris, Pts, Col);
	};
	const FLinearColor Edge(0.f, 0.f, 0.f, 0.32f * Alpha);
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector2D N = FVector2D(i % 2 == 0 ? 1.f : -1.f, i < 2 ? 1.f : -1.f) * UE_INV_SQRT_2;
		const FVector2D P(-N.Y, N.X);
		if (Tail > 1.f)
		{
			FLinearColor T = Main;
			T.A *= 0.75f;
			const float H = FMath::Max(0.5f * Size, 0.5f), A = Gap + Len * 0.8f, B = Gap + Len + Tail;
			const FVector2D Pts[] = { C + N * A - P * H, C + N * B - P * H, C + N * B + P * H, C + N * A + P * H };
			AddSmoothPoly(Tris, Pts, T);
		}
		Arm(N, Gap - 0.8f * Size, Gap + Len + 1.2f * Size, Wide * 0.5f + 0.8f * Size, Edge);
		Arm(N, Gap, Gap + Len, Wide * 0.5f, Main);
		if (bHead && CVarHitMarkerHeadCore.GetValueOnGameThread() > 0.f)
		{
			FLinearColor Core = bKill ? Amber : FLinearColor(FColor(0xFF, 0xF2, 0xD0));
			Core.A = Alpha;
			Arm(N, Gap + Len * 0.12f, Gap + Len * 0.8f, Wide * 0.5f * FMath::Clamp(CVarHitMarkerHeadCore.GetValueOnGameThread(), 0.f, 1.f), Core);
		}
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}
