// WeaponStats.h
// Stats de un arma, con la misma estructura que el panel de stats de MW (daño por zona, rangos,
// cadencia, velocidad de bala, hipfire por postura, recoil, handling, sway y movilidad).
//
// Cada arma tiene SUS PROPIOS valores en su UWeaponReceiverDataAsset (FWeaponBaseStats). Las
// piezas (UWeaponPartDataAsset) los modifican, y AMW19WeaponActor::RecalculateStats junta todo
// en FWeaponAggregatedStats, que es lo que leen el Character, la cámara, el movimiento y el
// WeaponComponent. Nada de esto es global: dos armas distintas = dos Data Assets distintos.
//
// Unidades: el panel usa metros, m/s, ms y grados, así que los campos editables usan esas mismas
// unidades (más fácil copiar números del panel). La conversión a cm / segundos se hace en código.
#pragma once

#include "CoreMinimal.h"
#include "WeaponStats.generated.h"

class UCurveFloat;

// Zona del cuerpo golpeada (para multiplicador de daño).
UENUM(BlueprintType)
enum class EWeaponHitZone : uint8
{
	None		UMETA(DisplayName = "Sin zona (x1.0)"),
	Head		UMETA(DisplayName = "Cabeza"),
	Neck		UMETA(DisplayName = "Cuello"),
	UpperTorso	UMETA(DisplayName = "Torso superior"),
	LowerTorso	UMETA(DisplayName = "Torso inferior"),
	UpperArms	UMETA(DisplayName = "Brazos"),
	LowerArms	UMETA(DisplayName = "Antebrazos / manos"),
	UpperLegs	UMETA(DisplayName = "Muslos"),
	LowerLegs	UMETA(DisplayName = "Piernas / pies")
};

UENUM(BlueprintType)
enum class EWeaponFireMode : uint8
{
	FullAuto	UMETA(DisplayName = "Automático"),
	SemiAuto	UMETA(DisplayName = "Semiautomático"),
	Burst		UMETA(DisplayName = "Ráfaga")
};

// Acción de movimiento tras la cual hay un delay antes de poder disparar.
UENUM(BlueprintType)
enum class EWeaponActionToFire : uint8
{
	Sprint,
	SprintInAir,
	Slide,
	Dive
};

// Un tramo de daño por distancia. El tramo vale desde StartMeters hasta el StartMeters del
// tramo siguiente (el último es abierto). Ej. Kastov: 0 m = 32, 41 m = 27, 53 m = 25.
USTRUCT(BlueprintType)
struct FWeaponDamageRangeBracket
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0", Units = "m"))
	float StartMeters = 0.f;

	// Daño BASE en este tramo (sin multiplicador de zona = el valor de "torso inferior" del panel).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0"))
	float Damage = 25.f;

	FWeaponDamageRangeBracket() {}
	FWeaponDamageRangeBracket(float InStartMeters, float InDamage) : StartMeters(InStartMeters), Damage(InDamage) {}
};

// Multiplicadores de daño por zona, sobre el daño del tramo de distancia. En el panel de MW el
// daño de cada zona = daño del tramo × multiplicador (cabeza 41 = 32 × 1.3).
USTRUCT(BlueprintType)
struct FWeaponHitZoneMultipliers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float Head = 1.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float Neck = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float UpperTorso = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float LowerTorso = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float UpperArms = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float LowerArms = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float UpperLegs = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage") float LowerLegs = 1.f;

	float Get(EWeaponHitZone Zone) const
	{
		switch (Zone)
		{
		case EWeaponHitZone::Head:			return Head;
		case EWeaponHitZone::Neck:			return Neck;
		case EWeaponHitZone::UpperTorso:	return UpperTorso;
		case EWeaponHitZone::LowerTorso:	return LowerTorso;
		case EWeaponHitZone::UpperArms:		return UpperArms;
		case EWeaponHitZone::LowerArms:		return LowerArms;
		case EWeaponHitZone::UpperLegs:		return UpperLegs;
		case EWeaponHitZone::LowerLegs:		return LowerLegs;
		default:							return 1.f;
		}
	}
};

// Dispersión MÁXIMA de cadera (grados, semiángulo del cono) por postura. El primer tiro sale con
// MinSpreadFraction de ese máximo y el bloom lo lleva hasta el 100%. Entre cadera y ADS se
// interpola con el ADSAlpha de la cámara.
//
// Regla (igual que el panel de MW): StandingDeg es el valor base "de pie". Cada valor de estado
// (moviéndose, saltando, deslizando, agachado, tumbado) REEMPLAZA al de pie solo en ese estado.
// Un valor de estado en 0 = el arma no lo define → se usa el de pie.
USTRUCT(BlueprintType)
struct FWeaponHipfireSpread
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float StandingDeg = 3.5f;

	// De pie caminando a velocidad completa (se interpola desde Standing según la velocidad).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float MovingDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float JumpingDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float SlidingDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float CrouchedDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float ProneDeg = 0.f;

	// Corriendo (sprint y super sprint). 0 = el arma no lo define → se usa el valor de "moviéndose"
	// (MovingDeg, o el de pie si tampoco está), que es lo que pasaba antes de existir este campo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float SprintingDeg = 0.f;

	// Devuelve el valor de estado si está definido (> 0), si no el de pie.
	float Resolve(float StateDeg) const { return StateDeg > 0.f ? StateDeg : StandingDeg; }

	// Valor de sprint: el propio si está definido, si no el de moviéndose (y si no, el de pie).
	float ResolveSprint() const { return SprintingDeg > 0.f ? SprintingDeg : Resolve(MovingDeg); }

	// Fracción del máximo con la que sale el primer tiro (sin bloom).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinSpreadFraction = 0.4f;

	// Dispersión en ADS completo, sin bloom. En MW19-MWIII es ~0: la bala va adonde apunta la mira.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread", meta = (ClampMin = "0.0", Units = "deg"))
	float ADSDeg = 0.f;

	// ---- Bloom (crecimiento de la dispersión al disparar seguido) ----
	// Antes vivían en el WeaponComponent del BP; los defaults son los mismos valores que había
	// allí, así que las armas que no los toquen se comportan igual que antes.

	// Cuánto sube el multiplicador de bloom por cada tiro seguido (empieza en 1).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread|Bloom", meta = (ClampMin = "0.0"))
	float SpreadGrowthPerShot = 0.4f;

	// Tope del multiplicador de bloom. En cadera, llegar al tope = dispersión máxima (100% del valor
	// de postura); en ADS multiplica directamente a ADSDeg. Con 1 o menos no hay bloom.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread|Bloom", meta = (ClampMin = "1.0"))
	float MaxSpreadMultiplier = 2.5f;

	// Velocidad con la que el bloom vuelve a 1 al dejar de disparar (interpolación exponencial,
	// más alto = vuelve más rápido; 3 ≈ vuelve casi del todo en ~1 s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread|Bloom", meta = (ClampMin = "0.0"))
	float BloomRecoverySpeed = 3.f;

	// Velocidad del cambio de dispersión al pasar de una postura/estado a otro (quieto → caminar →
	// correr, agacharse, saltar...). Interpolación exponencial: 12 ≈ llega en ~0.25 s.
	// 0 = cambio instantáneo (como antes).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread|Bloom", meta = (ClampMin = "0.0"))
	float StanceBlendSpeed = 12.f;
};

