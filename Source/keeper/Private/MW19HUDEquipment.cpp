// MW19HUDEquipment.cpp
// Letal y táctica abajo a la derecha, aviso de granada viva alrededor de la mira y círculo de la mecha mientras se cocina.
// Medidas del video 2026-12-26 22-41-39 (1080p, 145-148 s). Ver Docs/HUD.md.
#include "MW19HUD.h"
#include "MW19UIPaint.h"
#include "MW19Character.h"
#include "MW19Equipment.h"
#include "MW19Grenade.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

static TAutoConsoleVariable<int32> CVarGrenadeIcon(TEXT("cg_grenadeIndicator"), 1, TEXT("1 = aviso rojo de granada viva cerca, como en MW19; 0 = no."), ECVF_Default);

namespace
{
	/** Textura cuadrada centrada en (X, Y) y girada. */
	void SpunTile(UCanvas& C, UTexture2D* T, float X, float Y, float Side, float Deg, const FLinearColor& K)
	{
		if (!T || !T->GetResource() || K.A <= 0.003f) return;
		FCanvasTileItem I(FVector2D(X - Side * 0.5f, Y - Side * 0.5f), T->GetResource(), FVector2D(Side, Side), K);
		I.BlendMode = SE_BLEND_Translucent;
		I.PivotPoint = FVector2D(0.5f, 0.5f);
		I.Rotation = FRotator(0.f, Deg, 0.f);
		C.DrawItem(I);
	}
}

void AMW19HUD::DrawEquipment(float UIScale) const
{
	const AMW19Character* C = Cast<AMW19Character>(GetOwningPawn());
	if (!C) return;
	const float S = UIScale, RX = Canvas->ClipX - 1920.f * S;
	// Las teclas solo al aparecer: MW19 no las muestra y MWII sí (y hay que aprenderlas).
	const float Keys = 1.f - FMath::SmoothStep(5.5f, 6.5f, C->GetGameTimeSinceCreation());
	struct FSlot { EMW19EquipmentSlot Slot; float Icon, Count; const TCHAR* Key; };
	for (const FSlot& E : { FSlot{ EMW19EquipmentSlot::Tactical, 1776.3f, 1797.5f, TEXT("Q") }, FSlot{ EMW19EquipmentSlot::Lethal, 1849.f, 1870.f, TEXT("G") } })
	{
		const UMW19EquipmentDataAsset* D = C->GetEquipment(E.Slot);
		UTexture2D* Icon = D ? D->Icon.Get() : nullptr;
		if (!Icon) continue;
		const int32 N = C->GetEquipmentCount(E.Slot);
		if (N <= 0)
		{
			// Gastada: el icono queda oscuro, un poco más grande y corrido, sin número.
			const float Side = 40.f * S;
			MW19UI::Tile(*Canvas, Icon, RX + (E.Icon + 8.4f) * S - Side * 0.5f, 984.f * S - Side * 0.5f, Side, Side, MW19UI::Col(52, 52, 56, 0.9f));
			continue;
		}
		const float Side = 35.5f * S, X = RX + E.Icon * S - Side * 0.5f, Y = 984.f * S - Side * 0.5f;
		MW19UI::Tile(*Canvas, Icon, X + S, Y + S, Side, Side, FLinearColor(0.f, 0.f, 0.f, 0.4f));
		MW19UI::Tile(*Canvas, Icon, X, Y, Side, Side, MW19UI::Col(226, 225, 223, 0.94f));
		DrawUIText(FString::FromInt(N), RX + E.Count * S, 986.3f * S, 16.f, MW19UI::Col(236, 233, 228), S, TEXT("Light"), 0.f, 0.5f, 1.1f);
		if (Keys > 0.01f)
		{
			MW19UI::Tile(*Canvas, MW19UI::KeyCap(), RX + (E.Icon - 12.f) * S, 1026.f * S, 24.f * S, 22.f * S, FLinearColor(1.f, 1.f, 1.f, Keys));
			DrawUIText(E.Key, RX + E.Icon * S, 1037.f * S, 11.5f, MW19UI::Col(18, 18, 20, Keys), S, TEXT("Default"), 0.5f, 0.f, 1.1f);
		}
	}
}

