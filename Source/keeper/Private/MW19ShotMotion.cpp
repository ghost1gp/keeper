// Movimiento del arma por tiro como en MW19 (video 2026-12-26 22-41-39: M4 cadera/ADS, AK47 ADS). Tres partes, todas sobre el
// viewmodel entero (brazos, manos y arma son una sola malla):
//   1) clip por tiro: tag_weapon de vm_*_fire / vm_*_ads_fire originales; cada tiro lo reinicia;
//   2) clip sostenido: vm_*_recoil (aditivo), con el reloj de la rafaga; al soltar se apaga en ShotSustainReleaseSec;
//   3) golpe seco: entra en un cuadro y vuelve con un resorte critico (28 rad/s: el resto del video menos los clips ajusta a 0,02).
// Reemplaza (cg_shotMotion 1 y Feel.ShotMotionSet distinto de None) a GunKick / VmKick / HipWrist / GunPlay / GunFront /
// ShoulderKick por tiro y a la capa recoil_additive del ABP, que seguia sonando 1,7-3 s despues de soltar el gatillo.
#include "MW19Character.h"
#include "MW19CameraComponent.h"
#include "MW19WeaponAnimInstance.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponComponent.h"
#include "keeper.h"
#include "HAL/IConsoleManager.h"
#include "MW19ShotMotionData.inl"

static TAutoConsoleVariable<int32> CVarShotMotion(TEXT("cg_shotMotion"), 1, TEXT("1 = movimiento del arma por tiro con los clips originales de MW19; 0 = resortes de antes."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarShotMotionLog(TEXT("cg_shotMotionLog"), 0, TEXT("1 = log [SHOTMO] por cuadro."), ECVF_Default);
#define SHOT_CVAR(Var, Name, Help) static TAutoConsoleVariable<float> Var(TEXT(Name), -999.f, TEXT(Help " -999 = stats del arma."), ECVF_Default)
SHOT_CVAR(CVarShotPunchADS, "cg_shotPunchADS", "Golpe seco hacia el ojo por tiro en ADS (cm).");
SHOT_CVAR(CVarShotPunchHip, "cg_shotPunchHip", "Golpe seco hacia atras por tiro en cadera (cm).");
SHOT_CVAR(CVarShotPunchOmega, "cg_shotPunchOmega", "Vuelta del golpe seco (rad/s, critico).");
SHOT_CVAR(CVarShotDropADS, "cg_shotDropADS", "ADS: grados que baja la mira con el golpe.");
SHOT_CVAR(CVarShotPitchHip, "cg_shotPitchHip", "Cadera: cabeceo del golpe (grados, + = boca arriba).");
SHOT_CVAR(CVarShotRollADS, "cg_shotRollADS", "ADS: torsion por tiro (grados, con signo).");
SHOT_CVAR(CVarShotRollHip, "cg_shotRollHip", "Cadera: torsion por tiro (grados, con signo).");
SHOT_CVAR(CVarShotSustainHip, "cg_shotSustainHip", "Cadera: peso del clip de fuego sostenido.");
SHOT_CVAR(CVarShotSustainADS, "cg_shotSustainADS", "ADS: peso del clip de fuego sostenido.");
SHOT_CVAR(CVarShotSustainRelease, "cg_shotSustainRelease", "Constante de tiempo (s) con la que se apaga el clip sostenido al soltar.");
SHOT_CVAR(CVarShotBurstFade, "cg_shotBurstFade", "Fraccion del golpe que se pierde en fuego seguido.");
SHOT_CVAR(CVarShotDepthADS, "cg_shotDepthADS", "ADS: escala de la profundidad (clip + golpe).");
SHOT_CVAR(CVarShotHipDrop, "cg_shotHipDrop", "Cadera: cuanto de la caida del clip queda.");
#undef SHOT_CVAR

namespace MW19ShotMotion
{
	struct FTrack { const float* D; int32 N; };
	struct FSet { FTrack Hip, Ads, Recoil, BaseHip, BaseAds; };
#define SHOT_TRACK(Name) FTrack{ GShot##Name, (int32)(UE_ARRAY_COUNT(GShot##Name) / 7) }
#define SHOT_SET(W) FSet{ SHOT_TRACK(W##Hip), SHOT_TRACK(W##Ads), SHOT_TRACK(W##Recoil), SHOT_TRACK(W##BaseHip), SHOT_TRACK(W##BaseAds) }
	static const FSet Sets[] = { SHOT_SET(Akilo47), SHOT_SET(Mike4), SHOT_SET(Mpapa5) };
#undef SHOT_SET
#undef SHOT_TRACK
	static float Ov(const TAutoConsoleVariable<float>& C, float V) { const float O = C.GetValueOnGameThread(); return O > -998.f ? O : V; }
	static FTransform Lerp(const FTransform& A, const FTransform& B, float W)
	{
		return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), W), FMath::Lerp(A.GetLocation(), B.GetLocation(), W));
	}
	static FTransform Scale(const FTransform& A, float W) { return Lerp(FTransform::Identity, A, W); }
	// Suma de dos desplazamientos chicos alrededor del mismo punto (tag_weapon).
	static FTransform Add(const FTransform& A, const FTransform& B) { return FTransform(A.GetRotation() * B.GetRotation(), A.GetLocation() + B.GetLocation()); }
	static FTransform Sample(const FTrack& T, float Sec)
	{
		const float F = FMath::Clamp(Sec * 60.f, 0.f, (float)(T.N - 1));
		const int32 I = FMath::FloorToInt(F), J = FMath::Min(I + 1, T.N - 1);
		auto Read = [&T](int32 K) { const float* P = T.D + K * 7; return FTransform(FQuat(P[3], P[4], P[5], P[6]).GetNormalized(), FVector(P[0], P[1], P[2])); };
		return Lerp(Read(I), Read(J), F - I);
	}
	// Lo que el clip base del ABP ya mueve el arma en este cuadro (con su cruce y su peso).
	static FTransform AbpBase(const FSet& S, const UMW19WeaponAnimInstance& AI)
	{
		auto Of = [&S](EMW19WeaponAction A, float T)
		{
			return A == EMW19WeaponAction::Fire ? Sample(S.BaseHip, T) : A == EMW19WeaponAction::ADSFire ? Sample(S.BaseAds, T) : FTransform::Identity;
		};
		const FTransform Cur = Of(AI.CurrentAction, AI.ActionTimeElapsed), Prev = Of(AI.PreviousAction, AI.PreviousActionTimeElapsed);
		return Scale(Lerp(Prev, Cur, FMath::Clamp(AI.ActionBlendAlpha, 0.f, 1.f)), FMath::Clamp(AI.GetActionWeight(), 0.f, 1.f));
	}
}