USTRUCT(BlueprintType)
struct FWeaponRecoilStats
{
	GENERATED_BODY()

	// Multiplicador del kick del PRIMER tiro de cada ráfaga.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil", meta = (ClampMin = "0.0"))
	float FirstShotRecoilScale = 1.f;

	// Rampa de kick por bala (IW8 WeaponDef: Hip/ADSStartingViewKickPercent + ADSStartingKickBullets). Medido en MW19
	// (M4 ADS, video 2026-11-28 01-50-59): las 2 primeras balas suben ~2x lo que sube cada bala después. Las primeras
	// StartingKickBullets balas de la ráfaga patean StartingKickPercent del kick normal y suben en línea hasta el 100 %.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Rampa", meta = (ClampMin = "0"))
	int32 StartingKickBullets = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Rampa", meta = (ClampMin = "0.0"))
	float StartingKickPercent = 1.f;
	// Desde la bala EndingKickBullets (0 = nunca) el kick pasa a EndingKickPercent (IW8: *EndingViewKickPercent).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Rampa", meta = (ClampMin = "0"))
	int32 EndingKickBullets = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Rampa", meta = (ClampMin = "0.0"))
	float EndingKickPercent = 1.f;

	// Recoil agachado / cuerpo a tierra (IW8: ADSCrouch/ProneViewKickFactor). De pie = 1. Multiplica el kick de cada tiro (vertical y
	// horizontal); no toca la recuperación. 2026-12-09: -12 % agachado y -25 % cuerpo a tierra (antes CrouchKickFactor 0,85 /
	// ProneKickFactor 0,7, renombrados con CoreRedirects en DefaultEngine.ini).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Postura", meta = (ClampMin = "0.0"))
	float CrouchRecoilMultiplier = 0.88f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Postura", meta = (ClampMin = "0.0"))
	float ProneRecoilMultiplier = 0.75f;

	// Parte del retroceso que NO vuelve sola (IW8: ViewKickMaintainFraction). MW19 M4 ADS medido: ~12 % vertical. Se suma a RecoveryFraction:
	// recuperable = RecoveryFraction * (1 - ViewKickMaintainFraction).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ViewKickMaintainFraction = 0.12f;

	// Lo que el jugador baja con el mouse EN CONTRA del retroceso se descuenta de lo que falta recuperar (IW8:
	// KickOpposedInputScalar). 1 = se descuenta todo: si ya compensaste, la mira no se hunde al soltar el gatillo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil", meta = (ClampMin = "0.0"))
	float KickOpposedInputScalar = 1.f;

	// "Weapon recoil" del panel: subida media de la mira en fuego sostenido (°/s). El kick por
	// tiro sale de dividirlo por los tiros por segundo. Las curvas de patrón dan la FORMA (se
	// normalizan a su media). 0 = modo antiguo: las curvas se leen directamente en grados.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil", meta = (ClampMin = "0.0"))
	float RecoilDegPerSecond = 0.f;

	// "Horizontal / Vertical recoil control": velocidad (°/s) con la que la mira vuelve sola
	// al dejar de disparar. 0 = recuperación exponencial antigua del WeaponComponent.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil", meta = (ClampMin = "0.0"))
	float HorizontalRecoilControlDegPerSec = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil", meta = (ClampMin = "0.0"))
	float VerticalRecoilControlDegPerSec = 0.f;

	// "Recoil recovery": espera (ms) desde el último tiro antes de que empiece la recuperación.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil", meta = (ClampMin = "0.0", Units = "ms"))
	float RecoveryDelayMs = 0.f;

	// Forma de la vuelta (con recoil control > 0): rampa de arranque (s) hasta la velocidad del control y cola
	// exponencial (s) al acercarse al punto de partida. Calibrado con la M4: 0,07 / 0,11 (un tiro vuelve en ~0,25 s).
	// Variables de prueba cg_recoilRecoverRamp / cg_recoilRecoverTau (-1 = este valor).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Recuperacion", meta = (ClampMin = "0.0", Units = "s"))
	float RecoverRampSec = 0.07f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Recuperacion", meta = (ClampMin = "0.005", Units = "s"))
	float RecoverTauSec = 0.11f;

	// ---- Sensación del kick (no vienen del panel; ajustan cómo se SIENTE el recoil) ----

	// Fracción del recoil del panel que mueve la mira de verdad (1 = todo).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "0.0"))
	float AimKickScale = 1.f;

	// Tiempo (ms) en el que la mira llega a su nueva posición tras cada tiro (resorte
	// amortiguado). 0 = salto instantáneo. ~30-50 ms da un kick suave pero con respuesta.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "0.0", Units = "ms"))
	float KickSmoothingMs = 40.f;

