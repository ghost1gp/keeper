// MW19Options.cpp
#include "MW19Options.h"
#include "MW19Keys.h"
#include "keeper.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "Sound/SoundSubmix.h"

namespace MW19Options
{
	static constexpr int32 NumOpts = static_cast<int32>(EMW19Opt::Num);
	static constexpr double VideoSeconds = 15.;
	static const TCHAR* OptSection = TEXT("MW19.Opciones");

	static float Values[NumOpts];
	static IConsoleVariable* OptVars[NumOpts];
	static TArray<FIntPoint> Sizes;				// resoluciones de la lista
	static double VideoDeadline = 0.;
	static EWindowMode::Type OldMode = EWindowMode::Windowed;
	static FIntPoint OldSize = FIntPoint::ZeroValue;
	static float FpsApplied = -1.f;

	static bool IsTest()
	{
		static const bool bTest = FString(FCommandLine::Get()).Contains(TEXT("cg_autoTest")) && !FParse::Param(FCommandLine::Get(), TEXT("UserOptions"));
		return bTest;
	}
	bool IsIsolated() { return IsTest(); }
	void Flush() { if (!IsRunningCommandlet()) GConfig->Flush(false, GGameUserSettingsIni); }

	// ---------------- Video ----------------
	static UGameUserSettings* Video() { return UGameUserSettings::GetGameUserSettings(); }

	static void CommitVideo()
	{
		Video()->ApplyNonResolutionSettings();
		FpsApplied = -1.f;		// acaba de poner su propio límite de cuadros
		if (!IsTest()) Video()->SaveSettings();
	}

	static void ChangeWindow(EWindowMode::Type Mode, FIntPoint Size)
	{
		UGameUserSettings* U = Video();
		if (VideoDeadline <= 0.)
		{
			OldMode = U->GetFullscreenMode();
			OldSize = U->GetScreenResolution();
		}
		const FIntPoint Desk = U->GetDesktopResolution();
		if (Mode == EWindowMode::WindowedFullscreen) Size = Desk;
		else if (Mode == EWindowMode::Windowed && Desk.X > 0 && (Size.X >= Desk.X || Size.Y >= Desk.Y))
		{
			// Una ventana del tamaño del escritorio no entra con su borde: la más grande que sí.
			for (const FIntPoint& S : Sizes) if (S.X < Desk.X && S.Y < Desk.Y) Size = S;
		}
		U->SetFullscreenMode(Mode);
		U->SetScreenResolution(Size);
		U->ApplyResolutionSettings(false);
		VideoDeadline = FPlatformTime::Seconds() + VideoSeconds;
	}

	float VideoConfirmLeft() { return VideoDeadline > 0. ? FMath::Max(static_cast<float>(VideoDeadline - FPlatformTime::Seconds()), 0.01f) : 0.f; }

	void ConfirmVideo(bool bKeep)
	{
		if (VideoDeadline <= 0.) return;
		VideoDeadline = 0.;
		UGameUserSettings* U = Video();
		if (!bKeep)
		{
			U->SetFullscreenMode(OldMode);
			U->SetScreenResolution(OldSize);
			U->ApplyResolutionSettings(false);
		}
		U->ConfirmVideoMode();
		if (!IsTest()) U->SaveSettings();
	}

	void TickFrameLimit(bool bInMenu)
	{
		if (VideoDeadline > 0. && FPlatformTime::Seconds() > VideoDeadline) ConfirmVideo(false);
		if (GIsEditor || !GEngine || IsTest()) return;
		const EMW19Opt O = !FApp::HasFocus() ? EMW19Opt::FpsBackground : bInMenu ? EMW19Opt::FpsMenu : EMW19Opt::FpsGame;
		const float Limit = Get(O) >= Def(O).Max ? 0.f : Get(O);
		if (Limit == FpsApplied) return;
		FpsApplied = Limit;
		GEngine->SetMaxFPS(Limit);
	}

	// ---------------- Audio ----------------
	static bool bVolumeTouched = false;

	void ApplyToWorld(UWorld* World)
	{
		FAudioDevice* Device = World ? World->GetAudioDeviceRaw() : nullptr;
		const float Main = Gain(EMW19Opt::VolMaster), Effects = Gain(EMW19Opt::VolEffects), Menu = Gain(EMW19Opt::VolInterface);
		if (!Device || (!bVolumeTouched && Main == 1.f && Effects == 1.f && Menu == 1.f)) return;
		bVolumeTouched = true;
		Device->GetMainSubmixObject().SetSubmixOutputVolume(World, Main);
		// Todo lo del mundo sale por SMX_World (el aturdimiento la baja más: UMW19AudioComponent::SetDeafness); los menús, por SMX_Direct.
		auto Bus = [World](const TCHAR* Path, float V) { if (USoundSubmix* S = LoadObject<USoundSubmix>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) S->SetSubmixOutputVolume(World, V); };
		Bus(TEXT("/Game/_main/audio/mix/SMX_World.SMX_World"), Effects);
		Bus(TEXT("/Game/_main/audio/mix/SMX_Direct.SMX_Direct"), Menu);
	}