void AMW19HUD::DrawGrenadeWarning(float CenterX, float CenterY, float UIScale) const
{
	const APlayerController* PC = GetOwningPlayerController();
	if (CVarGrenadeIcon.GetValueOnGameThread() == 0 || !PC || !PC->PlayerCameraManager || !GetWorld()) return;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const float S = UIScale, Yaw = PC->PlayerCameraManager->GetCameraRotation().Yaw;
	// Late 1,7 veces por segundo y se queda un rato arriba de cada latido.
	const float A = FMath::Clamp(0.3f + 1.55f * (0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 1.7f * UE_TWO_PI)), 0.f, 1.f);
	for (TActorIterator<AMW19Grenade> It(GetWorld()); It; ++It)
	{
		const UMW19EquipmentDataAsset* D = It->IsDanger() ? It->GetItem() : nullptr;
		if (!D) continue;
		const FVector To = It->GetSimLocation() - Eye;
		if (To.Size() > D->DamageRadius || FMath::Abs(To.Z + 80.f) > 300.f) continue;
		const float Deg = To.Size2D() > 15.f ? FMath::FindDeltaAngleDegrees(Yaw, float(To.Rotation().Yaw)) : 0.f;
		const FVector2D Out(FMath::Sin(FMath::DegreesToRadians(Deg)), -FMath::Cos(FMath::DegreesToRadians(Deg)));
		const FLinearColor Red = MW19UI::Col(232, 14, 16, A), Dark(0.f, 0.f, 0.f, 0.35f * A);
		const float X = CenterX + float(Out.X) * 112.5f * S, Y = CenterY + float(Out.Y) * 112.5f * S;
		SpunTile(*Canvas, D->Icon.Get(), X + S, Y + S, 55.f * S, 0.f, Dark);
		SpunTile(*Canvas, D->Icon.Get(), X, Y, 55.f * S, 0.f, Red);
		SpunTile(*Canvas, MW19UI::Load(TEXT("/Game/_main/ui/match/hud_icon_grenade_direction_indicator")), CenterX + float(Out.X) * 153.5f * S, CenterY + float(Out.Y) * 153.5f * S, 20.6f * S, Deg, Red);
	}
}

void AMW19HUD::DrawCook(float CenterX, float CenterY, float UIScale) const
{
	const AMW19Character* C = Cast<AMW19Character>(GetOwningPawn());
	const float Cook = C ? C->GetCookFraction() : -1.f;
	if (Cook < 0.f) return;
	// Aro de cuatro cuartos: se apagan uno por uno en el sentido del reloj; el último es rojo.
	const float Side = 128.f * UIScale, Q = Cook * 4.f;
	SpunTile(*Canvas, MW19UI::Load(TEXT("/Game/_main/ui/match/hud_grenade_cook_full")), CenterX, CenterY, Side, 0.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
	for (int32 i = 0; i < 4; ++i)
	{
		const float Gone = Q - (i + 1);	// en cuartos: positivo = ya se apagó
		const FLinearColor K = i == 3 && Q >= 3.f ? MW19UI::Col(232, 30, 22) : FLinearColor::White;
		if (Gone < 0.f) SpunTile(*Canvas, MW19UI::Load(TEXT("/Game/_main/ui/match/hud_grenade_cook_qtr")), CenterX, CenterY, Side, 90.f * i, K.CopyWithNewOpacity(0.92f));
		else SpunTile(*Canvas, MW19UI::Load(TEXT("/Game/_main/ui/match/hud_grenade_cook_glow")), CenterX, CenterY, Side, 90.f * i, K.CopyWithNewOpacity(FMath::Clamp(1.f - Gone / 0.35f, 0.f, 1.f)));
	}
}