	// Variación aleatoria del kick por tiro (0 = idéntico, 0.15 = ±15%).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float KickRandomness = 0.1f;

	// Deriva horizontal (fracción del kick vertical) cuando el arma no tiene curva horizontal.
	// Es una onda lenta, no un zigzag tiro a tiro.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "0.0"))
	float HorizontalDriftRatio = 0.15f;

	// Deriva lateral constante (fracción del kick vertical; + = derecha, - = izquierda), para armas
	// cuyo patrón se va siempre hacia un lado. Llega a su valor completo en HorizontalBiasRampShots tiros.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel")
	float HorizontalBiasRatio = 0.f;

	// Deriva lateral en CADERA si es distinta de la de ADS (p. ej. la M4 tira a la derecha desde la cadera y en ADS va
	// recta). -99 = usar HorizontalBiasRatio también en cadera.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel")
	float HipHorizontalBiasRatio = -99.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "1.0"))
	float HorizontalBiasRampShots = 5.f;

	// Fracción del recoil que vuelve sola al soltar el gatillo (1 = la mira vuelve al punto de inicio).
	// -1 = usar la del WeaponComponent. En el video de MW de la Kastov vuelve entera en ~0.5 s.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float RecoveryFraction = -1.f;

	// Recoil de la mira en CADERA respecto del de RecoilDegPerSecond (1 = igual). En ADS manda ADSRecoilScale.
	// La MP5 (subfusil 9 mm) trepa menos desde la cadera que lo que da su GunKick.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "0.0"))
	float HipRecoilScale = 1.f;

	// Recoil en ADS respecto de cadera (en grados). -1 = usar el ADSRecoilMultiplier del WeaponComponent.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "-1.0"))
	float ADSRecoilScale = -1.f;

	// Escala del "punch" visual de cámara (no mueve la mira, solo se ve).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Feel", meta = (ClampMin = "0.0"))
	float VisualKickScale = 1.f;

	// Resistencia al flinch del panel: "flinch recibido 0,3x" = 0,7. El giro de la mira al recibir daño se multiplica por
	// (1 - FlinchResistance), recortado a [0, 1].
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Flinch", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlinchResistance = 0.f;

	// Escala del flinch por tipo de arma (GSC de MW19, updatedefaultflinchreduction): rifles/default 0,05, pistola 0,25,
	// DMR 0,2, k98 0,08, tirador 0,85. Flinch = clamp(daño x bg_viewKickScale, min, max) x esto x (1 - FlinchResistance).
	// Variable de prueba cg_flinchWeaponScale (-1 = este valor).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil|Flinch", meta = (ClampMin = "0.0"))
	float FlinchWeaponScale = 0.05f;

	// Patrón propio de esta arma (opcional). Si está vacío se usan las curvas del WeaponComponent.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil")
	TObjectPtr<UCurveFloat> VerticalPatternCurve;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil")
	TObjectPtr<UCurveFloat> HorizontalPatternCurve;
};

USTRUCT(BlueprintType)
struct FWeaponHandlingStats
{
	GENERATED_BODY()

	// 0 en cualquiera de estos = usar el valor por defecto del componente / la duración de la animación.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float ReloadTimeMs = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float ADSTimeMs = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float ADSInAirTimeMs = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float SprintToFireMs = 0.f;

	// "Tactical Sprint to Fire" (nuestro super sprint). 0 = igual que SprintToFireMs. Hoy lo usa el ataque del cuchillo y los puños.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float SuperSprintToFireMs = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float SprintToFireInAirMs = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float SlideToFireMs = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float DiveToFireMs = 0.f;

	// "ADS Out Speed": tiempo para salir de ADS. 0 = igual que ADSTimeMs.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float ADSOutTimeMs = 0.f;

	// "Raise Speed" / "Drop Speed" (sacar / guardar el arma). Por ahora solo se guardan: la duración
	// la da la animación de raise/drop.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float RaiseTimeMs = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling", meta = (ClampMin = "0.0", Units = "ms"))
	float DropTimeMs = 0.f;
};

USTRUCT(BlueprintType)
struct FWeaponSwayStats
{
	GENERATED_BODY()

	// Velocidad máxima (°/s) con la que deriva la mira en ADS quieto. 0 = sin sway idle.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway", meta = (ClampMin = "0.0"))
	float IdleADSSwayDegPerSec = 0.f;

	// Tiempo en ADS antes de que el sway idle empiece a aparecer.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway", meta = (ClampMin = "0.0", Units = "ms"))
	float IdleSwayDelayMs = 0.f;

	// Cuánto bob del arma queda en ADS (1 = igual que en cadera). Se usa solo si el panel no da
	// HipGunBobDeg y ADSGunBobDeg; si los da, la proporción es ADS / Hip.
	// Los valores globales del bob (por postura) son variables de consola bg_weaponBob*.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway", meta = (ClampMin = "0.0"))
	float ADSBobScale = 0.25f;

	// "Hip Gun Bob" / "ADS Gun Bob" del panel (grados). Solo se usa su proporción para el bob de ADS.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway", meta = (ClampMin = "0.0"))
	float HipGunBobDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway", meta = (ClampMin = "0.0"))
	float ADSGunBobDeg = 0.f;

	// "Hip Idle Sway", "Hip Turn Sway" y "Hip Strafe Accuracy" del panel (grados). Todavía no hay
	// sway idle de cadera ni penalización por strafe; el sway de giro de cadera lo ajusta el BP del
	// personaje (MW19|Sway). Quedan guardados como referencia.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway")
	float HipIdleSwayDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway")
	float HipTurnSwayDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sway")
	float HipStrafeAccuracyDeg = 0.f;

	float GetADSBobScale() const { return (HipGunBobDeg > 0.f && ADSGunBobDeg > 0.f) ? ADSGunBobDeg / HipGunBobDeg : ADSBobScale; }
};