	static void ApplyVolumes(float)
	{
		if (!GEngine) return;
		for (const FWorldContext& C : GEngine->GetWorldContexts()) if (C.World() && C.World()->IsGameWorld()) ApplyToWorld(C.World());
	}

	// ---------------- La tabla ----------------
	using FGetQuality = int32 (UGameUserSettings::*)() const;
	using FSetQuality = void (UGameUserSettings::*)(int32);

	static TArray<FDef> Build()
	{
		using enum EMW19Opt;
		TArray<FDef> T;
		T.SetNum(NumOpts);
		EMW19OptTab Tab = EMW19OptTab::General;
		const TCHAR* Section = TEXT("");
		auto Add = [&](EMW19Opt Id, const TCHAR* Key, const TCHAR* Name, const TCHAR* About, float Default) -> FDef&
		{
			FDef& D = T[static_cast<int32>(Id)];
			D.Id = Id; D.Tab = Tab; D.Section = Section; D.Key = Key; D.Name = Name; D.About = About; D.Default = Default;
			return D;
		};
		auto Pick = [&](EMW19Opt Id, const TCHAR* Key, const TCHAR* Name, const TCHAR* About, int32 Default, TArray<FString> Choices) -> FDef&
		{
			FDef& D = Add(Id, Key, Name, About, static_cast<float>(Default));
			D.Choices = MoveTemp(Choices);
			return D;
		};
		auto Toggle = [&](EMW19Opt Id, const TCHAR* Key, const TCHAR* Name, const TCHAR* About, bool bOn, const TCHAR* CVar = nullptr) -> FDef&
		{
			FDef& D = Pick(Id, Key, Name, About, bOn ? 1 : 0, { TEXT("Desactivado"), TEXT("Activado") });
			D.CVar = CVar;
			return D;
		};
		auto Slide = [&](EMW19Opt Id, const TCHAR* Key, const TCHAR* Name, const TCHAR* About, float Default, float Min, float Max, float Step, int32 Decimals, const TCHAR* Unit = TEXT("")) -> FDef&
		{
			FDef& D = Add(Id, Key, Name, About, Default);
			D.Min = Min; D.Max = Max; D.Step = Step; D.Decimals = Decimals; D.Unit = Unit;
			return D;
		};

		// ---- General ----
		Section = TEXT("HUD");
		Toggle(HitMarker, TEXT("Marcadores"), TEXT("Marcadores de impacto"), TEXT("Muestra una cruz en la mira cuando un disparo acierta: blanca si hiere y roja si elimina."), true, TEXT("cg_hitmarkers"));
		Toggle(ScoreFeed, TEXT("Puntuacion"), TEXT("Avisos de puntuación"), TEXT("Muestra al lado de la mira los puntos y las medallas de cada baja."), true, TEXT("cg_scoreFeed"));
		Toggle(Crosshair, TEXT("Reticula"), TEXT("Retícula"), TEXT("Muestra las cuatro rayas que marcan cuánto se abren los disparos al tirar desde la cadera."), true, TEXT("cg_crosshair"));
		Toggle(CenterDot, TEXT("PuntoCentral"), TEXT("Punto central"), TEXT("Muestra un punto en el centro de la pantalla cuando no se está apuntando."), true, TEXT("cg_centerDot"));
		Toggle(Compass, TEXT("Brujula"), TEXT("Brújula"), TEXT("Muestra arriba el rumbo, el nombre del lugar y los enemigos que disparan."), true, TEXT("cg_compass"));
		Toggle(Minimap, TEXT("Minimapa"), TEXT("Minimapa"), TEXT("Muestra el mapa de los alrededores en la esquina."), true, TEXT("cg_minimap"));
		Toggle(EnemyNames, TEXT("Nombres"), TEXT("Nombres de los enemigos"), TEXT("Muestra el nombre del enemigo que está bajo la mira."), true, TEXT("cg_enemyNames"));
		Section = TEXT("TELEMETRÍA");
		Toggle(ShowFps, TEXT("VerFPS"), TEXT("Contador de FPS"), TEXT("Muestra en la esquina superior izquierda los cuadros por segundo."), false);
		Toggle(ShowPing, TEXT("VerLatencia"), TEXT("Latencia del servidor"), TEXT("Muestra cuánto tardan los datos en ir al servidor y volver."), false);
		Toggle(ShowLoss, TEXT("VerPerdida"), TEXT("Pérdida de datos"), TEXT("Muestra qué parte de los datos se pierde en el camino al servidor."), false);

		// ---- Gráficos ----
		Tab = EMW19OptTab::Graphics;
		Section = TEXT("PANTALLA");
		auto Window = [&](FDef& D) { D.bGameOnly = D.bOnAccept = true; };
		{
			FDef& D = Pick(WindowMode, nullptr, TEXT("Modo de pantalla"), TEXT("Sin bordes deja pasar a otra ventana al instante. Pantalla completa permite elegir la resolución."), 1, { TEXT("Pantalla completa"), TEXT("Sin bordes"), TEXT("Ventana") });
			Window(D);
			D.Read = []() { return static_cast<float>(FMath::Clamp<int32>(Video()->GetFullscreenMode(), 0, 2)); };
			D.Apply = [](float V) { ChangeWindow(EWindowMode::ConvertIntToWindowMode(FMath::RoundToInt(V)), Video()->GetScreenResolution()); };
		}
		{
			FDef& D = Pick(Resolution, nullptr, TEXT("Resolución"), TEXT("Tamaño de la imagen. Sin bordes usa siempre la del escritorio."), 0, { TEXT("-") });
			Window(D);
			D.Read = []() { return static_cast<float>(FMath::Max(Sizes.Find(Video()->GetScreenResolution()), 0)); };
			D.Apply = [](float V) { if (Sizes.IsValidIndex(FMath::RoundToInt(V))) ChangeWindow(Video()->GetFullscreenMode(), Sizes[FMath::RoundToInt(V)]); };
		}
		{
			FDef& D = Toggle(VSync, nullptr, TEXT("Sincronización vertical"), TEXT("Evita que la imagen se corte al moverse, a cambio de más retardo."), false);
			D.bGameOnly = true;
			D.Read = []() { return Video()->IsVSyncEnabled() ? 1.f : 0.f; };
			D.Apply = [](float V) { Video()->SetVSyncEnabled(V > 0.5f); CommitVideo(); };
		}
		for (FDef* D : { &Slide(FpsGame, TEXT("FPSPartida"), TEXT("Límite de FPS en partida"), TEXT("Tope de cuadros por segundo mientras se juega."), 305.f, 30.f, 305.f, 5.f, 0),
			&Slide(FpsMenu, TEXT("FPSMenu"), TEXT("Límite de FPS en los menús"), TEXT("Tope de cuadros por segundo en el menú principal. Un valor bajo enfría la placa de video."), 60.f, 30.f, 305.f, 5.f, 0),
			&Slide(FpsBackground, TEXT("FPSFondo"), TEXT("Límite de FPS en segundo plano"), TEXT("Tope de cuadros por segundo cuando se está usando otra ventana."), 30.f, 5.f, 305.f, 5.f, 0) })
		{
			D->bGameOnly = true;
			D->MaxText = TEXT("Sin límite");
		}
		{
			FDef& D = Slide(Brightness, TEXT("Brillo"), TEXT("Brillo"), TEXT("Aclara u oscurece toda la imagen."), 50.f, 0.f, 100.f, 5.f, 0);
			D.bGameOnly = true;
			D.Apply = [](float V) { if (GEngine) GEngine->DisplayGamma = FMath::Lerp(1.6f, 2.8f, V / 100.f); };
		}
		Section = TEXT("VISTA");
		Slide(Fov, TEXT("CampoDeVision"), TEXT("Campo de visión"), TEXT("Cuántos grados del mundo se ven de lado a lado. Más alto muestra más, y los enemigos se ven más chicos."), 90.f, 60.f, 120.f, 1.f, 0).CVar = TEXT("cg_fov");
		Pick(AdsFov, TEXT("CampoDeVisionADS"), TEXT("Campo de visión al apuntar"), TEXT("Independiente: el aumento de cada mira es siempre el mismo. Afectado: cambia con el campo de visión."), 0, { TEXT("Independiente"), TEXT("Afectado") }).CVar = TEXT("cg_adsFovAffected");
		Slide(CameraMove, TEXT("MovimientoDeCamara"), TEXT("Movimiento de la cámara"), TEXT("Cuánto se mueve la vista al correr, disparar o recibir una explosión. Más bajo marea menos."), 100.f, 0.f, 100.f, 25.f, 0, TEXT(" %")).CVar = TEXT("cg_cameraMove");
		T[static_cast<int32>(CameraMove)].CVarScale = 0.01f;
		Section = TEXT("CALIDAD");
		const TArray<FString> Levels = { TEXT("Baja"), TEXT("Media"), TEXT("Alta"), TEXT("Ultra"), TEXT("Cinematográfica") };
		{
			FDef& D = Pick(Quality, nullptr, TEXT("Calidad general"), TEXT("Cambia de una vez todas las opciones de esta lista."), 3, Levels);
			D.Choices.Add(TEXT("Personalizada"));
			D.bGameOnly = true;
			D.Read = []()		// el nivel que comparten todas las de abajo
			{
				const float First = Get(QTextures);
				for (int32 i = static_cast<int32>(QTextures); i <= static_cast<int32>(QShading); ++i) if (Get(static_cast<EMW19Opt>(i)) != First) return 5.f;
				return First;
			};
			D.Apply = [](float V)
			{
				if (V > 4.5f) return;
				const float Scale = Video()->GetResolutionScaleNormalized();
				Video()->SetOverallScalabilityLevel(FMath::RoundToInt(V));
				Video()->SetResolutionScaleNormalized(Scale);		// la escala de resolución es otra opción
				CommitVideo();
			};
		}
		{
			FDef& D = Slide(RenderScale, nullptr, TEXT("Resolución de renderizado"), TEXT("Qué parte de la resolución se calcula de verdad; el resto se reconstruye. Bajarla es lo que más cuadros da."), 100.f, 50.f, 100.f, 5.f, 0, TEXT(" %"));
			D.bGameOnly = true;
			D.Read = []() { float Norm, V, Min, Max; Video()->GetResolutionScaleInformationEx(Norm, V, Min, Max); return FMath::RoundToFloat(V); };
			D.Apply = [](float V) { Video()->SetResolutionScaleValueEx(V); CommitVideo(); };
		}
		auto Level = [&](EMW19Opt Id, const TCHAR* Name, const TCHAR* About, FGetQuality Getter, FSetQuality Setter)
		{
			FDef& D = Pick(Id, nullptr, Name, About, 3, Levels);
			D.bGameOnly = true;
			D.Read = [Getter]() { return static_cast<float>(FMath::Clamp((Video()->*Getter)(), 0, 4)); };
			D.Apply = [Setter](float V) { (Video()->*Setter)(FMath::RoundToInt(V)); CommitVideo(); };
		};
		using UVideo = UGameUserSettings;
		Level(QTextures, TEXT("Texturas"), TEXT("Detalle de las superficies. Depende de la memoria de la placa de video."), &UVideo::GetTextureQuality, &UVideo::SetTextureQuality);
		Level(QShadows, TEXT("Sombras"), TEXT("Nitidez y alcance de las sombras."), &UVideo::GetShadowQuality, &UVideo::SetShadowQuality);
		Level(QLight, TEXT("Iluminación"), TEXT("Cómo rebota la luz entre las paredes y los objetos."), &UVideo::GetGlobalIlluminationQuality, &UVideo::SetGlobalIlluminationQuality);
		Level(QReflections, TEXT("Reflejos"), TEXT("Detalle de lo que se refleja en el metal, el agua y el vidrio."), &UVideo::GetReflectionQuality, &UVideo::SetReflectionQuality);
		Level(QEffects, TEXT("Efectos"), TEXT("Detalle del humo, el fuego y las explosiones."), &UVideo::GetVisualEffectQuality, &UVideo::SetVisualEffectQuality);
		Level(QPost, TEXT("Posprocesado"), TEXT("Calidad del brillo de las luces, el enfoque y el desenfoque de movimiento."), &UVideo::GetPostProcessingQuality, &UVideo::SetPostProcessingQuality);
		Level(QFoliage, TEXT("Vegetación"), TEXT("Cantidad de pasto y plantas."), &UVideo::GetFoliageQuality, &UVideo::SetFoliageQuality);
		Level(QDistance, TEXT("Distancia de detalle"), TEXT("Desde qué distancia los objetos se dibujan con menos detalle."), &UVideo::GetViewDistanceQuality, &UVideo::SetViewDistanceQuality);
		Level(QAntiAliasing, TEXT("Suavizado de bordes"), TEXT("Calidad con que se suavizan los bordes y se reconstruye la imagen."), &UVideo::GetAntiAliasingQuality, &UVideo::SetAntiAliasingQuality);
		Level(QShading, TEXT("Materiales"), TEXT("Calidad con que se calculan las superficies."), &UVideo::GetShadingQuality, &UVideo::SetShadingQuality);
		Section = TEXT("IMAGEN");
		Toggle(MotionBlur, TEXT("Desenfoque"), TEXT("Desenfoque de movimiento"), TEXT("Difumina lo que se mueve rápido."), false, TEXT("cg_motionBlur"));
		Slide(FilmGrain, TEXT("Grano"), TEXT("Grano de película"), TEXT("Textura de película sobre la imagen."), 0.25f, 0.f, 1.f, 0.05f, 2).CVar = TEXT("cg_filmGrain");

		// ---- Audio ----
		Tab = EMW19OptTab::Audio;
		Section = TEXT("VOLUMEN");
		Slide(VolMaster, TEXT("VolumenGeneral"), TEXT("Volumen general"), TEXT("Volumen de todo el juego."), 100.f, 0.f, 100.f, 5.f, 0).Apply = &ApplyVolumes;
		Slide(VolEffects, TEXT("VolumenEfectos"), TEXT("Volumen de los efectos"), TEXT("Volumen de las armas, los pasos, las explosiones y el ambiente."), 100.f, 0.f, 100.f, 5.f, 0).Apply = &ApplyVolumes;
		Slide(VolInterface, TEXT("VolumenInterfaz"), TEXT("Volumen de la interfaz"), TEXT("Volumen de los menús y de los avisos de la partida."), 100.f, 0.f, 100.f, 5.f, 0).Apply = &ApplyVolumes;
		{
			FDef& D = Slide(VolHitMarker, TEXT("VolumenMarcadores"), TEXT("Volumen de los marcadores"), TEXT("Volumen del chasquido que suena cuando un disparo acierta."), 100.f, 0.f, 100.f, 5.f, 0);
			D.CVar = TEXT("snd_hitMarkerVolume");
			D.CVarScale = 0.01f;
		}
		Section = TEXT("SONIDO");
		{
			FDef& D = Toggle(MuteBackground, TEXT("SilencioDeFondo"), TEXT("Silenciar en segundo plano"), TEXT("Corta el sonido cuando se está usando otra ventana."), true);
			D.bGameOnly = true;
			D.Apply = [](float V) { FApp::SetUnfocusedVolumeMultiplier(V > 0.5f ? 0.f : 1.f); };
		}
		Toggle(SoftTinnitus, TEXT("ZumbidoSuave"), TEXT("Reducir el zumbido"), TEXT("Baja el pitido agudo que queda después de una granada cegadora o de una explosión cercana."), false);

		// ---- Teclado y ratón ----
		Tab = EMW19OptTab::Keyboard;
		Section = TEXT("RATÓN");
		Slide(MouseSens, TEXT("RatonSensibilidad"), TEXT("Sensibilidad del ratón"), TEXT("Cuánto gira la vista con el ratón. Usa la misma escala que Modern Warfare: el mismo número gira lo mismo."), 6.f, 0.01f, 100.f, 0.1f, 2).Curve = 3.f;
		Slide(MouseVertical, TEXT("RatonVertical"), TEXT("Multiplicador vertical"), TEXT("Sensibilidad hacia arriba y abajo, comparada con la de los costados."), 1.f, 0.01f, 4.f, 0.05f, 2).Curve = 2.f;
		Slide(MouseAds, TEXT("RatonApuntando"), TEXT("Multiplicador al apuntar"), TEXT("Sensibilidad mientras se apunta con la mira, comparada con la normal."), 1.f, 0.1f, 4.f, 0.05f, 2).Curve = 2.f;
		Pick(AdsScaling, TEXT("RatonEscalado"), TEXT("Escalado al apuntar"), TEXT("Relativo: la sensibilidad baja según el aumento de la mira, para que moverla en la pantalla se sienta igual. Clásico: usa solo el campo de visión de la mira."), 0, { TEXT("Relativo"), TEXT("Clásico") });
		Slide(AdsCoefficient, TEXT("RatonCoeficiente"), TEXT("Coeficiente del monitor"), TEXT("Qué punto de la pantalla se siente igual con y sin mira: 0 es el centro; 1, el borde de arriba; 1,78, el costado de un monitor 16:9."), 1.33f, 0.f, 5.f, 0.05f, 2);
		Pick(AdsTiming, TEXT("RatonTransicion"), TEXT("Transición al apuntar"), TEXT("Cuándo cambia la sensibilidad al levantar la mira."), 1, { TEXT("Instantánea"), TEXT("Gradual"), TEXT("Al terminar") });
		Slide(MouseAccel, TEXT("RatonAceleracion"), TEXT("Aceleración del ratón"), TEXT("Gira más cuanto más rápido se mueve el ratón. En 0, la misma distancia gira siempre lo mismo."), 0.f, 0.f, 10.f, 0.1f, 2);
		Slide(MouseFilter, TEXT("RatonFiltro"), TEXT("Filtro del ratón"), TEXT("Reparte el movimiento en varios cuadros. Suaviza, pero agrega retardo."), 0.f, 0.f, 10.f, 0.5f, 2);
		Toggle(MouseInvert, TEXT("RatonInvertido"), TEXT("Invertir el eje vertical"), TEXT("Mover el ratón hacia adelante hace mirar hacia abajo."), false);
		Section = TEXT("COMPORTAMIENTO");
		const TArray<FString> HoldToggle = { TEXT("Mantener"), TEXT("Alternar") };
		Pick(AimToggle, TEXT("Apuntado"), TEXT("Apuntar con la mira"), TEXT("Mantener: se apunta mientras la tecla está apretada. Alternar: una vez apunta y otra deja de apuntar."), 0, HoldToggle);
		Pick(CrouchToggle, TEXT("AgacharseModo"), TEXT("Agacharse"), TEXT("Mantener: el personaje se para al soltar la tecla."), 1, HoldToggle);
		Pick(ProneToggle, TEXT("CuerpoATierraModo"), TEXT("Cuerpo a tierra"), TEXT("Mantener: el personaje se para al soltar la tecla."), 1, HoldToggle);
		Pick(SprintToggle, TEXT("CorrerModo"), TEXT("Correr"), TEXT("Alternar: con tocar la tecla se corre hasta frenar. Mantener: se corre mientras está apretada."), 1, HoldToggle);
		Toggle(AutoSprint, TEXT("CarreraAutomatica"), TEXT("Carrera automática"), TEXT("Avanzar es siempre correr, sin tocar la tecla."), false);

		// ---- Mando ----
		Tab = EMW19OptTab::Pad;
		Section = TEXT("DISTRIBUCIÓN");
		{
			TArray<FString> Names;
			for (const TCHAR* N : MW19Keys::PadLayouts()) Names.Add(N);
			Pick(PadLayout, TEXT("MandoBotones"), TEXT("Distribución de botones"), TEXT("Qué hace cada botón. Cambiar uno abajo la deja como personalizada."), 0, Names).Apply = [](float V) { MW19Keys::SetPadLayout(FMath::RoundToInt(V)); };
		}
		Toggle(PadFlip, TEXT("MandoGatillos"), TEXT("Intercambiar gatillos"), TEXT("Pone en los botones superiores lo que hacen los gatillos, y al revés."), false).Apply = [](float V) { MW19Keys::SetPadFlip(V > 0.5f); };
		Pick(StickLayout, TEXT("MandoPalancas"), TEXT("Distribución de palancas"), TEXT("Con qué palanca se camina y con cuál se mira."), 0, { TEXT("Predeterminada"), TEXT("Invertida"), TEXT("Clásica"), TEXT("Clásica invertida") });
		Section = TEXT("SENSIBILIDAD");
		Slide(PadSensX, TEXT("MandoHorizontal"), TEXT("Sensibilidad horizontal"), TEXT("Velocidad de giro hacia los costados."), 6.f, 1.f, 20.f, 1.f, 0);
		Slide(PadSensY, TEXT("MandoVertical"), TEXT("Sensibilidad vertical"), TEXT("Velocidad de giro hacia arriba y abajo."), 6.f, 1.f, 20.f, 1.f, 0);
		Slide(PadAds, TEXT("MandoApuntando"), TEXT("Multiplicador al apuntar"), TEXT("Sensibilidad mientras se apunta con la mira, comparada con la normal."), 1.f, 0.1f, 2.f, 0.05f, 2);
		Pick(PadCurve, TEXT("MandoCurva"), TEXT("Curva de respuesta"), TEXT("Estándar: fina cerca del centro. Lineal: el giro sigue exacto a la palanca. Dinámica: rápida al principio y fina en el medio."), 0, { TEXT("Estándar"), TEXT("Lineal"), TEXT("Dinámica") });
		Slide(PadDeadLeft, TEXT("MandoZonaIzquierda"), TEXT("Zona muerta izquierda"), TEXT("Cuánto hay que mover la palanca izquierda para que responda. Si el personaje se mueve solo, súbela."), 0.15f, 0.f, 0.5f, 0.01f, 2);
		Slide(PadDeadRight, TEXT("MandoZonaDerecha"), TEXT("Zona muerta derecha"), TEXT("Cuánto hay que mover la palanca derecha para que responda. Si la vista gira sola, súbela."), 0.15f, 0.f, 0.5f, 0.01f, 2);
		Toggle(PadInvert, TEXT("MandoInvertido"), TEXT("Invertir el eje vertical"), TEXT("Empujar la palanca hacia adelante hace mirar hacia abajo."), false);
		Section = TEXT("COMPORTAMIENTO");
		Pick(AimAssist, TEXT("MandoAyuda"), TEXT("Ayuda para apuntar"), TEXT("Predeterminada: la vista se frena sobre un enemigo y lo sigue un poco. Precisión: más fuerte, solo muy cerca. Enfoque: más fuerte al pasar de largo."), 0, { TEXT("Predeterminada"), TEXT("Precisión"), TEXT("Enfoque"), TEXT("Desactivada") });
		Pick(PadAimToggle, TEXT("MandoApuntado"), TEXT("Apuntar con la mira"), TEXT("Mantener: se apunta mientras el botón está apretado. Alternar: una vez apunta y otra deja de apuntar."), 0, HoldToggle);
		Pick(PadSlide, TEXT("MandoDeslizarse"), TEXT("Deslizarse"), TEXT("Con qué se desliza el personaje al correr: manteniendo el botón de agacharse o con solo tocarlo."), 0, { TEXT("Mantener"), TEXT("Tocar") });
		Toggle(PadAutoSprint, TEXT("MandoCarrera"), TEXT("Carrera automática"), TEXT("Empujar la palanca a fondo es siempre correr."), false);
		Toggle(Vibration, TEXT("MandoVibracion"), TEXT("Vibración"), TEXT("El mando vibra al disparar, al recibir daño y con las explosiones."), true);
		return T;
	}

