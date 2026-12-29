// MW19CharacterIdle.cpp
// Lo que hace AMW19Character cuando no hace nada: la cara que pone y los gestos de las manos en primera persona (los "fidget" de IW: acomodar
// los dedos, revisar el arma). Los de cuerpo entero que ven los demás están en UMW19BodyAnimInstance::UpdateIdleLife. Ver Docs/FACE_IDLE.md.
#include "MW19Character.h"
#include "keeper.h"
#include "MW19ArmsMeshComponent.h"
#include "MW19BodyAnimInstance.h"
#include "MW19CameraComponent.h"
#include "MW19FaceMeshComponent.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19WeaponComponent.h"
#include "WeaponAnimSet.h"
#include "WeaponReceiverDataAsset.h"
#include "Animation/AnimSequence.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarFidget(TEXT("cg_fidget"), 1,
	TEXT("Gestos de las manos en primera persona al quedarse quieto: 0 = no, 1 = sí (en las pruebas automáticas no), 2 = también en las pruebas, 3 = uno tras otro, en orden y con log."), ECVF_Default);

namespace
{
	/** Segundos quieto hasta el primer gesto y entre uno y otro, de cadera y apuntando. Estimados: no están en los datos de IW. */
	const FVector2D FidgetFirst[2] = { FVector2D(5.0, 9.0), FVector2D(3.0, 6.0) }, FidgetNext[2] = { FVector2D(7.0, 14.0), FVector2D(4.0, 8.0) };
	/** Uno de cada cuatro es de los grandes. Lo que tarda en soltarse si se corta (s). */
	constexpr float FidgetLargeShare = 0.25f, FidgetCut = 0.1f;
}

void AMW19Character::UpdateMood()
{
	if (IsDead() || !HeadMesh) return; // la cara de la muerte la pone HandleDeath
	const float Now = GetWorld()->GetTimeSeconds();
	const FMW19TPAnimState& S = TPAnimState;
	if (Health < MoodHealth - 0.5f) MoodPainUntil = Now + 0.9f;
	if (S.FireCount != MoodFire) MoodFireUntil = Now + 0.35f;
	if (S.ActionSeq != MoodAction)
	{
		MoodActionUntil = Now + (S.Action == EMW19TPAction::Reload || S.Action == EMW19TPAction::ReloadEmpty ? 2.2f : S.Action == EMW19TPAction::Melee ? 0.8f : 0.f);
	}
	MoodHealth = Health;
	MoodFire = S.FireCount;
	MoodAction = S.ActionSeq;
	HeadMesh->SetMood(Now < MoodPainUntil ? EMW19Mood::Pain
		: Now < MoodFireUntil ? (S.bAiming ? EMW19Mood::Fire : EMW19Mood::Angry)
		: Now < MoodActionUntil ? (S.Action == EMW19TPAction::Melee ? EMW19Mood::Angry : EMW19Mood::Reload)
		: S.bAiming ? EMW19Mood::Aim
		: S.bSprinting || S.bSliding ? EMW19Mood::Run
		: EMW19Mood::Idle);
}

void AMW19Character::UpdateFidget(float DeltaTime)
{
	UMW19ArmsMeshComponent* Arms = Cast<UMW19ArmsMeshComponent>(FirstPersonArmsMesh);
	if (!Arms) return;
	static const bool bScripted = FString(FCommandLine::Get()).Contains(TEXT("cg_autoTest"));
	const int32 Mode = CVarFidget.GetValueOnGameThread();
	const UWeaponReceiverDataAsset* Gun = GetActiveWeaponData();
	const UWeaponAnimSet* Set = Gun ? Gun->ArmsAnimSet.Get() : nullptr;
	const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
	const float ADS = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	const bool bAim = ADS > 0.99f;
	const bool bShot = TPAnimState.FireCount != Fidget.FireCount;
	Fidget.FireCount = TPAnimState.FireCount;
	const bool bCan = Mode > (bScripted ? 1 : 0) && Set && Set->Fidgets.Num() && AI && bFirstPersonLive && (bAim || ADS < 0.01f) && !bFireHeld && !bShot
		&& !AI->IsActionRunningPublic() && !bSwitchingWeapon && !Melee.bActive && Equip.Phase == EMW19EquipPhase::None && AI->GunStowWeight <= 0.001f && !IsMantling()
		&& !GetCharacterMovement()->IsFalling() && GetVelocity().SizeSquared2D() < FMath::Square(20.f) && !(WeaponComponent && WeaponComponent->IsReloading());
	if (!bCan || bAim != Fidget.bAim || Gun != Fidget.Gun)
	{
		// Cortado: lo que estuviera haciendo se suelta y la espera empieza de nuevo.
		Fidget.bAim = bAim;
		Fidget.Gun = Gun;
		Fidget.Wait = FMath::FRandRange(FidgetFirst[bAim].X, FidgetFirst[bAim].Y);
		if (Fidget.Clip) Fidget.Weight -= DeltaTime / FidgetCut;
	}
	else if (!Fidget.Clip && ((Fidget.Wait -= DeltaTime) <= 0.f || Mode == 3))
	{
		TArray<TObjectPtr<UAnimSequence>> List = bAim ? Set->FidgetsADS : Set->FidgetsLarge.Num() && FMath::FRand() < FidgetLargeShare ? Set->FidgetsLarge : Set->Fidgets;
		if (Mode == 3 && !bAim) { List = Set->FidgetsLarge; List.Append(Set->Fidgets); }
		if (List.Num())
		{
			// Sin repetir el último.
			int32 Pick = Mode == 3 ? (List.IndexOfByKey(Fidget.Last.Get()) + 1) % List.Num() : FMath::RandHelper(List.Num());
			if (List[Pick] == Fidget.Last) Pick = (Pick + 1) % List.Num();
			Fidget.Last = List[Pick];
			Fidget.Clip = List[Pick] ? UMW19BodyAnimInstance::BakeSequence(*UMW19BodyAnimInstance::LoadClips(), List[Pick], false) : nullptr;
			Fidget.Time = 0.f;
			Fidget.Weight = 1.f;
			if (Mode == 3 && Fidget.Clip) UE_LOG(LogKeeper, Display, TEXT("[FIDGET] %s (%.2f s)"), *Fidget.Last->GetName(), Fidget.Clip->GetLength());
		}
		Fidget.Wait = FMath::FRandRange(FidgetNext[bAim].X, FidgetNext[bAim].Y);
	}
	if (Fidget.Clip)
	{
		const float From = Fidget.Time > 0.f ? Fidget.Time : -0.001f;
		Fidget.Time += DeltaTime;
		if (Fidget.Weight <= 0.f || Fidget.Time >= Fidget.Clip->GetLength()) Fidget.Clip = nullptr;
		else if (Gun && Fidget.Weight >= 1.f)
		{
			for (const FMW19ActionSoundCue& Cue : Gun->ActionSounds)
			{
				if (Cue.ClipName == Fidget.Last->GetFName() && Cue.Time > From && Cue.Time <= Fidget.Time) PlayWeaponSoundLayer(Cue.Sounds, Cue.Volume);
			}
		}
	}
	Arms->SetFidget(Fidget.Clip, Fidget.Time, FMath::SmoothStep(0.f, 1.f, Fidget.Weight));
}
