// MW19CharacterInput.cpp
// Del teclado, el ratón y el mando a las funciones Input_* del personaje. Una vez por cuadro se mira qué está apretado: las teclas salen de
// MW19Keys y los comportamientos de MW19Options, así que todo se puede cambiar en juego. La vista usa las cuentas del ratón tal como llegan.
#include "MW19Character.h"
#include "MW19CameraComponent.h"
#include "MW19Grenade.h"
#include "MW19HUD.h"
#include "MW19Keys.h"
#include "MW19Match.h"
#include "MW19MovementComponent.h"
#include "MW19Options.h"
#include "MW19TargetDummy.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"

namespace MW19Input
{
	/** Grados por cuenta del ratón con sensibilidad 1: la constante de siempre de Call of Duty. */
	static constexpr float DegPerCount = 0.0066f;
	/** Giro con la palanca a fondo (°/s, a los costados y en vertical) desde la cadera y apuntando, y cuánto gana por segundo: aim_turnrate_* y
	 *  aim_accel_turnrate_lerp de la serie, que corresponden a sensibilidad 3. */
	static const FVector2D HipRate(260.0, 90.0), AdsRate(90.0, 55.0);
	static constexpr float RateGain = 1200.f;
	/** Un mismo botón según cuánto se lo mantiene. */
	static constexpr float SlideHold = 0.15f, ProneHold = 0.3f, UseTap = 0.25f, AutoSprintWait = 0.15f;
	/** Palanca: hasta dónde hay que llevarla adelante para seguir corriendo. */
	static constexpr float RunStick = 0.6f;

	static uint32 Bit(EMW19Key K) { return 1u << static_cast<uint32>(K); }
	/** Tangente de medio campo de visión vertical, de uno horizontal en 16:9. */
	static float TanV(float FovH) { return FMath::Tan(FMath::DegreesToRadians(FovH * 0.5f)) * 9.f / 16.f; }

	/** Una palanca ya sin su zona muerta (circular), de 0 a 1. Arriba y a la derecha, positivo. */
	static FVector2D Stick(const APlayerController& PC, bool bRight)
	{
		const FVector2D Raw(PC.PlayerInput->GetRawKeyValue(bRight ? EKeys::Gamepad_RightX : EKeys::Gamepad_LeftX),
			bRight ? -PC.PlayerInput->GetRawKeyValue(EKeys::Gamepad_RightY) : PC.PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftY));	// el motor da vuelta la derecha
		const float Len = static_cast<float>(Raw.Size()), Dead = MW19Options::Get(bRight ? EMW19Opt::PadDeadRight : EMW19Opt::PadDeadLeft);
		return Len <= Dead ? FVector2D::ZeroVector : Raw / Len * FMath::Min((Len - Dead) / (0.97f - Dead), 1.f);
	}
}