// Velocidades en m/s, como en el panel. 0 = no tocar la velocidad del MovementComponent.
USTRUCT(BlueprintType)
struct FWeaponMobilityStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0"))
	float MoveSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0"))
	float CrouchSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0"))
	float SprintSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0"))
	float ADSMoveSpeed = 0.f;

	// "Tactical Sprint Speed" (m/s) y "Tactical Sprint Duration" (s) = nuestro super sprint.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0"))
	float SuperSprintSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0", Units = "s"))
	float SuperSprintDurationSec = 0.f;

	// "Strafe Speed" y "Firing Move Speed" (m/s) del panel. Quedan como referencia: la velocidad de costado que se aplica
	// sale de StrafeSpeedMultiplier (el panel de MWII da StrafeSpeed / MoveSpeed ~0,77; MW19 se siente ~0,8).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0"))
	float StrafeSpeed = 0.f;

	// Velocidad por dirección, como fracción de la velocidad hacia adelante (1 = igual). Se mezclan por el ángulo del input:
	// adelante 1, costado Strafe, atrás Back, y las diagonales en proporción (W+D ~0,91 con 0,82). Agachado también; no en sprint,
	// slide ni cuerpo a tierra. 0 = el valor por defecto del componente de movimiento (0,82 / 0,68).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StrafeSpeedMultiplier = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BackSpeedMultiplier = 0.f;

	// Lo mismo apuntando (sobre ADSMoveSpeed). 0 = igual que en cadera.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ADSStrafeSpeedMultiplier = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ADSBackSpeedMultiplier = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility", meta = (ClampMin = "0.0"))
	float FiringMoveSpeed = 0.f;
};

// Todo lo que va en el Data Asset de cada arma (receiver), antes de piezas.
// Penetración de balas (wallbang, IW8/IW9: bulletPenetrationType / penetrateMultiplier). El poder se mide en "cm de yeso": cada
// capa cuesta grosor real (cm) x resistencia de la superficie (vidrio 0,15 ... yeso/madera 1 ... ladrillo 2,6, concreto 3,6, metal
// grueso 7). Si alcanza, la bala sigue con menos daño y un leve desvío. Los defaults son de un 5,56x45 (M4).
USTRUCT(BlueprintType)
struct FWeaponPenetrationStats
{
	GENERATED_BODY()

	// Poder total de penetración (cm de yeso equivalentes) que la bala puede gastar entre todas las capas. 0 = no penetra.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Penetration", meta = (ClampMin = "0.0", Units = "cm"))
	float PenetrationPowerCm = 26.f;

	// Capas (paredes, puertas, chapas) que puede atravesar como mucho.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Penetration", meta = (ClampMin = "0", ClampMax = "4"))
	int32 MaxPenetrationSurfaces = 2;

	// Daño que le queda a la bala cuando gastó todo el poder (con el poder entero queda el 100 %; en el medio, proporcional).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Penetration", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinPenetrationDamageFraction = 0.35f;

	// Desvío al azar (cono, grados) de la bala al salir de cada capa.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Penetration", meta = (ClampMin = "0.0", Units = "deg"))
	float PenetrationSpreadDeg = 1.5f;
};

USTRUCT(BlueprintType)
struct FWeaponBaseStats
{
	GENERATED_BODY()

	// ---- Daño ----
	// Caída de daño por distancia: tramos (metros, daño base). El daño de un tiro = daño del tramo en que cae la distancia
	// recorrida por la bala x multiplicador de la zona del cuerpo (AMW19Character::ComputeShotDamage). Si hay tramos, mandan
	// sobre BaseDamage / BaseEffectiveRange del Data Asset; vaciar la lista vuelve a la caída lineal vieja.
	// Por defecto, un fusil de asalto genérico de MW (30 hasta 37 m, 24 hasta 58 m, 21 después). Cada arma pone los de su panel
	// (M4: 34/31/26 a 0/40/58 m; Kastov 762: 34/27/25 a 0/41/53 m).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	TArray<FWeaponDamageRangeBracket> DamageRanges = { FWeaponDamageRangeBracket(0.f, 30.f), FWeaponDamageRangeBracket(37.f, 24.f), FWeaponDamageRangeBracket(58.f, 21.f) };

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	FWeaponHitZoneMultipliers HitZoneMultipliers;

	// ---- Potencia de fuego ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firepower")
	TArray<EWeaponFireMode> FireModes = { EWeaponFireMode::FullAuto };

	// m/s. El disparo es hitscan: por ahora solo se guarda (para trazadoras / futuro proyectil).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firepower", meta = (ClampMin = "0.0"))
	float BulletVelocity = 0.f;

	// Cargadores de reserva (reserva = capacidad × esto). 0 = usar StartingReserveAmmo del componente.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firepower", meta = (ClampMin = "0"))
	int32 ReserveMagazines = 0;

	// Penetración de paredes (wallbang). Kastov 7,62x39 más que la M4 5,56x45.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firepower")
	FWeaponPenetrationStats Penetration;

	// ---- Precisión ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Precision")
	FWeaponHipfireSpread Spread;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Precision")
	FWeaponRecoilStats Recoil;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Precision")
	FWeaponSwayStats Sway;

	// ---- Handling / movilidad ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handling")
	FWeaponHandlingStats Handling;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mobility")
	FWeaponMobilityStats Mobility;
};

USTRUCT(BlueprintType)
struct FWeaponAggregatedStats
{
	GENERATED_BODY()

	// Daño simple (cuando el arma no define DamageRanges).
	UPROPERTY(BlueprintReadOnly)
	float Damage = 25.f;

	UPROPERTY(BlueprintReadOnly)
	float RoundsPerMinute = 700.f;

	// Distancia (cm) hasta la que el daño es 100% (modo sin tramos).
	UPROPERTY(BlueprintReadOnly)
	float EffectiveRange = 2000.f;

	UPROPERTY(BlueprintReadOnly)
	int32 MagazineCapacity = 30;

