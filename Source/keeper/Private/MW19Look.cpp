#include "MW19Look.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"

static TAutoConsoleVariable<int32> CVarLook(TEXT("cg_look"), 1,
	TEXT("Gradación de imagen: 0 = sin (como estaba), 1 = MW19, 2 = MWII."), ECVF_Default);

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
	};
	// Salen de comparar percentiles de luminancia, saturación y tinte con los videos (Docs/LOOK.md).
	FLook GLooks[2] = {
		{ -0.25f, -0.5f, 5.f, 0.98f, 0.55f, 0.2f, 1.02f, 0.78f, FVector(1.01, 1.0, 0.98), FVector(1.03, 1.0, 0.95), 6500.f, 0.55f, 0.5f, 0.12f, 0.012f, 1.f, 1.f, 1.8f, 5750.f, 1.5f, 0.5f },
		{ 0.f, -0.5f, 5.f, 0.88f, 0.55f, 0.26f, 1.f, 0.9f, FVector(0.93, 0.98, 1.14), FVector(1.0, 1.0, 1.0), 6200.f, 0.45f, 0.45f, 0.08f, 0.006f, 0.95f, 0.95f, 1.4f, 6300.f, 1.f, 0.55f } };

	float* Field(FLook& L, const FString& K)
	{
#define F(Name) if (K.Equals(TEXT(#Name), ESearchCase::IgnoreCase)) return &L.Name;
		F(EV) F(EVMin) F(EVMax) F(Slope) F(Toe) F(Shoulder) F(Contrast) F(Sat) F(Temp) F(Vignette) F(Bloom) F(Grain) F(Lift) F(LocalShadow) F(LocalHigh)
		F(Sun) F(SunTemp) F(Sky) F(Indirect)
#undef F
		return nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdLookSet(TEXT("cg_lookSet"),
		TEXT("Ajusta la gradación activa: cg_lookSet <campo> <valor> (EV EVMin EVMax Slope Toe Shoulder Contrast Sat Temp Vignette Bloom Grain Lift LocalShadow LocalHigh Sun SunTemp Sky Indirect) o shadow/high <r> <g> <b>."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
		{
			if (A.Num() < 2 || !W) return;
			FLook& L = GLooks[FMath::Clamp(CVarLook.GetValueOnGameThread(), 1, 2) - 1];
			if (float* P = Field(L, A[0])) *P = FCString::Atof(*A[1]);
			else if (A.Num() > 3 && (A[0] == TEXT("shadow") || A[0] == TEXT("high")))
				(A[0] == TEXT("shadow") ? L.ShadowGain : L.HighGain) = FVector(FCString::Atof(*A[1]), FCString::Atof(*A[2]), FCString::Atof(*A[3]));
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
				Suns.Add({ C, C->Intensity, C->IndirectLightingIntensity, C->Temperature, static_cast<bool>(C->bUseTemperature) });
		if (ASkyLight* S = Cast<ASkyLight>(*It)) Skies.Add({ S->GetLightComponent(), S->GetLightComponent()->Intensity });
	}
	bBegun = true;
}

void UMW19LookSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const int32 Look = FMath::Clamp(CVarLook.GetValueOnGameThread(), 0, 2);
	if (bBegun && !bOff && Look != Applied) Apply(Look);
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
		}
	for (const FSky& S : Skies)
		if (USkyLightComponent* C = S.Light.Get()) C->SetIntensity(Look ? S.Intensity * L.Sky : S.Intensity);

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
	SET(ColorGainShadows, FVector4(L.ShadowGain.X, L.ShadowGain.Y, L.ShadowGain.Z, 1));
	SET(ColorGainHighlights, FVector4(L.HighGain.X, L.HighGain.Y, L.HighGain.Z, 1));
	SET(ColorOffsetShadows, FVector4(0, 0, 0, L.Lift));
	SET(VignetteIntensity, L.Vignette);
	SET(BloomIntensity, L.Bloom);
	SET(FilmGrainIntensity, L.Grain);
#undef SET
}
