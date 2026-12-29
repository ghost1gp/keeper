// MW19FrontendSheet.cpp
// La ficha de números de un arma, un cuchillo o una granada, con la forma de la tarjeta de estadísticas que mandó Ghost: a la izquierda el daño
// por zona del cuerpo y a la derecha los paneles. Todo sale de los Data Assets, con las piezas montadas y contra el arma de fábrica.
#include "MW19Frontend.h"
#include "MW19Equipment.h"
#include "MW19FrontendShared.h"
#include "MW19MenuPaint.h"
#include "MW19Melee.h"
#include "MW19WeaponActor.h"
#include "WeaponPartDataAsset.h"
#include "WeaponReceiverDataAsset.h"
#include "Engine/World.h"

using namespace MW19Menu;

namespace MW19Sheet
{
	struct FRow { FString Name, Value; float Now = 0.f, Factory = 0.f; bool bMoreIsBetter = true; };
	struct FGroup { FString Name; TArray<FRow> Rows; };

	/** Lugar de cada zona en la lámina del cuerpo (4 x 2 celdas) y del punto que la señala, en fracción de la celda. */
	struct FZone { EWeaponHitZone Zone; FVector2D Mark; float LineY; };
	static const FZone Zones[8] = {
		{ EWeaponHitZone::Head, { 0.500, 0.070 }, 0.070f }, { EWeaponHitZone::Neck, { 0.500, 0.161 }, 0.161f }, { EWeaponHitZone::UpperTorso, { 0.500, 0.228 }, 0.228f }, { EWeaponHitZone::LowerTorso, { 0.500, 0.342 }, 0.342f },
		{ EWeaponHitZone::UpperArms, { 0.750, 0.285 }, 0.285f }, { EWeaponHitZone::LowerArms, { 0.790, 0.410 }, 0.410f }, { EWeaponHitZone::UpperLegs, { 0.610, 0.590 }, 0.590f }, { EWeaponHitZone::LowerLegs, { 0.610, 0.790 }, 0.790f } };

	/** Decimales con coma. */
	static FString Num(float V, int32 Digits = 0, const TCHAR* Unit = TEXT(""))
	{
		const FString T = Digits == 0 ? FString::Printf(TEXT("%.0f"), V) : Digits == 1 ? FString::Printf(TEXT("%.1f"), V) : FString::Printf(TEXT("%.2f"), V);
		return T.Replace(TEXT("."), TEXT(",")) + Unit;
	}

