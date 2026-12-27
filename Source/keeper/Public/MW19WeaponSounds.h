// MW19WeaponSounds.h
// Sonidos de disparo del arma por capas, como los arma IW: cada disparo suma varias capas (estampido,
// mecánica, sub-grave) y algunas cambian en ADS. Cada lista tiene variaciones del mismo sonido: se elige
// una al azar sin repetir la anterior.
#pragma once

#include "CoreMinimal.h"
#include "MW19WeaponSounds.generated.h"

class USoundBase;

USTRUCT(BlueprintType)
struct FMW19WeaponFireSounds
{
	GENERATED_BODY()

	// Estampido del disparo (igual en hipfire y ADS). weap_*_fire_plr_shot_XX
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Disparo")
	TArray<TObjectPtr<USoundBase>> Shot;

	// Sub-grave del disparo (capa LFE). weap_*_fire_plr_lfe
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Disparo")
	TArray<TObjectPtr<USoundBase>> ShotLFE;

	// Mecánica del arma (cerrojo, resorte) en hipfire / en ADS. weap_*_fire_plr_mech(_ads)_XX
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Disparo")
	TArray<TObjectPtr<USoundBase>> Mech;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Disparo")
	TArray<TObjectPtr<USoundBase>> MechADS;

	// Primer disparo de cada apretón de gatillo (golpe del grupo de disparo). weap_*_fire_plr_first_fcg(_ads)_XX
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Disparo")
	TArray<TObjectPtr<USoundBase>> FirstShot;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Disparo")
	TArray<TObjectPtr<USoundBase>> FirstShotADS;

	// Últimas balas del cargador (LowAmmoRounds): clic metálico extra. weap_*_fcg_disconnector_plr(_ads)_XX
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pocas balas")
	TArray<TObjectPtr<USoundBase>> LowAmmo;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pocas balas")
	TArray<TObjectPtr<USoundBase>> LowAmmoADS;

	// Cuántas balas finales llevan la capa LowAmmo (contando la del disparo).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pocas balas", meta = (ClampMin = "0"))
	int32 LowAmmoRounds = 5;

	// Último disparo del cargador: clic extra que se SUMA (MW19 M4: weap_mike4_fire_dryfire_plr, el mismo del primer tiro;
	// Kastov de MWII: weap_akilo_fcg_deadtrig_plr).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vacío")
	TArray<TObjectPtr<USoundBase>> LastShot;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vacío")
	TArray<TObjectPtr<USoundBase>> LastShotADS;

	// Último disparo: estampido y mecánica propios que REEMPLAZAN a Shot y Mech (en MW19, weap_*_fire_last_plr encadena
	// last_fire + last_plr_mech + lfe en vez de fire_plr + mech). Vacío = se usan Shot / Mech.
	// MWII: weap_iw9_*_fire_plr_last_shot_XX y weap_*_fire_plr_last_mech(_ads)_XX.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vacío")
	TArray<TObjectPtr<USoundBase>> LastShotFire;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vacío")
	TArray<TObjectPtr<USoundBase>> LastShotMech;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vacío")
	TArray<TObjectPtr<USoundBase>> LastShotMechADS;

	// Gatillo apretado con el cargador vacío (MW19 M4: weap_mike4_deadtrigger_plr; Kastov: weap_akilo_fcg_dryfire_plr).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vacío")
	TArray<TObjectPtr<USoundBase>> DryFire;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vacío")
	TArray<TObjectPtr<USoundBase>> DryFireADS;

	// Eco cercano y lejano: no hay capas de reflexión del jugador en los archivos, así que se usan las
	// versiones a distancia del disparo (las que oyen los demás), más bajas y con un retardo.
	// Cercano: weap_*_fire_npc_med_XX. Lejano: weap_*_fire_npc_far_XX + weap_*_fire_npc_dist_XX.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Eco")
	TArray<TObjectPtr<USoundBase>> EchoNear;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Eco")
	TArray<TObjectPtr<USoundBase>> EchoFar;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Eco", meta = (ClampMin = "0"))
	float EchoNearDelay = 0.05f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Eco", meta = (ClampMin = "0"))
	float EchoNearVolume = 0.35f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Eco", meta = (ClampMin = "0"))
	float EchoFarDelay = 0.22f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Eco", meta = (ClampMin = "0"))
	float EchoFarVolume = 0.25f;

