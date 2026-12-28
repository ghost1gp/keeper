// MW19CameraComponent.cpp
#include "MW19CameraComponent.h"
#include "MW19WeaponMotion.h"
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

// Tope del FOV del mundo (slider de MW19: 60-120). Vale para cg_fov, cg_fovScale y el extra del sprint.
static constexpr float GMW19MinFov = 60.f;
static constexpr float GMW19MaxFov = 120.f;

static TAutoConsoleVariable<float> CVarAdsReverseBlend(TEXT("cg_adsReverseBlend"), 0.05f,
	TEXT("Segundos en que la velocidad del ADS da vuelta al soltar/volver a apuntar a mitad de camino (antes se invertía en un cuadro: tirón del poste de 14 px). ")
	TEXT("Entrar o salir desde quieto no cambia. 0 = como antes."), ECVF_Default);

static TAutoConsoleVariable<float> CVarCgFov(
	TEXT("cg_fov"), 80.f,
	TEXT("FOV horizontal del mundo (como el slider de MW19: 60-120, default 80). Medido a 16:9. Más de 120 se recorta a 120."),
	FConsoleVariableDelegate::CreateLambda([](IConsoleVariable* V)
	{
		// El valor guardado también queda recortado: `cg_fov 150` deja 120 (lo que se lee en consola es lo que se usa).
		const float Clamped = FMath::Clamp(V->GetFloat(), GMW19MinFov, GMW19MaxFov);
		if (!FMath::IsNearlyEqual(Clamped, V->GetFloat()))
		{
			// Misma prioridad con la que se seteó (consola, ini...): con una menor el motor ignora el Set.
			V->Set(Clamped, (EConsoleVariableFlags)(V->GetFlags() & ECVF_SetByMask));
		}
	}),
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
	const float Fov = FMath::Clamp(CVarCgFov.GetValueOnGameThread(), GMW19MinFov, GMW19MaxFov);
	return FMath::Clamp(Fov * CVarCgFovScale.GetValueOnGameThread(), 1.f, GMW19MaxFov);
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

static TAutoConsoleVariable<int32> CVarHeadBobLegacy(TEXT("cg_headBobLegacy"), 0,
	TEXT("1 = el head bob viejo de la cámara (seno propio, bEnableHeadBob / WalkBobAmplitude). 0 = solo el sincronizado con los pasos (cg_headBobScale)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakePitch(TEXT("cg_shotShakePitch"), -1.f, TEXT("Golpe de cámara por tiro hacia arriba (grados aprox. del pico; MW19 ADS ~0,3)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeYaw(TEXT("cg_shotShakeYaw"), -1.f, TEXT("Sacudón lateral al azar por tiro (grados aprox. del pico; MW19 ADS ~0,45)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeFreq(TEXT("cg_shotShakeFreq"), -1.f, TEXT("Frecuencia (Hz) del resorte del golpe de cámara por tiro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeDamping(TEXT("cg_shotShakeDamping"), -1.f, TEXT("Amortiguación del golpe de cámara por tiro (en ADS manda cg_shotShakeADSDamping)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCamTurnRoll(TEXT("cg_camTurnRoll"), -1.f, TEXT("Roll de cámara por inercia de giro: grados por cada grado/s de giro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCamTurnRollMax(TEXT("cg_camTurnRollMax"), -1.f, TEXT("Roll máximo de cámara al girar (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCamTurnRollFreq(TEXT("cg_camTurnRollFreq"), -1.f, TEXT("Frecuencia (Hz) del resorte del roll de cámara."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeHipScale(TEXT("cg_shotShakeHipScale"), -1.f, TEXT("Golpe de cámara en cadera respecto de ADS."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeHipPitch(TEXT("cg_shotShakeHipPitch"), -1.f, TEXT("Cadera: escala del golpe de cámara hacia arriba."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoilShakeRoll(TEXT("cg_recoilShakeRoll"), 0.12f,
	TEXT("Grados de roll al azar que suma cada disparo a la cámara (se desvanece solo). 0 = apagado."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarShotShakeRecoilLink(TEXT("cg_shotShakeRecoilLink"), 1,
	TEXT("1 = el golpe de cámara por tiro sale del recoil del tiro: arriba = recoil vertical x CameraKickPitch; costado al azar = (vertical + horizontal) x CameraKickYaw. 0 = golpe fijo por tiro (antes)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarShotShakeADSPitch(TEXT("cg_shotShakeADSPitch"), -1.f, TEXT("ADS: escala del golpe de cámara hacia arriba."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeADSYaw(TEXT("cg_shotShakeADSYaw"), -1.f, TEXT("ADS: escala del sacudón lateral."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeADSRoll(TEXT("cg_shotShakeADSRoll"), -1.f, TEXT("ADS: escala del roll de cámara por tiro."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeADSFreq(TEXT("cg_shotShakeADSFreq"), -1.f, TEXT("ADS: escala de la frecuencia (CameraKickFreqHz) del resorte de cámara."), ECVF_Default);
static TAutoConsoleVariable<float> CVarShotShakeADSDamping(TEXT("cg_shotShakeADSDamping"), -1.f, TEXT("ADS: amortiguación del resorte de cámara."), ECVF_Default);

void UMW19CameraComponent::AddRecoilShake(float VerticalDegrees, float HorizontalDegrees, float RawVertical, float RawHorizontal)
{
	// Impulso directo al resorte de cámara (sin filtro previo que disipe el primer tiro).
	// En cadera: ω = 9.0 rad/s (retorno lento de ~480-550 ms); en ADS: más lento y chico (CameraKickADS*).
	const float BaseW = 2.f * PI * FMath::Max(FeelOvCam(CVarShotShakeFreq, Feel.CameraKickFreqHz) * FeelOvCam(CVarShotShakeADSFreq, Feel.CameraKickADSFreqScale), 0.1f);
	const float W = FMath::Lerp(9.0f, BaseW, ADSAlpha);
	// Desfase por eje (cg_recoilAxisPhase): yaw y roll con frecuencia más baja y el impulso escalado igual (mismo pico).
	const float Lat = MW19WeaponMotion::GetRecoilAxisLateralScale();
	const float WRoll = W * 0.85f * Lat;
	const bool bLink = CVarShotShakeRecoilLink.GetValueOnGameThread() != 0;
	const float RV = FMath::Abs(RawVertical), RH = FMath::Abs(RawHorizontal);
	const float KP = FeelOvCam(CVarShotShakePitch, Feel.CameraKickPitch) * (bLink ? FMath::Max(RV, 0.45f) : 1.f);
	const float KY = FeelOvCam(CVarShotShakeYaw, Feel.CameraKickYaw) * (bLink ? FMath::Max(RV + RH, 0.55f) : 1.f);
	const float PitchScale = FMath::Lerp(FeelOvCam(CVarShotShakeHipPitch, Feel.CameraKickHipPitchScale), FeelOvCam(CVarShotShakeADSPitch, Feel.CameraKickADSPitchScale), ADSAlpha);
	const float ADSYawScale = FMath::Lerp(1.f, FeelOvCam(CVarShotShakeADSYaw, Feel.CameraKickADSYawScale), ADSAlpha);
	const float HipScale = FeelOvCam(CVarShotShakeHipScale, Feel.CameraKickHipScale);
	const float A = FMath::Lerp(HipScale, 1.f, ADSAlpha);

	const float PitchJitter = FMath::FRandRange(0.88f, 1.12f);
	const float YawImpulse = FMath::FRandRange(-1.f, 1.f) * KY * ADSYawScale + HorizontalDegrees * RecoilShakeScale * 0.5f * ADSYawScale;
	const float PitchImpulse = KP * PitchJitter * PitchScale + VerticalDegrees * RecoilShakeScale * 0.35f * PitchScale;
	ShotShakeVel += FVector2D(YawImpulse * Lat, PitchImpulse) * (A * W);
	LastShotPitchVel = PitchImpulse * A * W;

	// Micro-roll de cámara por resorte con variación aleatoria por tiro.
	const float RollAmp = CVarRecoilShakeRoll.GetValueOnGameThread() * FMath::Lerp(1.5f, FeelOvCam(CVarShotShakeADSRoll, Feel.CameraKickADSRollScale), ADSAlpha);
	LastShotRollVel = FMath::FRandRange(-1.f, 1.f) * RollAmp * WRoll * 1.4f;
	ShotShakeRollVel += LastShotRollVel;
}

void UMW19CameraComponent::QueueBoltKick(float Fraction, float DelaySec)
{
	if (Fraction <= 0.f) return;
	// Pitch y roll del golpe de este tiro, a una fracción: el cerrojo llegando al tope trasero.
	PendingBoltKicks.Add(FBoltKick{ DelaySec, LastShotPitchVel * Fraction, LastShotRollVel * Fraction });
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

static TAutoConsoleVariable<float> CVarCameraMove(TEXT("cg_cameraMove"), 1.f, TEXT("Cuánto se mueve la vista sola (pasos, disparos, giros y explosiones): 1 = todo, 0 = nada. Opción «Movimiento de la cámara»."), ECVF_Default);

float UMW19CameraComponent::GetADSWorldFov() const
{
	// FOV "Independent" del arma (o el default). En "Affected" mantiene el mismo aumento relativo a cg_fov 80 (el default de MW19), así que
	// con más cg_fov el ADS también se abre.
	const float Independent = (WeaponADSZoomFOV > 0.f) ? WeaponADSZoomFOV : DefaultADSZoomFOV;
	return CVarAdsFovAffected.GetValueOnGameThread() != 0 ? FovFromTanHalf(TanHalfDeg(GetCgFovEffective()) * TanHalfDeg(Independent) / TanHalfDeg(80.f)) : Independent;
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
	{
		// Velocidad constante como siempre (mismos tiempos de ADS); solo al invertir a mitad de camino la velocidad pasa por 0
		// en cg_adsReverseBlend en vez de dar vuelta en un cuadro.
		const float Dir = FMath::Sign(ADSTargetAlpha - ADSAlpha);
		const float WantVel = Dir * ADSSpeed;
		const float Blend = CVarAdsReverseBlend.GetValueOnGameThread();
		if (Blend > 0.f && ADSAlphaVel * WantVel < 0.f) bADSReversing = true;
		if (bADSReversing && Blend > 0.f && Dir != 0.f)
		{
			ADSAlphaVel = FMath::FInterpConstantTo(ADSAlphaVel, WantVel, DeltaTime, 2.f * ADSSpeed / Blend);
			if (FMath::IsNearlyEqual(ADSAlphaVel, WantVel)) bADSReversing = false;
		}
		else
		{
			ADSAlphaVel = WantVel;
			bADSReversing = false;
		}
		const float Prev = ADSAlpha;
		ADSAlpha = FMath::Clamp(ADSAlpha + ADSAlphaVel * DeltaTime, 0.f, 1.f);
		// No pasarse del objetivo (misma llegada exacta que FInterpConstantTo).
		if ((Prev - ADSTargetAlpha) * (ADSAlpha - ADSTargetAlpha) <= 0.f && ADSAlphaVel * Dir > 0.f) { ADSAlpha = ADSTargetAlpha; }
		if (ADSAlpha == ADSTargetAlpha) { ADSAlphaVel = 0.f; bADSReversing = false; }
	}
	// El zoom usa la misma duración pero con curva suave (sin arranque ni frenada en seco), como en MW.
	const float ADSEased = FMath::SmoothStep(0.f, 1.f, ADSAlpha);

	// Kick de FOV por velocidad, solo aplica cuando no se está apuntando
	const float SprintRatio = FMath::Clamp((Speed - WalkSpeed) / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
	const float CgFov = GetCgFovEffective();
	const float HipFOV = FMath::Min(CgFov + SprintRatio * SprintFOVAdd, GMW19MaxFov);

	const float TargetFOV = ToCurrentAspect(FMath::Lerp(HipFOV, GetADSWorldFov(), ADSEased));
	FieldOfView = FMath::FInterpTo(FieldOfView, TargetFOV, DeltaTime, FOVInterpSpeed);

	// FOV del viewmodel (arma + brazos, FirstPersonPrimitiveType=FirstPerson): independiente de
	// cg_fov, como en MW19 (mover el slider no cambia el tamaño del arma). Fijo en cadera y, si el
	// arma o la cámara definen un FOV de ADS, se interpola con el mismo ADSAlpha.
	const float HipVmFov = CVarViewmodelFovHip.GetValueOnGameThread() > 0.f ? CVarViewmodelFovHip.GetValueOnGameThread()
		: (WeaponHipViewmodelFOV > 0.f ? WeaponHipViewmodelFOV : FirstPersonFOV);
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

	if (bEnableHeadBob && CVarHeadBobLegacy.GetValueOnGameThread() != 0 && Move && Move->IsMovingOnGround() && Speed > 10.f)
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
	const float CameraMove = FMath::Clamp(CVarCameraMove.GetValueOnGameThread(), 0.f, 1.f);
	AppliedStanceCamLoc = StanceCamOffset.GetLocation() + MantleViewOffset + HeadBobLoc * CameraMove;
	SetRelativeLocation(BaseLoc + AppliedStanceCamLoc);

	// ---------------- RECOIL SHAKE (Resorte amortiguado: ω=9.0 rad/s, ζ=0.78 en cadera) ----------------
	{
		const float BaseW = 2.f * PI * FMath::Max(FeelOvCam(CVarShotShakeFreq, Feel.CameraKickFreqHz) * FeelOvCam(CVarShotShakeADSFreq, Feel.CameraKickADSFreqScale), 0.1f);
		const float W = FMath::Lerp(9.0f, BaseW, ADSAlpha);
		const float WY = W * MW19WeaponMotion::GetRecoilAxisLateralScale(); // desfase por eje: yaw y roll más lentos
		const float WRoll = W * 0.85f * MW19WeaponMotion::GetRecoilAxisLateralScale();
		for (int32 i = PendingBoltKicks.Num() - 1; i >= 0; --i)
		{
			FBoltKick& B = PendingBoltKicks[i];
			B.Delay -= DeltaTime;
			if (B.Delay <= 0.f)
			{
				ShotShakeVel.Y += B.PitchVel;
				ShotShakeRollVel += B.RollVel;
				PendingBoltKicks.RemoveAtSwap(i);
			}
		}
		const float Z = FMath::Lerp(0.78f, FMath::Clamp(FeelOvCam(CVarShotShakeADSDamping, Feel.CameraKickADSDamping), 0.05f, 2.f), ADSAlpha);
		const float Dts = FMath::Min(DeltaTime, 0.033f);
		const int32 N = FMath::Clamp(FMath::CeilToInt(Dts / 0.004f), 1, 16);
		const float Hs = Dts / N;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2D Wv(WY, W);
			const FVector2D Acc = -ShotShakeAngle * (Wv * Wv) - ShotShakeVel * (2.f * Z * Wv);
			ShotShakeVel += Acc * Hs;
			ShotShakeAngle += ShotShakeVel * Hs;

			const float RollAcc = -ShotShakeRoll * (WRoll * WRoll) - ShotShakeRollVel * (2.f * Z * WRoll);
			ShotShakeRollVel += RollAcc * Hs;
			ShotShakeRoll += ShotShakeRollVel * Hs;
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
	const FRotator Quake = StepQuakes(DeltaTime);
	const FRotator Moved = FRotator(ShotShakeAngle.Y + HeadBobRot.Pitch + Quake.Pitch, ShotShakeAngle.X + HeadBobRot.Yaw + Quake.Yaw, ShotShakeRoll + TurnRoll + HeadBobRot.Roll + Quake.Roll) * CameraMove;
	SetRelativeRotation((StanceCamOffset.GetRotation() * FQuat(Moved)).Rotator());
}

static TAutoConsoleVariable<float> CVarQuakeScale(TEXT("cg_quakeScale"), 1.f, TEXT("Cuánto tiembla la vista con las explosiones y el balanceo de aturdido (1 = normal, 0 = nada)."), ECVF_Default);

void UMW19CameraComponent::AddQuake(float Scale, float Duration)
{
	if (Scale <= 0.01f || Duration <= 0.f) return;
	if (Quakes.Num() >= 4) Quakes.RemoveAt(0);
	Quakes.Add({ Scale, Duration, 0.f, FVector(FMath::FRandRange(0.f, 200.f), FMath::FRandRange(0.f, 200.f), FMath::FRandRange(0.f, 200.f)) });
}

FRotator UMW19CameraComponent::StepQuakes(float DeltaTime)
{
	// Grados del pico con Scale = 1. El golpe entra entero en el primer cuadro y se apaga parejo.
	constexpr float Degrees = 5.f, Hz = 13.f;
	FRotator R = FRotator::ZeroRotator;
	for (int32 i = Quakes.Num() - 1; i >= 0; --i)
	{
		FQuake& Q = Quakes[i];
		const float A = Q.Scale * Degrees * FMath::Square(1.f - Q.Time / Q.Duration), T = Q.Time * Hz;
		R.Pitch += A * FMath::PerlinNoise1D(float(Q.Seed.X) + T);
		R.Yaw += A * 0.8f * FMath::PerlinNoise1D(float(Q.Seed.Y) + T * 0.9f);
		R.Roll += A * 1.1f * FMath::PerlinNoise1D(float(Q.Seed.Z) + T * 0.8f);
		Q.Time += DeltaTime;
		if (Q.Time >= Q.Duration) Quakes.RemoveAt(i);
	}
	if (StunSway > 0.001f)
	{
		// concussion_grenade_mp: la vista se hamaca con un período de 0,75 s, más de costado que de arriba abajo.
		StunSwayTime += DeltaTime;
		const float W = StunSwayTime * 2.f * PI / 0.75f, K = StunSway * (1.f - 0.6f * ADSAlpha);
		R.Pitch += K * 0.9f * FMath::Sin(W * 0.5f + 0.7f);
		R.Yaw += K * 1.1f * FMath::Sin(W * 0.31f);
		R.Roll += K * 2.2f * FMath::Sin(W * 0.42f + 1.3f);
	}
	else StunSwayTime = 0.f;
	return R * FMath::Max(CVarQuakeScale.GetValueOnGameThread(), 0.f);
}

void UMW19CameraComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	Super::GetCameraView(DeltaTime, DesiredView);
	// Giro de tag_camera del mantle: solo la vista (ver MantleCamLocal).
	if (!ActionCamLocal.Equals(FTransform::Identity, 1e-5))
	{
		const FQuat ABase = DesiredView.Rotation.Quaternion();
		DesiredView.Location += ABase.RotateVector(ActionCamLocal.GetLocation());
		DesiredView.Rotation = (ABase * ActionCamLocal.GetRotation()).Rotator();
	}
	if (!MantleCamLocal.Equals(FTransform::Identity, 1e-5))
	{
		const FQuat Base = DesiredView.Rotation.Quaternion();
		DesiredView.Location += Base.RotateVector(MantleCamLocal.GetLocation());
		DesiredView.Rotation = (Base * MantleCamLocal.GetRotation()).Rotator();
	}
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