	static void GunGroups(const FWeaponAggregatedStats& A, const FWeaponAggregatedStats& F, TArray<FGroup>& Out)
	{
		auto Row = [](FGroup& G, const FString& Name, float Now, float Factory, bool bMore, int32 Digits, const TCHAR* Unit) { if (Now > 0.f) G.Rows.Add({ Name, Num(Now, Digits, Unit), Now, Factory, bMore }); };
		const FWeaponBaseStats &S = A.Full, &B = F.Full;
		FGroup& Fire = Out.AddDefaulted_GetRef();
		Fire.Name = TEXT("POTENCIA DE FUEGO");
		for (int32 i = 0; i < S.DamageRanges.Num(); ++i)
		{
			const FWeaponDamageRangeBracket& R = S.DamageRanges[i];
			const FString Where = i + 1 < S.DamageRanges.Num() ? FString::Printf(TEXT("Daño de %s a %s m"), *Num(R.StartMeters), *Num(S.DamageRanges[i + 1].StartMeters)) : FString::Printf(TEXT("Daño a más de %s m"), *Num(R.StartMeters));
			Fire.Rows.Add({ Where, Num(R.Damage), i ? R.StartMeters : 0.f, i && B.DamageRanges.IsValidIndex(i) ? B.DamageRanges[i].StartMeters : 0.f, true });
		}
		Row(Fire, TEXT("Cadencia"), A.RoundsPerMinute, F.RoundsPerMinute, true, 0, TEXT(" rpm"));
		if (S.DamageRanges.Num() && A.RoundsPerMinute > 0.f)
		{
			// Al pecho y de cerca, contra 100 de vida: la primera bala sale en el instante cero.
			const int32 Shots = FMath::CeilToInt(100.f / FMath::Max(S.DamageRanges[0].Damage * S.HitZoneMultipliers.UpperTorso, 1.f));
			Fire.Rows.Add({ TEXT("Tiempo para eliminar"), FString::Printf(TEXT("%s  (%d balas)"), *Num((Shots - 1) * 60000.f / A.RoundsPerMinute, 0, TEXT(" ms")), Shots), 0.f, 0.f, false });
		}
		Row(Fire, TEXT("Velocidad de la bala"), S.BulletVelocity, B.BulletVelocity, true, 0, TEXT(" m/s"));
		Row(Fire, TEXT("Cargador"), A.MagazineCapacity, F.MagazineCapacity, true, 0, TEXT(" balas"));

		FGroup& Aim = Out.AddDefaulted_GetRef();
		Aim.Name = TEXT("PRECISIÓN");
		Row(Aim, TEXT("Dispersión de pie"), S.Spread.StandingDeg * A.SpreadMultiplier, B.Spread.StandingDeg * F.SpreadMultiplier, false, 1, TEXT("°"));
		Row(Aim, TEXT("Dispersión agachado"), S.Spread.Resolve(S.Spread.CrouchedDeg) * A.SpreadMultiplier, B.Spread.Resolve(B.Spread.CrouchedDeg) * F.SpreadMultiplier, false, 1, TEXT("°"));
		Row(Aim, TEXT("Dispersión cuerpo a tierra"), S.Spread.Resolve(S.Spread.ProneDeg) * A.SpreadMultiplier, B.Spread.Resolve(B.Spread.ProneDeg) * F.SpreadMultiplier, false, 1, TEXT("°"));
		Row(Aim, TEXT("Retroceso"), S.Recoil.RecoilDegPerSecond * A.RecoilMultiplier, B.Recoil.RecoilDegPerSecond * F.RecoilMultiplier, false, 1, TEXT(" °/s"));

		FGroup& Move = Out.AddDefaulted_GetRef();
		Move.Name = TEXT("MOVILIDAD");
		const float M = A.MovementSpeedMultiplier, N = F.MovementSpeedMultiplier;
		Row(Move, TEXT("Velocidad al caminar"), S.Mobility.MoveSpeed * M, B.Mobility.MoveSpeed * N, true, 2, TEXT(" m/s"));
		Row(Move, TEXT("Velocidad agachado"), S.Mobility.CrouchSpeed * M, B.Mobility.CrouchSpeed * N, true, 2, TEXT(" m/s"));
		Row(Move, TEXT("Velocidad al correr"), S.Mobility.SprintSpeed * M, B.Mobility.SprintSpeed * N, true, 2, TEXT(" m/s"));
		Row(Move, TEXT("Velocidad al apuntar"), S.Mobility.ADSMoveSpeed * M, B.Mobility.ADSMoveSpeed * N, true, 2, TEXT(" m/s"));

		FGroup& Hand = Out.AddDefaulted_GetRef();
		Hand.Name = TEXT("MANEJO");
		Row(Hand, TEXT("Tiempo para apuntar"), S.Handling.ADSTimeMs, B.Handling.ADSTimeMs, false, 0, TEXT(" ms"));
		Row(Hand, TEXT("Del sprint al disparo"), S.Handling.SprintToFireMs, B.Handling.SprintToFireMs, false, 0, TEXT(" ms"));
		Row(Hand, TEXT("Recarga"), S.Handling.ReloadTimeMs / 1000.f, B.Handling.ReloadTimeMs / 1000.f, false, 2, TEXT(" s"));
	}

	static void MeleeGroups(const UWeaponReceiverDataAsset& W, TArray<FGroup>& Out)
	{
		const FMW19MeleeStats& S = W.Melee;
		const FWeaponMobilityStats& M = W.Stats.Mobility;
		Out.Add({ TEXT("POTENCIA DE FUEGO"), { { TEXT("Daño del ataque"), Num(S.Damage) } } });
		Out.Add({ TEXT("PRECISIÓN"), { { TEXT("Alcance de pie"), Num(S.StandRange, 2, TEXT(" m")) }, { TEXT("Alcance agachado"), Num(S.CrouchRange, 2, TEXT(" m")) }, { TEXT("Alcance cuerpo a tierra"), Num(S.ProneRange, 2, TEXT(" m")) }, { TEXT("Alcance del ataque alterno"), Num(S.AlternateRange, 2, TEXT(" m")) } } });
		Out.Add({ TEXT("MOVILIDAD"), { { TEXT("Velocidad al caminar"), Num(M.MoveSpeed, 1, TEXT(" m/s")) }, { TEXT("Velocidad agachado"), Num(M.CrouchSpeed, 1, TEXT(" m/s")) }, { TEXT("Velocidad al correr"), Num(M.SprintSpeed, 1, TEXT(" m/s")) } } });
		Out.Add({ TEXT("MANEJO"), { { TEXT("Tiempo del ataque"), Num(S.AttackTime * 1000.f, 0, TEXT(" ms")) }, { TEXT("Tiempo del ataque alterno"), Num(S.AlternateAttackTime * 1000.f, 0, TEXT(" ms")) } } });
	}

