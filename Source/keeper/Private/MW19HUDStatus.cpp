// MW19HUDStatus.cpp
// Lo que el HUD muestra siempre, con las medidas del video 2026-12-26 21-04-33 (1080p): brújula arriba, arma y munición abajo a la derecha,
// aviso de recarga bajo la mira y nombre del enemigo que se está mirando. Ver Docs/HUD.md.
#include "MW19HUD.h"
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

	void Tile(UCanvas& C, UTexture2D* T, float X, float Y, float W, float H, const FLinearColor& K)
	{
		if (!T || !T->GetResource() || K.A <= 0.003f) return;
		FCanvasTileItem I(FVector2D(X, Y), T->GetResource(), FVector2D(W, H), K);
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	}
	/** Rectángulo con su sombra fina, como todo el HUD de MW19. */
	void Bar(UCanvas& C, float X, float Y, float W, float H, const FLinearColor& K, float S)
	{
		const float O = FMath::Max(1.f, S);
		Tile(C, MW19UI::White(), X + O, Y + O, W, H, FLinearColor(0.f, 0.f, 0.f, 0.45f * K.A));
		Tile(C, MW19UI::White(), X, Y, W, H, K);
	}
	UTexture2D* Diamond()
	{
		static TStrongObjectPtr<UTexture2D> T(MW19UI::Make(48, 48, TF_Bilinear, TA_Clamp, false, [](int32 x, int32 y) { return 22.f - FMath::Abs(x - 23.5f) - FMath::Abs(y - 23.5f); }));
		return T.Get();
	}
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
	// Cargador (26 px, negrita) y reserva (18 px, fina) contra x = 1748. Rojo cuando queda poco.
	DrawUIText(FString::FromInt(Mag), RX + 1748.f * S, 974.f * S, 26.f, bLow ? Col(218, 84, 48) : Col(236, 233, 228), S, TEXT("Bold"), 1.f, 0.5f, 1.2f);
	DrawUIText(FString::FromInt(Reserve), RX + 1748.f * S, 1004.f * S, 18.f, Reserve > 0 ? Col(222, 220, 216, 0.72f) : Col(200, 58, 40), S, TEXT("Light"), 1.f, 0.4f, 1.1f);

	// Modo de disparo: tecla B, cuatro balas (ráfaga) y una (tiro a tiro); el elegido va blanco y subrayado.
	Tile(*Canvas, MW19UI::KeyCap(), RX + 1529.f * S, 1025.f * S, 27.f * S, 24.f * S, FLinearColor::White);
	DrawUIText(TEXT("B"), RX + 1542.5f * S, 1037.f * S, 12.f, Col(18, 18, 20), S, TEXT("Default"), 0.5f, 0.f, 1.15f);
	const bool bSemi = Weapon->IsSemiAuto();
	const FLinearColor On = FLinearColor::White, Off = Col(205, 203, 200, 0.6f);
	for (int32 i = 0; i < 4; ++i) Bar(*Canvas, RX + 1583.f * S, (1028.f + i * 5.4f) * S, 10.f * S, 3.1f * S, bSemi ? Off : On, S);
	Bar(*Canvas, RX + 1614.f * S, 1036.2f * S, 13.f * S, 4.f * S, bSemi ? On : Off, S);
	Bar(*Canvas, RX + (bSemi ? 1608.f : 1575.f) * S, 1053.f * S, 25.f * S, 1.5f * S, On, S);

	// "R RECARGAR" bajo la mira cuando queda poco en el cargador.
	if (bLow && Reserve > 0 && !Weapon->IsReloading() && !Character->IsSwitchingWeapon())
	{
		const float CX = Canvas->ClipX * 0.5f, CY = Canvas->ClipY * 0.5f + 94.5f * S;
		Tile(*Canvas, MW19UI::KeyCap(), CX - 99.f * S, CY - 11.f * S, 23.f * S, 22.f * S, FLinearColor::White);
		DrawUIText(TEXT("R"), CX - 87.5f * S, CY, 11.5f, Col(18, 18, 20), S, TEXT("Medium"), 0.5f, 0.f);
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
		if ((Dummy && !Dummy->IsDown()) || (Other && !Other->IsDead())) { NamedEnemy = Hit.GetActor(); NamedTime = Now; }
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
