// MW19HUDStatus.cpp
// Lo que el HUD muestra siempre, con las medidas del video 2026-12-26 21-04-33 (1080p): brújula arriba, arma y munición abajo a la derecha,
// aviso de recarga bajo la mira y nombre del enemigo que se está mirando. Ver Docs/HUD.md.
#include "MW19HUD.h"
#include "MW19Keys.h"
#include "MW19Match.h"
#include "MW19UIPaint.h"
#include "MW19Character.h"
#include "MW19CameraComponent.h"
#include "MW19TargetDummy.h"
#include "MW19WeaponComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "keeper.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Camera/PlayerCameraManager.h"

static TAutoConsoleVariable<int32> CVarCompass(TEXT("cg_compass"), 1, TEXT("1 = brújula de MW19 arriba (rumbo y nombre del lugar); 0 = no."), ECVF_Default);
static TAutoConsoleVariable<float> CVarNorthYaw(TEXT("cg_northYaw"), -90.f, TEXT("Giro del mundo (yaw) que apunta al norte de la brújula."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarEnemyNames(TEXT("cg_enemyNames"), 1, TEXT("1 = nombre del enemigo que está bajo la mira, con su rombo rojo; 0 = no."), ECVF_Default);

namespace
{
	using MW19UI::Col;

	using MW19UI::Bar;
	using MW19UI::Diamond;
	using MW19UI::Tile;

	const TCHAR* Cardinal(int32 Deg)
	{
		static const TCHAR* Names[8] = { TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SO"), TEXT("O"), TEXT("NO") };
		return Deg % 45 ? nullptr : Names[(Deg / 45) % 8];
	}
	/** Nombre que va debajo de la brújula. Los mapas no traen zonas con nombre: va el del lugar entero. */
	FString PlaceName(const UWorld& W)
	{
		const FString M = W.GetMapName();
		if (M.Contains(TEXT("L_Frontend"))) return TEXT("CAMPO DE TIRO");
		if (M.Contains(TEXT("mp_br_tut"))) return TEXT("ARMISTICE");
		if (M.Contains(TEXT("mp_shipment"))) return TEXT("SHIPMENT");
		if (M.Contains(TEXT("mp_m_king"))) return TEXT("KING");
		if (M.Contains(TEXT("mp_killhouse"))) return TEXT("KILLHOUSE");
		return FString();
	}
}

void AMW19HUD::DrawCompass(float CenterX, float UIScale) const
{
	const APlayerController* PC = GetOwningPlayerController();
	if (CVarCompass.GetValueOnGameThread() == 0 || !PC || !PC->PlayerCameraManager || !GetWorld()) return;
	const float S = UIScale, Heading = FRotator::ClampAxis(PC->PlayerCameraManager->GetCameraRotation().Yaw - CVarNorthYaw.GetValueOnGameThread());

	// La cinta es un cilindro visto de frente: x = 470 sen(0,5185 d). Se apaga hacia las puntas y detrás del rumbo del medio.
	for (int32 Deg = 0; Deg < 360; Deg += 15)
	{
		const float D = FMath::FindDeltaAngleDegrees(Heading, static_cast<float>(Deg));
		if (FMath::Abs(D) > 95.f) continue;
		const float X = 470.f * FMath::Sin(FMath::DegreesToRadians(D * 0.5185f)), AX = FMath::Abs(X), Far = FMath::Clamp((AX - 91.f) / 226.f, 0.f, 1.f);
		const float A = FMath::SmoothStep(60.f, 90.f, AX) * (1.f - FMath::SmoothStep(215.f, 355.f, AX));
		if (A <= 0.01f) continue;
		const TCHAR* Name = Cardinal(Deg);
		Bar(*Canvas, CenterX + (X - 1.5f) * S, 20.f * S, 3.f * S, FMath::Lerp(11.f, 9.f, Far) * S, Col(222, 222, 218, 0.9f * A), S);
		DrawUIText(Name ? FString(Name) : FString::FromInt(Deg), CenterX + X * S, FMath::Lerp(42.5f, 38.7f, Far) * S, FMath::Lerp(Name ? 13.5f : 12.4f, 9.4f, Far), Name ? Col(240, 240, 238, A) : Col(198, 198, 194, A), S, Name ? TEXT("Default") : TEXT("Light"), 0.5f, 0.5f, 1.2f);
	}
	for (int32 i = -1; i <= 1; i += 2) Bar(*Canvas, CenterX + (i * 41.f - 1.f) * S, 26.f * S, 2.f * S, 29.f * S, Col(236, 234, 230), S);
	const int32 Near = FMath::RoundToInt(Heading / 45.f) * 45;
	const FLinearColor Orange = Col(236, 164, 72);
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Heading, static_cast<float>(Near))) < 11.25f) DrawUIText(Cardinal(Near % 360), CenterX, 41.5f * S, 21.f, Orange, S, TEXT("Medium"), 0.5f);
	else DrawUIText(FString::FromInt(FMath::RoundToInt(Heading) % 360), CenterX, 41.2f * S, 17.5f, Orange, S, TEXT("Medium"), 0.5f, 0.5f, 1.15f);
	const FString Place = PlaceName(*GetWorld());
	if (!Place.IsEmpty()) DrawUIText(Place, CenterX, 68.f * S, 12.6f, Orange, S, TEXT("Default"), 0.5f, 0.5f, 1.14f);
}

