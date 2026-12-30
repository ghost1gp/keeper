// MW19MovementComponent.cpp
#include "MW19MovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "keeper.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"

static TAutoConsoleVariable<float> CVarSlideDownTime(TEXT("cg_slideDownTime"), 0.4f,
	TEXT("Duracion (s) de la bajada de la camara al empezar el slide, con curva S. 0 = exponencial vieja."), ECVF_Default);
static TAutoConsoleVariable<float> CVarJumpHeight(TEXT("cg_jumpHeight"), -1.f,
	TEXT("Altura del salto en cm (JumpZVelocity = sqrt(2 g h) con la gravedad del componente). -1 = JumpApexHeight del componente (73)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCrouchTime(TEXT("cg_crouchTime"), -1.f,
	TEXT("Duración (s) de agacharse / pararse con curva S. -1 = CrouchTransitionTime del componente (0,22), 0 = exponencial vieja."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarShowSpeed(TEXT("cg_showSpeed"), 0,
	TEXT("1 = velocidad horizontal (u/s y m/s), tope, dirección del movimiento y estado en pantalla. 2 = además el detalle de clamps y velocidades del arma."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarDirSpeed(TEXT("cg_dirSpeed"), 1,
	TEXT("1 = velocidad por dirección del arma (costado / atrás, WeaponStats Mobility). 0 = misma velocidad en todas las direcciones (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideFriction(TEXT("cg_slideFriction"), -1.f,
	TEXT("Fricción del slide (-1 = SlideFriction del componente, 0,23; antes 0,35 y 0,15)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideBraking(TEXT("cg_slideBraking"), -1.f,
	TEXT("Frenado fijo del slide en cm/s² (-1 = SlideBraking del componente, 250)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideJumpScale(TEXT("cg_slideJumpScale"), -1.f,
	TEXT("Fracción de la velocidad horizontal que conserva el salto desde un slide (-1 = SlideJumpSpeedScale, 0,92; 1 = sin recorte)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSlideJumpAirBraking(TEXT("cg_slideJumpAirBraking"), -1.f,
	TEXT("Frenado horizontal en el aire tras saltar desde un slide, cm/s² hasta la velocidad de caminar (-1 = SlideJumpAirBraking, 220; 0 = sin frenado)."), ECVF_Default);

UMW19MovementComponent::UMW19MovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetNetworkMoveDataContainer(NetMoveContainer); // qué manda el cliente en cada movimiento (MW19MovementNet.h)

	// SIN ESTO, Crouch() no hace absolutamente nada — bCanCrouch es false por default en
	// Unreal, y CanCrouchInCurrentState() lo chequea antes de agachar. No tira ningún error,
	// simplemente no pasa nada, que es justo el síntoma que veníamos viendo.
	NavAgentProps.bCanCrouch = true;
	// El motor frena en el borde a quien está agachado: el slide se clavaba en la orilla de una plataforma en vez de caer.
	bCanWalkOffLedgesWhenCrouching = true;

	// Salto con gravedad firme estilo MW19 (ver JumpApexHeight): g = 980 * 1,65 = 1617 cm/s², v = sqrt(2 * 1617 * 73) = 486 cm/s,
	// 0,3 s hasta el punto más alto. Los escalones hasta 45 cm se suben caminando.
	GravityScale = 1.65f;
	JumpZVelocity = 486.f;
	MaxStepHeight = 45.f;

	MaxWalkSpeed = WalkSpeed;
	CurrentTargetSpeed = WalkSpeed;
	MaxWalkSpeedCrouched = CrouchSpeed;

	// Guardamos los valores "normales" del motor para poder restaurarlos después del slide
	OriginalGroundFriction = GroundFriction;
	OriginalBrakingDeceleration = BrakingDecelerationWalking;
}

void UMW19MovementComponent::UpdateJumpVelocity()
{
	const float Cv = CVarJumpHeight.GetValueOnGameThread();
	const float H = Cv >= 0.f ? Cv : JumpApexHeight;
	if (H > 0.f)
	{
		JumpZVelocity = FMath::Sqrt(2.f * FMath::Abs(GetGravityZ()) * H);
	}
}

void UMW19MovementComponent::BeginPlay()
{
	Super::BeginPlay();
	UpdateJumpVelocity();
	UE_LOG(LogKeeper, Display, TEXT("[JUMP] %s: gravedad %.0f cm/s² (x%.2f), JumpZVelocity %.0f cm/s -> %.1f cm, MaxStepHeight %.0f"), *GetNameSafe(GetOwner()),
		-GetGravityZ(), GravityScale, JumpZVelocity, JumpZVelocity * JumpZVelocity / (2.f * FMath::Max(1.f, FMath::Abs(GetGravityZ()))), MaxStepHeight);
	OriginalGroundFriction = GroundFriction;
	OriginalBrakingDeceleration = BrakingDecelerationWalking;

	if (ACharacter* Owner = Cast<ACharacter>(GetOwner()))
	{
		if (UCapsuleComponent* Capsule = Owner->GetCapsuleComponent())
		{
			StandingCapsuleHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
		}
	}
}

void UMW19MovementComponent::Crouch(bool bClientSimulation)
{
	if (!bClientSimulation && !CanCrouchInCurrentState())
	{
		return;
	}

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	// A propósito NO tocamos la cápsula acá — eso lo hace TickCapsuleHeight() de forma suave,
	// todos los frames. Esta función solo deja el estado interno del motor consistente
	// (bWantsToCrouch/bIsCrouched), que es lo que evita que se auto-revierta cada frame.
	if (!bClientSimulation)
	{
		Owner->bIsCrouched = true;
	}
	Owner->OnStartCrouch(0.f, 0.f);
}

void UMW19MovementComponent::UnCrouch(bool bClientSimulation)
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	if (!bClientSimulation)
	{
		// Con algo encima no entra parado: sigue agachado y se para solo cuando hay lugar (el motor lo reintenta cada movimiento).
		// En el servidor y en las repeticiones manda lo que ya decidió el cliente.
		if (CurrentState != EMW19MovementState::Prone && !IsNetDriven() && !Owner->bClientUpdating && !CanStandUpTo(StandingCapsuleHalfHeight))
		{
			bStandBlocked = true;
			bStandingFromSlideCancel = false;
			return;
		}
		bStandBlocked = false;
		Owner->bIsCrouched = false;
	}
	Owner->OnEndCrouch(0.f, 0.f);
}

float UMW19MovementComponent::GetMaxSpeed() const
{
	// En red el movimiento entero usa el tope con el que lo simuló el cliente (MW19MovementNet).
	return MoveSpeedCap >= 0.f ? MoveSpeedCap : ComputeMaxSpeed();
}

float UMW19MovementComponent::ComputeMaxSpeed() const
{
	// Base del motor: ya resuelve correctamente Walking/Crouched/Swimming/etc. por su cuenta,
	// leyendo MaxWalkSpeed/MaxWalkSpeedCrouched (que TickSprint sigue actualizando como
	// siempre, con su curva de aceleración) — no tocamos nada de eso.
	float Speed = Super::GetMaxSpeed();

	// Prone no es un modo nativo del motor, así que lo pisamos acá directo.
	if (CurrentState == EMW19MovementState::Prone)
	{
		Speed = ProneSpeed * WeaponSpeedMultiplier;
	}

	// Inercia/fatiga/frenado de aterrizaje: clamps TEMPORALES, calculados fresco cada frame —
	// nunca escriben sobre ninguna property persistente, así que no hay riesgo de que se
	// queden "pegados" después de que termine la ventana correspondiente.
	// Saliendo de un slide cancelado no se frena al pararse (en MW se conserva el impulso y se sigue esprintando).
	if (bStandingFromSlideCancel)
	{
	}
	else if (bIsCapsuleTransitioning)
	{
		Speed = FMath::Min(Speed, WalkSpeed * TransitionSpeedMultiplier * WeaponSpeedMultiplier);
	}
	else if (SettleTimeRemaining > 0.f)
	{
		Speed = FMath::Min(Speed, WalkSpeed * SettleSpeedMultiplier * WeaponSpeedMultiplier);
	}

	if (LandingBrakeTimeRemaining > 0.f)
	{
		Speed = FMath::Min(Speed, WalkSpeed * LandingBrakeSpeedMultiplier * WeaponSpeedMultiplier);
	}

	// Velocidad apuntando del arma (bAimingBlocksSprint = está en ADS). No limita el slide.
	if (bAimingBlocksSprint && WeaponADSMoveSpeed > 0.f && CurrentState != EMW19MovementState::Sliding
		&& MovementMode == MOVE_Walking)
	{
		Speed = FMath::Min(Speed, WeaponADSMoveSpeed * WeaponSpeedMultiplier);
	}

	// De costado / hacia atrás más lento, por arma (cadera o ADS).
	Speed *= GetDirectionalSpeedMultiplier();
	// Aturdidora encima: queda el 40 %.
	if (CurrentState != EMW19MovementState::Sliding) Speed *= FMath::Lerp(1.f, 0.4f, StunAlpha);

	return Speed;
}

void UMW19MovementComponent::SetWeaponDirectionalSpeed(float HipStrafe, float HipBack, float ADSStrafe, float ADSBack)
{
	WeaponStrafeMult = HipStrafe;
	WeaponBackMult = HipBack;
	WeaponADSStrafeMult = ADSStrafe;
	WeaponADSBackMult = ADSBack;
}

void UMW19MovementComponent::GetDirectionalSpeedScales(float& OutStrafe, float& OutBack) const
{
	OutStrafe = WeaponStrafeMult > 0.f ? WeaponStrafeMult : DefaultStrafeSpeedMultiplier;
	OutBack = WeaponBackMult > 0.f ? WeaponBackMult : DefaultBackSpeedMultiplier;
	if (bAimingBlocksSprint)
	{
		if (WeaponADSStrafeMult > 0.f) OutStrafe = WeaponADSStrafeMult;
		if (WeaponADSBackMult > 0.f) OutBack = WeaponADSBackMult;
	}
}

float UMW19MovementComponent::GetDirectionalSpeedMultiplier() const
{
	if (CVarDirSpeed.GetValueOnGameThread() == 0 || !CharacterOwner) return 1.f;
	if (CurrentState == EMW19MovementState::Sprinting || CurrentState == EMW19MovementState::Sliding
		|| CurrentState == EMW19MovementState::Mantling || CurrentState == EMW19MovementState::Prone) return 1.f;
	if (MovementMode != MOVE_Walking && MovementMode != MOVE_NavWalking) return 1.f;
	// Por el input (la aceleración pedida), no por la velocidad: al soltar las teclas el frenado no cambia.
	const FVector A = Acceleration.GetSafeNormal2D();
	if (A.IsNearlyZero()) return 1.f;
	const float F = FVector::DotProduct(A, CharacterOwner->GetActorForwardVector().GetSafeNormal2D());
	float Strafe, Back;
	GetDirectionalSpeedScales(Strafe, Back);
	// Mezcla por componentes al cuadrado: adelante 1, costado Strafe, atrás Back; W+D = 0,5 + 0,5 x Strafe.
	const float Fwd = FMath::Max(F, 0.f), Bwd = FMath::Max(-F, 0.f);
	return Fwd * Fwd + FMath::Max(1.f - F * F, 0.f) * Strafe + Bwd * Bwd * Back;
}

bool UMW19MovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	const bool bFromSlide = bSlideJumpPending;
	const bool bJumped = Super::DoJump(bReplayingMoves, DeltaTime); // adentro vuelve a llamar a CanJump: el aviso se borra después
	bSlideJumpPending = false;
	if (!bJumped)
	{
		return false;
	}
	if (bFromSlide)
	{
		if (!bReplayingMoves) bMoveSlideJump = true; // va en el movimiento que sale ahora
		// Saltar desde el slide ya no conserva todo el impulso (antes salía a la velocidad del slide y no frenaba en el aire).
		const float Cv = CVarSlideJumpScale.GetValueOnGameThread();
		const float Scale = FMath::Clamp(Cv >= 0.f ? Cv : SlideJumpSpeedScale, 0.f, 1.f);
		Velocity.X *= Scale;
		Velocity.Y *= Scale;
		bSlideJumpAir = true;
		SlideJumpAirCap = Velocity.Size2D();
	}
	return true;
}

void UMW19MovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
	// En el aire después de un salto desde el slide: frena hasta la velocidad de caminar del arma (el aire normal no frena nada:
	// BrakingDecelerationFalling y FallingLateralFriction están en 0).
	if (bSlideJumpAir && IsFalling())
	{
		const float Cv = CVarSlideJumpAirBraking.GetValueOnGameThread();
		const float Brake = Cv >= 0.f ? Cv : SlideJumpAirBraking;
		const float Target = WalkSpeed * WeaponSpeedMultiplier;
		// Tope que baja con el tiempo (el control en el aire volvía a acelerar hasta el tope de sprint en cada cuadro).
		SlideJumpAirCap = Brake > 0.f ? FMath::Max(Target, SlideJumpAirCap - Brake * DeltaTime) : SlideJumpAirCap;
		const float S = Velocity.Size2D();
		if (S > SlideJumpAirCap && S > KINDA_SMALL_NUMBER)
		{
			const float K = SlideJumpAirCap / S;
			Velocity.X *= K;
			Velocity.Y *= K;
		}
	}
	// Envión del golpe cuerpo a cuerpo: manda sobre el input y el frenado, solo en el piso.
	if (LungeSpeed > 0 && IsMovingOnGround())
	{
		const FVector Dir = FRotator(0.f, FRotator::DecompressAxisFromShort(LungeYaw), 0.f).Vector();
		Velocity.X = Dir.X * LungeSpeed;
		Velocity.Y = Dir.Y * LungeSpeed;
	}
}

void UMW19MovementComponent::StartMeleeLunge(const FVector& Dir, float SpeedCmS, float Seconds)
{
	if (Dir.SizeSquared2D() < KINDA_SMALL_NUMBER || SpeedCmS < 1.f || Seconds <= 0.f || !IsMovingOnGround()) return;
	LungeYaw = FRotator::CompressAxisToShort(Dir.Rotation().Yaw);
	LungeSpeed = (uint16)FMath::RoundToInt(FMath::Min(SpeedCmS, MaxLungeSpeed));
	LungeTimeLeft = FMath::Min(Seconds, MaxLungeTime);
}

void UMW19MovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateJumpVelocity();
	// El salto ya se procesó en este cuadro (o no se pudo): el aviso de "salto desde slide" no queda para otro salto.
	bSlideJumpPending = false;
	if (bSlideJumpAir && !IsFalling())
	{
		bSlideJumpAir = false;
	}
	// Peón de un cliente en el servidor, o copia en otro cliente: el estado y la cápsula llegan por la red, no se calculan acá.
	if (IsNetDriven())
	{
		SyncMeshToCapsule();
		return;
	}
	// Tirarse pedido en el aire. No va en NotifyLanded: el motor avisa del aterrizaje cuando todavía figura cayendo.
	if (bProneOnLand && IsMovingOnGround())
	{
		bProneOnLand = false;
		if (CurrentState != EMW19MovementState::Prone) TryProne();
	}
	if (CharacterOwner && !(CharacterOwner->GetLocalRole() == ROLE_AutonomousProxy))
	{
		bMoveSlideStart = bMoveSlideJump = false; // sin cliente no hay movimiento que mandar
	}
	if (LungeSpeed > 0 && (LungeTimeLeft -= DeltaTime) <= 0.f)
	{
		StopMeleeLunge();
	}

	if (SlideCooldownRemaining > 0.f)
	{
		SlideCooldownRemaining -= DeltaTime;
	}
	if (SlideExitGraceRemaining > 0.f)
	{
		SlideExitGraceRemaining -= DeltaTime;
		// Se quedó agachado: para volver a correr hay que pedirlo (si no, pararse más tarde arrancaba a correr solo).
		if (SlideExitGraceRemaining <= 0.f && bCrouchedFromSlide && bWantsToCrouch) StopSprint();
	}
	if (bCrouchedFromSlide && (CurrentState == EMW19MovementState::Prone || !(CharacterOwner && CharacterOwner->bIsCrouched)))
	{
		bCrouchedFromSlide = false;
	}

	TimeSinceLastSprintPress += DeltaTime;

	if (bIsSuperSprinting)
	{
		SuperSprintTimeRemaining -= DeltaTime;
		if (SuperSprintTimeRemaining <= 0.f)
		{
			bIsSuperSprinting = false;
			SuperSprintCooldownRemaining = SuperSprintCooldown;
		}
	}
	else if (SuperSprintCooldownRemaining > 0.f)
	{
		SuperSprintCooldownRemaining -= DeltaTime;
		if (SuperSprintCooldownRemaining <= 0.f && bSuperSprintQueued && !bAimingBlocksSprint && IsSuperSprintEnabled())
		{
			// El cooldown recién terminó y el jugador seguía "pidiendo" Super Sprint (spameó
			// Shift mientras esperaba) — lo disparamos automáticamente en este mismo frame,
			// sin necesitar otro double-tap cronometrado justo en el instante exacto.
			bSuperSprintQueued = false;
			bIsSuperSprinting = true;
			SuperSprintTimeRemaining = SuperSprintDuration;
			bWantsToSprint = true;
			UE_LOG(LogKeeper, Verbose, TEXT("[MW19-SPRINT] AUTO-FIRE (cooldown terminó con cola pendiente) t=%.3f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
		}
	}

	// Sin importar el estado, siempre interpolamos la cápsula hacia la altura que corresponda
	// (de pie/agachado/tumbado) — así las 3 transiciones se sienten parejas entre sí.
	TickCapsuleHeight(DeltaTime);
	SyncMeshToCapsule();

	switch (CurrentState)
	{
	case EMW19MovementState::Sprinting:
		TickSprint(DeltaTime);
		break;
	case EMW19MovementState::Sliding:
		TickSlide(DeltaTime);
		break;
	case EMW19MovementState::Mantling:
		TickMantle(DeltaTime);
		break;
	case EMW19MovementState::Prone:
		// Nada que actualizar frame a frame acá — la velocidad ya quedó fija en ProneSpeed
		// al entrar (TryProne). Ojo: NO cae en el default/TickSprint a propósito, porque
		// TickSprint podría reevaluar el sprint y sacarte de Prone sin que lo pidieras.
		break;
	default:
		// Interpolamos igual la velocidad target incluso fuera de sprint,
		// para que frenar a Walk también tenga una desaceleración suave.
		TickSprint(DeltaTime);
		break;
	}

	// Los timers de inercia/acomodo/aterrizaje se cuentan acá — el CLAMP en sí (que antes
	// escribía directo sobre MaxWalkSpeed/MaxWalkSpeedCrouched y se quedaba pegado ahí para
	// siempre después de que la ventana terminaba) ahora vive en GetMaxSpeed(), que el motor
	// recalcula fresco cada frame sin persistir nada.
	if (SettleTimeRemaining > 0.f)
	{
		SettleTimeRemaining -= DeltaTime;
	}
	if (LandingBrakeTimeRemaining > 0.f)
	{
		LandingBrakeTimeRemaining -= DeltaTime;
	}

	if ((bShowSpeedDebug || CVarShowSpeed.GetValueOnGameThread() > 0) && CharacterOwner && CharacterOwner->IsLocallyControlled() && CharacterOwner->IsPlayerControlled())
	{
		DrawSpeedDebug();
	}
}

void UMW19MovementComponent::NotifyLanded(float FallSpeed)
{
	if (FallSpeed >= MinFallSpeedForLandingBrake)
	{
		LandingBrakeTimeRemaining = LandingBrakeDuration;
	}
}

// ---------------- SPRINT ----------------

bool UMW19MovementComponent::CanSprintNow() const
{
	// Nunca mientras se apunta, y solo con input hacia adelante (W, W+A, W+D) — nunca de
	// costado solo o hacia atrás.
	// Agachado tampoco: sin esto, al terminar un slide con W apretada quedaba "corriendo" agachado (sin retícula, y agacharse no lo paraba).
	const bool bStaysCrouched = CharacterOwner && CharacterOwner->bIsCrouched && (bWantsToCrouch || bStandBlocked);
	return !bAimingBlocksSprint && !bMeleeBlocksSprint && StunAlpha < 0.25f && ForwardInputValue > KINDA_SMALL_NUMBER && !bStaysCrouched;
}

void UMW19MovementComponent::RememberAllowedCap()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const float Cap = GetAllowedSpeedCap();
	PrevAllowedCap = Now < PrevAllowedCapUntil ? FMath::Max(PrevAllowedCap, Cap) : Cap;
	PrevAllowedCapUntil = Now + 1.5f;
}

void UMW19MovementComponent::SetWeaponSpeedMultiplier(float NewMultiplier)
{
	RememberAllowedCap();
	WeaponSpeedMultiplier = NewMultiplier;
	// La velocidad agachado no pasa por TickSprint (no tiene aceleración/inercia propia en
	// este sistema), así que la ajustamos directo acá cada vez que cambia el multiplicador.
	MaxWalkSpeedCrouched = CrouchSpeed * WeaponSpeedMultiplier;
}

void UMW19MovementComponent::SetWeaponMobility(float MoveSpeedMs, float CrouchSpeedMs, float SprintSpeedMs, float ADSMoveSpeedMs,
	float SuperSprintSpeedMs, float SuperSprintDurationSec)
{
	RememberAllowedCap();
	// La primera vez guardamos las velocidades del componente (las de Details) como "sin arma".
	if (!bCapturedDefaultSpeeds)
	{
		DefaultWalkSpeed = WalkSpeed;
		DefaultCrouchSpeed = CrouchSpeed;
		DefaultSprintSpeed = SprintSpeed;
		DefaultSuperSprintSpeed = SuperSprintSpeed;
		DefaultSuperSprintDuration = SuperSprintDuration;
		bCapturedDefaultSpeeds = true;
	}
	SuperSprintDuration = SuperSprintDurationSec > 0.f ? SuperSprintDurationSec : DefaultSuperSprintDuration;

	WalkSpeed = MoveSpeedMs > 0.f ? MoveSpeedMs * 100.f : DefaultWalkSpeed;
	CrouchSpeed = CrouchSpeedMs > 0.f ? CrouchSpeedMs * 100.f : DefaultCrouchSpeed;
	SprintSpeed = SprintSpeedMs > 0.f ? SprintSpeedMs * 100.f : DefaultSprintSpeed;
	// Tactical sprint del arma si lo define; si no, el del componente. Nunca menor que el sprint.
	SuperSprintSpeed = FMath::Max(SuperSprintSpeedMs > 0.f ? SuperSprintSpeedMs * 100.f : DefaultSuperSprintSpeed, SprintSpeed);
	WeaponADSMoveSpeed = ADSMoveSpeedMs * 100.f;
	UE_LOG(LogKeeper, Log, TEXT("[SPEED] %s: caminar %.0f, sprint %.0f, táctico %.0f, agachado %.0f, ADS %.0f, x%.2f"), *GetNameSafe(GetOwner()),
		WalkSpeed, SprintSpeed, SuperSprintSpeed, CrouchSpeed, WeaponADSMoveSpeed, WeaponSpeedMultiplier);

	MaxWalkSpeedCrouched = CrouchSpeed * WeaponSpeedMultiplier;
	if (CurrentState != EMW19MovementState::Sprinting)
	{
		CurrentTargetSpeed = WalkSpeed;
		MaxWalkSpeed = WalkSpeed * WeaponSpeedMultiplier;
	}
}

float UMW19MovementComponent::GetSprintSpeedScale() const
{
	const float DefaultSprint = bCapturedDefaultSpeeds ? DefaultSprintSpeed : SprintSpeed;
	return DefaultSprint > KINDA_SMALL_NUMBER ? SprintSpeed / DefaultSprint : 1.f;
}

static TAutoConsoleVariable<float> CVarSlideExitGrace(TEXT("cg_slideExitGrace"), 0.45f,
	TEXT("Segundos después de que el slide termina solo (tiempo o velocidad) en que saltar o agacharse todavía lo cancelan (la animación de salida sigue ~0,3 s). 0 = solo durante el slide."), ECVF_Default);

// Super sprint apagado por ahora (pedido del usuario 2026-11-25): todo el código sigue, solo no se activa.
static TAutoConsoleVariable<int32> CVarSuperSprint(
	TEXT("cg_superSprint"), 0,
	TEXT("1 = super sprint (tactical sprint) con doble toque de sprint; 0 = deshabilitado."), ECVF_Default);

bool UMW19MovementComponent::IsSuperSprintEnabled() const
{
	return CVarSuperSprint.GetValueOnGameThread() != 0;
}

void UMW19MovementComponent::OnSprintPressed()
{
	const float NowLog = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	UE_LOG(LogKeeper, Verbose, TEXT("[MW19-SPRINT] OnSprintPressed t=%.3f TimeSinceLast=%.3f CooldownRemaining=%.3f bIsSuperSprinting=%s bSuperSprintQueued=%s bWantsToSprint=%s"),
		NowLog, TimeSinceLastSprintPress, SuperSprintCooldownRemaining,
		bIsSuperSprinting ? TEXT("true") : TEXT("false"),
		bSuperSprintQueued ? TEXT("true") : TEXT("false"),
		bWantsToSprint ? TEXT("true") : TEXT("false"));

	// Cancel slide con sprint (como en el video de Ghost 00-10-29): sale del slide directo a esprintar (nunca apaga el
	// sprint, aunque bWantsToSprint siga prendido del sprint anterior).
	if (CurrentState == EMW19MovementState::Sliding)
	{
		CancelSlide();
		bWantsToSprint = true;
		bSuperSprintQueued = false;
		TimeSinceLastSprintPress = 0.f;
		if (CanSprintNow()) CurrentState = EMW19MovementState::Sprinting;
		return;
	}
	if (CurrentState == EMW19MovementState::Mantling)
	{
		return;
	}

	// CoD reciente: pedir sprint estando agachado o tumbado te levanta automáticamente en vez
	// de bloquear el sprint — no hace falta pararte vos primero.
	if (ACharacter* Owner = Cast<ACharacter>(GetOwner()))
	{
		if (CurrentState == EMW19MovementState::Prone)
		{
			StandUpFromProne();
		}
		else if (Owner->bIsCrouched)
		{
			// Agachado (p. ej. al terminar un slide): se para y esprinta, no alterna el sprint a apagado. Si el agachado viene
			// de un slide completo, sin el recorte de velocidad de pararse (transición + acomodo): antes el sprint quedaba
			// trabado a ~0,5-0,75 de caminar durante ~0,45 s después del slide.
			if (bCrouchedFromSlide)
			{
				bStandingFromSlideCancel = true;
				SettleTimeRemaining = 0.f;
				bCrouchedFromSlide = false;
				SlideExitGraceRemaining = 0.f;
			}
			Owner->UnCrouch();
			bWantsToSprint = true;
			bSuperSprintQueued = false;
			TimeSinceLastSprintPress = 0.f;
			if (CanSprintNow()) CurrentState = EMW19MovementState::Sprinting;
			return;
		}
	}

	const bool bIsDoubleTap = TimeSinceLastSprintPress <= DoubleTapWindow;
	TimeSinceLastSprintPress = 0.f;

	// Super sprint deshabilitado (cg_superSprint 0): el doble toque solo deja el sprint normal prendido.
	if (bIsDoubleTap && !IsSuperSprintEnabled())
	{
		bWantsToSprint = true;
		bSuperSprintQueued = false;
		if (CanSprintNow())
		{
			CurrentState = EMW19MovementState::Sprinting;
		}
		return;
	}

	if (bIsDoubleTap)
	{
		// El jugador está claramente tratando de activar Super Sprint (esté disponible ahora
		// o no) — NUNCA caemos al toggle normal acá abajo. Así, spamear Shift de forma
		// "ansiosa" mientras se espera el cooldown no puede terminar apagando el sprint por
		// error (que era el bug: cada apretada de más caía en la rama de toggle y alternaba
		// el estado).
		if (!bIsSuperSprinting && !bAimingBlocksSprint)
		{
			if (SuperSprintCooldownRemaining <= 0.f)
			{
				bWantsToSprint = true;
				bIsSuperSprinting = true;
				SuperSprintTimeRemaining = SuperSprintDuration;
				bSuperSprintQueued = false;
				UE_LOG(LogKeeper, Verbose, TEXT("[MW19-SPRINT] DIRECT-FIRE (double-tap con cooldown listo) t=%.3f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
				if (CanSprintNow())
				{
					CurrentState = EMW19MovementState::Sprinting;
				}
			}
			else
			{
				// Todavía en cooldown: dejamos la intención "en cola" (ver TickComponent) y
				// mientras tanto seguimos en sprint normal, sin togglear nada.
				bSuperSprintQueued = true;
				bWantsToSprint = true;
				if (CanSprintNow())
				{
					CurrentState = EMW19MovementState::Sprinting;
				}
			}
		}
		return;
	}

	// Como en MW: apretar sprint SIEMPRE esprinta (nunca lo apaga). Antes era un toggle y en la prueba de Ghost
	// (2026-11-27) la mitad de las apretadas apagaban el sprint en vez de arrancarlo. El sprint termina al frenar,
	// apuntar o disparar.
	// Solo llegamos acá con una apretada "suelta" (no double-tap), así que cancelar la cola de
	// Super Sprint acá es correcto: es una señal clara de que el jugador ya no está insistiendo.
	bWantsToSprint = true;
	bSuperSprintQueued = false;

	if (bWantsToSprint && CanSprintNow())
	{
		CurrentState = EMW19MovementState::Sprinting;
	}
	else if (!bWantsToSprint)
	{
		bIsSuperSprinting = false;
		if (CurrentState == EMW19MovementState::Sprinting)
		{
			CurrentState = EMW19MovementState::None;
		}
	}
}

void UMW19MovementComponent::StartSprint()
{
	if (CurrentState == EMW19MovementState::Sliding || CurrentState == EMW19MovementState::Mantling)
	{
		return;
	}
	bWantsToSprint = true;
	if (CanSprintNow())
	{
		CurrentState = EMW19MovementState::Sprinting;
	}
}

void UMW19MovementComponent::StopSprint()
{
	bWantsToSprint = false;
	bIsSuperSprinting = false;
	if (CurrentState == EMW19MovementState::Sprinting)
	{
		CurrentState = EMW19MovementState::None;
	}
}

void UMW19MovementComponent::TickSprint(float DeltaTime)
{
	// Si el personaje se quedó completamente quieto (velocidad ~0 y sin input), apagamos el
	// toggle de sprint acá. Sin esto, "bWantsToSprint" queda pegado en true después de parar,
	// y la próxima vez que se aprieta W (sin tocar Shift de nuevo) el sprint arranca directo,
	// saltándose el Jog — que es exactamente el bug reportado.
	if (Velocity.SizeSquared2D() < FMath::Square(10.f) && FMath::Abs(ForwardInputValue) < KINDA_SMALL_NUMBER)
	{
		bWantsToSprint = false;
		bIsSuperSprinting = false;
		bSuperSprintQueued = false;
	}

	const bool bShouldBeSprinting = bWantsToSprint && CanSprintNow();

	// Re-evaluamos el estado cada frame: si iba corriendo y dejó de cumplir las condiciones
	// (empezó a apuntar, soltó W, se puso a strafear solo), vuelve a None solo; y si las
	// condiciones se vuelven a cumplir sin volver a tocar la tecla, retoma Sprinting solo.
	if (CurrentState != EMW19MovementState::Sliding && CurrentState != EMW19MovementState::Mantling)
	{
		CurrentState = bShouldBeSprinting ? EMW19MovementState::Sprinting : EMW19MovementState::None;
	}

	float TargetSpeed = WalkSpeed;
	float TimeToUse = SprintDecelTime;

	if (bShouldBeSprinting)
	{
		TargetSpeed = bIsSuperSprinting ? SuperSprintSpeed : SprintSpeed;
		TimeToUse = SprintAccelTime;
	}

	// Interpolación tipo "critically damped" simplificada: acercamos MaxWalkSpeed
	// al target a un ritmo constante determinado por TimeToUse, en vez de un salto brusco.
	const float InterpRate = FMath::Abs(TargetSpeed - CurrentTargetSpeed) / FMath::Max(TimeToUse, 0.01f);
	CurrentTargetSpeed = FMath::FInterpConstantTo(CurrentTargetSpeed, TargetSpeed, DeltaTime, FMath::Max(InterpRate, 50.f));

	MaxWalkSpeed = CurrentTargetSpeed * WeaponSpeedMultiplier;
}

// ---------------- SLIDE ----------------

void UMW19MovementComponent::TrySlide()
{
	if (SlideCooldownRemaining > 0.f) return;
	if (CurrentState != EMW19MovementState::Sprinting) return; // MW19: solo se puede slidear viniendo de sprint
	if (!IsMovingOnGround()) return;

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	CurrentState = EMW19MovementState::Sliding;
	SlideTimeRemaining = SlideDuration;
	SlideDirection = Velocity.GetSafeNormal2D();

	ApplySlideFriction(true);

	Velocity = SlideDirection * SlideImpulse;
	bMoveSlideStart = true; // red: el servidor aplica el mismo impulso en el movimiento que sale ahora

	Owner->Crouch();
}

void UMW19MovementComponent::ApplySlideFriction(bool bSliding)
{
	if (bSliding)
	{
		const float FrictionCv = CVarSlideFriction.GetValueOnGameThread(), BrakingCv = CVarSlideBraking.GetValueOnGameThread();
		GroundFriction = FrictionCv >= 0.f ? FrictionCv : SlideFriction;
		BrakingDecelerationWalking = BrakingCv >= 0.f ? BrakingCv : SlideBraking; // frena más despacio que caminando, para que "deslice"
	}
	else
	{
		GroundFriction = OriginalGroundFriction;
		BrakingDecelerationWalking = OriginalBrakingDeceleration;
	}
}

void UMW19MovementComponent::TickSlide(float DeltaTime)
{
	SlideTimeRemaining -= DeltaTime;

	// Mantiene el impulso en la dirección inicial del slide, decayendo naturalmente por la fricción del motor
	if (SlideTimeRemaining <= 0.f || Velocity.SizeSquared2D() < FMath::Square(WalkSpeed * 0.5f))
	{
		EndSlide();
	}
}

void UMW19MovementComponent::EndSlide()
{
	ApplySlideFriction(false);

	SlideCooldownRemaining = SlideCooldown;
	CurrentState = EMW19MovementState::None;
	// Terminado solo: sigue agachado, pero el final de la animación todavía acepta el cancel (CancelSlide).
	bCrouchedFromSlide = true;
	SlideExitGraceRemaining = FMath::Max(CVarSlideExitGrace.GetValueOnGameThread(), 0.f);

	// Se queda agachado (Crouch) hasta que el jugador suelte la tecla de crouch/slide;
	// eso lo maneja el Character, no el movement component.
}

// ---------------- MANTLE / VAULT ----------------

bool UMW19MovementComponent::TryMantle()
{
	if (CurrentState == EMW19MovementState::Mantling) return false;

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return false;

	const FVector Forward = Owner->GetActorForwardVector();
	const FVector Start = Owner->GetActorLocation();

	// 1) Trace horizontal para detectar si hay un obstáculo enfrente
	FHitResult WallHit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Owner);

	const FVector WallTraceEnd = Start + Forward * MantleTraceDistance;
	if (!GetWorld()->LineTraceSingleByChannel(WallHit, Start, WallTraceEnd, ECC_Visibility, Params))
	{
		return false; // no hay nada enfrente
	}

	// 2) Desde arriba del punto de impacto, trace hacia abajo para encontrar la altura de la superficie
	const FVector TopTraceStart = WallHit.ImpactPoint + Forward * 20.f + FVector(0, 0, MaxMantleHeight);
	const FVector TopTraceEnd = TopTraceStart - FVector(0, 0, MaxMantleHeight + 50.f);

	FHitResult SurfaceHit;
	if (!GetWorld()->LineTraceSingleByChannel(SurfaceHit, TopTraceStart, TopTraceEnd, ECC_Visibility, Params))
	{
		return false; // el obstáculo es más alto que MaxMantleHeight (o no hay superficie plana)
	}

	const float ObstacleHeight = SurfaceHit.ImpactPoint.Z - Start.Z;
	if (ObstacleHeight < MinMantleHeight || ObstacleHeight > MaxMantleHeight)
	{
		return false;
	}

	// 3) Chequeo de espacio libre arriba (que no haya techo bajo que lo trabe)
	FHitResult ClearanceHit;
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(
		ClearanceHit, SurfaceHit.ImpactPoint + FVector(0, 0, 5.f),
		SurfaceHit.ImpactPoint + FVector(0, 0, Owner->GetSimpleCollisionHalfHeight() * 2.f),
		ECC_Visibility, Params);
	if (bBlocked)
	{
		return false;
	}

	// Todo OK: arrancamos el mantle
	CurrentState = EMW19MovementState::Mantling;
	MantleTimeElapsed = 0.f;
	MantleStartLocation = Start;
	MantleTargetLocation = SurfaceHit.ImpactPoint + FVector(0, 0, Owner->GetSimpleCollisionHalfHeight() + 2.f);

	SetMovementMode(MOVE_Flying); // desactivamos gravedad/colisión de piso mientras dura la animación/traslado
	Velocity = FVector::ZeroVector;

	return true;
}

void UMW19MovementComponent::TickMantle(float DeltaTime)
{
	MantleTimeElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(MantleTimeElapsed / MantleDuration, 0.f, 1.f);

	// Ease-out: rápido al principio, se asienta suave al final (como el "pop" de MW19 al terminar de subir)
	const float EasedAlpha = 1.f - FMath::Pow(1.f - Alpha, 3.f);

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (Owner)
	{
		const FVector NewLocation = FMath::Lerp(MantleStartLocation, MantleTargetLocation, EasedAlpha);
		Owner->SetActorLocation(NewLocation, true);
	}

	if (Alpha >= 1.f)
	{
		EndMantle();
	}
}

void UMW19MovementComponent::EndMantle()
{
	SetMovementMode(MOVE_Walking);
	CurrentState = EMW19MovementState::None;
}

// ---------------- PRONE ----------------

bool UMW19MovementComponent::CanStandUpTo(float TargetHalfHeight) const
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return false;

	UCapsuleComponent* Capsule = Owner->GetCapsuleComponent();
	if (!Capsule) return false;

	const float CurrentHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float HeightDelta = TargetHalfHeight - CurrentHalfHeight;
	if (HeightDelta <= 0.f)
	{
		return true; // nos quedamos igual o nos achicamos, siempre hay lugar
	}

	// La media esfera de arriba de la cápsula, de donde está a donde quedaría con los pies en el mismo lugar (la cabeza sube el
	// doble de lo que crece la media altura). Radio 2 cm menor: una pared al costado no cuenta como techo.
	const float R = Capsule->GetScaledCapsuleRadius();
	const FVector Start = Owner->GetActorLocation() + FVector::UpVector * FMath::Max(CurrentHalfHeight - R, 0.f);
	const FVector End = Start + FVector::UpVector * (2.f * HeightDelta);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19ProneStandCheck), false, Owner);
	TArray<AActor*> Attached;
	Owner->GetAttachedActors(Attached, true, true);
	Params.AddIgnoredActors(Attached);

	FHitResult Hit;
	return !GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Capsule->GetCollisionObjectType(),
		FCollisionShape::MakeSphere(FMath::Max(R - 2.f, 5.f)), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
}

void UMW19MovementComponent::TryProne()
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	if (CurrentState == EMW19MovementState::Prone)
	{
		// Ya tumbado: la tecla de Crouch te levanta a AGACHADO (no de pie). Solo cambiamos
		// estado acá — TickCapsuleHeight() se encarga del resize suave cada frame. Usamos
		// Owner->Crouch() (no el flag a mano) para que el motor quede sincronizado.
		if (CanStandUpTo(GetCrouchedHalfHeight()))
		{
			CurrentState = EMW19MovementState::None;
			Owner->Crouch();
		}
		return;
	}

	if (CurrentState == EMW19MovementState::Sliding || CurrentState == EMW19MovementState::Mantling)
	{
		return; // no entramos a Prone en medio de un slide/mantle
	}
	if (IsFalling())
	{
		bProneOnLand = !bProneOnLand;		// en el aire no hay dónde tirarse: el pedido espera al piso (otra vez la tecla lo borra)
		return;
	}

	if (Owner->bIsCrouched)
	{
		Owner->UnCrouch();
	}
	StopSprint(); // pararse después no retoma la carrera
	CurrentState = EMW19MovementState::Prone;
	// Ya NO seteamos MaxWalkSpeed acá — GetMaxSpeed() lo resuelve fresco cada frame mientras
	// CurrentState sea Prone, sin dejar nada pisado de forma persistente.
}

void UMW19MovementComponent::StandUpFromProne()
{
	if (CurrentState != EMW19MovementState::Prone)
	{
		return;
	}

	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	// Tumbado + salto/espacio = levantarse DE PIE del todo (no solo agachado).
	if (CanStandUpTo(StandingCapsuleHalfHeight))
	{
		CurrentState = EMW19MovementState::None;
		Owner->UnCrouch();
	}
	// Si no hay lugar (algo bajo encima), nos quedamos tumbados — no hacemos nada.
}

void UMW19MovementComponent::TickCapsuleHeight(float DeltaTime)
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (!Owner) return;

	UCapsuleComponent* Capsule = Owner->GetCapsuleComponent();
	if (!Capsule) return;

	float TargetHalfHeight = StandingCapsuleHalfHeight;
	if (CurrentState == EMW19MovementState::Prone)
	{
		TargetHalfHeight = ProneCapsuleHalfHeight;
	}
	else if (Owner->bIsCrouched)
	{
		TargetHalfHeight = GetCrouchedHalfHeight();
	}

	const float CurrentHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	const bool bAtTarget = FMath::IsNearlyEqual(CurrentHalfHeight, TargetHalfHeight, 0.05f);

	if (bAtTarget)
	{
		SetCapsuleFeetPlanted(TargetHalfHeight); // el último resto: queda exacta
		if (bIsCapsuleTransitioning)
		{
			// Recién llegamos al target este mismo frame — arrancamos el "acomodo": un ratito
			// más de velocidad recortada, como si el personaje necesitara asentarse después
			// de haberse movido (efecto fatiga).
			bIsCapsuleTransitioning = false;
			SettleTimeRemaining = bStandingFromSlideCancel ? 0.f : SettleDuration;
			bStandingFromSlideCancel = false;
		}
		return; // ya llegamos, nada más que hacer con la cápsula este frame
	}

	bIsCapsuleTransitioning = true;

	// Si Prone está involucrado en esta transición (yendo HACIA Prone, o viniendo DESDE ahí —
	// lo detectamos porque la cápsula todavía está cerca de la altura de Prone) usamos el
	// interp speed específico de Prone, más lento por default que el de Crouch/Stand.
	const bool bInvolvesProne = FMath::IsNearlyEqual(TargetHalfHeight, ProneCapsuleHalfHeight, 0.5f)
		|| CurrentHalfHeight <= (ProneCapsuleHalfHeight + 5.f);
	const float InterpSpeed = bInvolvesProne ? ProneCapsuleInterpSpeed : CapsuleHeightInterpSpeed;

	float NewHalfHeight = FMath::FInterpTo(CurrentHalfHeight, TargetHalfHeight, DeltaTime, InterpSpeed);
	// De pie <-> agachado: curva S de duración fija, como MW19 (la exponencial tenía una cola de ~0,9 s).
	const float CrouchDur = CVarCrouchTime.GetValueOnGameThread() >= 0.f ? CVarCrouchTime.GetValueOnGameThread() : CrouchTransitionTime;
	// Solo agacharse/pararse en el piso: el slide y los saltos usan la misma cápsula, y con la curva rápida los combos de
	// slide + salto doblaban los saltos de la mano y el arma (batería: gun_pop 5,5 -> 10,6 cm).
	const bool bPlainCrouch = CurrentState == EMW19MovementState::None && IsMovingOnGround();
	// Bajada del slide: medida en MW19 contra las barreras (00-10-11, 7,12-7,52 s), pareja en ~0,4 s; la exponencial
	// llegaba a la mitad en 0,1 s.
	const bool bSlideDown = CurrentState == EMW19MovementState::Sliding && Owner->bIsCrouched;
	const float Duration = bSlideDown ? CVarSlideDownTime.GetValueOnGameThread() : CrouchDur;
	if (!bInvolvesProne && (bPlainCrouch || bSlideDown) && Duration > KINDA_SMALL_NUMBER)
	{
		if (!FMath::IsNearlyEqual(CrouchToHalfHeight, TargetHalfHeight, 0.05f))
		{
			// Objetivo nuevo (también a mitad de camino: arranca desde donde está, sin salto).
			CrouchFromHalfHeight = CurrentHalfHeight;
			CrouchToHalfHeight = TargetHalfHeight;
			CrouchTransitionElapsed = 0.f;
		}
		CrouchTransitionElapsed += DeltaTime;
		// Si se corta a mitad, el recorrido es más corto: la duración se escala con la distancia que falta.
		const float Full = FMath::Max(FMath::Abs(StandingCapsuleHalfHeight - GetCrouchedHalfHeight()), 1.f);
		const float Dur = Duration * FMath::Clamp(FMath::Abs(CrouchToHalfHeight - CrouchFromHalfHeight) / Full, 0.3f, 1.f);
		NewHalfHeight = FMath::Lerp(CrouchFromHalfHeight, CrouchToHalfHeight, FMath::SmoothStep(0.f, 1.f, CrouchTransitionElapsed / Dur));
	}
	else
	{
		CrouchToHalfHeight = -1.f;
	}
	// Se está parando y se metió abajo de algo: vuelve a la postura de antes (y se para solo cuando hay lugar).
	if (NewHalfHeight > CurrentHalfHeight && !CanStandUpTo(NewHalfHeight))
	{
		CrouchToHalfHeight = -1.f;
		bStandingFromSlideCancel = false;
		if (Owner->bIsCrouched)
		{
			CurrentState = EMW19MovementState::Prone;
			Owner->UnCrouch();
			Owner->bIsCrouched = false;
		}
		else
		{
			Owner->bIsCrouched = true;
			bStandBlocked = true;
			if (CurrentState == EMW19MovementState::Sprinting) CurrentState = EMW19MovementState::None;
		}
		return;
	}

	// Pies plantados: la cápsula crece o achica y el actor sube o baja lo mismo, así la base no se mueve.
	SetCapsuleFeetPlanted(NewHalfHeight);
}

void UMW19MovementComponent::SyncMeshToCapsule()
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Owner ? Owner->GetMesh() : nullptr;
	UCapsuleComponent* Capsule = Owner ? Owner->GetCapsuleComponent() : nullptr;
	// Con el ragdoll suelto la malla ya no sigue a la cápsula.
	if (!Mesh || !Capsule || StandingCapsuleHalfHeight <= 0.f || Mesh->IsSimulatingPhysics())
	{
		return;
	}
	if (!bMeshOffsetCached)
	{
		InitialMeshOffsetZ = Owner->GetBaseTranslationOffset().Z;
		bMeshOffsetCached = true;
	}
	// Cuánto bajó el centro respecto de estar de pie (la base de la cápsula no se mueve: TickCapsuleHeight compensa el actor).
	// Altura absoluta cada cuadro: ACharacter::OnStartCrouch / OnEndCrouch (también al pasar a cuerpo a tierra) vuelven a poner
	// la Z de la malla y de BaseTranslationOffset en la del CDO.
	const float Lift = (StandingCapsuleHalfHeight - Capsule->GetUnscaledCapsuleHalfHeight()) * Capsule->GetComponentScale().Z;
	const float WantZ = InitialMeshOffsetZ + Lift;
	FVector Base = Owner->GetBaseTranslationOffset();
	if (FMath::IsNearlyEqual(Base.Z, WantZ, 0.01f))
	{
		return;
	}
	// La posición relativa actual puede llevar el corrimiento del suavizado de red respecto de la base: se conserva.
	const float SmoothOffset = Mesh->GetRelativeLocation().Z - Base.Z;
	Base.Z = WantZ;
	AppliedMeshLift = Lift;
	Owner->CacheInitialMeshOffset(Base, Owner->GetBaseRotationOffsetRotator());
	FVector Rel = Mesh->GetRelativeLocation();
	Rel.Z = WantZ + SmoothOffset;
	Mesh->SetRelativeLocation(Rel);
}