void AMW19Character::TickInput(float DeltaTime)
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const AMW19HUD* Screen = PC ? Cast<AMW19HUD>(PC->GetHUD()) : nullptr;
	if (!PC || !PC->PlayerInput || (Screen && Screen->IsMenuOpen()))
	{
		ReleaseInput();
		return;
	}
	if (bDead)
	{
		Held = FMW19HeldInput();
		if (CanSkipRespawn() && MW19Keys::JustPressed(*PC, EMW19Key::Use)) Server_RequestRespawn();
		return;
	}

	FVector2D Walk = MW19Input::Stick(*PC, false), Turn = MW19Input::Stick(*PC, true);
	const int32 Sticks = MW19Options::Index(EMW19Opt::StickLayout);
	if (Sticks & 1) Swap(Walk, Turn);			// invertidas
	if (Sticks & 2) Swap(Walk.X, Turn.X);		// clásicas: la de avanzar también gira y la otra lleva de costado
	TickMoveInput(*PC, Walk, DeltaTime);

	const uint32 Before = Held.Keys;
	for (const MW19Keys::FDef& D : MW19Keys::All())
	{
		const uint32 Bit = MW19Input::Bit(D.Id);
		const bool bPadToo = !MW19Keys::SharesPad(D.Id);
		const bool bNew = MW19Keys::JustPressed(*PC, D.Id, bPadToo), bDown = MW19Keys::IsDown(*PC, D.Id, bPadToo);
		if ((Held.Keys & Bit) && (bNew || !bDown)) PressKey(D.Id, false);
		if (!bNew) continue;
		if (MW19Keys::JustPressed(*PC, D.Id, false)) Held.Pad &= ~Bit; else Held.Pad |= Bit;
		PressKey(D.Id, true);
		if (!bDown) PressKey(D.Id, false);		// un toque más corto que un cuadro, o la rueda
	}
	if (Before & Held.Keys & MW19Input::Bit(EMW19Key::Fire)) Input_Fire();		// el primero ya salió al apretar
	TickHeldKeys(DeltaTime);

	const FVector2D Look = MouseLook(*PC, DeltaTime) + PadLook(Turn, Walk, DeltaTime);
	if (!Look.IsZero()) Input_Look(Look);
}

void AMW19Character::ReleaseInput()
{
	if (Held.bMoving) Input_MoveReleased();
	Held.Stance = EMW19StanceButton::None;		// soltarlos acá no cuenta como un toque
	Held.UseTime = -1.f;
	for (const MW19Keys::FDef& D : MW19Keys::All()) if (Held.Keys & MW19Input::Bit(D.Id)) PressKey(D.Id, false);
	if (Held.bAimLatched) Input_AimStop();
	const bool bStandUp = Held.bStandUp;
	Held = FMW19HeldInput();
	Held.bStandUp = bStandUp;
}