bool AMW19Character::IsShotMotionActive() const
{
	return ShotMotionSet != EMW19ShotMotionSet::None && CVarShotMotion.GetValueOnGameThread() != 0;
}

void AMW19Character::ShotMotionFire()
{
	using namespace MW19ShotMotion;
	const FSet& S = Sets[(int32)ShotMotionSet - 1];
	const float A = FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f;
	// El clip se reinicia: lo que quedaba del anterior se funde en 1/30 s para que no salte.
	ShotCarry = Scale(Lerp(Sample(S.Hip, ShotTime), Sample(S.Ads, ShotTime), A), ShotClipW);
	// Rafaga nueva: si ya se apago el clip sostenido, su reloj arranca de cero.
	if (ShotSustainW < 0.05f && ShotTime > 0.25f) { ShotBurstTime = 0.f; ShotBurstShots = 0; }
	++ShotBurstShots;
	const float Gap = ShotTime;
	ShotTime = 0.f;
	ShotClipW = 1.f;
	// En fuego seguido el golpe afloja (AK: escala 1,49 el primer tiro, 1,37 desde el octavo). Se recupera en ~0,5 s.
	ShotBurstHeat = FMath::Max(ShotBurstHeat - FMath::Max(Gap - 0.2f, 0.f) * 2.f, 0.f);
	const float Fade = 1.f - FMath::Clamp(Ov(CVarShotBurstFade, CurrentFeel.ShotBurstFade), 0.f, 1.f) * ShotBurstHeat;
	ShotBurstHeat = FMath::Min(ShotBurstHeat + 0.14f, 1.f);
	const float J = ShotRand.FRandRange(0.96f, 1.04f);
	ShotPunchPending += Fade * J;
	// Torsion: impulso que da un pico de 1 en un resorte de 20 rad/s, amortiguacion 0,5 (pico a ~60 ms, cruza por 0 a ~0,18 s).
	constexpr float RW = 20.f, RZ = 0.5f;
	ShotRollVel += ShotRand.FRandRange(0.75f, 1.2f) * RW * FMath::Exp(RZ / FMath::Sqrt(1.f - RZ * RZ) * FMath::Acos(RZ));
}