// ---------------- DEBUG ----------------

void UMW19MovementComponent::DrawSpeedDebug() const
{
	if (!GEngine || !CharacterOwner) return;

	// cg_showSpeed 1: tres líneas fijas (keys 9006-9008, se pisan en su lugar; la pantalla las ordena de mayor a menor). 2: además el detalle de antes.
	const FVector V2(Velocity.X, Velocity.Y, 0.f);
	const float Speed = V2.Size();
	const float MaxSpeed = GetMaxSpeed();

	// Dirección del movimiento respecto de donde mira el personaje (8 sectores).
	FString DirStr = TEXT("quieto");
	float DirDeg = 0.f;
	if (Speed > 5.f)
	{
		const FVector Fwd = CharacterOwner->GetActorForwardVector().GetSafeNormal2D();
		const FVector Right = CharacterOwner->GetActorRightVector().GetSafeNormal2D();
		DirDeg = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(V2, Right), FVector::DotProduct(V2, Fwd)));
		static const TCHAR* Names[8] = { TEXT("adelante"), TEXT("adelante-der"), TEXT("derecha"), TEXT("atrás-der"),
			TEXT("atrás"), TEXT("atrás-izq"), TEXT("izquierda"), TEXT("adelante-izq") };
		DirStr = Names[FMath::RoundToInt(FMath::Fmod(DirDeg + 360.f, 360.f) / 45.f) % 8];
	}

	FString StateStr;
	switch (CurrentState)
	{
	case EMW19MovementState::Sprinting: StateStr = bIsSuperSprinting ? TEXT("super sprint") : TEXT("sprint"); break;
	case EMW19MovementState::Sliding:   StateStr = TEXT("slide"); break;
	case EMW19MovementState::Mantling:  StateStr = TEXT("mantle"); break;
	case EMW19MovementState::Prone:     StateStr = TEXT("cuerpo a tierra"); break;
	default:
		StateStr = IsFalling() ? (bSlideJumpAir ? TEXT("aire (salto de slide)") : TEXT("aire"))
			: CharacterOwner->bIsCrouched ? TEXT("agachado") : (Speed > 5.f ? TEXT("caminando") : TEXT("quieto"));
		break;
	}
	if (bAimingBlocksSprint) StateStr += TEXT(" + ADS");

	float Strafe, Back;
	GetDirectionalSpeedScales(Strafe, Back);
	const float DirMult = GetDirectionalSpeedMultiplier();

	GEngine->AddOnScreenDebugMessage(9008, 0.f, FColor::Green,
		FString::Printf(TEXT("Velocidad %4.0f u/s  (%.2f m/s)   tope %4.0f"), Speed, Speed / 100.f, MaxSpeed));
	GEngine->AddOnScreenDebugMessage(9007, 0.f, FColor::White,
		FString::Printf(TEXT("Dirección %s (%+.0f°)   x%.2f  [costado %.2f / atrás %.2f %s]"), *DirStr, DirDeg, DirMult, Strafe, Back,
			bAimingBlocksSprint ? TEXT("ADS") : TEXT("cadera")));
	GEngine->AddOnScreenDebugMessage(9006, 0.f, FColor::Yellow, FString::Printf(TEXT("Estado %s"), *StateStr));

	if (!bShowSpeedDebug && CVarShowSpeed.GetValueOnGameThread() < 2) return;

	FString ClampReason = TEXT("- ninguno -");
	if (bIsCapsuleTransitioning) ClampReason = FString::Printf(TEXT("TRANSITION (x%.2f)"), TransitionSpeedMultiplier);
	else if (SettleTimeRemaining > 0.f) ClampReason = FString::Printf(TEXT("SETTLE (x%.2f, %.2fs left)"), SettleSpeedMultiplier, SettleTimeRemaining);
	if (LandingBrakeTimeRemaining > 0.f) ClampReason += FString::Printf(TEXT(" + LANDING BRAKE (x%.2f, %.2fs left)"), LandingBrakeSpeedMultiplier, LandingBrakeTimeRemaining);

	GEngine->AddOnScreenDebugMessage(9003, 0.f, FColor::White,
		FString::Printf(TEXT("[SPEED] Walk=%.0f Sprint=%.0f SuperSprint=%.0f Crouch=%.0f Prone=%.0f ADS=%.0f  arma x%.2f"),
			WalkSpeed, SprintSpeed, SuperSprintSpeed, CrouchSpeed, ProneSpeed, WeaponADSMoveSpeed, WeaponSpeedMultiplier));
	GEngine->AddOnScreenDebugMessage(9004, 0.f, ClampReason.Contains(TEXT("-")) ? FColor::White : FColor::Orange,
		FString::Printf(TEXT("[SPEED] Clamp activo: %s"), *ClampReason));
	GEngine->AddOnScreenDebugMessage(9005, 0.f, FColor::Cyan,
		FString::Printf(TEXT("[SPEED] MaxWalkSpeed(prop)=%.0f MaxWalkSpeedCrouched(prop)=%.0f"), MaxWalkSpeed, MaxWalkSpeedCrouched));
}

bool UMW19MovementComponent::CancelSlide()
{
	// Tramo final de un slide que terminó solo: la animación de salida sigue y el jugador todavía está en el slide (antes
	// saltar solo lo paraba y agacharse se paraba con el frenado de pararse).
	const bool bTail = CurrentState != EMW19MovementState::Sliding && bCrouchedFromSlide && SlideExitGraceRemaining > 0.f
		&& IsMovingOnGround() && CharacterOwner && CharacterOwner->bIsCrouched;
	if (CurrentState != EMW19MovementState::Sliding && !bTail)
	{
		return false;
	}
	if (!bTail)
	{
		EndSlide();
	}
	bCrouchedFromSlide = false;
	SlideExitGraceRemaining = 0.f;
	SettleTimeRemaining = 0.f;
	++SlideCancelCount;
	bStandingFromSlideCancel = true;
	if (ACharacter* Owner = Cast<ACharacter>(GetOwner()))
	{
		Owner->UnCrouch();
	}
	return true;
}