	// Multiplicador final de recoil (1.0 = normal, <1 = menos recoil, >1 = más)
	UPROPERTY(BlueprintReadOnly)
	float RecoilMultiplier = 1.f;

	// Multiplicador final de spread/bloom
	UPROPERTY(BlueprintReadOnly)
	float SpreadMultiplier = 1.f;

	// Multiplicador de tiempo de ADS (1.0 = normal, >1 = más lento)
	UPROPERTY(BlueprintReadOnly)
	float ADSSpeedMultiplier = 1.f;

	// Multiplicador de velocidad de movimiento del personaje mientras este arma está equipada
	UPROPERTY(BlueprintReadOnly)
	float MovementSpeedMultiplier = 1.f;

	// Stats completas del arma, ya con las piezas aplicadas (tramos de daño escalados, tiempos
	// multiplicados, etc.).
	UPROPERTY(BlueprintReadOnly)
	FWeaponBaseStats Full;

	// Daño base (sin zona) a una distancia en cm. Devuelve -1 si el arma no usa tramos.
	float GetBracketDamageAtDistance(float DistanceCm) const
	{
		if (Full.DamageRanges.Num() == 0)
		{
			return -1.f;
		}
		const float Meters = DistanceCm / 100.f;
		float Result = Full.DamageRanges[0].Damage;
		for (const FWeaponDamageRangeBracket& B : Full.DamageRanges)
		{
			if (Meters >= B.StartMeters)
			{
				Result = B.Damage;
			}
		}
		return Result;
	}
};

// ---------------- SENSACIÓN DE DISPARO (gun feel) POR ARMA ----------------
// Todo lo procedural del disparo que no es el patrón de recoil de IW (ese está en FWeaponRecoilStats): resortes del
// viewmodel, golpe de cámara, reparto del kick de la mira, respiración, atraso al girar, codo y cuánto manda la
// animación de disparo en ADS. Lo lee el Character del Data Asset del arma equipada y lo interpola al cambiar de arma.
// Los valores por defecto son los calibrados con la M4 contra el video de MW19 (2026-11-28/29). Cada campo tiene una
// variable de consola con el mismo efecto: si la variable vale -1 (por defecto) manda este valor; si no, la variable.
// Presets de referencia (SMG / AR / tirador): Docs/GUN_FEEL.md y el comando cg_feelPreset.
// Clips de disparo originales de MW19 que mueven el arma por tiro (Private/MW19ShotMotionData.inl).
UENUM(BlueprintType)
enum class EMW19ShotMotionSet : uint8
{
	None	UMETA(DisplayName = "Ninguno (resortes de antes)"),
	Akilo47	UMETA(DisplayName = "AK-47 (akilo47)"),
	Mike4	UMETA(DisplayName = "M4A1 (mike4)"),
	Mpapa5	UMETA(DisplayName = "MP5 (mpapa5)")
};

USTRUCT(BlueprintType)
struct FWeaponFeelStats
{
	GENERATED_BODY()

	// --- Kick de la mira (control rotation) ---
	// Fracción del intervalo entre tiros en la que se reparte el kick de cada bala (>1 = se solapan, subida continua). cg_kickSpread
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira") float AimKickSpread = 1.1f;
	// 0 = parejo, 1 = golpe fuerte al inicio de cada tramo. cg_kickPunch
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira") float AimKickPunch = 0.35f;
	// Rigidez del resorte del kick cuando AimKickSpread = 0 (omega = valor / KickSmoothingMs). cg_kickSpring
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira") float AimKickSpring = 0.8f;
	// Variación al azar del ritmo de subida de cada tiro (0,12 = ±12 %; tope 0,5). cg_kickSpringJitter
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira") float AimKickSpringJitter = 0.12f;
	// Duración mínima (s) del tramo de kick de un tiro (pesa con cadencias altas). cg_kickMinTime
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira") float AimKickMinTimeSec = 0.06f;

	// --- Mira en ADS: hundimiento del poste en ráfaga (M4 en MW19: ~10 px a 1080p) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira ADS") float ADSSightSagPerShotDeg = 0.02f; // cg_adsSightSagPerShot
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira ADS") float ADSSightSagMaxDeg = 0.21f;      // cg_adsSightSagMax
	// Constante de tiempo (s) con la que vuelve al centro al soltar el gatillo (en ráfaga es 1,5 s). cg_adsSightSagReturn
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mira ADS") float ADSSightSagReturnSec = 0.15f;