void AMW19Character::PressKey(EMW19Key Key, bool bDown)
{
	const uint32 Bit = MW19Input::Bit(Key);
	if (bDown) Held.Keys |= Bit; else Held.Keys &= ~Bit;
	const bool bPad = (Held.Pad & Bit) != 0;
	UMW19MovementComponent* Move = GetMW19Movement();
	if (!Move) return;
	const EMW19MovementState State = Move->GetMovementState();

	switch (Key)
	{
	case EMW19Key::Jump: if (bDown) Input_JumpOrMantle(); break;

	case EMW19Key::Sprint:
		if (!bDown)
		{
			if (!bPad && !MW19Options::On(EMW19Opt::SprintToggle)) Input_SprintReleased();
			break;
		}
		if (bPad && Move->GetForwardInputValue() < MW19Input::RunStick) break;
		if (Held.bAimLatched) { Held.bAimLatched = false; Input_AimStop(); }
		Input_SprintPressed();
		break;

	case EMW19Key::Crouch:
		if (bPad)
		{
			// Un solo botón: tocarlo agacha o para, mantenerlo tumba, y corriendo desliza.
			if (bDown)
			{
				Held.StanceTime = 0.f;
				if (State == EMW19MovementState::Sprinting && !MW19Options::On(EMW19Opt::PadSlide)) { Held.Stance = EMW19StanceButton::Sprinting; break; }
				if (State == EMW19MovementState::None && bIsCrouched) { Held.Stance = EMW19StanceButton::Crouched; break; }
				Input_SlideOrCrouch();
				Held.Stance = State == EMW19MovementState::None ? EMW19StanceButton::Standing : EMW19StanceButton::None;
				break;
			}
			if (Held.Stance == EMW19StanceButton::Sprinting) Input_SprintReleased();
			if (Held.Stance == EMW19StanceButton::Sprinting || Held.Stance == EMW19StanceButton::Crouched) Input_SlideOrCrouch();
			Held.Stance = EMW19StanceButton::None;
			break;
		}
		if (MW19Options::On(EMW19Opt::CrouchToggle)) { if (bDown) Input_SlideOrCrouch(); }
		else if (!bDown) Held.bStandUp = true;
		else
		{
			Held.bStandUp = false;
			if (!bIsCrouched || State == EMW19MovementState::Prone || State == EMW19MovementState::Sliding) Input_SlideOrCrouch();
		}
		break;

	case EMW19Key::Prone:
		if (bDown) { if (MW19Options::On(EMW19Opt::ProneToggle) || State != EMW19MovementState::Prone) Input_Prone(); }
		else if (!MW19Options::On(EMW19Opt::ProneToggle) && State == EMW19MovementState::Prone) Input_JumpOrMantle();	// tumbado, para
		break;

	case EMW19Key::Fire:
		if (bDown) { Input_FireStarted(); Input_Fire(); }
		else Input_FireReleased();
		break;

	case EMW19Key::Aim:
		if (!MW19Options::On(bPad ? EMW19Opt::PadAimToggle : EMW19Opt::AimToggle))
		{
			if (bDown) Input_AimStart(); else Input_AimStop();
		}
		else if (bDown)
		{
			if (Held.bAimLatched) Input_AimStop(); else Input_AimStart();
			Held.bAimLatched = bAimHeld;		// con el cuchillo no se apunta: es el otro ataque
		}
		break;

	case EMW19Key::Reload:
		if (!bPad) { if (bDown) Input_Reload(); break; }
		// En el mando también es usar: con un arma en el piso delante, tocarlo recarga y mantenerlo la recoge.
		if (bDown)
		{
			if (!FocusedPickup.IsValid()) { Input_Reload(); break; }
			Held.UseTime = 0.f;
			Input_InteractStarted();
		}
		else if (bInteractHeld)
		{
			const bool bTap = Held.UseTime >= 0.f && Held.UseTime < MW19Input::UseTap && !bInteractConsumed;
			Held.UseTime = -1.f;
			Input_InteractReleased();
			if (bTap) Input_Reload();
		}
		break;

	case EMW19Key::Use: if (bDown) Input_InteractStarted(); else Input_InteractReleased(); break;
	case EMW19Key::Lethal: if (bDown) Input_LethalPressed(); else Input_LethalReleased(); break;
	case EMW19Key::Tactical: if (bDown) Input_TacticalPressed(); else Input_TacticalReleased(); break;
	case EMW19Key::Melee: if (bDown) Input_Melee(); break;
	case EMW19Key::FireMode: if (bDown) Input_ToggleFireMode(); break;
	case EMW19Key::Inspect: if (bDown) Input_Inspect(); break;
	case EMW19Key::NextWeapon: if (bDown) Input_SwitchWeapon(); break;
	case EMW19Key::Weapon1: if (bDown) Input_WeaponSlot1(); break;
	case EMW19Key::Weapon2: if (bDown) Input_WeaponSlot2(); break;
	case EMW19Key::Weapon3: if (bDown) Input_WeaponSlot3(); break;
	case EMW19Key::Weapon4: if (bDown) Input_WeaponSlot4(); break;
	default: break;		// caminar va en TickMoveInput y la tabla de puntuación, en el HUD
	}
}

