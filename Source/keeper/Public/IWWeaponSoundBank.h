// Banco de sonidos de disparo al estilo de IW (MW19): una lista de alias como la del .sabs del arma
// (weapon_<clase>_<arma>.all.sabs.csv). Es independiente del sistema de capas fijas de FMW19WeaponFireSounds: un arma usa
// este banco si su Data Asset tiene IWSoundBank asignado (y snd_iwFire 1); si no, sigue con el sistema anterior.
// La estructura sirve para cualquier clase (AR, SMG, LMG, pistola, sniper, escopeta): cada alias dice CUÁNDO suena
// (Trigger + filtros) y CÓMO (volumen cadera/ADS, caída en ráfaga, voces, retardo, tono). Docs/IW_WEAPON_AUDIO.md.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "IWWeaponSoundBank.generated.h"

class USoundBase;

UENUM(BlueprintType)
enum class EIWWeaponClass : uint8
{
	AssaultRifle,
	SMG,
	LMG,
	Pistol,
	Sniper,
	Marksman,
	Shotgun,
	Launcher,
	Other
};

// Papel de la capa: solo informativo (registro, contadores de prueba). El comportamiento lo dan Trigger y los filtros.
UENUM(BlueprintType)
enum class EIWAliasRole : uint8
{
	Fire,        // weap_*_fire_plr: estampido
	Mech,        // weap_*_fire_plr_mech: mecánica (cerrojo, resorte)
	LFE,         // weap_*_fire_plr_lfe: sub
	FirstShot,   // weap_*_fire_first_plr: clic del primer tiro
	LastShot,    // weap_*_fire_last_plr: estampido/clic de la bala que vacía el cargador
	LowAmmo,     // pocas balas (p. ej. disconnector en armas que lo usan así)
	Atmo,        // weap_<clase>_fire_plr_atmo_ext/int: aire del lugar (la cola)
	Reflection,  // ecos / reflexiones
	DryFire,     // gatillo en vacío (dryfire / deadtrigger)
	Other
};

// Cuándo suena el alias.
UENUM(BlueprintType)
enum class EIWAliasTrigger : uint8
{
	EveryShot,        // en cada disparo
	FirstShotOfPull,  // solo en el 1er disparo del apretón
	FollowUpShot,     // desde el 2º disparo del apretón
	LastRound,        // solo en la bala que vacía el cargador
	LowAmmo,          // si después del disparo quedan menos de LowAmmoRounds balas
	DryFire           // gatillo apretado con el cargador vacío (no es un disparo)
};

UENUM(BlueprintType)
enum class EIWAliasSpace : uint8
{
	Any,
	Exterior,
	Interior
};

UENUM(BlueprintType)
enum class EIWAliasFireMode : uint8
{
	Any,
	SemiOnly,
	AutoOnly
};

USTRUCT(BlueprintType)
struct FIWSoundAlias
{
	GENERATED_BODY()

	// Nombre del alias de IW (p. ej. weap_mpapa5_fire_plr). Solo para registro.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Alias")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Alias")
	EIWAliasRole Role = EIWAliasRole::Other;

	// Desactivado = importado pero sin sonar (p. ej. una capa que existe en IW pero no se oye en la referencia).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Alias")
	bool bEnabled = true;

	// Variaciones (se elige una al azar sin repetir la anterior).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Alias")
	TArray<TObjectPtr<USoundBase>> Variations;

	// Variaciones en ADS (_ads). Vacío = las mismas de Variations.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Alias")
	TArray<TObjectPtr<USoundBase>> VariationsADS;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cuándo")
	EIWAliasTrigger Trigger = EIWAliasTrigger::EveryShot;

	// No suena en la bala que vacía el cargador (MW19 MP5: el clic de primer tiro no suena en la última bala aunque sea
	// la primera del apretón; un estampido normal no suena si hay un fire_last que lo reemplaza).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cuándo")
	bool bSkipOnLastRound = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cuándo")
	EIWAliasSpace Space = EIWAliasSpace::Any;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cuándo")
	EIWAliasFireMode FireMode = EIWAliasFireMode::Any;

	// Volumen lineal en cadera (relativo al Volume del banco).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float Volume = 1.f;

	// Volumen en ADS. < 0 = el de cadera.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla")
	float VolumeADS = -1.f;

	// Variación aleatoria de volumen por disparo (± dB).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float VolumeRandomDb = 0.f;

	// Tono aleatorio entre PitchMin y PitchMax (1 = original).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0.1"))
	float PitchMin = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0.1"))
	float PitchMax = 1.f;
	// Tono en ADS (0 = el de cadera). En MW19 el sub va a ~1,13 en cadera y ~0,97 en ADS.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float PitchMinADS = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float PitchMaxADS = 0.f;

