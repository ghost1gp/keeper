// MW19HUDDamage.cpp
// Lo que se ve al recibir daño y al morir: sangre y viñeta según la vida, golpe, venas de las puertas de la muerte, arco rojo de dirección,
// tinte rojo de la muerte, tarjeta del que te mató, tabla de atacantes y cuenta para reaparecer.
// Medidas de 1920 x 1080: videos 2026-12-26 21-04-33 (MW19) y 2026-12-09 01-00-02 (MWII, el arco y la tabla). Ver Docs/LIFE.md.
#include "MW19HUD.h"
#include "MW19Match.h"
#include "MW19UIPaint.h"
#include "MW19Character.h"
#include "MW19Combat.h"
#include "MW19TargetDummy.h"
#include "WeaponReceiverDataAsset.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarPainOverlay(TEXT("cg_painOverlay"), 1, TEXT("1 = sangre, viñeta y venas al perder vida; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarDamageArc(TEXT("cg_damageArc"), 1, TEXT("1 = arco rojo hacia donde vino el daño; 0 = no."), ECVF_Default);

FString AMW19HUD::NameOf(const AActor* A)
{
	if (!A) return FString();
	if (A->IsA<AMW19TargetDummy>()) return TEXT("Maniquí");
	const APawn* P = Cast<APawn>(A);
	const FString N = P && P->GetPlayerState() ? P->GetPlayerState()->GetPlayerName() : FString();
	return N.IsEmpty() ? TEXT("Enemigo") : N;
}

void AMW19HUD::DrawFullscreen(const TCHAR* Texture, float Alpha) const
{
	if (Alpha > 0.004f) MW19UI::Tile(*Canvas, MW19UI::Load(*(FString(TEXT("/Game/_main/ui/pain/")) + Texture)), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(1.f, 1.f, 1.f, FMath::Min(Alpha, 1.f)));
}

void AMW19HUD::DrawPain()
{
	const AMW19Character* C = Cast<AMW19Character>(GetOwningPawn());
	if (!C || !GetWorld() || CVarPainOverlay.GetValueOnGameThread() == 0) return;
	const float Now = GetWorld()->GetTimeSeconds(), Pain = C->GetPainView();
	// Manchas en los bordes desde los primeros tiros y oscurecido con poca vida.
	DrawFullscreen(TEXT("ui_player_pain_damage_overlay"), 0.9f * FMath::SmoothStep(0.25f, 0.85f, Pain));
	DrawFullscreen(TEXT("ui_player_pain_blood_overlay"), FMath::SmoothStep(0.04f, 0.6f, Pain));
	// Puertas de la muerte: venas que laten (~1,1 por segundo, golpe rápido y caída lenta).
	const float Door = FMath::Clamp((Pain - 0.4f) / 0.4f, 0.f, 1.f);
	if (Door > 0.f)
	{
		const float Beat = FMath::Pow(1.f - FMath::Frac(Now * 1.1f), 2.2f);
		DrawFullscreen(TEXT("ui_player_pain_deathsdoor_pulse_overlay"), Door * (0.16f + 0.2f * Beat));
	}
	// Golpe: un destello de ~0,2 s, más fuerte con más daño.
	const float Hit = Now - C->LastPainTime;
	if (Hit >= 0.f && Hit < 0.35f) DrawFullscreen(TEXT("ui_player_pain_impact_overlay"), FMath::Clamp(C->LastPainAmount / 50.f, 0.25f, 1.f) * 0.75f * FMath::Exp(-Hit / 0.09f));
}