	static TArray<FDef>& Table()
	{
		static TArray<FDef> T = Build();
		return T;
	}
	TConstArrayView<FDef> All() { return Table(); }
	const FDef& Def(EMW19Opt O) { return Table()[static_cast<int32>(O)]; }

	const TCHAR* TabName(EMW19OptTab Tab)
	{
		static const TCHAR* const Names[] = { TEXT("GENERAL"), TEXT("GRÁFICOS"), TEXT("AUDIO"), TEXT("TECLADO Y RATÓN"), TEXT("MANDO") };
		return Names[FMath::Min<int32>(static_cast<int32>(Tab), UE_ARRAY_COUNT(Names) - 1)];
	}

	static float Limit(const FDef& D, float V)
	{
		if (D.Choices.Num()) return static_cast<float>(FMath::Clamp(FMath::RoundToInt(V), 0, D.Choices.Num() - 1));
		const float P = D.Decimals == 0 ? 1.f : D.Decimals == 1 ? 10.f : 100.f;
		return FMath::RoundToFloat(FMath::Clamp(V, D.Min, D.Max) * P) / P;
	}

	float Get(EMW19Opt O)
	{
		const int32 i = static_cast<int32>(O);
		const FDef& D = Def(O);
		if (D.Read) return D.Read();
		return OptVars[i] ? Limit(D, OptVars[i]->GetFloat() / D.CVarScale) : Values[i];
	}