// Cada enemigo que dispara es un rombo rojo sobre la brújula: salta a 40 px, se asienta en 24 a los 0,18 s y sigue mientras siga disparando
// (video 2026-12-26 21-04-33, 49,58-50,18 s). Cuánto queda después del último tiro no se ve en el video: acá, un segundo.
void AMW19HUD::DrawCompassShots(float CenterX, float UIScale)
{
	const APlayerController* PC = GetOwningPlayerController();
	const APawn* Me = GetOwningPawn();
	if (CVarCompass.GetValueOnGameThread() == 0 || !PC || !PC->PlayerCameraManager || !Me) return;
	const float S = UIScale, Now = GetWorld()->GetTimeSeconds(), Yaw = PC->PlayerCameraManager->GetCameraRotation().Yaw;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		const AMW19Character* E = *It;
		if (E == Me || E->IsDead() || !AMW19GameState::AreEnemies(Me, E)) { CompassShots.Remove(E); continue; }
		const uint8 Fire = E->GetTPAnimState().FireCount;
		FCompassShot* F = CompassShots.Find(E);
		if (!F) { F = &CompassShots.Add(E); F->Fire = Fire; }
		if (F->Fire != Fire)
		{
			F->Fire = Fire;
			if (Now - F->Last > 1.5f) F->Since = Now;
			F->Last = Now;
		}
		const FVector To = E->GetActorLocation() - Eye;
		const float A = 1.f - FMath::Clamp((Now - F->Last - 1.f) / 0.5f, 0.f, 1.f), D = FMath::FindDeltaAngleDegrees(Yaw, static_cast<float>(To.Rotation().Yaw));
		if (A <= 0.f || To.Size2D() > 9000.f || FMath::Abs(D) > 95.f) continue;
		static const float At[] = { 0.f, 0.017f, 0.05f, 0.083f, 0.117f, 0.15f, 0.184f }, Px[] = { 23.f, 28.f, 36.f, 40.f, 38.f, 30.f, 24.f };
		const float T = Now - F->Since;
		float Size = 24.f;
		for (int32 i = 1; i < 7; ++i) if (T < At[i]) { Size = FMath::Lerp(Px[i - 1], Px[i], (T - At[i - 1]) / (At[i] - At[i - 1])); break; }
		const float X = CenterX + 470.f * FMath::Sin(FMath::DegreesToRadians(D * 0.5185f)) * S, Y = 17.f * S;
		auto Mark = [&](float Side, const FLinearColor& K) { const float W = Side * S * 48.f / 44.f; Tile(*Canvas, Diamond(), X - W * 0.5f, Y - W * 0.5f, W, W, K); };
		Mark(Size + 1.5f, FLinearColor(0.f, 0.f, 0.f, 0.35f * A));
		if (Size > 24.5f) Mark(Size, Col(126, 26, 20, 0.85f * A));		// el borde oscuro del salto
		Mark(FMath::Min(Size, 24.f + (Size - 24.f) * 0.45f), Col(253, 25, 20, A));
	}
}

bool AMW19HUD::IsRoundKey(const FString& Label) { return Label.Len() == 1 && MW19Keys::UsingPad(); }

float AMW19HUD::MeasureKey(EMW19Key Key, float H, float UIScale) { return MeasureKey(MW19Keys::Label(Key), H, UIScale); }
float AMW19HUD::DrawKey(EMW19Key Key, float X, float CenterY, float H, float UIScale, float Alpha, float Align) const { return DrawKey(MW19Keys::Label(Key), X, CenterY, H, UIScale, Alpha, Align); }

