// MW19Options.h
// Las opciones del juego: una sola tabla con el nombre, la explicación, el rango y lo que cambia cada una. La página (MW19OptionsPage) la
// dibuja, el personaje lee de acá la sensibilidad y los comportamientos, y todo queda en GameUserSettings.ini, [MW19.Opciones]. Los nombres,
// los rangos y los valores de fábrica son los de MW19 (Docs/OPTIONS.md); el campo de visión arranca en 90, como en los videos de referencia.
// En las pruebas (cg_autoTest en la línea de comandos) se arranca con todo de fábrica y el archivo no se toca, salvo con -UserOptions.
#pragma once

#include "CoreMinimal.h"

class UWorld;

enum class EMW19OptTab : uint8 { General, Graphics, Audio, Keyboard, Pad, Num };

enum class EMW19Opt : uint8
{
	// General
	HitMarker, ScoreFeed, Crosshair, CenterDot, Compass, Minimap, EnemyNames, ShowFps, ShowPing, ShowLoss,
	// Gráficos
	WindowMode, Resolution, VSync, FpsGame, FpsMenu, FpsBackground, Brightness, Fov, AdsFov, CameraMove,
	Quality, RenderScale, QTextures, QShadows, QLight, QReflections, QEffects, QPost, QFoliage, QDistance, QAntiAliasing, QShading, MotionBlur, FilmGrain,
	// Audio
	VolMaster, VolEffects, VolInterface, VolHitMarker, MuteBackground, SoftTinnitus,
	// Teclado y ratón
	MouseSens, MouseVertical, MouseAds, AdsScaling, AdsCoefficient, AdsTiming, MouseAccel, MouseFilter, MouseInvert, AimToggle, CrouchToggle, ProneToggle, SprintToggle, AutoSprint,
	// Mando
	PadLayout, PadFlip, StickLayout, PadSensX, PadSensY, PadAds, PadCurve, PadDeadLeft, PadDeadRight, PadInvert, AimAssist, PadAimToggle, PadSlide, PadAutoSprint, Vibration,
	Num
};

namespace MW19Options
{
	struct FDef
	{
		EMW19Opt Id;
		EMW19OptTab Tab;
		const TCHAR* Section;
		const TCHAR* Key;			// en el .ini; nulo: lo guarda el motor (UGameUserSettings)
		const TCHAR* Name;
		const TCHAR* About;
		float Default = 0.f;
		/** Con opciones, el valor es el lugar en la lista. Sin opciones es un deslizador. */
		TArray<FString> Choices;
		float Min = 0.f, Max = 1.f, Step = 1.f;
		int32 Decimals = 0;
		const TCHAR* Unit = TEXT("");
		/** Lo que se lee con el deslizador al máximo ("Sin límite"). */
		const TCHAR* MaxText = nullptr;
		/** Más que 1: el deslizador da más lugar a los valores chicos. */
		float Curve = 1.f;
		/** Variable de consola que lleva el valor (multiplicado por CVarScale). */
		const TCHAR* CVar = nullptr;
		float CVarScale = 1.f;
		TFunction<float()> Read;
		TFunction<void(float)> Apply;
		/** Dentro del editor no se toca: ahí valen los ajustes del editor. */
		bool bGameOnly = false;
		/** Cambia la ventana: la página lo aplica recién al aceptar, y después hay que confirmarlo. */
		bool bOnAccept = false;
	};

	/** Prueba automática: nada de lo guardado por la persona vale ni se pisa. */
	bool IsIsolated();
	TConstArrayView<FDef> All();
	const FDef& Def(EMW19Opt O);
	float Get(EMW19Opt O);
	inline bool On(EMW19Opt O) { return Get(O) > 0.5f; }
	inline int32 Index(EMW19Opt O) { return FMath::RoundToInt(Get(O)); }
	/** Volumen de 0 a 1. */
	inline float Gain(EMW19Opt O) { return Get(O) / 100.f; }
	void Set(EMW19Opt O, float Value);
	/** El valor que queda un lugar más allá (deslizador: un paso). */
	float Next(EMW19Opt O, float From, int32 Dir, float Big = 1.f);
	/** Los de fábrica de una pestaña, con sus teclas. La ventana y la resolución quedan como están. */
	void Reset(EMW19OptTab Tab);
	/** Falso: se ve gris (dentro del editor los gráficos son los del editor; el coeficiente solo sirve con el escalado relativo). */
	bool IsAvailable(EMW19Opt O);
	FString Text(EMW19Opt O, float Value);
	inline FString Text(EMW19Opt O) { return Text(O, Get(O)); }

	/** Nombre de cada pestaña. */
	const TCHAR* TabName(EMW19OptTab Tab);

	/** Una vez, al arrancar el módulo. */
	void Register();
	/** Al disco: el archivo está en memoria mientras se tocan las opciones. */
	void Flush();
	/** Lo que vive en el dispositivo de sonido del mundo que se abrió. */
	void ApplyToWorld(UWorld* World);
	/** Límite de cuadros según dónde se está: jugando, en un menú o con la ventana atrás. */
	void TickFrameLimit(bool bInMenu);

	/** Cambió el tamaño o el modo de la ventana: hay que confirmarlo antes de estos segundos o vuelve al de antes. */
	float VideoConfirmLeft();
	void ConfirmVideo(bool bKeep);
}