	static FString Digits(const FDef& D, float V)
	{
		return D.Decimals == 0 ? FString::Printf(TEXT("%.0f"), V) : D.Decimals == 1 ? FString::Printf(TEXT("%.1f"), V) : FString::Printf(TEXT("%.2f"), V);
	}

	void Set(EMW19Opt O, float V)
	{
		const int32 i = static_cast<int32>(O);
		const FDef& D = Def(O);
		V = Limit(D, V);
		if (!IsAvailable(O) || V == Get(O)) return;
		Values[i] = V;
		if (OptVars[i]) OptVars[i]->SetWithCurrentPriority(V * D.CVarScale);
		if (D.Apply) D.Apply(V);
		if (!D.Key) return;
		if (V == D.Default) GConfig->RemoveKey(OptSection, D.Key, GGameUserSettingsIni);
		else GConfig->SetString(OptSection, D.Key, *Digits(D, V), GGameUserSettingsIni);
	}

	float Next(EMW19Opt O, float From, int32 Dir, float Big)
	{
		const FDef& D = Def(O);
		if (D.Choices.Num())
		{
			const int32 Last = D.Choices.Num() - (O == EMW19Opt::Quality ? 2 : 1), Now = FMath::RoundToInt(From);		// "Personalizada" no se elige: sale de cambiar otra
			return static_cast<float>(Dir > 0 ? (Now >= Last ? Now : Now + 1) : FMath::Max(Now - 1, 0));
		}
		const float S = D.Step * Big;		// al múltiplo del paso que sigue
		return Limit(D, (Dir > 0 ? FMath::FloorToFloat(From / S + 0.01f) + 1.f : FMath::CeilToFloat(From / S - 0.01f) - 1.f) * S);
	}

