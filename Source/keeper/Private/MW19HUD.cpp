// MW19HUD.cpp
#include "MW19HUD.h"
#include "MW19Character.h"
#include "MW19CameraComponent.h"
#include "MW19WeaponComponent.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19MovementComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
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

void AMW19HUD::BeginPlay()
{
	Super::BeginPlay();
	if (!CrossHalfHorizontal)
	{
		CrossHalfHorizontal = LoadObject<UTexture2D>(nullptr, TEXT("/Game/_main/ui/hud/hud_icon_cross_half.hud_icon_cross_half"));
	}
	if (!CrossHalfVertical)
	{
		CrossHalfVertical = LoadObject<UTexture2D>(nullptr, TEXT("/Game/_main/ui/hud/hud_icon_cross_half_vertical.hud_icon_cross_half_vertical"));
	}
}

void AMW19HUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}

	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.5f;
	const float UIScale = Canvas->ClipY / 1080.f;

	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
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
	const bool bReloading = (Weapon && Weapon->IsReloading()) || (ArmsAnim && ArmsAnim->CurrentAction == EMW19WeaponAction::Inspect);
	// Corriendo y en el slide MW19 esconde las rayas y deja solo el punto (Call of Duty 2026-11-27 00-10-11, 4,5-5,3 s).
	const UMW19MovementComponent* Move = Character ? Character->GetMW19Movement() : nullptr;
	const bool bSprintOrSlide = Move && (Move->GetMovementState() == EMW19MovementState::Sprinting || Move->GetMovementState() == EMW19MovementState::Sliding);
	const float CrosshairAlpha = (bReloading || bSprintOrSlide) ? 0.f : FMath::Clamp(1.f - ADSAlpha * 2.f, 0.f, 1.f);
	if (CrosshairAlpha > 0.f)
	{
		DrawCrosshair(CenterX, CenterY, UIScale, GapPx, CrosshairAlpha);
	}

	// Punto central: solo en cadera (Ghost 2026-11-29: en ADS no); se desvanece al apuntar, como la cruz.
	const float DotAlpha = FMath::Clamp(1.f - ADSAlpha * 2.f, 0.f, 1.f);
	if (bShowCenterDot && DotAlpha > 0.f)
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

	DrawWeaponPickupPrompt(CenterX, CenterY, UIScale);

	if (CVarHitMarkers.GetValueOnGameThread() != 0)
	{
		DrawHitMarker(CenterX, CenterY, UIScale);
	}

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
		const float SegShort = 4.f * TextureSegmentScale * UIScale;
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

void AMW19HUD::DrawAmmo(float UIScale)
{
	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	const UMW19WeaponComponent* Weapon = Character ? Character->WeaponComponent.Get() : nullptr;
	if (!Weapon || !GEngine)
	{
		return;
	}

	UFont* BigFont = GEngine->GetLargeFont();
	UFont* SmallFont = GEngine->GetMediumFont();

	const FString MagText = FString::FromInt(Weapon->GetAmmoInMagazine());
	const FString ReserveText = FString::FromInt(Weapon->GetReserveAmmo());

	const float Margin = 60.f * UIScale;
	const float BigScale = 2.2f * UIScale;
	const float SmallScale = 1.4f * UIScale;

	float MagW, MagH, ResW, ResH;
	GetTextSize(MagText, MagW, MagH, BigFont, BigScale);
	GetTextSize(ReserveText, ResW, ResH, SmallFont, SmallScale);

	const float BaseY = Canvas->ClipY - Margin;
	const float ResX = Canvas->ClipX - Margin - ResW;
	const float MagX = ResX - 12.f * UIScale - MagW;

	// Cargador bajo (<= 30%) en rojo, como aviso.
	const int32 Cap = FMath::Max(Weapon->GetMagazineCapacity(), 1);
	const bool bLow = Weapon->GetAmmoInMagazine() <= FMath::CeilToInt(Cap * 0.3f);
	const FLinearColor MagColor = bLow ? FLinearColor(1.f, 0.3f, 0.25f, 1.f) : FLinearColor::White;

	DrawText(MagText, FLinearColor(0.f, 0.f, 0.f, 0.5f), MagX + 2.f, BaseY - MagH + 2.f, BigFont, BigScale);
	DrawText(MagText, MagColor, MagX, BaseY - MagH, BigFont, BigScale);
	DrawText(ReserveText, FLinearColor(0.f, 0.f, 0.f, 0.5f), ResX + 2.f, BaseY - ResH + 2.f, SmallFont, SmallScale);
	DrawText(ReserveText, FLinearColor(1.f, 1.f, 1.f, 0.7f), ResX, BaseY - ResH, SmallFont, SmallScale);

	if (Weapon->IsReloading())
	{
		const FString R = TEXT("RECARGANDO");
		float RW, RH;
		GetTextSize(R, RW, RH, SmallFont, 1.2f * UIScale);
		DrawText(R, FLinearColor(1.f, 1.f, 1.f, 0.85f), Canvas->ClipX * 0.5f - RW * 0.5f, Canvas->ClipY * 0.5f + 60.f * UIScale, SmallFont, 1.2f * UIScale);
	}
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

	// "Mantén [F] para cambiar por M4" (o "para recoger" si hay un slot libre). La tecla va en un recuadro.
	UFont* Font = GEngine->GetMediumFont();
	const float Scale = 1.5f * UIScale;
	const FString Before = TEXT("Mantén");
	const FString Key = TEXT("F");
	const FString After = FString::Printf(TEXT("%s %s"), Character->HasEmptyWeaponSlot() ? TEXT("para recoger") : TEXT("para cambiar por"),
		*Data->WeaponName.ToString());
	float BW, BH, KW, KH, AW, AH;
	GetTextSize(Before, BW, BH, Font, Scale);
	GetTextSize(Key, KW, KH, Font, Scale);
	GetTextSize(After, AW, AH, Font, Scale);
	const float Space = 9.f * UIScale;
	const float BoxPad = 7.f * UIScale;
	const float BoxW = KW + BoxPad * 2.f;
	const float BoxH = KH + 2.f * UIScale;
	const float Total = BW + Space + BoxW + Space + AW;
	float X = CenterX - Total * 0.5f;
	const FLinearColor TextColor(1.f, 1.f, 1.f, 0.95f);
	const FLinearColor Shadow(0.f, 0.f, 0.f, 0.6f);

	DrawText(Before, Shadow, X + 1.5f, Y + 1.5f, Font, Scale);
	DrawText(Before, TextColor, X, Y, Font, Scale);
	X += BW + Space;

	// Recuadro de la tecla: fondo oscuro y borde claro.
	const float BoxY = Y - 1.f * UIScale;
	const float B = FMath::Max(1.5f * UIScale, 1.f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), X, BoxY, BoxW, BoxH);
	DrawRect(TextColor, X, BoxY, BoxW, B);
	DrawRect(TextColor, X, BoxY + BoxH - B, BoxW, B);
	DrawRect(TextColor, X, BoxY, B, BoxH);
	DrawRect(TextColor, X + BoxW - B, BoxY, B, BoxH);
	DrawText(Key, TextColor, X + BoxPad, Y, Font, Scale);
	X += BoxW + Space;

	DrawText(After, Shadow, X + 1.5f, Y + 1.5f, Font, Scale);
	DrawText(After, TextColor, X, Y, Font, Scale);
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