void AMW19HUD::DrawDamageArcs(float CenterX, float CenterY, float UIScale) const
{
	const AMW19Character* C = Cast<AMW19Character>(GetOwningPawn());
	const APlayerController* PC = GetOwningPlayerController();
	if (!C || !PC || !PC->PlayerCameraManager || !GetWorld() || CVarDamageArc.GetValueOnGameThread() == 0) return;
	const float Now = GetWorld()->GetTimeSeconds(), CamYaw = PC->PlayerCameraManager->GetCameraRotation().Yaw;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	TArray<FCanvasUVTri> Tris;
	for (const FMW19DamageMark& M : C->GetDamageMarks())
	{
		// Aparece en dos cuadros, aguanta 3,2 s y se va en 1 s.
		const float Age = Now - M.Time, Life = FMath::Clamp(Age / 0.033f, 0.f, 1.f) * (1.f - FMath::Clamp((Age - 3.2f) / 1.f, 0.f, 1.f));
		if (Life <= 0.f) continue;
		// Medialuna de ±23° a 376 px de la mira: 19 px en el medio y en punta a los costados; afuera nítida, adentro difusa y con sombra.
		const float Mid = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(CamYaw, (M.Source - Eye).Rotation().Yaw)), Half = FMath::DegreesToRadians(23.f);
		constexpr int32 Steps = 36, Rings = 5;
		const FLinearColor Red = MW19UI::Col(158, 24, 24), Dark = MW19UI::Col(24, 6, 6);
		struct FRim { FVector2D P[Rings]; FLinearColor K[Rings]; } Prev;
		for (int32 i = 0; i <= Steps; ++i)
		{
			const float U = 2.f * i / Steps - 1.f, A = Mid + U * Half, W = 1.f - U * U, Thick = 1.f + 18.f * W, Fade = FMath::SmoothStep(0.05f, 0.7f, W) * 0.86f * Life;
			const FVector2D Dir(FMath::Sin(A), -FMath::Cos(A)), O(CenterX, CenterY);
			const float R[Rings] = { 377.6f, 375.4f, 376.f - Thick * 0.5f, 376.f - Thick, 376.f - Thick - 8.f }, K[Rings] = { 0.f, Fade, Fade * 0.9f, Fade * 0.4f, 0.f };
			FRim Rim;
			for (int32 k = 0; k < Rings; ++k) { Rim.P[k] = O + Dir * (R[k] * UIScale); Rim.K[k] = (k < 3 ? Red : Dark).CopyWithNewOpacity(K[k]); }
			if (i > 0)
			{
				for (int32 k = 0; k + 1 < Rings; ++k)
				{
					FCanvasUVTri T;
					T.V0_UV = T.V1_UV = T.V2_UV = FVector2D::ZeroVector;
					T.V0_Pos = Prev.P[k]; T.V1_Pos = Rim.P[k]; T.V2_Pos = Rim.P[k + 1];
					T.V0_Color = Prev.K[k]; T.V1_Color = Rim.K[k]; T.V2_Color = Rim.K[k + 1];
					Tris.Add(T);
					T.V1_Pos = Rim.P[k + 1]; T.V2_Pos = Prev.P[k + 1];
					T.V1_Color = Rim.K[k + 1]; T.V2_Color = Prev.K[k + 1];
					Tris.Add(T);
				}
			}
			Prev = Rim;
		}
	}
	if (Tris.Num() == 0) return;
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

int32 AMW19HUD::CardOf(const AActor* A)
{
	const APawn* P = Cast<APawn>(A);
	const AMW19PlayerState* S = P ? P->GetPlayerState<AMW19PlayerState>() : nullptr;
	return S ? S->Card : 0;
}

