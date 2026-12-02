// MW19HUD.cpp
#include "MW19HUD.h"
#include "MW19Character.h"
#include "MW19CameraComponent.h"
#include "MW19WeaponComponent.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19MovementComponent.h"
#include "Engine/Canvas.h"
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