	void Reset(EMW19OptTab Tab)
	{
		for (const FDef& D : Table()) if (D.Tab == Tab && !D.bOnAccept && D.Id != EMW19Opt::Quality) Set(D.Id, D.Default);
		if (Tab == EMW19OptTab::Keyboard) MW19Keys::ResetKeyboard();
	}

	bool IsAvailable(EMW19Opt O)
	{
		if (Def(O).bGameOnly && GIsEditor) return false;
		if (O == EMW19Opt::Resolution) return Video()->GetFullscreenMode() != EWindowMode::WindowedFullscreen;
		if (O == EMW19Opt::AdsCoefficient) return Index(EMW19Opt::AdsScaling) == 0;
		return true;
	}

	FString Text(EMW19Opt O, float V)
	{
		const FDef& D = Def(O);
		if (D.Choices.Num()) return D.Choices[FMath::Clamp(FMath::RoundToInt(V), 0, D.Choices.Num() - 1)];
		if (D.MaxText && V >= D.Max) return D.MaxText;
		return Digits(D, V).Replace(TEXT("."), TEXT(",")) + D.Unit;
	}

	// ---------------- Arranque ----------------
	static void AfterEngine()
	{
		if (!GEngine || IsRunningCommandlet()) return;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
		Sizes.RemoveAll([](const FIntPoint& P) { return P.X < 1280 || P.Y < 720; });
		if (const FIntPoint Now = Video()->GetScreenResolution(); Now.X > 0) Sizes.AddUnique(Now);
		Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		FDef& R = Table()[static_cast<int32>(EMW19Opt::Resolution)];
		R.Choices.Reset();
		for (const FIntPoint& P : Sizes) R.Choices.Add(FString::Printf(TEXT("%d x %d"), P.X, P.Y));
		if (R.Choices.Num() == 0) R.Choices.Add(TEXT("-"));
		// Lo que necesita el motor ya creado (el resto son variables de consola y valores que se leen al usarse).
		for (const FDef& D : Table()) if (D.Apply && !D.Read && !(D.bGameOnly && GIsEditor) && Get(D.Id) != D.Default) D.Apply(Get(D.Id));
	}