void AMW19HUD::DrawEmblemAndCard(int32 Card, float X, float Y, float K, float Alpha, float Show) const
{
	const FLinearColor Bone = MW19UI::Col(226, 224, 218, Alpha), Red = MW19UI::Col(224, 36, 48, Alpha);
	const float CX = X + 91.f * K, W = 360.f * K, H = 90.f * K;
	// De a cuadraditos de 18 px, en desorden: así entran las tarjetas de los carteles de MW19.
	auto Scatter = [&](UTexture2D* T, float PX, float PY, float PW, float PH, const FLinearColor& C)
	{
		if (Show >= 1.f) { MW19UI::Tile(*Canvas, T, PX, PY, PW, PH, C); return; }
		if (!T || !T->GetResource()) return;
		const int32 NX = FMath::Max(1, FMath::RoundToInt(PW / (18.f * K))), NY = FMath::Max(1, FMath::RoundToInt(PH / (18.f * K)));
		for (int32 j = 0; j < NY; ++j)
		{
			for (int32 i = 0; i < NX; ++i)
			{
				if (FMath::Frac(FMath::Abs(FMath::Sin(i * 12.9898f + j * 78.233f + PX * 0.01f)) * 43758.547f) > Show) continue;
				FCanvasTileItem I(FVector2D(PX + PW * i / NX, PY + PH * j / NY), T->GetResource(), FVector2D(PW / NX, PH / NY), FVector2D(float(i) / NX, float(j) / NY), FVector2D(float(i + 1) / NX, float(j + 1) / NY), C);
				I.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(I);
			}
		}
	};
	Scatter(MW19UI::Load(TEXT("/Game/_main/ui/match/icon_skull_large")), X + 14.f * K, Y, 58.f * K, 58.f * K, Bone);
	for (int32 i = 0; i < 2 && Show > 0.5f; ++i)
	{
		const float Top = Y + (53.f + 12.f * i) * K, Mid = X + 43.f * K, T = 8.f * K, D = 15.f * K, Half = 21.f * K;
		for (const float Side : { -1.f, 1.f })
		{
			MW19UI::Tri(*Canvas, { Mid + Side * Half, Top }, { Mid, Top + D }, { Mid, Top + D + T }, Bone);
			MW19UI::Tri(*Canvas, { Mid + Side * Half, Top }, { Mid, Top + D + T }, { Mid + Side * Half, Top + T }, Bone);
		}
	}
	UTexture2D* Pic = Card > 0 ? MW19UI::Load(*FString::Printf(TEXT("/Game/_main/ui/cards/ui_playercard_%03d"), Card)) : nullptr;
	if (Pic) { Scatter(Pic, CX, Y, W, H, FLinearColor(1.f, 1.f, 1.f, Alpha)); return; }
	// La blanca y roja, de fábrica.
	Scatter(MW19UI::White(), CX, Y, W, H, MW19UI::Col(240, 239, 236, Alpha));
	if (Show < 1.f) return;
	MW19UI::Tri(*Canvas, { CX + 148.f * K, Y }, { CX + W, Y }, { CX + W, Y + 28.f * K }, Red);
	MW19UI::Tri(*Canvas, { CX, Y + 65.f * K }, { CX, Y + H }, { CX + 190.f * K, Y + H }, Red);
}

void AMW19HUD::DrawCard(const FString& Title, const FString& Name, int32 Card, float CenterX, float UIScale, float Alpha, float Left, float Zoom) const
{
	// Panel de 520 px con el nombre, la calavera con galones y la tarjeta. Crece alrededor de (960, 999).
	const float S = UIScale, K = S * Zoom;
	auto X = [&](float Px) { return CenterX + (Left + Px - 960.f) * K; };
	auto Y = [&](float Py) { return 999.f * S + (Py - 999.f) * K; };
	MW19UI::Rect(*Canvas, X(0.f), Y(936.f), 520.f * K, 130.f * K, FLinearColor(0.f, 0.f, 0.f, 0.3f * Alpha));
	DrawUIText(Title, CenterX, 921.5f * S, 17.f, MW19UI::Col(232, 230, 224, Alpha), S, TEXT("Default"), 0.5f, 0.6f);
	DrawUIText(Name, X(6.f), Y(956.5f), 11.f * Zoom, MW19UI::Col(224, 224, 218, Alpha), S);
	DrawEmblemAndCard(Card, X(7.f), Y(970.f), K, Alpha);
}

