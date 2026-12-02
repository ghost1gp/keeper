// MW19CameraComponent.cpp
#include "MW19CameraComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"

// ---------------- Variables de consola estilo MW19 ----------------
// Variable de consola con prioridad sobre el stat del arma: -1 (por defecto) = usar FWeaponFeelStats del arma equipada.
static float FeelOvCam(const TAutoConsoleVariable<float>& C, float StatValue)
{
	const float V = C.GetValueOnGameThread();
	return V >= 0.f ? V : StatValue;
}

static TAutoConsoleVariable<float> CVarCgFov(
	TEXT("cg_fov"), 80.f,
	TEXT("FOV horizontal del mundo (como el slider de MW19: 60-120, default 80). Medido a 16:9."),
	ECVF_Default);

static TAutoConsoleVariable<float> CVarCgFovScale(
	TEXT("cg_fovScale"), 1.f,
	TEXT("Multiplicador de cg_fov. FOV final del mundo = cg_fov * cg_fovScale."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarAdsFovAffected(
	TEXT("cg_adsFovAffected"), 0,
	TEXT("Opción 'ADS Field of View' de MW19: 0 = Independent (ADS fijo por arma), 1 = Affected (el ADS escala con cg_fov)."),
	ECVF_Default);

// Overrides de prueba del FOV del viewmodel (0 = usar las propiedades / el Data Asset).
static TAutoConsoleVariable<float> CVarViewmodelFovHip(
	TEXT("cg_viewmodelFov"), 0.f,
	TEXT("FOV del arma en cadera (grados, 16:9). 0 = FirstPersonFOV del BP. Más bajo = arma más grande."), ECVF_Default);
static TAutoConsoleVariable<float> CVarViewmodelFovADS(
	TEXT("cg_viewmodelFovADS"), 0.f,
	TEXT("FOV del arma en ADS (grados, 16:9). 0 = el del arma / FirstPersonADSFOV."), ECVF_Default);

static float TanHalfDeg(float Deg) { return FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Deg, 1.f, 170.f) * 0.5f)); }
static float FovFromTanHalf(float T) { return FMath::RadiansToDegrees(2.f * FMath::Atan(T)); }

float UMW19CameraComponent::GetCgFovEffective()
{
	const float Fov = FMath::Clamp(CVarCgFov.GetValueOnGameThread(), 60.f, 120.f);
	return FMath::Clamp(Fov * CVarCgFovScale.GetValueOnGameThread(), 1.f, 170.f);
}

float UMW19CameraComponent::ToCurrentAspect(float ReferenceHorizontalFOV) const
{
	float CurrentAspect = FOVReferenceAspect;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 1.f && Size.Y > 1.f)
		{
			CurrentAspect = Size.X / Size.Y;
		}
	}
	// Hor+: el FOV vertical queda fijo y el horizontal se abre o cierra con el ancho de pantalla.
	return FovFromTanHalf(TanHalfDeg(ReferenceHorizontalFOV) * CurrentAspect / FMath::Max(FOVReferenceAspect, 0.1f));
}

UMW19CameraComponent::UMW19CameraComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	FieldOfView = 80.f;
	FirstPersonFieldOfView = FirstPersonFOV;
	FirstPersonScale = FirstPersonHipScale;

	// SIN ESTO, los valores de FirstPersonFieldOfView/FirstPersonScale de arriba se IGNORAN
	// por completo — son casilleros maestros separados que hay que activar explícitamente
	// (en el editor están en Camera Component → Camera Options → "Enable First Person Field
	// Of View" / "Enable First Person Scale"). Los seteamos acá para no depender de que
	// alguien los tilde a mano en cada Blueprint.
	bEnableFirstPersonFieldOfView = true;
	bEnableFirstPersonScale = true;
}

void UMW19CameraComponent::BeginPlay()
{
	Super::BeginPlay();
	CameraBaseRelativeLocation = GetRelativeLocation();
	FieldOfView = ToCurrentAspect(GetCgFovEffective());
	FirstPersonFieldOfView = ToCurrentAspect(FirstPersonFOV);
	FirstPersonScale = FirstPersonHipScale;
	bEnableFirstPersonFieldOfView = true;
	bEnableFirstPersonScale = true;
}

void UMW19CameraComponent::SetIsAiming(bool bNewIsAiming)
{
	bIsAiming = bNewIsAiming;
}

