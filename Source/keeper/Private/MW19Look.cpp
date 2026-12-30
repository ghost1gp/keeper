#include "MW19Look.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

static TAutoConsoleVariable<int32> CVarLook(TEXT("cg_look"), 1,
	TEXT("Gradación de imagen: 0 = sin (como estaba), 1 = MW19, 2 = MWII."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarMotionBlur(TEXT("cg_motionBlur"), 0, TEXT("1 = desenfoque de movimiento; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFilmGrain(TEXT("cg_filmGrain"), 0.25f, TEXT("Grano de película: 0 a 1, como el deslizador de MW19 (0,25 = el de fábrica, el que se midió en los videos)."), ECVF_Default);

namespace
{
	struct FLook
	{
		float EV, EVMin, EVMax;			// compensación y rango de la exposición automática (EV100)
		float Slope, Toe, Shoulder;		// curva fílmica
		float Contrast, Sat;
		FVector ShadowGain, HighGain;	// tinte de sombras y luces
		float Temp;						// balance de blancos (K; menos = más frío)
		float Vignette, Bloom, Grain;
		float Lift;						// negro mínimo (lineal)
		float LocalShadow, LocalHigh;	// exposición local (1 = apagada)
		float Sun, SunTemp, Sky, Indirect;	// multiplicadores de sol, cielo y rebote
		float SatShadow;				// saturación solo de las sombras
		float SunAngle, Mie;			// disco del sol (grados: penumbra) y bruma del aire: lo que traiga el mapa, como mínimo esto
		float SunScatter = 1.f;			// cuánto alumbra el sol a la niebla volumétrica (haces de luz)
		float FogExt = 0.f, FogG = 0.f, FogDist = 0.f;	// niebla volumétrica: densidad, brillo hacia la cámara y alcance (cm); FogExt 0 = la del mapa
		float AO = 0.f, AORadius = 120.f, AOPower = 2.2f;	// oclusión en las junturas; 0 = la corta de Lumen
		float Contact = 0.f;			// sombra de contacto del sol (fracción de la pantalla)
		FVector SunTint = FVector::OneVector;	// tinte del sol, encima de la temperatura
		FVector SkyTint = FVector::OneVector;	// tinte de la luz del cielo (sombras), encima del que traiga el mapa
		FVector FogTint = FVector::OneVector;	// color del polvo en la niebla volumétrica
		float FogDensity = 1.f;			// multiplica la densidad de la niebla del mapa
	};
	// Salen de comparar percentiles de luminancia, saturación y tinte con los videos (Docs/LOOK.md).
	const FLook GDefaults[2] = {
		{ -0.45f, -4.f, 5.f, 1.1f, 0.44f, 0.16f, 1.02f, 0.87f, FVector(0.95, 0.98, 1.04), FVector(1.03, 1.0, 0.95), 6500.f, 0.55f, 0.5f, 0.12f, 0.f, 0.55f, 0.65f, 1.2f, 5700.f, 1.5f, 1.1f, 0.9f, 2.5f, 0.03f,
			3.f, 1.5f, 0.7f, 9000.f, 0.95f, 120.f, 2.2f, 0.1f, FVector(1.0, 0.92, 0.80) },
		{ 0.f, -0.5f, 5.f, 0.88f, 0.55f, 0.26f, 1.f, 0.9f, FVector(0.93, 0.98, 1.14), FVector(1.0, 1.0, 1.0), 6200.f, 0.45f, 0.45f, 0.08f, 0.006f, 0.95f, 0.95f, 1.4f, 6300.f, 1.f, 0.55f, 1.f, 0.f, 0.f } };
	FLook GLooks[2] = { GDefaults[0], GDefaults[1] };

	/** Lo que cambia en un mapa respecto de la gradación MW19. */
	struct FMapLook { const TCHAR* Map; float SunAngle, SunScatter, FogExt, FogDensity, Sky; FVector SkyTint, FogTint; };
	const FMapLook GMapLooks[] = {
		// La niebla de Shipment ya era densa: con el volumen encendido va a un cuarto, y un poco fría para que el sol cálido no la vuelva sepia.
		{ TEXT("mp_shipment"), 2.5f, 2.5f, 1.2f, 0.26f, 1.5f, FVector(0.93, 1.0, 1.2), FVector(0.85, 0.93, 1.0) },
		// Las vigas y rejas del techo se dibujan nítidas en el piso y en el polvo. El cielo de estos dos venía cálido: el tinte lo lleva a frío, y el
		// polvo más denso levanta los negros como en las capturas.
		{ TEXT("mp_killhouse"), 0.85f, 3.5f, 1.5f, 2.5f, 2.f, FVector(0.85, 1.0, 1.42), FVector(0.95, 0.98, 1.0) },
		{ TEXT("mp_m_king"), 0.85f, 3.5f, 1.5f, 2.5f, 2.f, FVector(0.85, 1.03, 1.57), FVector(0.95, 0.98, 1.0) } };

	/** Con Lumen el motor no usa la oclusión del volumen de postproceso si está prendida la corta de Lumen: es una o la otra. */
	void UseVolumeAO(bool bOn)
	{
		static IConsoleVariable* Short = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO"));
		static IConsoleVariable* Volume = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.DiffuseIndirect.SSAO"));
		if (Short) Short->Set(bOn ? 0 : 1, ECVF_SetByCode);
		if (Volume) Volume->Set(bOn ? 1 : 0, ECVF_SetByCode);
	}

	float* Field(FLook& L, const FString& K)
	{
#define F(Name) if (K.Equals(TEXT(#Name), ESearchCase::IgnoreCase)) return &L.Name;
		F(EV) F(EVMin) F(EVMax) F(Slope) F(Toe) F(Shoulder) F(Contrast) F(Sat) F(Temp) F(Vignette) F(Bloom) F(Grain) F(Lift) F(LocalShadow) F(LocalHigh)
		F(Sun) F(SunTemp) F(Sky) F(Indirect) F(SatShadow) F(SunAngle) F(Mie)
		F(SunScatter) F(FogExt) F(FogG) F(FogDist) F(AO) F(AORadius) F(AOPower) F(Contact) F(FogDensity)
#undef F
		return nullptr;
	}

	FVector* Tint(FLook& L, const FString& K)
	{
		return K == TEXT("shadow") ? &L.ShadowGain : K == TEXT("high") ? &L.HighGain : K == TEXT("suntint") ? &L.SunTint
			: K == TEXT("skytint") ? &L.SkyTint : K == TEXT("fogtint") ? &L.FogTint : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdLookSet(TEXT("cg_lookSet"),
		TEXT("Ajusta la gradación activa: cg_lookSet <campo> <valor> (EV EVMin EVMax Slope Toe Shoulder Contrast Sat Temp Vignette Bloom Grain Lift LocalShadow LocalHigh Sun SunTemp Sky Indirect SatShadow SunAngle Mie SunScatter FogExt FogG FogDist AO AORadius AOPower Contact FogDensity) o shadow/high/suntint/skytint/fogtint <r> <g> <b>."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
		{
			if (A.Num() < 2 || !W) return;
			FLook& L = GLooks[FMath::Clamp(CVarLook.GetValueOnGameThread(), 1, 2) - 1];
			if (float* P = Field(L, A[0])) *P = FCString::Atof(*A[1]);
			else if (FVector* V = A.Num() > 3 ? Tint(L, A[0]) : nullptr) *V = FVector(FCString::Atof(*A[1]), FCString::Atof(*A[2]), FCString::Atof(*A[3]));
			if (UMW19LookSubsystem* S = W->GetSubsystem<UMW19LookSubsystem>()) S->Invalidate();
		}));
}

void UMW19LookSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer) { bOff = true; return; }
	for (TActorIterator<AActor> It(&InWorld); It; ++It)
	{
		if (It->ActorHasTag(TEXT("MW19Look.Off"))) bOff = true;
		if (ADirectionalLight* D = Cast<ADirectionalLight>(*It))
			if (UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(D->GetLightComponent()))
				Suns.Add({ C, C->Intensity, C->IndirectLightingIntensity, C->Temperature, C->LightSourceAngle, C->VolumetricScatteringIntensity, C->ContactShadowLength, C->GetLightColor(), static_cast<bool>(C->bUseTemperature) });
		if (ASkyLight* S = Cast<ASkyLight>(*It)) Skies.Add({ S->GetLightComponent(), S->GetLightComponent()->Intensity, S->GetLightComponent()->GetLightColor() });
		if (USkyAtmosphereComponent* A = It->FindComponentByClass<USkyAtmosphereComponent>()) Airs.Add({ A, A->MieScatteringScale });
		if (UExponentialHeightFogComponent* F = It->FindComponentByClass<UExponentialHeightFogComponent>())
			Fogs.Add({ F, static_cast<bool>(F->bEnableVolumetricFog), F->VolumetricFogScatteringDistribution, F->VolumetricFogExtinctionScale, F->VolumetricFogDistance, F->FogDensity, F->VolumetricFogAlbedo });
	}
	// Lo ajustado con cg_lookSet dura hasta cambiar de mapa.
	GLooks[0] = GDefaults[0];
	GLooks[1] = GDefaults[1];
	const FString Map = UWorld::RemovePIEPrefix(InWorld.GetMapName());
	for (const FMapLook& M : GMapLooks)
		if (Map == M.Map)
		{
			GLooks[0].SunAngle = M.SunAngle;
			GLooks[0].SunScatter = M.SunScatter;
			GLooks[0].FogExt = M.FogExt;
			GLooks[0].FogDensity = M.FogDensity;
			GLooks[0].Sky = M.Sky;
			GLooks[0].SkyTint = M.SkyTint;
			GLooks[0].FogTint = M.FogTint;
		}
	if (bOff) UseVolumeAO(false);
	bBegun = true;
}

void UMW19LookSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const int32 Look = FMath::Clamp(CVarLook.GetValueOnGameThread(), 0, 2);
	const float Grain = FMath::Clamp(CVarFilmGrain.GetValueOnGameThread(), 0.f, 1.f) / 0.25f;
	const bool bBlur = CVarMotionBlur.GetValueOnGameThread() != 0;
	if (bBegun && !bOff && (Look != Applied || Grain != GrainApplied || bBlur != bBlurApplied))
	{
		GrainApplied = Grain;
		bBlurApplied = bBlur;
		Apply(Look);
	}
	if (Volume && Look > 0 && !bOff && FMath::Abs(Pain - PainApplied) > 0.004f)
	{
		PainApplied = Pain;
		Volume->Settings.ColorSaturation = FVector4(1, 1, 1, GLooks[Look - 1].Sat * FMath::Lerp(1.f, 0.5f, Pain));
	}
}

void UMW19LookSubsystem::Apply(int32 Look)
{
	Applied = Look;
	PainApplied = -1.f;
	const FLook& L = GLooks[FMath::Max(Look, 1) - 1];
	for (const FSun& S : Suns)
		if (UDirectionalLightComponent* C = S.Light.Get())
		{
			C->SetIntensity(Look ? S.Intensity * L.Sun : S.Intensity);
			C->SetIndirectLightingIntensity(Look ? S.Indirect * L.Indirect : S.Indirect);
			C->SetUseTemperature(Look ? true : S.bUseTemperature);
			C->SetTemperature(Look ? L.SunTemp : S.Temperature);
			C->SetLightSourceAngle(Look ? FMath::Max(S.Angle, L.SunAngle) : S.Angle);
			C->SetLightColor(Look ? S.Color * FLinearColor(L.SunTint) : S.Color);
			C->SetVolumetricScatteringIntensity(Look ? S.Scatter * L.SunScatter : S.Scatter);
			C->ContactShadowLength = Look && L.Contact > 0.f ? L.Contact : S.Contact;
			C->MarkRenderStateDirty();
		}
	for (const FSky& S : Skies)
		if (USkyLightComponent* C = S.Light.Get())
		{
			C->SetIntensity(Look ? S.Intensity * L.Sky : S.Intensity);
			C->SetLightColor(Look ? S.Color * FLinearColor(L.SkyTint) : S.Color);
		}
	for (const FAir& A : Airs)
		if (USkyAtmosphereComponent* C = A.Air.Get()) C->SetMieScatteringScale(Look ? FMath::Max(A.Mie, L.Mie) : A.Mie);
	for (const FFog& F : Fogs)
		if (UExponentialHeightFogComponent* C = F.Fog.Get())
		{
			const bool bOwn = Look && L.FogExt > 0.f;
			C->SetVolumetricFog(bOwn || F.bVolumetric);
			C->SetVolumetricFogScatteringDistribution(bOwn ? L.FogG : F.G);
			C->SetVolumetricFogExtinctionScale(bOwn ? L.FogExt : F.Extinction);
			C->SetVolumetricFogDistance(bOwn ? L.FogDist : F.Distance);
			C->SetVolumetricFogAlbedo(bOwn ? FLinearColor(L.FogTint).ToFColor(false) : F.Albedo);
			C->SetFogDensity(Look ? F.Density * L.FogDensity : F.Density);
		}
	UseVolumeAO(Look && L.AO > 0.f);

	if (!Volume)
	{
		FActorSpawnParameters P; P.ObjectFlags |= RF_Transient;
		Volume = GetWorld()->SpawnActor<APostProcessVolume>(P);
		if (!Volume) return;
		Volume->bUnbound = true;
		Volume->Priority = 5.f;		// por encima del volumen del mapa, por debajo de los que pidan otra cosa a propósito
	}
	Volume->bEnabled = Look > 0;
	FPostProcessSettings& S = Volume->Settings;
	S = FPostProcessSettings();
#define SET(Name, Value) S.bOverride_##Name = true; S.Name = Value
	SET(AutoExposureMethod, AEM_Histogram);
	SET(AutoExposureBias, L.EV);
	SET(AutoExposureMinBrightness, L.EVMin);
	SET(AutoExposureMaxBrightness, L.EVMax);
	SET(AutoExposureSpeedUp, 2.5f);
	SET(AutoExposureSpeedDown, 1.2f);
	SET(LocalExposureShadowContrastScale, L.LocalShadow);
	SET(LocalExposureHighlightContrastScale, L.LocalHigh);
	SET(FilmSlope, L.Slope);
	SET(FilmToe, L.Toe);
	SET(FilmShoulder, L.Shoulder);
	SET(WhiteTemp, L.Temp);
	SET(ColorContrast, FVector4(1, 1, 1, L.Contrast));
	SET(ColorSaturation, FVector4(1, 1, 1, L.Sat));
	SET(ColorSaturationShadows, FVector4(1, 1, 1, L.SatShadow));
	SET(ColorGainShadows, FVector4(L.ShadowGain.X, L.ShadowGain.Y, L.ShadowGain.Z, 1));
	SET(ColorGainHighlights, FVector4(L.HighGain.X, L.HighGain.Y, L.HighGain.Z, 1));
	SET(ColorOffsetShadows, FVector4(0, 0, 0, L.Lift));
	SET(VignetteIntensity, L.Vignette);
	SET(BloomIntensity, L.Bloom);
	SET(FilmGrainIntensity, L.Grain * GrainApplied);
	SET(LensFlareIntensity, 0.f);
	if (L.AO > 0.f)
	{
		SET(AmbientOcclusionIntensity, L.AO);
		SET(AmbientOcclusionRadius, L.AORadius);
		SET(AmbientOcclusionPower, L.AOPower);
	}
	SET(MotionBlurTargetFPS, 0);
	SET(MotionBlurAmount, bBlurApplied ? 0.4f : 0.f);
	SET(MotionBlurMax, 4.f);
#undef SET
}

// ---------------- Cegado y aturdido ----------------
bool UMW19LookSubsystem::EnsureBlast()
{
	if (BlastVolume) return true;
	UWorld* W = GetWorld();
	if (!W || !W->IsGameWorld() || W->GetNetMode() == NM_DedicatedServer) return false;
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_main/fx/M_PP_Blast.M_PP_Blast"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!M) return false;
	FActorSpawnParameters P; P.ObjectFlags |= RF_Transient;
	BlastVolume = W->SpawnActor<APostProcessVolume>(P);
	if (!BlastVolume) return false;
	BlastMID = UMaterialInstanceDynamic::Create(M, this);
	BlastVolume->bUnbound = true;
	BlastVolume->bEnabled = false;
	BlastVolume->Priority = 100.f;
	BlastVolume->Settings.AddBlendable(BlastMID, 1.f);
	return true;
}

void UMW19LookSubsystem::SetMenuBlur(bool bOn)
{
	UWorld* W = GetWorld();
	if (!MenuVolume && bOn && W)
	{
		FActorSpawnParameters P; P.ObjectFlags |= RF_Transient;
		MenuVolume = W->SpawnActor<APostProcessVolume>(P);
		if (!MenuVolume) return;
		MenuVolume->bUnbound = true;
		MenuVolume->Priority = 110.f;
		// Dos pasadas, a lo ancho y a lo alto (Scripts/frontend/menu_blur.py).
		for (const TCHAR* Path : { TEXT("/Game/_main/fx/M_PP_MenuBlurH.M_PP_MenuBlurH"), TEXT("/Game/_main/fx/M_PP_MenuBlurV.M_PP_MenuBlurV") })
			if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) MenuVolume->Settings.AddBlendable(M, 1.f);
	}
	if (MenuVolume) MenuVolume->bEnabled = bOn;
}

void UMW19LookSubsystem::SetBlast(float White, float Ghost, float Blur, float Double, float Desat)
{
	const bool bOn = BlastWarm > 0 || FMath::Max(FMath::Max3(White, Ghost, Blur), FMath::Max(Double, Desat)) > 0.003f;
	if (!bOn)
	{
		if (BlastVolume) BlastVolume->bEnabled = false;
		return;
	}
	if (!EnsureBlast()) return;
	BlastWarm = FMath::Max(BlastWarm - 1, 0);
	BlastVolume->bEnabled = true;
	BlastMID->SetScalarParameterValue(TEXT("White"), White);
	BlastMID->SetScalarParameterValue(TEXT("Ghost"), GhostTex ? Ghost : 0.f);
	BlastMID->SetScalarParameterValue(TEXT("Blur"), Blur);
	BlastMID->SetScalarParameterValue(TEXT("Double"), Double);
	BlastMID->SetScalarParameterValue(TEXT("Desat"), Desat);
}

void UMW19LookSubsystem::CaptureGhost(const APawn* Viewer)
{
	const APlayerController* PC = Viewer ? Cast<APlayerController>(Viewer->GetController()) : nullptr;
	const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!Cam || !EnsureBlast()) return;
	int32 VX = 0, VY = 0;
	PC->GetViewportSize(VX, VY);
	const int32 H = 432, Wide = FMath::Clamp(VY > 0 ? FMath::RoundToInt(float(H) * VX / VY / 8.f) * 8 : 768, 256, 1536);
	if (!GhostTex)
	{
		GhostTex = NewObject<UTextureRenderTarget2D>(this);
		GhostTex->RenderTargetFormat = RTF_RGBA16f;
		GhostTex->ClearColor = FLinearColor::Black;
		GhostTex->bAutoGenerateMips = true;		// el material la normaliza con el promedio (el último mip)
		GhostTex->AddressX = GhostTex->AddressY = TA_Clamp;
		GhostTex->InitAutoFormat(Wide, H);
	}
	else if (GhostTex->SizeX != Wide) GhostTex->ResizeTarget(Wide, H);
	if (!GhostCapture)
	{
		USceneCaptureComponent2D* C = NewObject<USceneCaptureComponent2D>(BlastVolume);
		C->TextureTarget = GhostTex;
		C->bCaptureEveryFrame = C->bCaptureOnMovement = false;
		C->CaptureSource = SCS_SceneColorHDRNoAlpha;
		// Una foto sola y borrosa: sin lo que cuesta o necesita varios cuadros.
		C->ShowFlags.SetLumenGlobalIllumination(false);
		C->ShowFlags.SetLumenReflections(false);
		C->ShowFlags.SetVolumetricFog(false);
		C->ShowFlags.SetMotionBlur(false);
		C->ShowFlags.SetAntiAliasing(false);
		C->ShowFlags.SetTemporalAA(false);
		C->ShowFlags.SetBloom(false);
		C->ShowFlags.SetContactShadows(false);
		C->ShowFlags.SetDistanceFieldAO(false);
		C->RegisterComponent();
		GhostCapture = C;
		BlastMID->SetTextureParameterValue(TEXT("GhostTex"), GhostTex);
	}
	GhostCapture->HiddenActors.Reset();
	TArray<AActor*> Mine;
	Viewer->GetAttachedActors(Mine, true, true);
	for (AActor* A : Mine) GhostCapture->HiddenActors.Add(A);
	GhostCapture->HiddenActors.Add(const_cast<APawn*>(Viewer));
	GhostCapture->SetWorldLocationAndRotation(Cam->GetCameraLocation(), Cam->GetCameraRotation());
	GhostCapture->FOVAngle = Cam->GetFOVAngle();
	GhostCapture->CaptureSceneDeferred();
}