void AMW19HUD::DrawAttackers(const FMW19KillInfo& K, float UIScale, float Alpha) const
{
	if (!K.Killer || Alpha <= 0.01f) return;
	const float S = UIScale, R = Canvas->ClipX - 1920.f * S;
	const FLinearColor White = MW19UI::Col(232, 232, 228, Alpha), Red = MW19UI::Col(206, 52, 44, Alpha);
	DrawUIText(FString::Printf(TEXT("ATACANTES: %d"), FMath::Max<int32>(K.Attackers, 1)), R + 1484.f * S, 287.f * S, 9.f, White, S, TEXT("Default"), 0.f, 0.5f, 1.1f);
	DrawUIText(TEXT("DAÑO"), R + 1762.f * S, 287.f * S, 9.f, White, S, TEXT("Default"), 1.f, 0.5f, 1.1f);
	DrawUIText(TEXT("IMPACTOS"), R + 1776.f * S, 287.f * S, 9.f, White, S, TEXT("Default"), 0.f, 0.5f, 1.1f);
	MW19UI::Rect(*Canvas, R + 1770.f * S, 281.f * S, FMath::Max(1.f, S), 12.f * S, White.CopyWithNewOpacity(0.6f * Alpha));
	MW19UI::Rect(*Canvas, R + 1470.f * S, 299.f * S, 350.f * S, 21.f * S, FLinearColor(0.f, 0.f, 0.f, 0.45f * Alpha));
	MW19UI::Tile(*Canvas, MW19UI::Diamond(), R + 1473.f * S, 303.f * S, 13.f * S, 13.f * S, Red);
	DrawUIText(NameOf(K.Killer), R + 1490.f * S, 309.5f * S, 10.f, Red, S);
	if (UTexture2D* Icon = KillIcon(K.Weapon, K.Kind)) MW19UI::Tile(*Canvas, Icon, R + 1645.f * S, 300.f * S, 40.f * S, 40.f * S * Icon->GetSizeY() / FMath::Max(Icon->GetSizeX(), 1), White);
	DrawUIText(FString::FromInt(K.Damage), R + 1762.f * S, 309.5f * S, 10.f, White, S, TEXT("Default"), 1.f);
	DrawUIText(FString::FromInt(K.Hits), R + 1776.f * S, 309.5f * S, 10.f, White, S);
}

UTexture2D* AMW19HUD::KillIcon(const UObject* Weapon, EMW19DamageKind Kind)
{
	if (const UMW19EquipmentDataAsset* E = Cast<UMW19EquipmentDataAsset>(Weapon)) return E->Icon.Get(); // también el cuchillo arrojadizo
	const UWeaponReceiverDataAsset* W = Cast<UWeaponReceiverDataAsset>(Weapon);
	if (Kind == EMW19DamageKind::Melee && (!W || !W->IsMelee())) return MW19UI::Load(TEXT("/Game/_main/ui/match/hud_icon_weapon_melee")); // culatazo
	return W ? W->HUDIcon.Get() : nullptr;
}

// De la muerte a la reaparición se pasa por negro: se cierra en 0,1 s, queda 0,3 s y abre en 0,33 s (video 2026-12-26 21-04-33, 112,55-113,30 s).
void AMW19HUD::DrawSpawnFade()
{
	const AMW19Character* C = Cast<AMW19Character>(GetOwningPawn());
	if (!C) return;
	float Black = 1.f - FMath::Clamp((GetWorld()->GetTimeSeconds() - C->SpawnFadeStart - 0.3f) / 0.33f, 0.f, 1.f);
	if (C->IsDead()) Black = C->IsMatchOver() ? 0.f : 1.f - FMath::Clamp((C->RespawnDelay - C->GetDeathTime()) / 0.1f, 0.f, 1.f);
	if (Black > 0.f) MW19UI::Rect(*Canvas, 0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.f, 0.f, 0.f, Black));
}