	static FAutoConsoleCommand GOptCommand(TEXT("cg_opt"), TEXT("cg_opt: lista las opciones; cg_opt <clave>: muestra una; cg_opt <clave> <valor>: la cambia (con opciones, el lugar en la lista desde 0). Las claves son las de [MW19.Opciones]."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		for (const FDef& D : Table())
		{
			if (Args.Num() > 0 && !(D.Key && Args[0].Equals(D.Key, ESearchCase::IgnoreCase))) continue;
			if (Args.Num() > 1) Set(D.Id, FCString::Atof(*Args[1].Replace(TEXT(","), TEXT("."))));
			UE_LOG(LogKeeper, Display, TEXT("[OPT] %s / %s = %s (%s)"), TabName(D.Tab), D.Name, *Text(D.Id), D.Key ? D.Key : TEXT("del motor"));
		}
	}));

	void Register()
	{
		if (IsTest())
		{
			// Lo que se guarde en la prueba queda en memoria: sirve para lo que viene después y el archivo de la persona no cambia.
			GConfig->DisableFileOperations();
			GConfig->EmptySectionsMatchingString(TEXT("MW19."), GGameUserSettingsIni);
		}
		MW19Keys::Load();
		for (const FDef& D : Table())
		{
			const int32 i = static_cast<int32>(D.Id);
			Values[i] = D.Default;
			if (D.CVar) OptVars[i] = IConsoleManager::Get().FindConsoleVariable(D.CVar);
			FString Line;
			if (!D.Key || !GConfig->GetString(OptSection, D.Key, Line, GGameUserSettingsIni)) continue;
			Values[i] = Limit(D, FCString::Atof(*Line));
			// Solo lo que la persona cambió: con el de fábrica manda lo que diga la configuración del proyecto.
			if (OptVars[i] && Values[i] != D.Default) OptVars[i]->SetWithCurrentPriority(Values[i] * D.CVarScale);
		}
		MW19Keys::SetPadLayout(Index(EMW19Opt::PadLayout));
		MW19Keys::SetPadFlip(On(EMW19Opt::PadFlip));
		FCoreDelegates::OnPostEngineInit.AddStatic(&AfterEngine);
	}
}