static TAutoConsoleVariable<float> CVarShotShakePitch(TEXT("cg_shotShakePitch"), -1.f, TEXT("Golpe de cámara por tiro hacia arriba (grados aprox. del pico; MW19 ADS ~0,3)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeYaw(TEXT("cg_shotShakeYaw"), -1.f, TEXT("Sacudón lateral al azar por tiro (grados aprox. del pico; MW19 ADS ~0,45)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeFreq(TEXT("cg_shotShakeFreq"), -1.f, TEXT("Frecuencia (Hz) del resorte del golpe de cámara por tiro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeDamping(TEXT("cg_shotShakeDamping"), -1.f, TEXT("Amortiguación del golpe de cámara por tiro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCamTurnRoll(TEXT("cg_camTurnRoll"), -1.f, TEXT("Roll de cámara por inercia de giro: grados por cada grado/s de giro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCamTurnRollMax(TEXT("cg_camTurnRollMax"), -1.f, TEXT("Roll máximo de cámara al girar (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCamTurnRollFreq(TEXT("cg_camTurnRollFreq"), -1.f, TEXT("Frecuencia (Hz) del resorte del roll de cámara."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeHipScale(TEXT("cg_shotShakeHipScale"), -1.f, TEXT("Golpe de cámara en cadera respecto de ADS."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoilShakeRoll(TEXT("cg_recoilShakeRoll"), 0.12f,
	TEXT("Grados de roll al azar que suma cada disparo a la cámara (se desvanece solo). 0 = apagado."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarShotShakeRecoilLink(TEXT("cg_shotShakeRecoilLink"), 1,
	TEXT("1 = el golpe de cámara por tiro sale del recoil del tiro: arriba = recoil vertical x CameraKickPitch; costado al azar = (vertical + horizontal) x CameraKickYaw. 0 = golpe fijo por tiro (antes)."), ECVF_Default);

void UMW19CameraComponent::AddRecoilShake(float VerticalDegrees, float HorizontalDegrees, float RawVertical, float RawHorizontal)
{
	// Escalamos MUY para abajo el recoil "crudo" del arma: esto es un cosquilleo cosmético,
	// el recoil real lo muestra la animación del arma (PlayFireMontage), no la cámara.
	const float ScaledVertical = VerticalDegrees * RecoilShakeScale;
	const float ScaledHorizontal = HorizontalDegrees * RecoilShakeScale;

	TargetShakeOffset.Pitch = FMath::Clamp(TargetShakeOffset.Pitch - ScaledVertical, -RecoilShakeMaxDegrees, RecoilShakeMaxDegrees);
	TargetShakeOffset.Yaw = FMath::Clamp(TargetShakeOffset.Yaw + ScaledHorizontal, -RecoilShakeMaxDegrees, RecoilShakeMaxDegrees);
	{
		const float W = 2.f * PI * FMath::Max(FeelOvCam(CVarShotShakeFreq, Feel.CameraKickFreqHz), 0.1f);
		const float A = bIsAiming ? 1.f : FeelOvCam(CVarShotShakeHipScale, Feel.CameraKickHipScale);
		// Vinculado al recoil (Ghost 2026-12-01): CameraKickPitch / CameraKickYaw pasan a ser multiplicadores del recoil del tiro.
		const bool bLink = CVarShotShakeRecoilLink.GetValueOnGameThread() != 0;
		const float RV = FMath::Abs(RawVertical), RH = FMath::Abs(RawHorizontal);
		const float KP = FeelOvCam(CVarShotShakePitch, Feel.CameraKickPitch) * (bLink ? RV : 1.f);
		const float KY = FeelOvCam(CVarShotShakeYaw, Feel.CameraKickYaw) * (bLink ? RV + RH : 1.f);
		ShotShakeVel += FVector2D(FMath::FRandRange(-1.f, 1.f) * KY, KP) * (A * W);
	}
	// Micro-roll al azar por tiro (casi imperceptible): le saca lo mecánico a la ráfaga sin mover la mira.
	const float RollAmp = CVarRecoilShakeRoll.GetValueOnGameThread() * (bIsAiming ? 0.5f : 1.f);
	TargetShakeOffset.Roll = FMath::Clamp(TargetShakeOffset.Roll + FMath::FRandRange(-RollAmp, RollAmp), -RollAmp * 2.f, RollAmp * 2.f);
}

float UMW19CameraComponent::GetCurrentSpeed2D() const
{
	if (const ACharacter* Owner = Cast<ACharacter>(GetOwner()))
	{
		if (const UCharacterMovementComponent* Move = Owner->GetCharacterMovement())
		{
			return Move->Velocity.Size2D();
		}
	}
	return 0.f;
}

void UMW19CameraComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const float Speed = GetCurrentSpeed2D();
	const ACharacter* Owner = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
	const float WalkSpeed = Move ? Move->MaxWalkSpeedCrouched * 0.f + 300.f : 300.f; // referencia base

	// ---------------- FOV ----------------
	// Alpha de ADS con distinta velocidad de entrada/salida (más rápido para salir del ADS, como en el juego real)
	const float ADSTargetAlpha = bIsAiming ? 1.f : 0.f;
	const float ADSSpeed = 1.f / FMath::Max(GetEffectiveADSTime(bIsAiming), 0.01f);
	ADSAlpha = FMath::FInterpConstantTo(ADSAlpha, ADSTargetAlpha, DeltaTime, ADSSpeed);
	// El zoom usa la misma duración pero con curva suave (sin arranque ni frenada en seco), como en MW.
	const float ADSEased = FMath::SmoothStep(0.f, 1.f, ADSAlpha);

	// Kick de FOV por velocidad, solo aplica cuando no se está apuntando
	const float SprintRatio = FMath::Clamp((Speed - WalkSpeed) / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
	const float CgFov = GetCgFovEffective();
	const float HipFOV = CgFov + SprintRatio * SprintFOVAdd;

	// ADS: FOV "Independent" del arma (o el default). En "Affected" mantiene el mismo aumento
	// relativo a cg_fov 80 (el default de MW19), así que con más cg_fov el ADS también se abre.
	const float IndependentADSFOV = (WeaponADSZoomFOV > 0.f) ? WeaponADSZoomFOV : DefaultADSZoomFOV;
	const float ADSWorldFOV = (CVarAdsFovAffected.GetValueOnGameThread() != 0)
		? FovFromTanHalf(TanHalfDeg(CgFov) * TanHalfDeg(IndependentADSFOV) / TanHalfDeg(80.f))
		: IndependentADSFOV;

	const float TargetFOV = ToCurrentAspect(FMath::Lerp(HipFOV, ADSWorldFOV, ADSEased));
	FieldOfView = FMath::FInterpTo(FieldOfView, TargetFOV, DeltaTime, FOVInterpSpeed);

	// FOV del viewmodel (arma + brazos, FirstPersonPrimitiveType=FirstPerson): independiente de
	// cg_fov, como en MW19 (mover el slider no cambia el tamaño del arma). Fijo en cadera y, si el
	// arma o la cámara definen un FOV de ADS, se interpola con el mismo ADSAlpha.
	const float HipVmFov = CVarViewmodelFovHip.GetValueOnGameThread() > 0.f ? CVarViewmodelFovHip.GetValueOnGameThread() : FirstPersonFOV;
	const float ViewmodelADSFOV = CVarViewmodelFovADS.GetValueOnGameThread() > 0.f ? CVarViewmodelFovADS.GetValueOnGameThread()
		: ((WeaponADSViewmodelFOV > 0.f) ? WeaponADSViewmodelFOV : FirstPersonADSFOV);
	const float ViewmodelFOV = (ViewmodelADSFOV > 0.f)
		? FMath::Lerp(HipVmFov, ViewmodelADSFOV, ADSEased)
		: HipVmFov;
	FirstPersonFieldOfView = ToCurrentAspect(ViewmodelFOV);

	// Escala del arma: esta SÍ blendea entre hip y ADS, mismo ADSAlpha que el FOV del mundo.
	const float TargetFirstPersonScale = FMath::Lerp(FirstPersonHipScale, FirstPersonADSScale, ADSEased);
	FirstPersonScale = FMath::FInterpTo(FirstPersonScale, TargetFirstPersonScale, DeltaTime, FOVInterpSpeed);

	// ---------------- HEAD BOB ----------------
	// La cámara SOLO hace head bob (y el shake de recoil, más abajo). La alineación real de
	// ADS la maneja AMW19Character moviendo los brazos, no esta cámara.
	FVector HipTargetLocation = CameraBaseRelativeLocation;

	if (bEnableHeadBob && Move && Move->IsMovingOnGround() && Speed > 10.f)
	{
		const bool bSprinting = Speed > WalkSpeed * 1.1f;
		const float BobMultiplier = FMath::Lerp(bSprinting ? SprintBobMultiplier : 1.f, ADSBobMultiplier, ADSAlpha);

		BobTimeAccum += DeltaTime * WalkBobFrequency * (Speed / FMath::Max(WalkSpeed, 1.f));

		const float BobOffsetZ = FMath::Sin(BobTimeAccum * PI * 2.f) * WalkBobAmplitude * BobMultiplier;
		const float BobOffsetY = FMath::Sin(BobTimeAccum * PI) * WalkBobAmplitude * 0.5f * BobMultiplier;

		HipTargetLocation = CameraBaseRelativeLocation + FVector(0.f, BobOffsetY, BobOffsetZ);
	}

	// El offset de postura (tag_camera) va aparte del suavizado: se saca antes de interpolar y se vuelve a sumar.
	const FVector BaseLoc = FMath::VInterpTo(GetRelativeLocation() - AppliedStanceCamLoc, HipTargetLocation, DeltaTime, 8.f);
	AppliedStanceCamLoc = StanceCamOffset.GetLocation();
	SetRelativeLocation(BaseLoc + AppliedStanceCamLoc);

	// ---------------- RECOIL SHAKE ----------------
	// Decae rápido de vuelta a cero: es un "cosquilleo" corto y seco, no un offset persistente.
	TargetShakeOffset = FMath::RInterpTo(TargetShakeOffset, FRotator::ZeroRotator, DeltaTime, RecoilShakeDecaySpeed * 0.4f);
	CurrentShakeOffset = FMath::RInterpTo(CurrentShakeOffset, TargetShakeOffset, DeltaTime, RecoilShakeDecaySpeed);
	// Golpe de cámara por tiro (MW19, M4 ADS video 2026-11-28): la vista salta en el cuadro del tiro, se pasa un poco
	// hacia arriba y vuelve, con un sacudón lateral al azar. Resorte amortiguado rápido.
	{
		const float W = 2.f * PI * FMath::Max(FeelOvCam(CVarShotShakeFreq, Feel.CameraKickFreqHz), 0.1f);
		const float Z = FMath::Clamp(FeelOvCam(CVarShotShakeDamping, Feel.CameraKickDamping), 0.05f, 2.f);
		// Cuadros muy largos (capturas, enganches): se recorta el paso para que el resorte no se vuelva inestable.
		const float Dts = FMath::Min(DeltaTime, 0.033f);
		const int32 N = FMath::Clamp(FMath::CeilToInt(Dts / 0.004f), 1, 16);
		const float Hs = Dts / N;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2D Acc = -ShotShakeAngle * (W * W) - ShotShakeVel * (2.f * Z * W);
			ShotShakeVel += Acc * Hs;
			ShotShakeAngle += ShotShakeVel * Hs;
		}
	}
	// Roll de cámara por inercia de giro: al girar rápido la vista se inclina un poco hacia el lado del giro (como la
	// cabeza siguiendo el cuerpo) y vuelve con un resorte. Sutil; casi nada en ADS.
	{
		const APawn* Pawn = Cast<APawn>(GetOwner());
		const float Yaw = Pawn ? Pawn->GetControlRotation().Yaw : 0.f;
		float Rate = 0.f;
		if (bHasPrevTurnYaw && DeltaTime > 0.f) Rate = FRotator::NormalizeAxis(Yaw - PrevTurnYaw) / DeltaTime;
		PrevTurnYaw = Yaw; bHasPrevTurnYaw = true;
		const float Max = FeelOvCam(CVarCamTurnRollMax, Feel.CameraRollMax);
		const float Target = FMath::Clamp(Rate * FeelOvCam(CVarCamTurnRoll, Feel.CameraRollIntensity), -Max, Max) * FMath::Lerp(1.f, 0.2f, ADSAlpha);
		const float W = 2.f * PI * FMath::Max(FeelOvCam(CVarCamTurnRollFreq, Feel.CameraRollFreqHz), 0.1f);
		const float Dts = FMath::Min(DeltaTime, 0.033f);
		const int32 N = FMath::Clamp(FMath::CeilToInt(Dts / 0.004f), 1, 16);
		const float Hs = Dts / N;
		for (int32 i = 0; i < N; ++i)
		{
			TurnRollVel += ((Target - TurnRoll) * (W * W) - TurnRollVel * (2.f * 0.75f * W)) * Hs;
			TurnRoll += TurnRollVel * Hs;
		}
	}
	SetRelativeRotation((StanceCamOffset.GetRotation() * FQuat(CurrentShakeOffset + FRotator(ShotShakeAngle.Y, ShotShakeAngle.X, TurnRoll))).Rotator());
}

float UMW19CameraComponent::GetEffectiveADSTime(bool bIn) const
{
	const ACharacter* Owner = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
	const bool bInAir = Move && Move->IsFalling();

	if (bInAir && WeaponADSInAirTime > 0.f)
	{
		return WeaponADSInAirTime;
	}
	if (!bIn && WeaponADSOutTime > 0.f)
	{
		return WeaponADSOutTime;
	}
	if (WeaponADSTime > 0.f)
	{
		return WeaponADSTime;
	}
	return bIn ? ADSInTime : ADSOutTime;
}