float AMW19HUD::MeasureKey(const FString& Label, float H, float UIScale)
{
	if (Label.Len() <= 1) return (IsRoundKey(Label) ? H : FMath::RoundToFloat(H * 1.09f)) * UIScale;
	return MeasureUIText(Label, H * 0.42f, UIScale, TEXT("Medium")) + H * 0.7f * UIScale;
}

float AMW19HUD::DrawKey(const FString& Label, float X, float CenterY, float H, float UIScale, float Alpha, float Align) const
{
	const float W = MeasureKey(Label, H, UIScale), Tall = H * UIScale;
	X -= W * Align;
	if (IsRoundKey(Label)) Tile(*Canvas, MW19UI::Disc(), X, CenterY - Tall * 0.5f, W, Tall, FLinearColor(1.f, 1.f, 1.f, Alpha));
	else MW19UI::Cap(*Canvas, X, CenterY - Tall * 0.5f, W, Tall, FLinearColor(1.f, 1.f, 1.f, Alpha));
	DrawUIText(Label, X + W * 0.5f, CenterY, H * (Label.Len() > 1 ? 0.42f : 0.5f), Col(18, 18, 20, Alpha), UIScale, TEXT("Medium"), 0.5f, 0.f, Label.Len() > 1 ? 1.f : 1.08f);
	return W;
}

void AMW19HUD::DrawAmmo(float UIScale)
{
	const AMW19Character* Character = Cast<AMW19Character>(GetOwningPawn());
	const UMW19WeaponComponent* Weapon = Character ? Character->WeaponComponent.Get() : nullptr;
	const UWeaponReceiverDataAsset* Data = Character ? Character->GetActiveWeaponData() : nullptr;
	if (!Data || !Weapon) return;
	const float S = UIScale, RX = Canvas->ClipX - 1920.f * S;		// las medidas son de 1920 x 1080 y cuelgan del borde derecho
	const int32 Mag = Weapon->GetAmmoInMagazine(), Reserve = Weapon->GetReserveAmmo();
	const bool bLow = Mag <= FMath::CeilToInt(FMath::Max(Weapon->GetMagazineCapacity(), 1) * 0.3f);

	// Silueta: 150 x 75 centrada en (1569, 988).
	if (UTexture2D* Icon = Data->HUDIcon.Get())
	{
		const float W = 150.f * S, H = W * Icon->GetSizeY() / FMath::Max(Icon->GetSizeX(), 1), X = RX + 1569.f * S - W * 0.5f, Y = 988.5f * S - H * 0.5f;
		Tile(*Canvas, Icon, X + S, Y + S, W, H, FLinearColor(0.f, 0.f, 0.f, 0.4f));
		Tile(*Canvas, Icon, X, Y, W, H, Col(226, 225, 223, 0.94f));
	}
	if (Data->IsMelee()) return; // cuchillo y puños: solo la silueta
	// Cargador (26 px, negrita) y reserva (18 px, fina) contra x = 1748. Rojo cuando queda poco.
	DrawUIText(FString::FromInt(Mag), RX + 1748.f * S, 974.f * S, 26.f, bLow ? Col(218, 84, 48) : Col(236, 233, 228), S, TEXT("Bold"), 1.f, 0.5f, 1.2f);
	DrawUIText(FString::FromInt(Reserve), RX + 1748.f * S, 1004.f * S, 18.f, Reserve > 0 ? Col(222, 220, 216, 0.72f) : Col(200, 58, 40), S, TEXT("Light"), 1.f, 0.4f, 1.1f);

	// Modo de disparo: su tecla, cuatro balas (ráfaga) y una (tiro a tiro); el elegido va blanco y subrayado.
	DrawKey(EMW19Key::FireMode, RX + 1556.f * S - MeasureKey(EMW19Key::FireMode, 24.f, S), 1037.f * S, 24.f, S);
	const bool bSemi = Weapon->IsSemiAuto();
	const FLinearColor On = FLinearColor::White, Off = Col(205, 203, 200, 0.6f);
	for (int32 i = 0; i < 4; ++i) Bar(*Canvas, RX + 1583.f * S, (1028.f + i * 5.4f) * S, 10.f * S, 3.1f * S, bSemi ? Off : On, S);
	Bar(*Canvas, RX + 1614.f * S, 1036.2f * S, 13.f * S, 4.f * S, bSemi ? On : Off, S);
	Bar(*Canvas, RX + (bSemi ? 1608.f : 1575.f) * S, 1053.f * S, 25.f * S, 1.5f * S, On, S);

	// "R RECARGAR" (o la tecla que tenga) bajo la mira cuando queda poco en el cargador; sin reserva, el aviso amarillo (video 2026-12-26 21-04-33:
	// mayúsculas de 15 px centradas en 961, 634). El rojo del cargador vacío no está en ninguna captura.
	if (bLow && Reserve <= 0)
	{
		DrawUIText(Mag > 0 ? TEXT("POCA MUNICIÓN") : TEXT("SIN MUNICIÓN"), Canvas->ClipX * 0.5f + S, Canvas->ClipY * 0.5f + 94.f * S, 15.f, Mag > 0 ? Col(226, 204, 52) : Col(218, 84, 48), S, TEXT("Default"), 0.5f, 0.6f, 1.03f);
	}
	else if (bLow && Reserve > 0 && !Weapon->IsReloading() && !Character->IsSwitchingWeapon())
	{
		const float CX = Canvas->ClipX * 0.5f, CY = Canvas->ClipY * 0.5f + 94.5f * S;
		DrawKey(EMW19Key::Reload, CX - 76.f * S - MeasureKey(EMW19Key::Reload, 22.f, S), CY, 22.f, S);
		DrawUIText(TEXT("RECARGAR"), CX - 68.f * S, CY, 13.f, Col(238, 238, 236), S, TEXT("Default"), 0.f, 0.5f);
	}
}