void AMW19HUD::DrawDeath(float CenterX, float CenterY, float UIScale)
{
	const AMW19Character* C = Cast<AMW19Character>(GetOwningPawn());
	if (!C || !C->IsDead()) return;
	const float S = UIScale, T = C->GetDeathTime();
	const FMW19KillInfo& K = C->GetDeathInfo().Kill;
	const bool bFirst = C->IsDeathFirstPerson();
	if (bFirst)
	{
		// Gotas en los bordes toda la vista y tinte rojo parejo que se va en 0,2 s.
		DrawFullscreen(TEXT("ui_player_death_overlay"), 0.8f);
		if (T < 0.2f) MW19UI::Rect(*Canvas, 0.f, 0.f, Canvas->ClipX, Canvas->ClipY, MW19UI::Col(74, 0, 0, 0.84f * (1.f - FMath::Pow(T / 0.2f, 1.5f))));
		DeathCutTime = GetWorld()->GetTimeSeconds();
	}
	const float Cut = GetWorld()->GetTimeSeconds() - DeathCutTime;
	if (!bFirst && Cut < 0.2f)
	{
		// Corte a la cámara de atrás: destello gris con la rejilla de puntos.
		const float A = 1.f - Cut / 0.2f;
		MW19UI::Rect(*Canvas, 0.f, 0.f, Canvas->ClipX, Canvas->ClipY, MW19UI::Col(138, 138, 138, A));
		MW19UI::Dots(*Canvas, 0.f, 0.f, Canvas->ClipX, Canvas->ClipY, S, 0.25f * A);
	}
	if (K.Killer)
	{
		DrawCard(TEXT("Ejecutor"), NameOf(K.Killer), CardOf(K.Killer), CenterX, S, FMath::Clamp(T / 0.05f, 0.f, 1.f));
		if (K.Killer != C) DrawAttackers(K, S, 1.f);
	}
	// Cuenta para reaparecer (caja azul de puntos) y la tecla para no esperar.
	if (!bFirst)
	{
		const float Left = FMath::Max(C->RespawnDelay - T, 0.f), Y0 = K.Killer ? 776.f : 903.f, X0 = CenterX - 115.f * S;
		MW19UI::Rect(*Canvas, X0, Y0 * S, 230.f * S, 78.f * S, MW19UI::Col(12, 74, 116, 0.86f));
		MW19UI::Dots(*Canvas, X0, Y0 * S, 230.f * S, 78.f * S, S, 0.3f);
		const FLinearColor Line = MW19UI::Col(150, 190, 214, 0.6f);
		const float P = FMath::Max(1.f, S);
		MW19UI::Rect(*Canvas, X0, Y0 * S, 230.f * S, P, Line);
		MW19UI::Rect(*Canvas, X0, (Y0 + 77.f) * S, 230.f * S, P, Line);
		MW19UI::Rect(*Canvas, X0, Y0 * S, P, 78.f * S, Line);
		MW19UI::Rect(*Canvas, X0 + 229.f * S, Y0 * S, P, 78.f * S, Line);
		DrawUIText(TEXT("Reaparición en:"), CenterX, (Y0 + 21.f) * S, 15.f, MW19UI::Col(226, 232, 236), S, TEXT("Light"), 0.5f, 0.4f);
		DrawUIText(FString::Printf(TEXT("0:%04.1f"), Left), CenterX, (Y0 + 57.f) * S, 19.f, MW19UI::Col(240, 243, 245), S, TEXT("Default"), 0.5f, 0.4f);
	}
	if (C->CanSkipRespawn())
	{
		const float Y = (bFirst || !K.Killer ? 868.f : 744.f) * S;
		const FString Before = TEXT("Pulsa"), After = TEXT("para reaparecer");
		const float BW = MeasureUIText(Before, 13.f, S), AW = MeasureUIText(After, 13.f, S), KW = 25.f * S, G = 8.f * S, X = CenterX - (BW + AW + KW + 2.f * G) * 0.5f;
		DrawUIText(Before, X, Y, 13.f, MW19UI::Col(236, 236, 234), S);
		MW19UI::Tile(*Canvas, MW19UI::KeyCap(), X + BW + G, Y - 11.f * S, KW, 22.f * S, FLinearColor::White);
		DrawUIText(TEXT("F"), X + BW + G + KW * 0.5f, Y, 11.5f, MW19UI::Col(18, 18, 20), S, TEXT("Medium"), 0.5f, 0.f);
		DrawUIText(After, X + BW + KW + 2.f * G, Y, 13.f, MW19UI::Col(236, 236, 234), S);
	}
}