void AMW19Character::TickMoveInput(const APlayerController& PC, const FVector2D& Stick, float DeltaTime)
{
	UMW19MovementComponent* Move = GetMW19Movement();
	if (!Move) return;
	auto Key = [&PC](EMW19Key Id) { return MW19Keys::IsDown(PC, Id) ? 1.0 : 0.0; };
	FVector2D Dir(Key(EMW19Key::Right) - Key(EMW19Key::Left), Key(EMW19Key::Forward) - Key(EMW19Key::Back));
	const bool bStick = Dir.IsZero() && !Stick.IsZero();
	if (bStick) Dir = Stick;
	if (!Dir.IsZero()) Input_Move(Dir);
	else if (Held.bMoving) Input_MoveReleased();
	Held.bMoving = !Dir.IsZero();
	if (bStick && Dir.Y < MW19Input::RunStick && Move->IsSprintWanted()) Input_SprintReleased();

	// Correr sin tocar la tecla (carrera automática) o mientras está apretada ("mantener").
	const uint32 Run = MW19Input::Bit(EMW19Key::Sprint);
	const bool bHeldRun = (Held.Keys & Run) && !(Held.Pad & Run) && !MW19Options::On(EMW19Opt::SprintToggle);
	const bool bWant = (bHeldRun || MW19Options::On(bStick ? EMW19Opt::PadAutoSprint : EMW19Opt::AutoSprint)) && Dir.Y > 0.8 && !Move->IsSprintWanted()
		&& Move->GetMovementState() == EMW19MovementState::None && !bIsCrouched && !bAimHeld && !bFireHeld;
	Held.SprintWait = bWant ? Held.SprintWait + DeltaTime : 0.f;
	if (bWant && (bHeldRun || Held.SprintWait >= MW19Input::AutoSprintWait)) Input_SprintPressed();
}

void AMW19Character::TickHeldKeys(float DeltaTime)
{
	const UMW19MovementComponent* Move = GetMW19Movement();
	if (!Move) return;
	const EMW19MovementState State = Move->GetMovementState();
	if (Held.Stance != EMW19StanceButton::None)
	{
		Held.StanceTime += DeltaTime;
		const bool bSlide = Held.Stance == EMW19StanceButton::Sprinting;
		if (Held.StanceTime >= (bSlide ? MW19Input::SlideHold : MW19Input::ProneHold))
		{
			Held.Stance = EMW19StanceButton::None;
			if (bSlide) Input_SlideOrCrouch();
			else if (State == EMW19MovementState::None) Input_Prone();
		}
	}
	if (Held.UseTime >= 0.f) Held.UseTime += DeltaTime;
	// Se soltó agacharse: de pie cuando termina el deslizamiento (el agachado empieza recién en el movimiento de este cuadro).
	if (Held.bStandUp && State != EMW19MovementState::Sliding && (bIsCrouched || !Move->bWantsToCrouch))
	{
		Held.bStandUp = false;
		if (bIsCrouched && State != EMW19MovementState::Prone) Input_SlideOrCrouch();
	}
	if (Held.bAimLatched && (bSwitchingWeapon || Melee.bActive || IsUsingEquipment() || IsMantling()))
	{
		Held.bAimLatched = false;
		Input_AimStop();
	}
}

// ---------------- Vista ----------------
FVector2D AMW19Character::MouseLook(const APlayerController& PC, float DeltaTime)
{
	using enum EMW19Opt;
	const FVector2D Raw(PC.PlayerInput->GetRawKeyValue(EKeys::MouseX), PC.PlayerInput->GetRawKeyValue(EKeys::MouseY));
	if (Raw.IsZero() && Held.Mouse.IsZero()) return FVector2D::ZeroVector;

	float Zoom = 1.f;
	const float Alpha = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	const bool bAiming = FirstPersonCamera && FirstPersonCamera->IsAiming();
	const int32 Timing = MW19Options::Index(AdsTiming);
	if (const float T = Timing == 0 ? (bAiming ? 1.f : 0.f) : Timing == 1 ? FMath::SmoothStep(0.f, 1.f, Alpha) : (Alpha >= 0.99f ? 1.f : 0.f); T > 0.f)
	{
		const float Hip = UMW19CameraComponent::GetCgFovEffective(), Ads = FirstPersonCamera->GetADSWorldFov();
		float Ratio = Ads / Hip;		// clásico
		if (!MW19Options::On(AdsScaling))
		{
			// Relativo: el mismo movimiento lleva la mira a la misma distancia en la pantalla, medida en el punto que dice el coeficiente.
			const float C = MW19Options::Get(AdsCoefficient), TanHip = MW19Input::TanV(Hip), TanAds = MW19Input::TanV(Ads);
			Ratio = C < 0.01f ? TanAds / TanHip : FMath::Atan(C * TanAds) / FMath::Atan(C * TanHip);
		}
		Zoom = FMath::Lerp(1.f, Ratio * MW19Options::Get(MouseAds), T);
	}
	const float CountsPerMs = static_cast<float>(Raw.Size()) / FMath::Max(DeltaTime * 1000.f, 0.1f);
	const float Sens = MW19Options::Get(MouseSens) + MW19Options::Get(MouseAccel) * 0.1f * CountsPerMs;
	const float Vertical = MW19Options::Get(MouseVertical) * (MW19Options::On(MouseInvert) ? -1.f : 1.f);
	Held.Mouse += Raw * FVector2D(1.0, Vertical) * (MW19Input::DegPerCount * Sens * Zoom);
	const float Filter = MW19Options::Get(MouseFilter) * 0.005f;
	const FVector2D Out = Filter > 0.f && Held.Mouse.Size() > 0.001 ? Held.Mouse * (1.f - FMath::Exp(-DeltaTime / Filter)) : Held.Mouse;
	Held.Mouse -= Out;
	return Out;
}