void AMW19HUD::DrawEnemyName(float CenterX, float CenterY, float UIScale)
{
	const APlayerController* PC = GetOwningPlayerController();
	const APawn* Pawn = GetOwningPawn();
	if (CVarEnemyNames.GetValueOnGameThread() == 0 || !PC || !Pawn || !PC->PlayerCameraManager || !GetWorld()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector From = PC->PlayerCameraManager->GetCameraLocation();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19EnemyName), false, Pawn);
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, From + PC->PlayerCameraManager->GetCameraRotation().Vector() * 6000.f, ECC_GameTraceChannel1, Q) && Hit.GetActor())
	{
		const AMW19TargetDummy* Dummy = Cast<AMW19TargetDummy>(Hit.GetActor());
		const AMW19Character* Other = Cast<AMW19Character>(Hit.GetActor());
		// Los compañeros llevan su nombre siempre (MW19HUDMatch.cpp).
		if ((Dummy && !Dummy->IsDown() && Dummy->ShowsName()) || (Other && !Other->IsDead() && AMW19GameState::AreEnemies(Pawn, Other))) { NamedEnemy = Hit.GetActor(); NamedTime = Now; }
	}
	const AActor* Enemy = NamedEnemy.Get();
	const float A = 1.f - FMath::Clamp((Now - NamedTime - 0.1f) / 0.25f, 0.f, 1.f);
	if (!Enemy || A <= 0.01f) return;
	const AMW19TargetDummy* Dummy = Cast<AMW19TargetDummy>(Enemy);
	const AMW19Character* Other = Cast<AMW19Character>(Enemy);
	if ((Dummy && Dummy->IsDown()) || (Other && Other->IsDead())) return;
	const USkeletalMeshComponent* Body = Dummy ? Dummy->Body.Get() : Other->GetMesh();
	const FVector Scr = Canvas->Project(Body->GetSocketLocation(TEXT("j_head")) + FVector(0.f, 0.f, 24.f));
	if (Scr.Z <= 0.f) return;
	const FString Name = Dummy ? FString(TEXT("Maniquí")) : (Other->GetPlayerState() ? Other->GetPlayerState()->GetPlayerName() : FString(TEXT("Enemigo")));
	const float S = UIScale, W = MeasureUIText(Name, 12.f, S, TEXT("Light")) * 1.12f, X = Scr.X - (W + 22.f * S) * 0.5f, Y = Scr.Y - 10.f * S;
	Tile(*Canvas, Diamond(), X, Y - 9.f * S, 18.f * S, 18.f * S, Col(206, 32, 28, A));
	DrawUIText(Name, X + 23.f * S, Y, 12.f, Col(204, 34, 30, A), S, TEXT("Light"), 0.f, 0.5f, 1.12f);
}