	// --- Resortes del viewmodel (masa-amortiguador) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Viewmodel") float ViewmodelPosFreqHz = 7.f;   // cg_vmPosFreq
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Viewmodel") float ViewmodelPosDamping = 0.72f; // cg_vmPosDamping (1 = sin rebote)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Viewmodel") float ViewmodelRotFreqHz = 9.f;   // cg_gunKickFreq
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Viewmodel") float ViewmodelRotDamping = 0.75f; // cg_gunKickDamping
	// Rigidez extra en ADS (culata apoyada): multiplica las frecuencias de arriba con el alpha del ADS (la de posición
	// solo si ViewmodelPosFreqHzADS = 0).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Viewmodel") float ADSStiffnessMultiplier = 1.f;
	// Resorte de posición propio del ADS (se mezcla con el de cadera según el alpha del ADS). Medido en MW19 (M4, video
	// 2026-11-28): tras cada golpe hacia el ojo la mira vuelve sin rebote y en ráfaga oscila ~3,8-5,5 cm, lo que da
	// ~2,2 Hz críticamente amortiguado. 0 = usar el de cadera. cg_vmPosFreqADS / cg_vmPosDampingADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Viewmodel") float ViewmodelPosFreqHzADS = 2.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Viewmodel") float ViewmodelPosDampingADS = 1.f;

	// --- Impulso por bala sobre el viewmodel ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float KickBackHip = 1.2f;   // cm hacia el hombro. cg_vmKickBack
	// En ADS el golpe hacia el ojo es SECO: mueve la posición de una (no velocidad) y el resorte de ADS la devuelve.
	// MW19 M4: el anillo del alza pasa de ~62 a ~92 px en un cuadro = ~4,7 cm con el alza de nuestra M4 a 14,6 cm del
	// ojo; en ráfaga oscila 84-100 px. (Kastov en su DA: el alza crece ~16 % = 1,8 cm.) cg_vmKickBackADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float KickBackADS = 4.7f;   // cm hacia el ojo (eye relief)
	// Tope suave de cuánto puede acercarse el arma al ojo en ADS (cm), para que la mira no atraviese la cámara.
	// Hasta el 75 % es lineal; arriba se comprime hacia el tope. 0 = sin tope. cg_vmKickBackADSMax
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float ADSKickBackMaxCm = 5.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float KickUp = 0.12f;       // cm. cg_vmKickUp
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float KickRotHip = 1.4f;    // grados (pitch arriba, yaw de la tabla de ráfaga). cg_gunKickHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float KickRotADS = 0.8f;    // cg_gunKickADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float KickRollHip = 1.2f;   // grados al azar. cg_vmKickRoll
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float KickRollADSScale = 0.3f;

	// --- Vuelta a la pose base en cadera (arma pesada) ---
	// Todo lo que el tiro desplaza en cadera (viewmodel, muñeca, clip de empuje y mira) espera HipRecoveryDelaySec desde el
	// último tiro y vuelve con un resorte HipRecoveryOmega (rad/s) / HipRecoveryDamping: 6,5 / 0,82 = ~0,5 s. En ADS no pesa.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipRecoveryDelaySec = 0.135f; // cg_hipRecoveryDelay
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipRecoveryOmega = 6.5f;      // cg_hipRecoveryOmega (más bajo = más lento)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipRecoveryDamping = 0.82f;    // cg_hipRecoveryDamping
	// Rigidez que queda durante la espera (fracción) y tope de lo que se acumula en ráfaga (en golpes de un tiro).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipHoldStiffness = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipKickStackMax = 1.5f;
	// Fracción del golpe de la muñeca que queda sostenida y vuelve lento; el resto es el sacudón seco de cada tiro.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipWristHoldShare = 0.5f;
	// Techo vertical propio de la ráfaga (en golpes de un tiro), aparte de HipKickStackMax: giro del brazo + Z (lo que levanta
	// la mano izquierda) y cabeceo sostenido de la muñeca (lo que levanta el cañón). Limita lo que se acumula, no la salida:
	// el primer tiro y la curva de vuelta quedan iguales. Nunca pasan de HipKickStackMax.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipRiseStackMax = 0.6f;       // cg_hipRiseMax
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipWristRiseStackMax = 1.15f; // cg_hipWristRiseMax (1,15 = un tiro entero)
	// Techo del cabeceo sostenido de la muñeca en ráfaga (en golpes de un tiro). El primer tiro usa HipWristRiseStackMax
	// entero; desde el segundo el techo baja de a poco hasta este valor, con rodilla suave. cg_hipWristBurstMax
	// Igual al del primer tiro = sin efecto (así queda el M4); la Kastov lleva 0,4 y 0,15 en su Data Asset.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipWristBurstRiseMax = 1.15f;
	// Lo mismo para el giro del brazo + Z (arranca en HipRiseStackMax): es lo que más levanta el cañón en ráfaga. cg_hipRiseBurstMax
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cadera") float HipRiseBurstMax = 0.6f;

	// --- Juego de la mano derecha / culata ---
	// Capa visual encima del retroceso: la parte de atrás del arma se mueve y la boca (cadera) o el poste de la mira (ADS)
	// quedan en el mismo píxel, así no cambia la puntería ni la trepada. Vuelve con su propio resorte, aparte de HipRecovery*.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayBackHip = 1.2f; // cm hacia atrás por tiro. cg_playBackHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayBackADS = 0.6f; // cg_playBackADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayPitchHip = 1.1f; // grados: la culata cabecea alrededor de la boca. cg_playPitchHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayPitchADS = 0.06f; // alrededor del poste: se ve en el alza. cg_playPitchADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayRollHip = 1.1f; // grados al azar por tiro. cg_playRollHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayRollADS = 0.5f; // sobre la línea de mira. cg_playRollADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayFreqHz = 6.5f; // cg_playFreq
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayDamping = 0.45f; // menos de 1 = se balancea antes de quedar quieta. cg_playDamping
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayMoveRoll = 1.2f; // grados caminando de costado a 300 cm/s. cg_playMoveRoll
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayMoveSwayDeg = 0.7f; // balanceo orgánico (ruido) al moverse. cg_playMoveSway
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayLookRoll = 0.6f; // grados girando la vista a 180 °/s. cg_playLookRoll
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayAimRoll = 0.9f; // grados al subir o bajar la mira. cg_playAimRoll
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayMoveADSScale = 0.35f; // cuánto queda del movimiento (caminar y girar) en ADS. cg_playMoveADS
	// Juego de la parte delantera (guardamanos, poste, boca): gira alrededor del agarre en cadera y del alza en ADS, con la
	// mano izquierda pegada al arma. En ADS la bala sigue al poste tal como se ve. 0 = delantera fija (default).
	// Defaults de plantilla (2026-12-04): un poco más de vida que la Kastov aprobada (0,6 / 0,3 / 0,5 / 0,3).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayFrontHip = 0.75f; // grados de pico por tiro, dirección al azar. cg_playFrontHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayFrontADS = 0.3348f; // cg_playFrontADS. 2026-12-07: x0,93 (0,36), mano izquierda 7 % más firme en ADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayFrontSwayHip = 0.65f; // grados de deriva lenta sin disparar. cg_playFrontSwayHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayFrontSwayADS = 0.31806f; // cg_playFrontSwayADS. 2026-12-07: x0,93 (0,38); 2026-12-09: x0,90 (0,3534)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayFrontFreqHz = 8.f; // cg_playFrontFreq
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Juego") float PlayFrontDamping = 0.35f; // cg_playFrontDamping

	// --- Golpe al hombro (empuje axial hacia atrás por tiro) ---
	// Desde d89aff3 el retroceso en X de cadera (KickBackHip) usa el resorte lento de la vuelta de cadera (HipRecoveryOmega
	// ~1 Hz): llega al pico en ~150 ms y en ráfaga queda como un corrimiento fijo, sin golpe. Este es un golpe aparte, seco,
	// por el eje ojo -> boca en cadera y ojo -> poste en ADS: el punto de mira no se corre en pantalla (no cambia la altura
	// ni la trepada), solo el arma y los brazos van hacia el hombro y vuelven. Cada tiro reemplaza la velocidad que quedaba
	// (en ráfaga no se acumula ni entra en resonancia). cg_shoulderKickHip / ADS / Freq / Damping
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float ShoulderKickHip = 1.4f; // cm de pico por tiro
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float ShoulderKickADS = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float ShoulderKickFreqHz = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impulso") float ShoulderKickDamping = 0.55f;

	// --- Movimiento por tiro como MW19 (MW19ShotMotion.cpp) ---
	// Con un juego de clips elegido, el arma la mueven los clips originales mas un golpe seco, y los resortes de arriba
	// (KickBack*, KickRot*, Juego, ShoulderKick, HipWrist) no reciben impulsos. Medido en el video 2026-12-26 22-41-39.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") EMW19ShotMotionSet ShotMotionSet = EMW19ShotMotionSet::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotPunchADSCm = 4.2f;      // cg_shotPunchADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotPunchHipCm = 2.f;       // cg_shotPunchHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotPunchOmega = 28.f;      // cg_shotPunchOmega (rad/s)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotPunchADSDropDeg = 1.f;  // cg_shotDropADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotPunchHipPitchDeg = 1.f; // cg_shotPitchHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotRollADSDeg = 1.f;       // cg_shotRollADS (con signo)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotRollHipDeg = 0.f;       // cg_shotRollHip (con signo)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotSustainHip = 1.f;       // cg_shotSustainHip
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotSustainADS = 0.f;       // cg_shotSustainADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotSustainReleaseSec = 0.06f; // cg_shotSustainRelease
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotBurstFade = 0.f;        // cg_shotBurstFade
	// Escala de lo que se mueve en profundidad en ADS (clip + golpe): distancia alza-ojo de keeper / la de MW19. cg_shotDepthADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotDepthScaleADS = 1.f;
	// Cuanto de la caida (Z) del clip por tiro queda en cadera. cg_shotHipDrop
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiro MW19") float ShotHipDropScale = 1.f;

	// --- Cargador vacío ---
	// Segundos desde la última bala hasta la recarga automática (o el clic), sin esperar a que termine el clip de disparo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cargador vacio") float EmptyReloadDelaySec = 0.25f;

	// --- Golpe de cámara por tiro (medido en MW19 ADS: ~0,3° arriba, ~0,45° de costado) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickPitch = 0.35f;   // cg_shotShakePitch
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickYaw = 0.45f;     // cg_shotShakeYaw
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickHipScale = 1.f;  // cg_shotShakeHipScale
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickHipPitchScale = 1.18f; // cg_shotShakeHipPitch (solo arriba, solo cadera)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickFreqHz = 11.f;   // cg_shotShakeFreq
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickDamping = 0.85f; // cg_shotShakeDamping
	// En ADS: escalas del golpe de arriba, del costado y del roll, y de la frecuencia (11 Hz x 0,36 = ~4 Hz, suave). La
	// trepada de la mira no pasa por acá (es la Control Rotation).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickADSPitchScale = 0.95f; // cg_shotShakeADSPitch
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickADSYawScale = 0.45f;   // cg_shotShakeADSYaw
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickADSRollScale = 0.45f;  // cg_shotShakeADSRoll
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickADSFreqScale = 0.36f;  // cg_shotShakeADSFreq
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraKickADSDamping = 0.9f;     // cg_shotShakeADSDamping
	// Roll por inercia de giro: grados por cada grado/s de giro, tope y frecuencia. cg_camTurnRoll*
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraRollIntensity = 0.0025f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraRollMax = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camara") float CameraRollFreqHz = 2.5f;

	// --- Atraso del arma al girar (peso) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inercia") float SwayFreqHz = 3.5f;   // cg_swaySpringFreq (más bajo = arma más pesada)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Inercia") float SwayDamping = 0.55f; // cg_swaySpringDamping (menos = más overshoot)

	// --- Respiración / micro-sway ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Respiracion") float BreathDeg = 0.25f;      // cg_vmBreathDeg
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Respiracion") float BreathADSScale = 0.25f; // cg_vmBreathADS
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Respiracion") float BreathRate = 0.25f;     // cg_vmBreathRate (ciclos/s)

	// --- Sway quieto en ADS: el arma sigue a la vista con atraso (video kastov-m4-sway-ads.mp4) ---
	// La vista deriva con el sway idle (FWeaponSwayStats). El arma gira en contra de esa deriva una fracción
	// (IdleSwayGunLagScale) de la deriva filtrada con constante IdleSwayGunLagSec: en pantalla la mira repite la vista
	// invertida, más chica y atrasada. 0 = la mira va pegada a la vista. Medido en Docs/GUN_FEEL.md ("Sway quieto en ADS").
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway idle ADS") float IdleSwayGunLagSec = 0.f;     // cg_idleSwayGunLag
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway idle ADS") float IdleSwayGunLagScale = 0.f;   // cg_idleSwayGunLagScale (horizontal)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway idle ADS") float IdleSwayGunLagScaleY = 0.f;  // cg_idleSwayGunLagScaleY (vertical)

	// --- Cuerpo ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cuerpo") float ElbowCompression = 4.f;     // cg_elbowCompression
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cuerpo") float FlinchViewmodelScale = 1.f; // cg_flinchViewmodel

	// --- Animación de disparo vs procedural ---
	// En ADS, fracción del movimiento de la mira que trae la animación de disparo que se cancela (1 = la mira la mueven
	// solo los resortes; 0 = la animación entera). La mecánica interna (cerrojo, cargador, dedos) no se toca. cg_adsFireLockScale
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animacion") float FireAnimADSLock = 0.35f;
	// Lo mismo pero en profundidad (hacia/desde el ojo): 1 = la distancia de la mira al ojo la maneja solo el resorte
	// (KickBackADS). Con 0 la cola de la animación seguía empujando el arma ~0,7 cm atrás 0,4 s después de soltar, y en
	// MW19 la mira vuelve en cuanto sale el último tiro. cg_adsFireDepthLock
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animacion") float FireAnimADSDepthLock = 1.f;
	// Recargando apuntado: 1 = el arma se queda a la distancia normal del ADS; 0 = la que trae el clip <recarga>_ads (la
	// aleja ~15 cm y se ve chica, como si el FOV quedara trabado hasta terminar). 0,7 = tamaño de MW19 en Kastov y M4
	// (2026-12-02 03-11-31.mp4); con 1 el cajón de la Kastov tapa la mira. cg_reloadADSDepth
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animacion") float ReloadADSDepthLock = 0.7f;
	// Recargando apuntado: cuánto se endereza la inclinación que trae el clip _ads (gira alrededor del guión). 1 = el arma
	// queda como en el ADS quieto; 0 = la inclinación entera (al entrar el cargador el cajón de la Kastov tapa la mira).
	// Las armas con bADSAlignRearToFront siguen siempre a 1. cg_reloadADSSightLock
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animacion") float ReloadADSSightLock = 0.5f;
	// Recargando apuntado: el giro (roll) del clip _ads pasa por un resorte crítico (girando alrededor del guión, la mira
	// delantera no se mueve). Medido 2026-12-07 con [RELADS]: la recarga vacía de la Kastov rolaba 14° -> 1° a 130°/s y la
	// normal arrancaba con un salto de 2,5° en un frame. RollScale = cuánto del giro (respecto del de antes de recargar)
	// queda; RollSmooth = tiempo (s) del resorte (0 = sin filtro). cg_reloadADSRollScale / cg_reloadADSRollSmooth
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animacion") float ReloadADSRollScale = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animacion") float ReloadADSRollSmooth = 0.12f;
	// Recarga apuntando: cuánto del vaivén del clip _ads queda en pantalla (0 = mira clavada en el centro). En MW19 la mira se
	// corre 5-15 px y hasta 34 al meter el cargador (video 2026-12-26 22-41-39, M4 48,9-52 s). cg_reloadADSLife
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animacion") float ReloadADSLife = 1.f;

	// --- Caminar en ADS (stride): cuánto se corre la mira según la dirección. Medido en MW19 (video
	// M4-Kastov-ADS-Sway-8dir.mp4, px a 1080p): de costado la mira va hacia el lado contrario (M4 ±9 px, Kastov ±3 px) y
	// en cualquier dirección sube un poco (M4 ~2,5 px, Kastov ~1,3 px); adelante/atrás casi no la corre. Multiplican los
	// coeficientes ADS de bg_weaponmotion_stride_* (cg_adsStrideSide / cg_adsStrideForward / cg_adsStrideUp, 999 = el stat).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSStrideSideScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSStrideForwardScale = 1.f;
	// Grados de pitch hacia arriba del arma caminando en ADS a velocidad máxima de ADS (+ = la mira sube).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSStrideUpDeg = 0.f;
	// Máximo que el poste delantero se aleja del centro caminando en ADS (px a 1080p; el arma gira alrededor del alza).
	// M4-Kastov-ADS-Sway-8dir.mp4: en la M4 el poste casi no se mueve y el anillo trasero se balancea alrededor (2 px).
	// La Kastov ya mueve el poste poco (±3 px): 10 deja su sway calibrado. cg_adsFrontPostMaxPx (-1 = este valor).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSFrontPostMaxPx = 10.f;
	// Miras alineadas (bADSAlignRearToFront): px (1080p) que el alza queda por encima del poste caminando en ADS. MW M4: ~11. cg_adsRearRiseMove
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSRearRiseMovePx = 0.f;
	// Desfase dinámico alza/poste (Ghost 2026-12-03). Caminando en ADS, cuánto queda del bloqueo que alinea el alza con el poste
	// (cg_adsSightLock): 1 = las dos miras se mueven juntas (antes), 0 = el alza se balancea libre con el paso. Con 0 la Kastov
	// da ~21 px de oscilación lateral alza-poste; MW19 (M4-Kastov-ADS-Sway-8dir.mp4) 17-20. cg_adsSightLockMove. Negativo = agranda el desfase del paso (-0,5 = x1,5).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSSightLockMoving = 0.2f;
	// Girando en ADS: grados que el arma se atrasa alrededor del poste por cada 100 grados/s de giro (el alza se corre hacia
	// el lado del giro y vuelve con un rebote al frenar; el poste y la bala no se mueven). cg_adsTurnGap / cg_adsTurnGapMax
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSTurnGapDeg = 0.13f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSTurnGapMaxDeg = 0.2f;
	// Bob caminando en ADS (2026-12-04, M4-Kastov-ADS-Sway-8dir.mp4 cuadro a cuadro): en MW19 la mira marca el paso cada
	// ~0,8 s de lado a lado y ~0,4 s arriba/abajo en las 8 direcciones. Con el ritmo atado a la velocidad de ADS keeper daba
	// ~1,6 s y ~0,8 s. Ritmo = x la velocidad (solo en ADS); amplitud = x el bob de ADS del arma. cg_adsBobRate / cg_adsBobAmp
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSBobRateScale = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Caminar ADS") float ADSBobAmpScale = 1.f;
};