FVector2D AMW19Character::PadLook(const FVector2D& Stick, const FVector2D& MoveStick, float DeltaTime)
{
	using enum EMW19Opt;
	FVector2D Follow;
	const float Slow = AssistAim(!Stick.IsZero() || !MoveStick.IsZero(), Follow);
	const float Len = static_cast<float>(Stick.Size());
	const int32 Curve = MW19Options::Index(PadCurve);
	const float Push = Curve == 0 ? Len * Len : Curve == 1 ? Len : 0.5f * Len + 0.5f * (0.5f + 4.f * FMath::Cube(Len - 0.5f));
	const float Ads = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	const FVector2D Gain(0.4 + 0.2 * MW19Options::Get(PadSensX), 0.4 + 0.2 * MW19Options::Get(PadSensY));
	const FVector2D Full = FMath::Lerp(MW19Input::HipRate, MW19Input::AdsRate, static_cast<double>(Ads)) * Gain * (FMath::Lerp(1.f, MW19Options::Get(PadAds), Ads) * Slow);
	FVector2D Want = Len > 0.f ? Stick / Len * Push * Full : FVector2D::ZeroVector;
	if (MW19Options::On(PadInvert)) Want.Y *= -1.0;
	// Frena en el acto; para acelerar tarda un poco, así los giros cortos son finos.
	auto Toward = [](double Now, double Goal, double Step)
	{
		const double From = Now * Goal > 0.0 ? Now : 0.0;
		return FMath::Abs(Goal) <= FMath::Abs(From) ? Goal : FMath::Clamp(Goal, From - Step, From + Step);
	};
	Held.PadRate = FVector2D(Toward(Held.PadRate.X, Want.X, MW19Input::RateGain * Gain.X * DeltaTime), Toward(Held.PadRate.Y, Want.Y, MW19Input::RateGain * Gain.Y * DeltaTime));
	return Held.PadRate * DeltaTime + Follow;
}