	static void ThrowGroups(const UMW19EquipmentDataAsset& E, TArray<FGroup>& Out)
	{
		FGroup Fire{ TEXT("POTENCIA DE FUEGO") };
		if (E.InnerDamage > 0.f) { Fire.Rows.Add({ TEXT("Daño en el centro"), Num(E.InnerDamage) }); Fire.Rows.Add({ TEXT("Daño en el borde"), Num(E.OuterDamage) }); }
		Fire.Rows.Add({ TEXT("Daño del golpe"), Num(E.ImpactDamage) });
		Out.Add(MoveTemp(Fire));
		FGroup Reach{ TEXT("ALCANCE") };
		if (E.DamageRadius > 0.f) Reach.Rows.Add({ TEXT("Radio del daño"), Num(E.DamageRadius / 100.f, 1, TEXT(" m")) });
		if (E.StunRadius > 0.f) Reach.Rows.Add({ TEXT("Radio del efecto"), Num(E.StunRadius / 100.f, 1, TEXT(" m")) });
		Reach.Rows.Add({ TEXT("Velocidad del tiro"), Num(E.ThrowSpeed / 100.f, 1, TEXT(" m/s")) });
		Out.Add(MoveTemp(Reach));
		FGroup Hand{ TEXT("MANEJO") };
		if (E.Fuse > 0.f) Hand.Rows.Add({ TEXT("Mecha"), Num(E.Fuse, 2, TEXT(" s")) + (E.bCookable ? TEXT("  (se cocina)") : TEXT("")) });
		Hand.Rows.Add({ TEXT("Tiempo hasta soltarla"), Num((E.QuickInTime + E.ReleaseTime) * 1000.f, 0, TEXT(" ms")) });
		Hand.Rows.Add({ TEXT("Cantidad"), Num(E.MaxCount) });
		Out.Add(MoveTemp(Hand));
	}
}

void AMW19Frontend::OpenSheet()
{
	if (!bInMenu || IsBusy() || Zone != EMW19FrontendZone::Armeria) return;
	int32 Gun = INDEX_NONE;
	switch (Step)
	{
	case EMW19MenuStep::Equipo: SheetItem = KitObject(Focus); break;
	case EMW19MenuStep::Arma: SheetItem = ClassWeapons.IsValidIndex(Focus) ? Weapons[ClassWeapons[Focus]].Get() : nullptr; break;
	case EMW19MenuStep::Armero: SheetItem = Weapons[Loadout[EditRow]]; break;
	case EMW19MenuStep::Objeto: SheetItem = Items.IsValidIndex(Focus) ? Items[Focus].Get() : nullptr; break;
	default: return;
	}
	if (!SheetItem) { DenyTime = 0.f; Play(EMW19MenuSound::Deny); return; }
	if (const UWeaponReceiverDataAsset* W = Cast<UWeaponReceiverDataAsset>(SheetItem); W && !W->IsMelee()) Gun = Weapons.IndexOfByKey(W);
	if (Gun != INDEX_NONE)
	{
		// Las stats se suman al armar el arma: se arman dos de prueba, ocultas, y se tiran.
		auto Measure = [this, Gun](const TArray<TObjectPtr<UWeaponPartDataAsset>>& Parts, FWeaponAggregatedStats& Out)
		{
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			AMW19WeaponActor* A = GetWorld()->SpawnActor<AMW19WeaponActor>(AMW19WeaponActor::StaticClass(), FTransform(FVector(0.f, 0.f, -2000.f)), P);
			if (!A) return;
			A->SetActorHiddenInGame(true);
			A->SetPartOverrides(Parts);
			A->InitializeWorldModel(Weapons[Gun]);
			Out = A->GetAggregatedStats();
			A->Destroy();
		};
		Measure(Builds[Gun].Parts, Menu->Sheet);
		Measure({}, Menu->SheetFactory);
	}
	SheetFrom = Step;
	SheetFocus = Focus;
	Play(EMW19MenuSound::Select);
	GoTo(Zone, EMW19MenuStep::Ficha);
}