	// Caída en ráfaga (dB) a la que se llega en BurstRampShots disparos seguidos (cadera / ADS; ADS < 0 = cadera).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float BurstDropDb = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla")
	float BurstDropDbADS = -1.f;

	// Pasa altos de este alias (Hz, 12 dB/oct; 0 = sin filtro). Solo en el mezclador exacto. Para reemplazos que traen más
	// graves que el wav original (M4: aire de rifle genérico en lugar de weap_ar2).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0", ClampMax = "2000"))
	float HighPassHz = 0.f;

	// Empieza N segundos adentro del archivo (exacto a la muestra). Los wav de IW traen ~20-30 ms de silencio al inicio.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempo", meta = (ClampMin = "0"))
	float StartOffsetSec = 0.f;

	// Segundo del archivo donde está el ataque (los wav de IW traen 20-30 ms antes). El mezclador exacto alinea este punto,
	// así las capas atacan juntas aunque cada una tenga su tono. 0 = se alinea el comienzo del archivo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempo", meta = (ClampMin = "0"))
	float AttackSec = 0.f;

	// Retardo del ataque desde el ataque del disparo (exacto a la muestra; negativo = antes). En la vía vieja (snd_iwExact 0)
	// es un timer con precisión de un cuadro y los negativos se ignoran.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tiempo")
	float DelaySec = 0.f;

	// Voces simultáneas de este alias (0 = sin límite). Al pasarse se corta la más vieja con un fundido.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voces", meta = (ClampMin = "0"))
	int32 MaxVoices = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Voces", meta = (ClampMin = "0"))
	float VoiceStealFadeSec = 0.05f;
};

// Banda de ecualizador paramétrico (campana) del bus del arma.
USTRUCT(BlueprintType)
struct FIWBusEQBand
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "EQ", meta = (ClampMin = "20", ClampMax = "20000"))
	float FrequencyHz = 1000.f;

	// Ancho de la campana en octavas (0,1-2).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "EQ", meta = (ClampMin = "0.1", ClampMax = "2"))
	float BandwidthOctaves = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "EQ", meta = (ClampMin = "-30", ClampMax = "20"))
	float GainDb = 0.f;
};

UCLASS(BlueprintType)
class KEEPER_API UIWWeaponSoundBank : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco")
	EIWWeaponClass WeaponClass = EIWWeaponClass::AssaultRifle;

	// Tabla de alias de origen (documentación), p. ej. weapon_sm_mpapa5.all.sabs.csv.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco")
	FString SourceAliasTable;

	// Volumen general del banco (multiplica a todos los alias).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco", meta = (ClampMin = "0"))
	float Volume = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco")
	TArray<FIWSoundAlias> Aliases;

	// Los wav mono (estampido, clic) suenan a nivel completo en los dos canales, como el centro de una mezcla estéreo.
	// Unreal los reparte según MonoChannelUpmixMethod (Linear en este proyecto: -6 dB por canal); sin esto quedan por debajo
	// de las capas estéreo (mecánica, LFE, atmo).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco")
	bool bMonoFullLevel = true;

	// Del disparo al ataque del estampido. Es el margen que absorbe el temblor del cuadro y del búfer de audio para que la
	// ráfaga salga pareja; los wav ya traían 30 ms de silencio, así que no suma retardo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco", meta = (ClampMin = "0.01"))
	float LeadSec = 0.0305f;

	// Trigger LowAmmo: suena si después del disparo quedan menos de estas balas.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco", meta = (ClampMin = "0"))
	int32 LowAmmoRounds = 0;

	// Ráfaga: disparos separados por menos de BurstGapSec cuentan como seguidos; la caída de cada alias llega a su total
	// en BurstRampShots disparos y vuelve a 0 con una pausa mayor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco", meta = (ClampMin = "1"))
	int32 BurstRampShots = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco", meta = (ClampMin = "0"))
	float BurstGapSec = 0.12f;

	// Ecualizador del bus (antes del compresor) mientras suena este banco: el color final de la mezcla del juego, que los
	// wav sueltos no traen (MP5: menos medios "de caja" y más graves de cuerpo, medido contra el video). Vacío = plano.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco")
	TArray<FIWBusEQBand> BusEQ;

	// Interior = hay techo a menos de esta distancia sobre la cámara (filtro Space de los alias).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banco", meta = (ClampMin = "0"))
	float IndoorCeilingDistance = 1200.f;
};