float AMW19Character::AssistAim(bool bSticks, FVector2D& OutTurn)
{
	OutTurn = FVector2D::ZeroVector;
	const int32 Kind = MW19Options::Index(EMW19Opt::AimAssist);
	const UWorld* World = GetWorld();
	if (Kind > 2 || !World || !FirstPersonCamera || !MW19Keys::UsingPad())
	{
		Held.AssistTarget = nullptr;
		return 1.f;
	}
	// Medidas de la serie: en una pantalla de 480 px de alto, a menos de 45 px del enemigo la vista gira al 40 % (50 % apuntando) y lo acompaña
	// en un 60 % de lo que se mueve. Las otras dos clases son una estimación.
	struct FKind { float Region, Hip, Ads, Edge, Follow; };
	static constexpr FKind Kinds[] = { { 45.f, 0.4f, 0.5f, 1.f, 0.6f }, { 22.f, 0.3f, 0.35f, 1.f, 0.75f }, { 58.f, 0.6f, 0.7f, 0.55f, 0.6f } };
	const FKind& K = Kinds[Kind];
	const FVector Eye = FirstPersonCamera->GetComponentLocation();
	const FTransform View(GetControlRotation(), Eye);
	const float Alpha = FMath::SmoothStep(0.f, 1.f, FirstPersonCamera->GetADSAlpha());
	const float Px = 240.f / MW19Input::TanV(FMath::Lerp(UMW19CameraComponent::GetCgFovEffective(), FirstPersonCamera->GetADSWorldFov(), Alpha));

	const AActor* Best = nullptr;
	float BestOut = K.Region;
	FVector BestCenter = FVector::ZeroVector;
	auto Try = [&](const AActor* Target, const FVector& Low, const FVector& High)
	{
		const FVector L = View.InverseTransformPositionNoScale(Low), H = View.InverseTransformPositionNoScale(High);
		if (FMath::Min(L.X, H.X) < 50.0 || L.X > 5000.0) return;
		const FVector2D Near = FMath::ClosestPointOnSegment2D(FVector2D::ZeroVector, FVector2D(L.Y / L.X, L.Z / L.X) * Px, FVector2D(H.Y / H.X, H.Z / H.X) * Px);
		const float Out = static_cast<float>(FMath::Max(FMath::Abs(Near.X) - 22.0 / L.X * Px, FMath::Abs(Near.Y)));		// 22 cm: medio cuerpo
		if (Out >= BestOut) return;
		const FVector Center = (Low + High) * 0.5;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19AimAssist), false, this);
		Q.AddIgnoredActor(Target);
		if (World->LineTraceTestByChannel(Eye, Center, ECC_Visibility, Q) && World->LineTraceTestByChannel(Eye, High, ECC_Visibility, Q)) return;
		if (AMW19Grenade::SmokeBetween(World, Eye, Center) > 0.3f) return;
		Best = Target;
		BestOut = Out;
		BestCenter = Center;
	};
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		const AMW19Character* C = *It;
		if (C == this || C->IsDead() || !AMW19GameState::AreEnemies(this, C)) continue;
		const FVector At = C->GetActorLocation(), Half(0.0, 0.0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 10.f);
		Try(C, At - Half, At + Half);
	}
	for (TActorIterator<AMW19TargetDummy> It(GetWorld()); It; ++It)
	{
		if (It->IsDown() || !It->Body) continue;
		const FBoxSphereBounds B = It->Body->Bounds;
		Try(*It, B.Origin - FVector(0.0, 0.0, B.BoxExtent.Z - 5.0), B.Origin + FVector(0.0, 0.0, B.BoxExtent.Z - 5.0));
	}
	const FRotator Dir = Best ? (BestCenter - Eye).Rotation() : FRotator::ZeroRotator;
	if (Best && bSticks && Held.AssistTarget.Get() == Best)
	{
		const FRotator Moved = (Dir - Held.AssistDir).GetNormalized();
		OutTurn = FVector2D(FMath::Clamp(Moved.Yaw, -4.0, 4.0), FMath::Clamp(Moved.Pitch, -4.0, 4.0)) * K.Follow;
	}
	Held.AssistTarget = Best;
	Held.AssistDir = Dir;
	return Best ? FMath::Lerp(K.Hip, K.Ads, Alpha) * (BestOut > 0.f ? K.Edge : 1.f) : 1.f;
}

void AMW19Character::Rumble(float Big, float Small, float Seconds) const
{
	if (!IsLocalHuman() || !MW19Keys::UsingPad() || !MW19Options::On(EMW19Opt::Vibration)) return;
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	if (Big > 0.f) PC->PlayDynamicForceFeedback(Big, Seconds, true, false, true, false);
	if (Small > 0.f) PC->PlayDynamicForceFeedback(Small, Seconds, false, true, false, true);
}