	// Aire del ambiente en cada tiro (en MW19, weap_*_fire_plr_atmo: secundaria de cada disparo, con variaciones de
	// exterior e interior). Interior = techo a menos de Reflections.IndoorCeilingDistance. Afuera, si AtmoExterior está
	// vacío, el ambiente lo ponen las reflexiones y su cola (Reflections.Distant). Suena en 2D y se corta con el tiro
	// siguiente como las colas (snd_tailVoices). weap_ar_fire_plr_atmo_int1_XX / weap_ar*_fire_plr_atmo_ext1_XX
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ambiente")
	TArray<TObjectPtr<USoundBase>> AtmoExterior;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ambiente")
	TArray<TObjectPtr<USoundBase>> AtmoInterior;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ambiente", meta = (ClampMin = "0"))
	float AtmoVolume = 0.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float Volume = 1.f;

	// Volumen de cada capa respecto de Volume. Los wav de IW vienen todos normalizados a 0 dB: el balance real lo
	// ponían sus soundaliases. Medido contra los videos de CoD (2026-11-27): en el golpe los agudos quedan ~15 dB
	// bajo el sub, así que mecánica / clics van bastante más bajos que el estampido.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float ShotVolume = 1.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float LFEVolume = 2.26f; // 1,6 + 3 dB (2026-12-10)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float MechVolume = 0.18f; // 0,32 - 5 dB (2026-12-10)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float FirstShotVolume = 0.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float LowAmmoVolume = 0.25f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float LastShotVolume = 0.5f;

	// Ráfaga sostenida: desde el 2º tiro del apretón, estampido y LFE bajan estos dB (en CoD el 1º tiro de la Kastov
	// sobresale ~5 dB y luego se estabiliza). 0 = sin énfasis.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float SustainedShotAttenuationDb = 1.5f;

	// Corte de la cola propia del estampido: a los ShotFadeSec segundos el wav del disparo se desvanece en 0,1 s. Para
	// wavs que traen cola larga (Kastov de MWII: su cola temprana sonaba ~5 dB más que la del AK de MW19). 0 = entero.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mezcla", meta = (ClampMin = "0"))
	float ShotFadeSec = 0.f;
};

// Sonido sincronizado con una animación del arma (como los notetracks "ps_wfoly_..." de los xanims de IW):
// cuando el clip de brazos de la acción actual se llama ClipName y su reloj pasa Time, suena una variación.
USTRUCT(BlueprintType)
struct FMW19ActionSoundCue
{
	GENERATED_BODY()

	// Nombre del clip de brazos (p. ej. vm_p04_ar_akilo_reload).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Foley")
	FName ClipName;

	// Segundos de clip (tiempo del notetrack).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Foley", meta = (ClampMin = "0"))
	float Time = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Foley")
	TArray<TObjectPtr<USoundBase>> Sounds;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Foley", meta = (ClampMin = "0"))
	float Volume = 1.f;
};

// Reflexiones del disparo del jugador según el entorno (como las de IW: cerca/medio/lejos por dirección).
USTRUCT(BlueprintType)
struct FMW19WeaponReflections
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> CloseFront;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> CloseSide;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> CloseRear;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> MedFront;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> MedSide;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> MedRear;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> FarFront;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> FarSide;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> FarRear;
	// Cola lejana del entorno abierto (suena siempre, más baja).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") TArray<TObjectPtr<USoundBase>> Distant;

	// Distancias (cm) que separan cerca / medio / lejos; más allá de FarDistance no hay reflexión en esa dirección.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") float CloseDistance = 800.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") float MedDistance = 2500.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") float FarDistance = 6000.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") float Volume = 1.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") float DistantVolume = 0.6f;

	// Las reflexiones suenan en el punto de rebote, en 3D, con retardo 2·d / SpeedOfSound (como en MW: "the whole game
	// has a concept of the actual speed of sound"). Sin sub: el sub de la cola de CoD desaparece enseguida.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones", meta = (ClampMin = "1000")) float SpeedOfSound = 34300.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones", meta = (ClampMin = "0")) float HighPassHz = 160.f;
	// Techo a menos de esta distancia (traza hacia arriba) = interior: no suena la cola abierta (Distant).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reflexiones") float IndoorCeilingDistance = 1200.f;
};
