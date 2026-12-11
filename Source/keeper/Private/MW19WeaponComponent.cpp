// MW19WeaponComponent.cpp
#include "MW19WeaponComponent.h"
#include "keeper.h"
#include "Curves/CurveFloat.h"
#include "MW19WeaponMotion.h"

// Recuperación orgánica del recoil: en vez de volver a velocidad constante (con 1-2 tiros eso era un salto de 1-2
// cuadros), la velocidad arranca suave (rampa) y frena al acercarse al centro (cola exponencial). El tope sigue
// siendo el recoil control del arma, así un cargador entero tarda lo mismo que antes en volver.
// Los valores son del arma (FWeaponRecoilStats::RecoverTauSec / RecoverRampSec); las variables los pisan para probar.
static TAutoConsoleVariable<int32> CVarIdleSwayUseDelay(TEXT("cg_idleSwayDelay"), 0, TEXT("ADS: 1 = el sway idle espera ADS completo + IdleSwayDelayMs del DA (como antes); 0 = arranca apenas se apunta."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleSwaySpeed(TEXT("cg_idleSwaySpeed"), -1.f,
	TEXT("Sway quieto en ADS: velocidad pico (grados/s) de la deriva de la vista. -1 = IdleADSSwayDegPerSec del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipSpreadStandScale(TEXT("cg_hipSpreadStandScale"), 0.891f,
	TEXT("Cadera: factor de pie / quieto sobre el valor del panel (StandingDeg). Kastov: 7,7 -> 6,86 (cruz 46 px como el video)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHipSpreadMoveScale(TEXT("cg_hipSpreadMoveScale"), 1.69f,
	TEXT("Cadera: factor caminando sobre el valor del panel (MovingDeg). Kastov: 8,8 -> 14,87 (cruz ~100 px como el video)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleSwayYRatio(TEXT("cg_idleSwayYRatio"), 0.6f,
	TEXT("Sway quieto en ADS: amplitud vertical / horizontal de la deriva de la vista (video kastov-m4-sway-ads: ~0,6)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoverTau(TEXT("cg_recoilRecoverTau"), -1.f,
	TEXT("Constante de tiempo (s) de la cola de la recuperación del recoil: cuanto más alta, más suave llega al centro. -1 = la del arma."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoverRamp(TEXT("cg_recoilRecoverRamp"), -1.f,
	TEXT("Segundos que tarda la recuperación en tomar velocidad (arranque suave). 0 = instantáneo. -1 = la del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarRecoilShotLog(TEXT("cg_recoilShotLog"), 0, TEXT("1 = log [RECOIL] del kick de cada tiro (postura, rampa)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoilRefireKeep(TEXT("cg_recoilRefireKeep"), 1.f,
	TEXT("Ráfagas cortas seguidas: fracción de la velocidad de vuelta que queda al volver a disparar (antes 0,25 y se congelaba)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoilRefireRepay(TEXT("cg_recoilRefireRepay"), 0.04f,
	TEXT("Ráfagas cortas seguidas: constante de tiempo (s) con que se devuelve lo que la cámara bajó al deslizarse (el patrón no cambia)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRecoilRefireCoast(TEXT("cg_recoilRefireCoast"), 0.025f,
	TEXT("Ráfagas cortas seguidas: constante de tiempo (s) con que la caída se apaga al volver a disparar. 0 = se corta en el cuadro (antes)."), ECVF_Default);

// Control activo del jugador: mientras tira el mouse hacia abajo (durante o justo después de la ráfaga) la recuperación
// automática se frena en proporción, para no sumar su bajada encima de la mano ni hundir la mira al soltar el gatillo.
static TAutoConsoleVariable<float> CVarCounterRecoilDamp(TEXT("cg_counterRecoilDamp"), 1.f,
	TEXT("Control activo: cuánto frena la recuperación automática del pitch el tirón del mouse hacia abajo (0 = apagado, 1 = la frena entera a cg_counterRecoilRef)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCounterRecoilRef(TEXT("cg_counterRecoilRef"), 5.f,
	TEXT("Control activo: °/s de tirón hacia abajo con el que la recuperación se frena del todo (proporcional por debajo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCounterRecoilRelease(TEXT("cg_counterRecoilRelease"), 0.25f,
	TEXT("Control activo: segundos en que la recuperación vuelve a su ritmo después de soltar el mouse (entra en ~30 ms)."), ECVF_Default);

// Misma convención que FeelOv del Character: variable negativa (por defecto) = manda el stat del arma.
static float RecoilOv(const TAutoConsoleVariable<float>& C, float StatValue)
{
	const float V = C.GetValueOnGameThread();
	return V >= 0.f ? V : StatValue;
}

UMW19WeaponComponent::UMW19WeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UMW19WeaponComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UMW19WeaponComponent::NotifySprintEnded()
{
	NotifyActionEnded(bStanceInAir ? EWeaponActionToFire::SprintInAir : EWeaponActionToFire::Sprint);
}

void UMW19WeaponComponent::NotifyActionEnded(EWeaponActionToFire Action)
{
	float Delay = SprintToFireDelay;
	switch (Action)
	{
	case EWeaponActionToFire::SprintInAir:
		Delay = SprintToFireInAirDelay > 0.f ? SprintToFireInAirDelay : SprintToFireDelay;
		break;
	case EWeaponActionToFire::Slide:
		Delay = SlideToFireDelay > 0.f ? SlideToFireDelay : SprintToFireDelay;
		break;
	case EWeaponActionToFire::Dive:
		Delay = DiveToFireDelay > 0.f ? DiveToFireDelay : SprintToFireDelay;
		break;
	default:
		break;
	}
	SprintEndCooldown = FMath::Max(SprintEndCooldown, Delay);
}

void UMW19WeaponComponent::SetStanceState(float InADSAlpha, float InMoveAlpha, bool bInCrouched, bool bInProne, bool bInAir, bool bInSliding)
{
	StanceADSAlpha = FMath::Clamp(InADSAlpha, 0.f, 1.f);
	StanceMoveAlpha = FMath::Clamp(InMoveAlpha, 0.f, 1.f);
	bStanceCrouched = bInCrouched;
	bStanceProne = bInProne;
	bStanceInAir = bInAir;
	bStanceSliding = bInSliding;
}

FVector2D UMW19WeaponComponent::ConsumeIdleSwayDelta()
{
	const FVector2D Delta = PendingIdleSwayDelta;
	PendingIdleSwayDelta = FVector2D::ZeroVector;
	return Delta;
}

UCurveFloat* UMW19WeaponComponent::GetVerticalCurve() const
{
	return WeaponRecoil.VerticalPatternCurve ? WeaponRecoil.VerticalPatternCurve.Get() : VerticalRecoilCurve.Get();
}

UCurveFloat* UMW19WeaponComponent::GetHorizontalCurve() const
{
	return WeaponRecoil.HorizontalPatternCurve ? WeaponRecoil.HorizontalPatternCurve.Get() : HorizontalRecoilCurve.Get();
}

void UMW19WeaponComponent::TickIdleSway(float DeltaTime)
{
	// Sway idle en ADS: después de IdleSwayDelay apuntando, la mira deriva en un "8" lento cuya
	// velocidad pico es IdleADSSwayDegPerSec. Se aplica como delta a la Control Rotation, así que
	// las balas van a donde apunta la mira (como en MW). Al soltar ADS el sway vuelve a cero suave.
	const bool bFullADS = bIsAiming && StanceADSAlpha >= 0.95f;
	ADSHeldTime = bFullADS ? ADSHeldTime + DeltaTime : 0.f;

	const float SwaySpeed = CVarIdleSwaySpeed.GetValueOnGameThread() >= 0.f ? CVarIdleSwaySpeed.GetValueOnGameThread() : WeaponSway.IdleADSSwayDegPerSec;
	// Activación inmediata (pedido de Ghost): arranca apenas se apunta, sin esperar ADS completo ni IdleSwayDelay (cg_idleSwayDelay 1 = como antes), con rampa de ~0,1 s para no saltar.
	const bool bSwayActive = SwaySpeed > 0.f && bIsAiming && (CVarIdleSwayUseDelay.GetValueOnGameThread() == 0 || (bFullADS && ADSHeldTime * 1000.f >= WeaponSway.IdleSwayDelayMs));
	IdleSwayAmplitudeAlpha = FMath::FInterpConstantTo(IdleSwayAmplitudeAlpha, bSwayActive ? 1.f : 0.f, DeltaTime, bSwayActive ? 10.f : 4.f);

	// Lissajous 1:2 con período de 4 s. Velocidad pico ≈ A·ω (eje X) → A = velocidad / ω.
	// Al moverse o girar, el sway idle se atenúa hacia bg_weaponmotion_idle_max_*_factor, con
	// rampas de idle_movement_smooth_duration_in/out (como en MW).
	const float IdleTarget = MW19WeaponMotion::ComputeIdleMotionTargetFactor(IdleMoveSpeedIps, IdleTurnDegPerSec);
	const float IdleRampSec = IdleTarget < IdleMotionFactor ? MW19WeaponMotion::GetIdleSmoothInSec() : MW19WeaponMotion::GetIdleSmoothOutSec();
	IdleMotionFactor = IdleRampSec > KINDA_SMALL_NUMBER
		? FMath::FInterpConstantTo(IdleMotionFactor, IdleTarget, DeltaTime, 1.f / IdleRampSec)
		: IdleTarget;

	// Cada eje oscila con su propia frecuencia (r_scope_relief_sway_freq_x/y: 1.3 y 1.1 en MW). Al no
	// ser múltiplos, el recorrido no se repite (ping-pong "aleatorio") en vez de un 8 fijo.
	// Velocidad pico del eje X ≈ A·ω·fx → A = velocidad / (ω·fx), así IdleADSSwayDegPerSec se respeta.
	constexpr float Omega = 2.f * PI / 4.f;
	const FVector2D Freq = MW19WeaponMotion::GetIdleSwayFrequencyScale();
	const float Amplitude = SwaySpeed / (Omega * FMath::Max(Freq.X, 0.01f)) * IdleMotionFactor * MW19WeaponMotion::GetSwayScale(); // cg_swayScale
	IdleSwayPhase = FMath::Fmod(IdleSwayPhase + DeltaTime * Omega * Freq.X, 2.f * PI);
	IdleSwayPhaseY = FMath::Fmod(IdleSwayPhaseY + DeltaTime * Omega * Freq.Y, 2.f * PI);

	const FVector2D NewOffset(
		FMath::Sin(IdleSwayPhase) * Amplitude * IdleSwayAmplitudeAlpha,
		FMath::Sin(IdleSwayPhaseY) * CVarIdleSwayYRatio.GetValueOnGameThread() * Amplitude * IdleSwayAmplitudeAlpha);

	PendingIdleSwayDelta += NewOffset - IdleSwayOffset;
	IdleSwayOffset = NewOffset;
}

bool UMW19WeaponComponent::CanFire() const
{
	if (SprintEndCooldown > 0.f || bIsReloading || AmmoInMagazine <= 0)
	{
		return false;
	}

	// TimeBetweenShots (60/RPM) bloquea el disparo entre tiros — sin esto, Input_Fire() (llamado
	// cada frame mientras se mantiene el gatillo) dispararía cada frame.
	const float TimeBetweenShots = 60.f / FMath::Max(RoundsPerMinute, 1.f);
	return TimeSinceLastShot >= TimeBetweenShots;
}

float UMW19WeaponComponent::ComputeTargetHipMaxDeg() const
{
	// Regla común a todas las armas: el Data Asset guarda los valores del panel de MW y se convierten a lo que muestra
	// la cruz con dos factores calibrados con el video kastov-hip-spread-in-movmnt.mp4 (Kastov: panel 7,7 / 8,8 -> cruz
	// 46 / 100 px a 1080p). Los demás estados no están medidos: usan su valor del panel (o el de pie ya convertido).
	FWeaponHipfireSpread S = WeaponSpread;
	S.StandingDeg *= FMath::Max(CVarHipSpreadStandScale.GetValueOnGameThread(), 0.f);
	if (S.MovingDeg > 0.f) S.MovingDeg *= FMath::Max(CVarHipSpreadMoveScale.GetValueOnGameThread(), 0.f);

	// Máximo de cadera según postura/estado: el valor del estado reemplaza al de pie; si el
	// arma no lo define (0), se queda el de pie (sprint sin valor propio usa el de moviéndose).
	if (bStanceSliding)
	{
		return S.Resolve(S.SlidingDeg);
	}
	if (bStanceInAir)
	{
		return S.Resolve(S.JumpingDeg);
	}
	if (bStanceProne)
	{
		return S.Resolve(S.ProneDeg);
	}
	if (bStanceCrouched)
	{
		return S.Resolve(S.CrouchedDeg);
	}
	if (bStanceSprinting)
	{
		return S.ResolveSprint();
	}
	// Quieto → caminando: proporcional a la velocidad (MoveAlpha 0..1 sobre la de caminar).
	return FMath::Lerp(S.StandingDeg, S.Resolve(S.MovingDeg), StanceMoveAlpha);
}

float UMW19WeaponComponent::GetCurrentSpreadDeg() const
{
	if (!bHasWeaponSpread)
	{
		// Arma sin stats de spread en su Data Asset: comportamiento antiguo.
		const float BaseSpread = bIsAiming ? ADSSpreadDeg : HipFireSpreadDeg;
		return BaseSpread * CurrentSpreadMultiplier * PartSpreadMultiplier;
	}

	const FWeaponHipfireSpread& S = WeaponSpread;

	// Suavizado en TickComponent; si todavía no corrió ningún Tick, el objetivo directo.
	const float HipMax = SmoothedHipMaxDeg >= 0.f ? SmoothedHipMaxDeg : ComputeTargetHipMaxDeg();

	// Bloom 0..1 → del primer tiro (MinSpreadFraction) al máximo.
	const float MaxMult = S.MaxSpreadMultiplier;
	const float BloomAlpha = MaxMult > 1.f
		? FMath::Clamp((CurrentSpreadMultiplier - 1.f) / (MaxMult - 1.f), 0.f, 1.f)
		: 1.f;
	const float HipSpread = HipMax * FMath::Lerp(S.MinSpreadFraction, 1.f, BloomAlpha);
	// En ADS completo no hay bloom (MW19-MWIII: la bala va adonde apunta la mira; el bloom en ADS fue cosa de Vanguard).
	const float ADSSpread = S.ADSDeg;

	// Interpolado con el ADSAlpha real de la cámara (no un corte seco hip/ADS).
	return FMath::Lerp(HipSpread, ADSSpread, StanceADSAlpha) * PartSpreadMultiplier;
}

FVector2D UMW19WeaponComponent::FireShot()
{
	if (!CanFire())
	{
		return FVector2D::ZeroVector;
	}

	// --- Munición ---
	AmmoInMagazine = FMath::Max(AmmoInMagazine - 1, 0);

	// --- Spread / bloom --- (el cono real lo aplica el trace del Character con GetCurrentSpreadDeg)
	CurrentSpreadMultiplier = FMath::Min(CurrentSpreadMultiplier + GetSpreadGrowthPerShot(), FMath::Max(GetMaxSpreadMultiplier(), 1.f));

	// --- Recoil por curva ---
	float VerticalRecoil = 0.f;
	float HorizontalRecoil = 0.f;

	const UCurveFloat* VCurve = GetVerticalCurve();
	const UCurveFloat* HCurve = GetHorizontalCurve();
	const float ShotIndex = static_cast<float>(ShotsFiredInBurst);

	// Fase aleatoria de la deriva horizontal, nueva en cada ráfaga (a veces tira a la izq., a veces a la der.).
	if (ShotsFiredInBurst == 0)
	{
		BurstDriftPhase = FMath::FRandRange(0.f, 2.f * PI);
	}

	if (WeaponRecoil.RecoilDegPerSecond > 0.f)
	{
		// Modo stats del arma: kick medio por tiro = (°/s) / (tiros/s). Las curvas solo dan la
		// forma del patrón, normalizadas a la media de la curva vertical.
		const float ShotsPerSecond = FMath::Max(RoundsPerMinute, 1.f) / 60.f;
		const float NominalKick = WeaponRecoil.RecoilDegPerSecond / ShotsPerSecond;
		const float Norm = FMath::Max(VerticalPatternMean, KINDA_SMALL_NUMBER);

		VerticalRecoil = NominalKick * ((VCurve && bVerticalPatternUsable) ? VCurve->GetFloatValue(ShotIndex) / Norm : 1.f);
		HorizontalRecoil = NominalKick * ((HCurve && bHorizontalPatternUsable)
			? HCurve->GetFloatValue(ShotIndex) / Norm
			: FMath::Sin(ShotsFiredInBurst * 0.35f + BurstDriftPhase) * WeaponRecoil.HorizontalDriftRatio);
		// Deriva lateral fija del arma (p. ej. el AK tira a la derecha): entra de a poco en los
		// primeros tiros, así el comienzo de la ráfaga sube casi recto.
		const float BiasRatio = (!bIsAiming && WeaponRecoil.HipHorizontalBiasRatio > -90.f) ? WeaponRecoil.HipHorizontalBiasRatio : WeaponRecoil.HorizontalBiasRatio;
		HorizontalRecoil += NominalKick * BiasRatio
			* FMath::Clamp(ShotIndex / FMath::Max(WeaponRecoil.HorizontalBiasRampShots, 1.f), 0.f, 1.f);

		VerticalRecoil *= WeaponRecoil.AimKickScale;
		HorizontalRecoil *= WeaponRecoil.AimKickScale;
	}
	else
	{
		if (VCurve)
		{
			VerticalRecoil = VCurve->GetFloatValue(ShotIndex);
		}
		else
		{
			// Fallback si no se asignó curva: recoil vertical simple que crece y se satura
			VerticalRecoil = FMath::Min(0.15f + ShotsFiredInBurst * 0.02f, 0.6f);
		}

		if (HCurve)
		{
			HorizontalRecoil = HCurve->GetFloatValue(ShotIndex);
		}
		else
		{
			// Fallback: zigzag simple izquierda/derecha
			HorizontalRecoil = FMath::Sin(ShotsFiredInBurst * 0.9f) * 0.08f;
		}
	}

	if (ShotsFiredInBurst == 0)
	{
		VerticalRecoil *= WeaponRecoil.FirstShotRecoilScale;
		HorizontalRecoil *= WeaponRecoil.FirstShotRecoilScale;
	}

	// Variación aleatoria leve para que no sea idéntico tiro a tiro
	const float Randomness = WeaponRecoil.RecoilDegPerSecond > 0.f ? WeaponRecoil.KickRandomness : RecoilRandomness;
	VerticalRecoil *= FMath::FRandRange(1.f - Randomness, 1.f + Randomness);
	HorizontalRecoil *= FMath::FRandRange(1.f - Randomness, 1.f + Randomness);

	// Rampa por bala (inicio / fin de ráfaga) y postura, como los Starting/EndingKickPercent y los factores de
	// agachado / cuerpo a tierra de IW8.
	{
		float Ramp = 1.f;
		const int32 StartN = WeaponRecoil.StartingKickBullets;
		if (StartN > 0 && ShotsFiredInBurst < StartN)
		{
			Ramp = FMath::Lerp(WeaponRecoil.StartingKickPercent, 1.f, static_cast<float>(ShotsFiredInBurst) / StartN);
		}
		if (WeaponRecoil.EndingKickBullets > 0 && ShotsFiredInBurst >= WeaponRecoil.EndingKickBullets)
		{
			Ramp = WeaponRecoil.EndingKickPercent;
		}
		const float StanceFactor = bStanceProne ? WeaponRecoil.ProneRecoilMultiplier : (bStanceCrouched ? WeaponRecoil.CrouchRecoilMultiplier : 1.f);
		VerticalRecoil *= Ramp * StanceFactor;
		HorizontalRecoil *= Ramp * StanceFactor;
		if (CVarRecoilShotLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[RECOIL] tiro %d postura %s x%.2f: kick vertical %.3f, horizontal %.3f (rampa %.2f)"), ShotsFiredInBurst + 1,
				bStanceProne ? TEXT("tierra") : (bStanceCrouched ? TEXT("agachado") : TEXT("pie")), StanceFactor, VerticalRecoil, HorizontalRecoil, Ramp);
		}
	}

	const float RecoilMult = (bIsAiming ? ADSRecoilMultiplier : WeaponRecoil.HipRecoilScale) * PartRecoilMultiplier;
	VerticalRecoil *= RecoilMult;
	HorizontalRecoil *= RecoilMult;

	// bg_recoil_viewkick_scale: escala global del kick que mueve la mira.
	const float ViewKick = MW19WeaponMotion::GetViewKickScale();
	const FVector2D ShotRecoil(HorizontalRecoil * ViewKick, VerticalRecoil * ViewKick);

	// Solo una fracción del kick se recupera sola después; el resto lo compensa el jugador.
	AccumulatedRecoilOffset += ShotRecoil * RecoilRecoveryFraction * (1.f - FMath::Clamp(WeaponRecoil.ViewKickMaintainFraction, 0.f, 1.f));
	// Interrupción fluida: la velocidad de recuperación en curso no se corta (antes x0,25 y, con el retraso, se congelaba en el
	// mismo cuadro: la caída frenaba en seco antes de la subida). Se desliza y se apaga en cg_recoilRefireCoast (ver TickRecoil).
	RecoveryVelocity *= FMath::Clamp(CVarRecoilRefireKeep.GetValueOnGameThread(), 0.f, 1.f);

	ShotsFiredInBurst++;
	// Fuego continuo: se arrastra el sobrante del frame para que la cadencia sea exacta (600 rpm = 100 ms
	// entre tiros); si se reseteara a 0, cada tiro se iría al frame siguiente y la ráfaga sonaría irregular.
	{
		const float TimeBetweenShots = 60.f / FMath::Max(RoundsPerMinute, 1.f);
		// Solo el sobrante de UN cuadro: con clics rápidos (100-200 ms entre tiros) se arrastraba todo el tiempo de más y la
		// segunda bala salía ~16 ms después de la primera, con el botón todavía apretado o recién soltándose.
		const float Extra = TimeSinceLastShot - TimeBetweenShots;
		TimeSinceLastShot = (Extra > 0.f && Extra <= LastTickDelta + KINDA_SMALL_NUMBER) ? FMath::Min(Extra, TimeBetweenShots * 0.99f) : 0.f;
	}

	BroadcastAmmo();

	return ShotRecoil;
}

void UMW19WeaponComponent::ApplyPlayerAimCompensation(const FVector2D& LookDeltaDeg)
{
	// Mouse en contra del retroceso pendiente: ese tramo ya lo hizo el jugador, no hay que "devolverlo" otra vez.
	const float Scalar = FMath::Max(WeaponRecoil.KickOpposedInputScalar, 0.f);
	auto Discount = [Scalar](double& Off, double Look)
	{
		if (Off * Look < 0.0)
		{
			const double Cut = FMath::Min(FMath::Abs(Off), FMath::Abs(Look) * Scalar);
			Off -= FMath::Sign(Off) * Cut;
		}
	};
	Discount(AccumulatedRecoilOffset.X, LookDeltaDeg.X);
	Discount(AccumulatedRecoilOffset.Y, LookDeltaDeg.Y);
	// Tirón hacia abajo de este cuadro (control activo, cg_counterRecoilDamp).
	if (LookDeltaDeg.Y < 0.0) CounterPullDeg += -LookDeltaDeg.Y;
}

FVector2D UMW19WeaponComponent::ConsumeRecoilRecoveryDelta()
{
	const FVector2D Delta = PendingRecoveryDelta;
	PendingRecoveryDelta = FVector2D::ZeroVector;
	return Delta;
}

void UMW19WeaponComponent::ApplyStatModifiers(const FWeaponAggregatedStats& Stats)
{
	RoundsPerMinute = Stats.RoundsPerMinute;
	PartRecoilMultiplier = Stats.RecoilMultiplier;
	PartSpreadMultiplier = Stats.SpreadMultiplier;
	CurrentMagazineCapacity = FMath::Max(Stats.MagazineCapacity, 1);

	// --- Stats completas del Data Asset del arma ---
	const FWeaponBaseStats& Full = Stats.Full;

	// Recuperación y escala de ADS del recoil: del Data Asset si los define (>= 0), si no las del BP.
	if (DefaultRecoilRecoveryFraction < 0.f) { DefaultRecoilRecoveryFraction = RecoilRecoveryFraction; DefaultADSRecoilMultiplier = ADSRecoilMultiplier; }
	RecoilRecoveryFraction = Full.Recoil.RecoveryFraction >= 0.f ? Full.Recoil.RecoveryFraction : DefaultRecoilRecoveryFraction;
	ADSRecoilMultiplier = Full.Recoil.ADSRecoilScale >= 0.f ? Full.Recoil.ADSRecoilScale : DefaultADSRecoilMultiplier;

	// Con un arma equipada, el spread sale siempre de su Data Asset (HipFireSpreadDeg/ADSSpreadDeg
	// del componente quedan solo como fallback sin arma).
	// Incluye el bloom (SpreadGrowthPerShot, MaxSpreadMultiplier, BloomRecoverySpeed) y el
	// suavizado entre posturas (StanceBlendSpeed).
	bHasWeaponSpread = true;
	WeaponSpread = Full.Spread;
	SmoothedHipMaxDeg = -1.f; // arma/piezas nuevas: arrancar en el valor exacto, sin interpolar desde el arma anterior
	WeaponRecoil = Full.Recoil;
	WeaponSway = Full.Sway;
	WeaponReserveMagazines = Full.ReserveMagazines;

	const FWeaponHandlingStats& H = Full.Handling;
	WeaponReloadTime = H.ReloadTimeMs / 1000.f;
	if (H.SprintToFireMs > 0.f)
	{
		SprintToFireDelay = H.SprintToFireMs / 1000.f;
	}
	SprintToFireInAirDelay = H.SprintToFireInAirMs / 1000.f;
	SlideToFireDelay = H.SlideToFireMs / 1000.f;
	DiveToFireDelay = H.DiveToFireMs / 1000.f;

	// Media de la curva vertical sobre un cargador, para usarla solo como "forma" del patrón.
	VerticalPatternMean = 1.f;
	bVerticalPatternUsable = false;
	bHorizontalPatternUsable = false;
	if (const UCurveFloat* VCurve = GetVerticalCurve())
	{
		float Sum = 0.f;
		for (int32 i = 0; i < CurrentMagazineCapacity; ++i)
		{
			Sum += FMath::Abs(VCurve->GetFloatValue(static_cast<float>(i)));
		}
		const float Mean = Sum / CurrentMagazineCapacity;
		bVerticalPatternUsable = Mean > KINDA_SMALL_NUMBER;
		VerticalPatternMean = bVerticalPatternUsable ? Mean : 1.f;
	}
	if (const UCurveFloat* HCurve = GetHorizontalCurve())
	{
		for (int32 i = 0; i < CurrentMagazineCapacity && !bHorizontalPatternUsable; ++i)
		{
			bHorizontalPatternUsable = FMath::Abs(HCurve->GetFloatValue(static_cast<float>(i))) > KINDA_SMALL_NUMBER;
		}
	}

	// Si se cambió a un cargador más chico, lo que sobra vuelve a la reserva (permitimos +1 en recámara).
	const int32 MaxInMag = CurrentMagazineCapacity + (bChamberRoundOnTacticalReload ? 1 : 0);
	if (AmmoInMagazine > MaxInMag)
	{
		ReserveAmmo += AmmoInMagazine - MaxInMag;
		AmmoInMagazine = MaxInMag;
	}

	BroadcastAmmo();

	// Nota: EffectiveRange y Damage se usan desde el trace del Character, y ADSSpeedMultiplier
	// desde la cámara — este componente no los necesita directamente.
}

void UMW19WeaponComponent::ResetAmmoForNewWeapon()
{
	if (bIsReloading)
	{
		bIsReloading = false;
		OnReloadStateChanged.Broadcast(false);
	}

	if (WeaponReserveMagazines > 0)
	{
		// Reserva definida por el arma: N cargadores completos.
		MaxReserveAmmo = CurrentMagazineCapacity * WeaponReserveMagazines;
		StartingReserveAmmo = MaxReserveAmmo;
	}

	AmmoInMagazine = CurrentMagazineCapacity;
	ReserveAmmo = FMath::Min(StartingReserveAmmo, MaxReserveAmmo);
	ADSHeldTime = 0.f;
	IdleSwayAmplitudeAlpha = 0.f;
	PendingIdleSwayDelta -= IdleSwayOffset;
	IdleSwayOffset = FVector2D::ZeroVector;
	ShotsFiredInBurst = 0;
	CurrentSpreadMultiplier = 1.f;
	AccumulatedRecoilOffset = FVector2D::ZeroVector;
	PendingRecoveryDelta = FVector2D::ZeroVector;

	BroadcastAmmo();
}

static TAutoConsoleVariable<int32> CVarSprintReload(TEXT("cg_sprintReload"), 1,
	TEXT("1 = se puede recargar esprintando: recargar no corta el sprint y esprintar no cancela la recarga (MW19). 0 = como antes (el sprint la cancela)."), ECVF_Default);

bool UMW19WeaponComponent::AllowsSprintReload()
{
	return CVarSprintReload.GetValueOnGameThread() != 0;
}

bool UMW19WeaponComponent::CanReload() const
{
	return !bIsReloading && ReserveAmmo > 0 && AmmoInMagazine < CurrentMagazineCapacity;
}

bool UMW19WeaponComponent::StartReload(float Duration)
{
	if (!CanReload())
	{
		return false;
	}

	bIsReloading = true;
	bReloadCommitted = false;
	bReloadWasTactical = AmmoInMagazine > 0;
	ReloadDuration = Duration > KINDA_SMALL_NUMBER ? Duration : FallbackReloadDuration;
	ReloadTimeElapsed = 0.f;

	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-AMMO] StartReload: %d/%d (reserva %d), %s, %.2fs"),
		AmmoInMagazine, CurrentMagazineCapacity, ReserveAmmo,
		bReloadWasTactical ? TEXT("táctica") : TEXT("en vacío"), ReloadDuration);

	OnReloadStateChanged.Broadcast(true);
	return true;
}

void UMW19WeaponComponent::CancelReload()
{
	if (!bIsReloading)
	{
		return;
	}

	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-AMMO] CancelReload (balas ya transferidas: %s)"),
		bReloadCommitted ? TEXT("sí") : TEXT("no"));

	bIsReloading = false;
	OnReloadStateChanged.Broadcast(false);
}

void UMW19WeaponComponent::CommitReloadAmmo()
{
	if (bReloadCommitted)
	{
		return;
	}
	bReloadCommitted = true;

	const int32 TargetInMag = CurrentMagazineCapacity
		+ ((bReloadWasTactical && bChamberRoundOnTacticalReload) ? 1 : 0);
	const int32 Needed = FMath::Max(TargetInMag - AmmoInMagazine, 0);
	const int32 Taken = FMath::Min(Needed, ReserveAmmo);

	AmmoInMagazine += Taken;
	ReserveAmmo -= Taken;

	BroadcastAmmo();
}

void UMW19WeaponComponent::FinishReload()
{
	CommitReloadAmmo();
	bIsReloading = false;

	// Cargador nuevo = patrón de recoil y bloom desde cero.
	ShotsFiredInBurst = 0;
	CurrentSpreadMultiplier = 1.f;

	OnReloadStateChanged.Broadcast(false);
}

void UMW19WeaponComponent::AddReserveAmmo(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}
	ReserveAmmo = FMath::Min(ReserveAmmo + Amount, MaxReserveAmmo);
	BroadcastAmmo();
}

void UMW19WeaponComponent::BroadcastAmmo()
{
	OnAmmoChanged.Broadcast(AmmoInMagazine, ReserveAmmo);
}

void UMW19WeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (SprintEndCooldown > 0.f)
	{
		SprintEndCooldown -= DeltaTime;
	}

	TimeSinceLastShot += DeltaTime;
	LastTickDelta = DeltaTime;

	// --- Recarga ---
	if (bIsReloading)
	{
		ReloadTimeElapsed += DeltaTime;
		if (!bReloadCommitted && ReloadTimeElapsed >= ReloadDuration * ReloadCommitFraction)
		{
			CommitReloadAmmo();
		}
		if (ReloadTimeElapsed >= ReloadDuration)
		{
			FinishReload();
		}
	}

	const float TimeBetweenShots = 60.f / FMath::Max(RoundsPerMinute, 1.f);

	// El patrón de recoil vuelve al primer tiro tras bg_weaponmotion_recoil_anim_time_reset_cooldown
	// (300 ms en MW) sin disparar; el bloom de spread empieza a recuperarse apenas se suelta el gatillo.
	if (TimeSinceLastShot > FMath::Max(TimeBetweenShots * 1.5f, MW19WeaponMotion::GetRecoilResetCooldownSec()))
	{
		ShotsFiredInBurst = 0;
	}
	if (TimeSinceLastShot > TimeBetweenShots * 1.5f)
	{
		CurrentSpreadMultiplier = FMath::FInterpTo(CurrentSpreadMultiplier, 1.f, DeltaTime, GetBloomRecoverySpeed());
	}

	// Dispersión de postura suavizada (quieto/caminar/sprint/agachado/salto...): la retícula y el
	// cono de las balas se abren y cierran de forma continua, sin saltos.
	if (bHasWeaponSpread)
	{
		const float Target = ComputeTargetHipMaxDeg();
		const float BlendSpeed = WeaponSpread.StanceBlendSpeed;
		SmoothedHipMaxDeg = (SmoothedHipMaxDeg < 0.f || BlendSpeed <= 0.f)
			? Target
			: FMath::FInterpTo(SmoothedHipMaxDeg, Target, DeltaTime, BlendSpeed);
	}

	// Recupera (pull-down) la parte recuperable del recoil hacia cero con física de resorte subamortiguado:
	// - En cadera: espera, ω y ζ de FWeaponFeelStats (HipRecovery*), nunca antes de que pueda salir el próximo tiro.
	// - En ADS: RecoveryDelay >= 1.75x el intervalo entre tiros, para que la mira trepe libremente en ráfagas.
	const float BaseDelay = WeaponRecoil.RecoveryDelayMs > 0.f
		? WeaponRecoil.RecoveryDelayMs / 1000.f
		: TimeBetweenShots * 1.5f;
	const float RecoveryDelay = bIsAiming
		? FMath::Max(BaseDelay, TimeBetweenShots * 1.75f)
		: FMath::Max(HipRecoveryDelay, TimeBetweenShots * 1.1f);
	const float DelayRampWindow = FMath::Max(RecoveryDelay * 0.75f, 0.08f);
	const float RawAlpha = FMath::Clamp((TimeSinceLastShot - RecoveryDelay) / DelayRampWindow, 0.f, 1.f);
	const float RecoveryAlpha = FMath::SmoothStep(0.f, 1.f, RawAlpha);
	// Control activo (cg_counterRecoilDamp): envolvente del tirón hacia abajo del jugador (°/s respecto de cg_counterRecoilRef),
	// rápida al entrar y suave al soltar. Frena solo la recuperación del pitch, como si su reloj fuera más lento: no se acumula
	// velocidad mientras está frenada y retoma sin saltos.
	float PitchTimeScale = 1.f;
	{
		const float Rate = DeltaTime > 0.f ? CounterPullDeg / DeltaTime : 0.f;
		CounterPullDeg = 0.f;
		const float Damp = FMath::Clamp(CVarCounterRecoilDamp.GetValueOnGameThread(), 0.f, 1.f);
		const float Target = Damp > 0.f ? FMath::Clamp(Rate / FMath::Max(CVarCounterRecoilRef.GetValueOnGameThread(), 0.1f), 0.f, 1.f) : 0.f;
		const float Tau = Target > CounterPullEnv ? 0.03f : FMath::Max(CVarCounterRecoilRelease.GetValueOnGameThread(), 0.01f);
		CounterPullEnv += (Target - CounterPullEnv) * (1.f - FMath::Exp(-DeltaTime / Tau));
		PitchTimeScale = 1.f - Damp * CounterPullEnv;
	}
	if (RecoveryAlpha > 0.f && DeltaTime > 0.f)
	{
		const FVector2D Before = AccumulatedRecoilOffset;
		const float HSpeed = WeaponRecoil.HorizontalRecoilControlDegPerSec;
		const float VSpeed = WeaponRecoil.VerticalRecoilControlDegPerSec;
		const float Tau = FMath::Max(RecoilOv(CVarRecoverTau, WeaponRecoil.RecoverTauSec), 0.015f);
		const float Ramp = FMath::Max(RecoilOv(CVarRecoverRamp, WeaponRecoil.RecoverRampSec), 0.01f);
		const float ADSOmega = 0.85f / FMath::Max(Tau, Ramp);
		const float Omega = (bIsAiming ? ADSOmega : HipRecoveryOmega) * FMath::Sqrt(RecoveryAlpha);
		const float Zeta = bIsAiming ? 0.78f : HipRecoveryZeta;

		auto RecoverSpring = [&](double& Off, double& Vel, float MaxSpeed, float Dt, float W)
		{
			if (FMath::IsNearlyZero(Off, 1e-4) && FMath::IsNearlyZero(Vel, 1e-3))
			{
				Off = 0.0;
				Vel = 0.0;
				return;
			}
			const double Acc = -Off * (W * W) - Vel * (2.0 * Zeta * W);
			Vel += Acc * Dt;
			if (MaxSpeed > 0.f)
			{
				Vel = FMath::Clamp(Vel, -(double)MaxSpeed, (double)MaxSpeed);
			}
			Off += Vel * Dt;
		};

		const float FallbackSpeed = FMath::Max(RecoilRecoverySpeed, 1.f) * 15.f;
		// Desfase por eje (cg_recoilAxisPhase): el yaw vuelve algo más lento que el pitch.
		RecoverSpring(AccumulatedRecoilOffset.X, RecoveryVelocity.X, HSpeed > 0.f ? HSpeed : FallbackSpeed, DeltaTime, Omega * MW19WeaponMotion::GetRecoilAxisLateralScale());
		RecoverSpring(AccumulatedRecoilOffset.Y, RecoveryVelocity.Y, VSpeed > 0.f ? VSpeed : FallbackSpeed, DeltaTime * PitchTimeScale, Omega);
		PendingRecoveryDelta += AccumulatedRecoilOffset - Before;
	}
	else if (DeltaTime > 0.f && !RecoveryVelocity.IsNearlyZero(1e-3))
	{
		// Re-disparo en plena vuelta: la caída se desliza y se apaga en ~2 cuadros mientras sube la patada (transición orgánica).
		// Solo mueve la cámara: el recoil acumulado no cambia y lo bajado se devuelve abajo, así el patrón queda idéntico.
		const float Coast = CVarRecoilRefireCoast.GetValueOnGameThread();
		if (Coast > 0.f)
		{
			const double Decay = FMath::Exp(-DeltaTime / Coast);
			const FVector2D Step = FVector2D(RecoveryVelocity) * (Coast * (1.0 - Decay)); // integral exacta de v·e^(-t/τ)
			PendingRecoveryDelta += Step;
			RecoilCoastDebt += Step;
			RecoveryVelocity *= Decay;
		}
		else
		{
			RecoveryVelocity = FVector2D::ZeroVector;
		}
	}
	if (DeltaTime > 0.f && !RecoilCoastDebt.IsNearlyZero(1e-5))
	{
		// Devolución suave (cg_recoilRefireRepay): la patada sube un poco más empinada y llega al mismo pico que antes.
		const float Repay = FMath::Max(CVarRecoilRefireRepay.GetValueOnGameThread(), 0.f);
		const FVector2D R = Repay > 0.f ? RecoilCoastDebt * (1.0 - FMath::Exp(-DeltaTime / Repay)) : RecoilCoastDebt;
		PendingRecoveryDelta -= R;
		RecoilCoastDebt -= R;
	}

	TickIdleSway(DeltaTime);
}

void UMW19WeaponComponent::SetAmmoState(int32 InAmmoInMagazine, int32 InReserveAmmo)
{
	if (bIsReloading)
	{
		bIsReloading = false;
		OnReloadStateChanged.Broadcast(false);
	}
	// +1: bala en recámara tras una recarga táctica.
	AmmoInMagazine = FMath::Clamp(InAmmoInMagazine, 0, CurrentMagazineCapacity + 1);
	ReserveAmmo = FMath::Clamp(InReserveAmmo, 0, FMath::Max(MaxReserveAmmo, InReserveAmmo));
	BroadcastAmmo();
}