void AMW19Frontend::DrawSheet(const FMW19MenuPaint& Base, float ScreenW) const
{
	using namespace MW19Sheet;
	using FPaint = FMW19MenuPaint;
	FPaint P = Base;
	const float In = P.Alpha;
	const UWeaponReceiverDataAsset* W = Cast<UWeaponReceiverDataAsset>(SheetItem);
	const UMW19EquipmentDataAsset* E = Cast<UMW19EquipmentDataAsset>(SheetItem);
	const bool bGun = W && !W->IsMelee();
	TArray<FGroup> Groups;
	if (bGun) GunGroups(Menu->Sheet, Menu->SheetFactory, Groups);
	else if (W) MeleeGroups(*W, Groups);
	else if (E) ThrowGroups(*E, Groups);

	// ---- Nombre, clase y contra qué se compara ----
	const float X0 = 97.f, PanelY = 246.f, PanelH = 740.f, LeftW = 700.f, RightX = 818.f, RightW = FMath::Min(ScreenW, 1920.f) - RightX - 97.f;
	const FString Name = Upper(Describe(SheetItem).Name);
	const float NameW = P.Text(Name, X0, 190.f, 30.f, FPaint::Col(240, 240, 238), TEXT("Bold"));
	const FString Kind = Upper(bGun ? FString(ClassName[static_cast<int32>(W->WeaponClass)]) : W ? FString(TEXT("Cuerpo a cuerpo")) : E && E->IsLethal() ? FString(TEXT("Letal")) : FString(TEXT("Táctica")));
	const float KindW = P.Width(Kind, 14.f, TEXT("Bold")) + 32.f;
	P.Box(X0 + NameW + 28.f, 173.f, KindW, 34.f, FPaint::Col(75, 190, 224));
	P.Text(Kind, X0 + NameW + 28.f + KindW * 0.5f, 190.f, 14.f, FPaint::Col(8, 14, 18), TEXT("Bold"), 0.5f, 0.f);
	if (bGun) P.Text(TEXT("COMPARADA CON LA DE FÁBRICA"), X0, 225.f, 11.5f, FPaint::Col(176, 180, 184), TEXT("Default"));

	auto Panel = [&P](float X, float Y, float PW, float PH, float Head, const FString& Title, bool bDash)
	{
		P.Box(X, Y, PW, PH, FPaint::Col(20, 21, 24, 0.86f));
		P.Fade(X, Y, PW, Head, FPaint::Col(52, 53, 58, 0.55f), true);
		P.Frame(X, Y, PW, PH, 1.f, FPaint::Col(112, 116, 122, 0.55f));
		if (bDash) P.Box(X + 15.f, Y + Head * 0.5f - 1.5f, 22.f, 3.f, FPaint::Col(226, 228, 230));
		P.Text(Title, X + (bDash ? 53.f : 15.f), Y + Head * 0.5f, 15.f, FPaint::Col(214, 217, 220), TEXT("Bold"));
	};

	// ---- Daño por zona ----
	Panel(X0, PanelY, LeftW, PanelH, 60.f, TEXT("DISTRIBUCIÓN DEL DAÑO"), false);
	P.Box(X0 + LeftW * 0.66f, PanelY + 60.f, LeftW * 0.34f - 1.f, PanelH - 61.f, FPaint::Col(255, 255, 255, 0.025f));
	const float BodyH = 650.f, BodyW = BodyH * 0.5f, BX = X0 + 62.f, BY = PanelY + 74.f, NumX = X0 + LeftW * 0.69f;
	float Damage[8], Best = 1.f;
	for (int32 i = 0; i < 8; ++i)
	{
		if (bGun) Damage[i] = (Menu->Sheet.Full.DamageRanges.Num() ? Menu->Sheet.Full.DamageRanges[0].Damage : Menu->Sheet.Damage) * Menu->Sheet.Full.HitZoneMultipliers.Get(Zones[i].Zone);
		else Damage[i] = W ? W->Melee.Damage : E ? FMath::Max(E->InnerDamage, E->ImpactDamage) : 0.f;
		Best = FMath::Max(Best, Damage[i]);
	}
	UTexture2D* Sheet = MW19UI::Load(TEXT("/Game/_main/ui/T_Ficha_Cuerpo"));
	for (int32 i = 0; i < 8; ++i)
	{
		// Rojo pleno donde más duele; lo que resta daño tira a naranja apagado.
		const float K = FMath::Clamp((Damage[i] / Best - 0.6f) / 0.4f, 0.f, 1.f);
		const FVector2D UV((i % 4) * 0.25, (i / 4) * 0.5);
		P.Tex(Sheet, BX, BY, BodyW, BodyH, FMath::Lerp(FPaint::Col(176, 92, 30, 0.8f), FPaint::Col(226, 42, 12), K) * FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(0.35f + Damage[i] * 0.02f, 0.f, 1.f)), UV, UV + FVector2D(0.25, 0.5));
	}
	for (int32 i = 0; i < 8; ++i)
	{
		const FVector2D M(BX + Zones[i].Mark.X * BodyW, BY + Zones[i].Mark.Y * BodyH);
		const float LY = BY + Zones[i].LineY * BodyH;
		P.Line(M * P.S, FVector2D(BX + BodyW + 30.f, LY) * P.S, FPaint::Col(196, 198, 200, 0.8f));
		P.Line(FVector2D(BX + BodyW + 30.f, LY) * P.S, FVector2D(NumX - 10.f, LY) * P.S, FPaint::Col(196, 198, 200, 0.8f));
		P.Tex(MW19UI::Diamond(), M.X - 4.5f, M.Y - 4.5f, 9.f, 9.f, FPaint::Col(240, 240, 240));
		P.Text(Num(Damage[i]), NumX, LY, 14.f, FPaint::Col(220, 222, 224), TEXT("Medium"));
		if (bGun && Damage[i] > 0.f) P.Text(FString::Printf(TEXT("%d balas"), FMath::CeilToInt(100.f / FMath::Max(FMath::RoundToFloat(Damage[i]), 1.f))), X0 + LeftW - 18.f, LY, 10.5f, FPaint::Col(140, 143, 147), TEXT("Default"), 1.f);
	}

	// ---- Paneles ----
	int32 Rows = 0;
	for (const FGroup& G : Groups) Rows += G.Rows.Num();
	const float Head = 46.f, Gap = 16.f, RowH = FMath::Min(39.f, (PanelH - Groups.Num() * Head - (Groups.Num() - 1) * Gap) / FMath::Max(Rows, 1));
	float Y = PanelY;
	for (const FGroup& G : Groups)
	{
		const float H = Head + G.Rows.Num() * RowH;
		Panel(RightX, Y, RightW, H, Head, G.Name, true);
		P.Box(RightX + RightW * 0.555f, Y + Head, RightW * 0.445f - 1.f, H - Head - 1.f, FPaint::Col(255, 255, 255, 0.03f));
		for (int32 i = 0; i < G.Rows.Num(); ++i)
		{
			const FRow& R = G.Rows[i];
			const float CY = Y + Head + (i + 0.5f) * RowH, VX = RightX + RightW * 0.555f + 22.f;
			if (i & 1) P.Box(RightX + 1.f, CY - RowH * 0.5f, RightW - 2.f, RowH, FPaint::Col(255, 255, 255, 0.022f));
			P.Text(R.Name, RightX + 52.f, CY, 13.f, FPaint::Col(190, 194, 198), TEXT("Default"));
			const float VW = P.Text(R.Value, VX, CY, 13.f, FPaint::Col(224, 226, 228), TEXT("Medium"));
			const float Diff = R.Factory > 0.f ? (R.Now / R.Factory - 1.f) * 100.f : 0.f;
			if (FMath::Abs(Diff) >= 0.5f) P.Text(FString::Printf(TEXT("%+.0f %%"), Diff), VX + VW + 18.f, CY, 11.5f, (Diff > 0.f) == R.bMoreIsBetter ? FEGoodCol : FEBadCol, TEXT("Medium"));
		}
		Y += H + Gap;
	}
	P.Alpha = In;
}