void AMW19Character::ApplyShotMotion(FTransform& InOutArmsRel, float DeltaTime)
{
	using namespace MW19ShotMotion;
	ShotMotionCam = FTransform::Identity;
	UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
	const bool bOn = IsShotMotionActive();
	if (AI) AI->SetShotMotion(bOn);
	if (!bOn || !AI || !FirstPersonCamera || !FirstPersonArmsMesh)
	{
		return;
	}
	const FSet& S = Sets[(int32)ShotMotionSet - 1];
	const float A = FirstPersonCamera->GetADSAlpha();
	// Resortes: golpe seco (entra en 16 ms) y torsion.
	const float W = FMath::Max(Ov(CVarShotPunchOmega, CurrentFeel.ShotPunchOmega), 1.f);
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt / 0.002f), 1, 32);
	const float H = Dt / N;
	for (int32 i = 0; i < N; ++i)
	{
		const float In = FMath::Min(ShotPunchPending, H / 0.016f * FMath::Max(ShotPunchPending, 0.6f));
		ShotPunch += In;
		ShotPunchPending -= In;
		ShotPunchVel += (-ShotPunch * W * W - ShotPunchVel * 2.f * W) * H;
		ShotPunch += ShotPunchVel * H;
		ShotRollVel += (-ShotRoll * 400.f - ShotRollVel * 20.f) * H;
		ShotRoll += ShotRollVel * H;
	}
	// Otra accion (recarga, melee, correr) corta la cola del clip.
	const bool bOther = AI->IsActionRunningPublic() && !AI->IsFireFamilyAction();
	ShotClipW = bOther ? FMath::FInterpConstantTo(ShotClipW, 0.f, Dt, 1.f / 0.1f) : ShotClipW;
	const float Interval = WeaponComponent ? 60.f / FMath::Max(WeaponComponent->RoundsPerMinute, 60.f) : 0.1f;
	const float Release = FMath::Max(Ov(CVarShotSustainRelease, CurrentFeel.ShotSustainReleaseSec), 0.005f);
	ShotSustainW = ShotBurstShots > 1 && ShotTime < Interval * 1.15f && !bOther ? // desde el segundo tiro: uno suelto no levanta la boca
		 FMath::FInterpConstantTo(ShotSustainW, 1.f, Dt, 1.f / 0.05f) : ShotSustainW * FMath::Exp(-Dt / Release);
	const float SustainScale = FMath::Lerp(Ov(CVarShotSustainHip, CurrentFeel.ShotSustainHip), Ov(CVarShotSustainADS, CurrentFeel.ShotSustainADS), A);

	FTransform Clip = Scale(Lerp(Sample(S.Hip, ShotTime), Sample(S.Ads, ShotTime), A), ShotClipW);
	Clip = Add(Clip, Scale(ShotCarry, FMath::Clamp(1.f - ShotTime * 30.f, 0.f, 1.f)));
	{
		FVector L = Clip.GetLocation();
		// Cadera (6 tiros sueltos del M4, 24-71 s del video): el arma vuelve al sitio sin pasarse hacia adelante, sin caer y casi
		// sin bajar la boca. La cola del clip (X +0,8 cm, Z -1 cm, cabeceo 1 grado a 0,35 s) no se ve: solo queda la torsion.
		const float Keep = FMath::Lerp(Ov(CVarShotHipDrop, CurrentFeel.ShotHipDropScale), 1.f, A);
		L.Z *= Keep;
		if (L.X > 0.f) L.X *= Keep;
		FRotator R = Clip.Rotator();
		R.Pitch *= Keep;
		R.Yaw *= Keep;
		Clip = FTransform(R, L);
	}
	const float DepthK = FMath::Lerp(1.f, Ov(CVarShotDepthADS, CurrentFeel.ShotDepthScaleADS), A);
	const FTransform Sustain = Scale(Sample(S.Recoil, ShotBurstTime), ShotSustainW * SustainScale);
	const FTransform Base = AbpBase(S, *AI);
	const float Back = ShotPunch * FMath::Lerp(Ov(CVarShotPunchHip, CurrentFeel.ShotPunchHipCm), Ov(CVarShotPunchADS, CurrentFeel.ShotPunchADSCm), A);
	const float PitchHip = ShotPunch * Ov(CVarShotPitchHip, CurrentFeel.ShotPunchHipPitchDeg) * (1.f - A);
	const float DropAds = ShotPunch * Ov(CVarShotDropADS, CurrentFeel.ShotPunchADSDropDeg) * A;
	const float RollDeg = ShotRoll * FMath::Lerp(Ov(CVarShotRollHip, CurrentFeel.ShotRollHipDeg), Ov(CVarShotRollADS, CurrentFeel.ShotRollADSDeg), A);
	ShotTime += DeltaTime;
	ShotBurstTime += DeltaTime;

	const FName GunBone(TEXT("tag_weapon"));
	const USkeletalMeshComponent* GunComp = FindViewmodelBoneComponent(GunBone);
	if (!GunComp)
	{
		return;
	}
	const FVector Gun = InOutArmsRel.TransformPosition(FirstPersonArmsMesh->GetComponentTransform().InverseTransformPosition(GunComp->GetSocketLocation(GunBone)));
	FTransform D = Add(Clip, Sustain);
	D.SetLocation(FVector(D.GetLocation().X * DepthK, D.GetLocation().Y, D.GetLocation().Z));
	D = FTransform(D.GetRotation() * Base.GetRotation().Inverse(), D.GetLocation() - Base.GetLocation() - FVector(Back * DepthK, 0.f, 0.f));
	D.SetRotation(FRotator(PitchHip, 0.f, 0.f).Quaternion() * D.GetRotation());
	// Alrededor de tag_weapon -> transform en espacio de camara.
	FTransform M(D.GetRotation(), Gun + D.GetLocation() - D.GetRotation().RotateVector(Gun));
	if (FMath::Abs(RollDeg) > 1e-4f)
	{
		// La torsion va sobre la linea de la mira (ADS) o el eje del canio (cadera): la mira casi no se corre.
		FVector P = Gun;
		if (A > 0.f && CurrentWeapon)
		{
			P = FMath::Lerp(P, InOutArmsRel.TransformPosition(FirstPersonArmsMesh->GetComponentTransform().InverseTransformPosition(CurrentWeapon->GetAimFocusTransform().GetLocation())), A);
		}
		P = M.TransformPosition(P);
		const FQuat R = FRotator(0.f, 0.f, RollDeg).Quaternion();
		M = M * FTransform(R, P - R.RotateVector(P));
	}
	if (FMath::Abs(DropAds) > 1e-4f)
	{
		M = M * FTransform(FRotator(-DropAds, 0.f, 0.f).Quaternion());
	}
	ShotMotionCam = M;
	InOutArmsRel = InOutArmsRel * M;
	if (CVarShotMotionLog.GetValueOnGameThread() != 0 && ShotTime < 2.f)
	{
		UE_LOG(LogKeeper, Display, TEXT("[SHOTMO] t=%.4f since=%.4f ads=%.2f punch=%.3f roll=%.3f clip=(%.2f,%.2f,%.2f) sus=%.2f/%.2f base=(%.2f,%.2f,%.2f) gun=(%.2f,%.2f,%.2f) act=%d at=%.3f aw=%.2f"),
			GetWorld()->GetTimeSeconds(), ShotTime - DeltaTime, A, ShotPunch, ShotRoll, Clip.GetLocation().X, Clip.GetLocation().Y, Clip.GetLocation().Z, ShotSustainW, ShotBurstTime,
			Base.GetLocation().X, Base.GetLocation().Y, Base.GetLocation().Z, Gun.X, Gun.Y, Gun.Z, (int32)AI->CurrentAction, AI->ActionTimeElapsed, AI->GetActionWeight());
	}
}
