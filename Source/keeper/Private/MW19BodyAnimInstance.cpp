// MW19BodyAnimInstance.cpp — ver el header.
#include "MW19BodyAnimInstance.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19MovementComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "WeaponAnimSet.h"
#include "WeaponStats.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "HAL/IConsoleManager.h"
#include "TwoBoneIK.h"
#include "MW19WeaponActor.h"
#include "MW19Equipment.h"
#include "AssetRegistry/IAssetRegistry.h"
#if WITH_EDITOR
#include "Editor.h"
#endif

TSharedPtr<UMW19BodyAnimInstance::FClipLibrary> UMW19BodyAnimInstance::SharedLibrary;

static TAutoConsoleVariable<int32> CVarTPAnimLog(TEXT("cg_tpAnimLog"), 0,
	TEXT("1 = escribe [TPANIM] una vez por segundo (velocidad, dirección, pesos de andar, ADS, acción) del cuerpo de tercera persona."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPPitchSign(TEXT("cg_tpPitchSign"), -1.f,
	TEXT("Signo del giro de la columna con el pitch de la mira en el cuerpo de tercera persona."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArchLower(TEXT("cg_fpArchLower"), 30.f,
	TEXT("Cuerpo en primera persona: arco hacia atrás en j_spinelower (grados). Es la bisagra de abajo: todo el torso de arriba, el chaleco y los hombros quedan detrás de la cámara."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarSpineYawShare(TEXT("cg_spineYawShare"), TEXT("0.6 0.25 0.15"),
	TEXT("Reparto del giro lateral de la columna (giro en el sitio, contra-giro de la pelvis, topes de pecho TP/FP) entre j_spinelower, j_spineupper y j_spine4. Antes 0.4 0.3 0.3: el pecho se retorcía ~28° sobre la cintura en un giro de 67,5°."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPTorsoYawMax(TEXT("cg_tpTorsoYawMax"), 15.f,
	TEXT("Cuerpo TP: giro lateral máximo del pecho (j_spine4) respecto del actor (grados; los strafe lo giran hasta ~30° y el tren superior del viewmodel va con el actor). <0 = sin tope."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPProneCrawlArms(TEXT("cg_tpProneCrawlArms"), 1,
	TEXT("Cuerpo TP: 1 = cuerpo a tierra y moviéndose (>5 cm/s) el tren superior del viewmodel baja a 0 en 0,15 s y los brazos hacen el arrastre del clip de cuerpo entero (salvo durante recarga / inspect / cambio de arma)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPMantle(TEXT("cg_tpMantle"), 1,
	TEXT("Cuerpo TP: 1 = durante el mantle el tren superior del viewmodel baja a 0 y el clip de mantle del componente manda a cuerpo entero (tiempo del componente, calibración de manos y pies)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPVMSpine(TEXT("cg_tpVMSpine"), 1.f,
	TEXT("Cuerpo TP: cuánto del movimiento del torso del viewmodel (j_spine4 respecto de la cámara, sobre su pose base) toma la columna, escalonado j_spinelower 25 %, j_spineupper 60 %, j_spine4 100 %. 0 = la columna no sigue a las acciones (los hombros saltaban en la recarga)."), ECVF_Default);
static void GetSpineYawShare(float Out[3])
{
	Out[0] = 0.6f; Out[1] = 0.25f; Out[2] = 0.15f;
	TArray<FString> P;
	CVarSpineYawShare.GetValueOnGameThread().ParseIntoArrayWS(P);
	if (P.Num() != 3) return;
	float V[3], Sum = 0.f;
	for (int32 i = 0; i < 3; ++i) { V[i] = FMath::Max(FCString::Atof(*P[i]), 0.f); Sum += V[i]; }
	if (Sum < 0.01f) return;
	for (int32 i = 0; i < 3; ++i) Out[i] = V[i] / Sum;
}
static TAutoConsoleVariable<float> CVarFPTorsoYawMax(TEXT("cg_fpTorsoYawMax"), 5.f,
	TEXT("Cuerpo en primera persona: giro lateral máximo del pecho respecto de la cámara (grados; los clips de strafe lo giran hasta ~30°). <0 = sin tope."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFPTurnHipsStay(TEXT("cg_fpTurnHipsStay"), 1,
	TEXT("Cuerpo en primera persona, giro en el sitio: 1 = la cadera se queda detrás de la cámara (solo giran los pies anclados); 0 = el cuerpo entero orbita alrededor del eje del actor como en TP (la cintura, 29 cm detrás, quedaba al costado de la cámara con el cinturón y el chaleco en cuadro)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPPelvisYawMax(TEXT("cg_fpPelvisYawMax"), -1.f,
	TEXT("Cuerpo en primera persona: giro máximo de la pelvis (j_mainroot con las piernas) respecto de la cámara, fuera del giro en el sitio (grados). <0 = sin tope: las piernas siguen el strafe como en TP."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPTurnMax(TEXT("cg_fpTurnMax"), 20.f,
	TEXT("Cuerpo en primera persona: cuánto pueden quedar las piernas giradas respecto de la cámara en el giro en el sitio (grados; en TP hasta 67,5°). <0 = sin tope."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArchUpper(TEXT("cg_fpArchUpper"), 15.f,
	TEXT("Cuerpo en primera persona: arco hacia atrás en j_spineupper (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArchChest(TEXT("cg_fpArchChest"), 65.f,
	TEXT("Cuerpo en primera persona: arco hacia atrás en j_spine4 y sus ayudantes j_proc_* (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArchNeck(TEXT("cg_fpArchNeck"), 45.f,
	TEXT("Cuerpo en primera persona: arco hacia atrás en j_neck (grados)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArmDown(TEXT("cg_fpArmDown"), 35.f,
	TEXT("Cuerpo en primera persona: los brazos van hacia atrás, inclinados hacia abajo estos grados (-1 = brazos sin tocar)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPArmSpread(TEXT("cg_fpArmSpread"), 0.25f,
	TEXT("Cuerpo en primera persona: apertura lateral de los brazos hacia atrás (0 = pegados al eje del cuerpo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFPClavBack(TEXT("cg_fpClavBack"), 0.8f,
	TEXT("Cuerpo en primera persona: cuánto se llevan las clavículas (los hombros) hacia atrás (0 = sin tocar, 1 = 45°)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarDeathDirFlip(TEXT("cg_deathDirFlip"), 0,
	TEXT("1 = invierte la convención de dirección de los clips de muerte (_8 = tiro desde adelante)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPPitchScale(TEXT("cg_tpPitchScale"), 1.f,
	TEXT("Escala del pitch de la mira repartido en columna/cuello del cuerpo de tercera persona (1 = todo el ángulo)."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarTurnInPlace(TEXT("cg_turnInPlace"), 1,
	TEXT("1 = giro en el sitio: quieto, los pies quedan anclados y la pelvis/columna absorben el giro de la cámara hasta cg_turnThreshold."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnThreshold(TEXT("cg_turnThreshold"), 67.5f,
	TEXT("Grados entre la cámara y los pies a partir de los que se reproduce el clip de giro en el sitio (pedido: 65-70)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnMaxOffset(TEXT("cg_turnMaxOffset"), 100.f,
	TEXT("Tope de la torsión pies-cámara: girando más rápido que el clip, los pies se arrastran para no pasar de acá."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnPelvisShare(TEXT("cg_turnPelvisShare"), 0.3f,
	TEXT("Parte de la torsión que absorbe la pelvis (j_mainroot); el resto va a la columna. Las rodillas se corrigen con IK."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTurnRate(TEXT("cg_turnRate"), 1.15f,
	TEXT("Velocidad de reproducción del clip de giro en el sitio."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTurnLog(TEXT("cg_turnLog"), 0,
	TEXT("1 = [TURN] cada 0,1 s: ángulo pies-cámara, pesos, clip y posición en el mundo de los tobillos (para medir si patinan)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSlideBody(TEXT("cg_slideBody"), 1,
	TEXT("1 = el cuerpo usa el clip de slide (sdr_mp_strafe_slide_*) mientras se desliza; 0 = pose de agachado."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarTPUpperVM(TEXT("cg_tpUpperVM"), 1,
	TEXT("Cuerpo TP: la mitad de arriba (clavículas, brazos, manos y arma) sale de los clips vm_ del arma equipada (1) o de los clips TP (0)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPVMOffX(TEXT("cg_tpVMOffX"), 0.f, TEXT("Cuerpo TP: corrimiento de la cámara del viewmodel respecto de la cabeza, adelante (cm, ejes de la mira)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPVMOffY(TEXT("cg_tpVMOffY"), 0.f, TEXT("Cuerpo TP: corrimiento de la cámara del viewmodel respecto de la cabeza, derecha (cm)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPVMOffZ(TEXT("cg_tpVMOffZ"), 0.f, TEXT("Cuerpo TP: corrimiento de la cámara del viewmodel respecto de la cabeza, arriba (cm)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPVMClav(TEXT("cg_tpVMClav"), 1.f, TEXT("Cuerpo TP: cuánto toman las clavículas la rotación del viewmodel (0-1)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPVMArmRoll(TEXT("cg_tpVMArmRoll"), 1,
	TEXT("Cuerpo TP: 1 = hombro y codo toman la rotación completa del viewmodel (con su roll) antes del IK y los twist del brazo copian los del viewmodel. 0 = solo se apuntan (roll del clip de locomoción: muñecas retorcidas)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPVMElbowRollShare(TEXT("cg_tpVMElbowRollShare"), 0.5f,
	TEXT("Cuerpo TP: parte del twist que sobra entre codo y muñeca (respecto del viewmodel) que absorbe el codo girando sobre el antebrazo (0-1)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPVMLeftGrip(TEXT("cg_tpVMLeftGrip"), 2,
	TEXT("Cuerpo TP, mano izquierda fuera de las acciones: 2 = agarre del Data Asset del arma (LeftHandGripLocation/Rotation respecto de j_gun, el mismo que usa el IK final de primera persona); 1 = socket tag_ik_loc_le del cañón (antes: no es el agarre, la mano quedaba abajo del guardamanos y el brazo torcido); 0 = la pose del clip vm_."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPVMRaiseClips(TEXT("cg_tpVMRaiseClips"), 2,
	TEXT("Cuerpo TP, cambio de arma: 2 = clips TP de bajar / subir (iw9_mp_ar_*_raise_first_stand, sdr_mp_lower_2_chest_ar_*) en la mitad de arriba, encima del viewmodel (sin muñeca quebrada); 1 = clips vm_ de raise/drop (sacan el arma de la pantalla girando la muñeca: en TP la muñeca se ve quebrada); 0 = el arma cambia sobre la pose de reposo."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPSwitchMatchFP(TEXT("cg_tpSwitchMatchFP"), 1,
	TEXT("Cuerpo TP, cambio de arma con clips TP: 1 = se aceleran para durar lo mismo que el raise / drop de primera persona. 0 = a su velocidad."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPDirFromInput(TEXT("cg_tpDirFromInput"), 1,
	TEXT("Cuerpo TP: 1 = la dirección de la locomoción sale del input (aceleración) y gira hasta ella en cg_tpDirBlend s; 0 = de la velocidad suavizada (antes: al invertir la marcha tardaba ~1 s)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPDirBlend(TEXT("cg_tpDirBlend"), 0.12f,
	TEXT("Cuerpo TP: segundos para girar 180° la dirección de la locomoción."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPDirWeights(TEXT("cg_tpDirWeights"), 1,
	TEXT("Cuerpo TP: 1 = cada clip de las 8 direcciones tiene su peso, que va a su objetivo con un resorte críticamente amortiguado (cg_tpDirWeightBlend s, curva en S); al invertir la marcha cruza directo adelante <-> atrás. 0 = ángulo suavizado y mezcla lineal de las dos direcciones vecinas (antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPLandLog(TEXT("cg_tpLandLog"), 0,
	TEXT("1 = [TPLAND] por cuadro al aterrizar: peso del aire, del aterrizaje y fracción de la locomoción que se ve."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPLandOrder(TEXT("cg_tpLandOrder"), 1,
	TEXT("Cuerpo TP al aterrizar: 1 = el clip de aterrizaje entra entero debajo del aire que se funde (sin que se cuele la locomoción); 0 = encima con fundido de entrada (antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPLandNoInput(TEXT("cg_tpLandNoInput"), 1,
	TEXT("Cuerpo TP/FP: 1 = si al tocar el piso no hay input de movimiento, aterrizaje quieto (stand_jump_land) y la locomoción de 8 direcciones no arranca por la inercia que queda (la velocidad que mueve las piernas va a 0 hasta que vuelva el input). 0 = por velocidad (antes)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPDirWeightBlend(TEXT("cg_tpDirWeightBlend"), 0.17f,
	TEXT("Cuerpo TP: segundos en que el peso de una dirección llega a su objetivo (~98 %)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPDirLog(TEXT("cg_tpDirLog"), 0,
	TEXT("Pruebas: [TPDIR] cada cuadro con velocidad, input, dirección usada y velocidad suavizada del cuerpo."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPVMShortLoopHold(TEXT("cg_tpVMShortLoopHold"), 0.25f,
	TEXT("Cuerpo TP: los bucles base vm_ (idle / ADS / sprint) más cortos que esto (s) quedan fijos en el cuadro 0 (los idle de 3 cuadros temblaban en bucle). 0 = todos en bucle (antes)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTPVMLog(TEXT("cg_tpVMLog"), 0, TEXT("Pruebas: [TPVM] cada 0,1 s (clip, error de las muñecas, mano izquierda contra el guardamanos, cañón contra la mira)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarFPBodyPitchOffset(TEXT("cg_fpBodyPitchOffset"), 5.f,
	TEXT("Cuerpo en primera persona: grados que se inclinan las piernas hacia atrás desde la cadera (los pies siguen apoyados en el piso). 2026-12-07: 0 (antes 10): con 10 las punteras quedaban 14 cm detrás de las del cuerpo TP y no caían sobre su sombra; la cámara ya va 12 cm adelante. 2026-12-08: 5 (Ghost: al mirar abajo las piernas se veían pegadas a la cámara); las punteras quedan ~8 cm detrás de las del TP."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPMantleBlendIn(TEXT("cg_tpMantleBlendIn"), 0.12f,
	TEXT("Mantle TP: segundos de entrada del clip de cuerpo (curva en S; antes 0,08 lineal)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPMantleBlendOut(TEXT("cg_tpMantleBlendOut"), 0.22f,
	TEXT("Mantle TP: segundos de salida del clip de cuerpo a la locomoción (curva en S; antes 0,2 lineal)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTPMantleFootBlend(TEXT("cg_tpMantleFootBlend"), 0.18f,
	TEXT("Mantle TP: segundos finales del clip en que los pies pasan a apoyar al ras del piso que tienen debajo (después sigue cg_footFloor)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFootFloor(TEXT("cg_footFloor"), 1,
	TEXT("Cuerpo TP: baja o sube la pose para que la suela del pie apoyado quede en el piso real (traza), en vez de a la altura de la cápsula (que flota ~2 cm)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarIdleLife(TEXT("cg_tpIdleLife"), 1,
	TEXT("Cuerpo parado: 0 = pose quieta, 1 = respira y los demás cada tanto miran alrededor o cambian el peso, 2 = seguido, también el propio, y con log."), ECVF_Default);
static TAutoConsoleVariable<float> CVarIdleGunSway(TEXT("cg_tpIdleGunSway"), 0.6f,
	TEXT("Cuánto del vaivén del pecho parado siguen los brazos y el arma en tercera persona (apuntando, nada)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFeetLog(TEXT("cg_feetLog"), 0,
	TEXT("Pruebas: [FEET] cada 0,1 s, altura de tobillos y bolas sobre el piso (cm) de la malla TP y la de primera persona."), ECVF_Default);

namespace
{
	// Numpad de IW: 8 adelante, 9 adelante-derecha, 6 derecha, 3 atrás-derecha, 2 atrás, 1 atrás-izquierda, 4 izquierda, 7 adelante-izquierda.
	const int32 GNumpad[8] = { 8, 9, 6, 3, 2, 1, 4, 7 };
	// Velocidad de cada andar (cm/s) si el clip no trae el avance de tag_origin (medido en los .seanim: walk 228, run 475, sprint 677).
	const float GStandFallbackSpeed[3] = { 228.6f, 475.f, 677.f };
	const float GCrouchFallbackSpeed[3] = { 120.f, 220.f, 0.f };
	const float GProneFallbackSpeed[3] = { 90.f, 0.f, 0.f };

	bool IsFingerBone(const FString& N)
	{
		return N.Contains(TEXT("index")) || N.Contains(TEXT("mid_")) || N.Contains(TEXT("ring")) || N.Contains(TEXT("pinky"))
			|| N.Contains(TEXT("thumb")) || N.Contains(TEXT("meta"));
	}
}

void FMW19BodyAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
}

bool FMW19BodyAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	if (Pose.Num() == 0)
	{
		Output.ResetToRefPose();
		return true;
	}
	const FBoneContainer& RB = Output.Pose.GetBoneContainer();
	for (FCompactPoseBoneIndex I : Output.Pose.ForEachBoneIndex())
	{
		const int32 MeshIndex = RB.MakeMeshPoseIndex(I).GetInt();
		Output.Pose[I] = Pose.IsValidIndex(MeshIndex) ? Pose[MeshIndex] : RB.GetRefPoseTransform(I);
	}
	return true;
}

void UMW19BodyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	Character = Cast<AMW19Character>(GetOwningActor());
	bInitialized = false;
}

const FMW19BakedClip* UMW19BodyAnimInstance::BakeSequence(FClipLibrary& Into, UAnimSequence* Seq, bool bAdditive)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_BakeSequence);
	USkeleton* Sk = Seq ? Seq->GetSkeleton() : nullptr;
	if (!Sk) return nullptr;
	const FReferenceSkeleton& R = Sk->GetReferenceSkeleton();
	TArray<FName> Tracks;
	bool bRaw = false;
#if WITH_EDITOR
	if (const IAnimationDataModel* Model = Seq->GetDataModel())
	{
		Model->GetBoneTrackNames(Tracks);
		bRaw = true;
	}
#endif
	if (Tracks.Num() == 0)
	{
		for (const FTrackToSkeletonMap& M : Seq->GetCompressedTrackToSkeletonMapTable()) Tracks.Add(R.GetBoneName(M.BoneTreeIndex));
		bRaw = false;
	}
	TSharedPtr<FMW19BakedClip> Clip = MakeShared<FMW19BakedClip>();
	Clip->Name = Seq->GetName();
	Clip->bAdditive = bAdditive;
	Clip->FrameRate = FMath::Max(float(Seq->GetSamplingFrameRate().AsDecimal()), 1.f);
	Clip->NumFrames = FMath::Max(Seq->GetNumberOfSampledKeys(), 1);
	TArray<int32> SkelIndex;
	int32 OriginTrack = INDEX_NONE;
	for (const FName& T : Tracks)
	{
		const int32 SI = R.FindBoneIndex(T);
		if (SI == INDEX_NONE) continue;
		if (T == TEXT("tag_origin")) OriginTrack = SkelIndex.Num();
		Clip->Bones.Add(T);
		SkelIndex.Add(SI);
	}
	const int32 NB = Clip->Bones.Num();
	Clip->Frames.SetNum(Clip->NumFrames * NB);
	const float Len = Seq->GetPlayLength();
	bool bWhole = false;
#if WITH_EDITOR
	// Los datos crudos, una pista entera por vez: cuadro por cuadro y hueso por hueso tardaba 16-29 ms por clip.
	if (bRaw)
	{
		TArray<FTransform> Keys;
		bWhole = true;
		for (int32 B = 0; B < NB && bWhole; ++B)
		{
			Keys.Reset();
			Seq->GetDataModel()->GetBoneTrackTransforms(Clip->Bones[B], Keys);
			bWhole = Keys.Num() == Clip->NumFrames;
			for (int32 F = 0; F < Clip->NumFrames && bWhole; ++F) Clip->Frames[F * NB + B] = FTransform3f(Keys[F]);
		}
	}
#endif
	if (!bWhole)
	for (int32 F = 0; F < Clip->NumFrames; ++F)
	{
		const double Time = FMath::Min(double(F) / Clip->FrameRate, double(Len));
		for (int32 B = 0; B < NB; ++B)
		{
			FTransform T;
			Seq->GetBoneTransform(T, FSkeletonPoseBoneIndex(SkelIndex[B]), Time, bRaw);
			Clip->Frames[F * NB + B] = FTransform3f(T);
		}
	}
	if (OriginTrack != INDEX_NONE && Clip->NumFrames > 1)
	{
		Clip->RootMotion = Clip->Key(Clip->NumFrames - 1, OriginTrack).GetLocation() - Clip->Key(0, OriginTrack).GetLocation();
	}
	const FMW19BakedClip* Out = Clip.Get();
	Into.Add(Seq->GetPathName(), Clip);
	return Out;
}

const FMW19BakedClip* UMW19BodyAnimInstance::FindClip(const TArray<FString>& Candidates, bool bAdditive)
{
	for (const FString& Name : Candidates)
	{
		const FString Path = ClipFolder / Name;
		if (const TSharedPtr<FMW19BakedClip>* Cached = Clips().Find(Path))
		{
			if (Cached->IsValid()) return Cached->Get();
			continue;
		}
		UAnimSequence* Seq = FPackageName::DoesPackageExist(Path) ? LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
		if (!Seq)
		{
			Clips().Add(Path, nullptr);
			continue;
		}
		const FMW19BakedClip* Clip = BakeSequence(Clips(), Seq, bAdditive);
		Clips().Add(Path, Clips().FindRef(Seq->GetPathName()));
		if (Clip) return Clip;
	}
	return nullptr;
}

FString UMW19BodyAnimInstance::GetWeaponKey() const
{
	const UWeaponReceiverDataAsset* W = Character ? Character->GetActiveWeaponData() : nullptr;
	const FString N = W ? W->GetName() : FString();
	if (W && W->IsMelee()) return W->Melee.Kind == EMW19MeleeKind::Knife ? TEXT("me_knife") : TEXT("me_fists");
	if (N.Contains(TEXT("Kastov")) || N.Contains(TEXT("AK"))) return TEXT("akilo");
	return TEXT("mike4");
}

// Prioridad: wm_ (world model) -> iw9_mp_ -> iw8 (sdr_mp_/mp_) -> genérico de rifle (M4). Si no hay ninguno, el vm_ del arma
// (solo dedos: el resto de los huesos del viewmodel está en el espacio de la cámara y no sirve para el cuerpo).
const FMW19BakedClip* UMW19BodyAnimInstance::FindAction(const FString& Suffix, const FString& K)
{
	const FString K8 = K == TEXT("akilo") ? TEXT("akilo47") : K; // nombre del arma en MW19
	TArray<FString> C;
	if (K.StartsWith(TEXT("me_")))
	{
		// Cuchillo y puños: sus propios clips de sacar y guardar; el resto (inspeccionar) sale del viewmodel.
		if (Suffix == TEXT("raise")) C = { K == TEXT("me_knife") ? TEXT("iw9_mp_raise_me_knife") : TEXT("iw9_mp_me_fists_raise_stand") };
		else if (Suffix == TEXT("lower")) C = { K == TEXT("me_knife") ? TEXT("iw9_mp_lower_me_knife") : TEXT("iw9_mp_me_fists_drop_stand") };
	}
	else if (Suffix == TEXT("reload"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_reload"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_reload_stand"), *K),
			FString::Printf(TEXT("mp_stand_custom_reload_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_reload_stand") };
	}
	else if (Suffix == TEXT("reload_empty"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_reload_empty"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_reload_empty_stand"), *K),
			FString::Printf(TEXT("mp_stand_custom_reload_empty_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_reload_empty_stand") };
	}
	else if (Suffix == TEXT("inspect"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_inspect"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_inspect_stand"), *K),
			FString::Printf(TEXT("sdr_mp_inspect_stand_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_inspect_stand") };
	}
	else if (Suffix == TEXT("raise"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_raise"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_raise_first_stand"), *K),
			FString::Printf(TEXT("sdr_mp_raise_first_stand_ar_%s"), *K8), TEXT("iw9_mp_ar_mike4_raise_first_stand") };
	}
	else if (Suffix == TEXT("lower"))
	{
		C = { FString::Printf(TEXT("wm_ar_%s_drop"), *K), FString::Printf(TEXT("iw9_mp_ar_%s_lower_stand"), *K),
			FString::Printf(TEXT("sdr_mp_lower_2_chest_ar_%s"), *K8), TEXT("sdr_mp_lower_2_chest_ar_mike4") };
	}
	else if (Suffix == TEXT("fire") || Suffix == TEXT("fire_ads"))
	{
		const TCHAR* Ads = Suffix == TEXT("fire_ads") ? TEXT("_ads") : TEXT("");
		C = { FString::Printf(TEXT("wm_ar_%s_fire%s"), *K, Ads), FString::Printf(TEXT("iw9_mp_stand_fire_ar_%s%s"), *K, Ads),
			FString::Printf(TEXT("mp_stand_custom_fire_ar_%s%s"), *K8, Ads), FString::Printf(TEXT("iw9_mp_stand_fire_ar_mike4%s"), Ads) };
	}
	if (const FMW19BakedClip* Clip = FindClip(C, Suffix.StartsWith(TEXT("fire"))))
	{
		return Clip;
	}
	// Último recurso: el clip vm_ del arma (dedos).
	const UWeaponReceiverDataAsset* W = Character ? Character->GetActiveWeaponData() : nullptr;
	const UWeaponAnimSet* Set = W ? W->ArmsAnimSet.Get() : nullptr;
	UAnimSequence* Vm = nullptr;
	if (Set)
	{
		if (Suffix == TEXT("reload")) Vm = Set->Reload.Base;
		else if (Suffix == TEXT("reload_empty")) Vm = Set->ReloadEmpty.Base;
		else if (Suffix == TEXT("inspect")) Vm = Set->Inspect.Base;
		else if (Suffix == TEXT("raise")) Vm = Set->Raise.Base;
		else if (Suffix == TEXT("lower")) Vm = Set->Drop.Base;
		else if (Suffix == TEXT("fire")) Vm = Set->Fire.Base;
		else if (Suffix == TEXT("fire_ads")) Vm = Set->ADSFire.Base;
	}
	if (!Vm) return nullptr;
	if (const TSharedPtr<FMW19BakedClip>* Cached = Clips().Find(Vm->GetPathName())) return Cached->Get();
	return BakeSequence(Clips(), Vm, false);
}

const TArray<int32>& UMW19BodyAnimInstance::GetBoneMap(const FMW19BakedClip* Clip)
{
	if (const TArray<int32>* Found = BoneMaps.Find(Clip)) return *Found;
	TArray<int32>& Map = BoneMaps.Add(Clip);
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	for (const FName& B : Clip->Bones)
	{
		const int32 I = Mesh ? Mesh->GetBoneIndex(B) : INDEX_NONE;
		// La raíz y tag_origin quedan en la referencia (el avance lo hace la cápsula).
		Map.Add(I > 0 && B != TEXT("tag_origin") ? I : INDEX_NONE);
	}
	return Map;
}

void UMW19BodyAnimInstance::ApplyClip(const FMW19BakedClip* Clip, float Time, float Weight, bool bFingersOnly, bool bUpperOnly, bool bLowerOnly)
{
	if (!Clip || Weight <= 0.001f || Clip->NumFrames == 0) return;
	const TArray<int32>& Map = GetBoneMap(Clip);
	const int32 NB = Clip->Bones.Num();
	const float F = FMath::Clamp(Time * Clip->FrameRate, 0.f, float(Clip->NumFrames - 1));
	const int32 F0 = FMath::FloorToInt(F);
	const int32 F1 = FMath::Min(F0 + 1, Clip->NumFrames - 1);
	const float A = F - F0;
	for (int32 B = 0; B < NB; ++B)
	{
		const int32 M = Map[B];
		if (M < 0 || !Pose.IsValidIndex(M)) continue;
		if (bFingersOnly && !FingerBones.Contains(Clip->Bones[B])) continue;
		if (bUpperOnly && !(UpperBody.IsValidIndex(M) && UpperBody[M])) continue;
		if (bLowerOnly && UpperBody.IsValidIndex(M) && UpperBody[M]) continue;
		FTransform T;
		T.Blend(Clip->Key(F0, B), Clip->Key(F1, B), A);
		if (Weight >= 0.999f) Pose[M] = T;
		else Pose[M].BlendWith(T, Weight);
	}
}

void UMW19BodyAnimInstance::ApplyAdditive(const FMW19BakedClip* Clip, float Weight, float Time)
{
	if (!Clip || Weight <= 0.001f || Clip->NumFrames == 0) return;
	const TArray<int32>& Map = GetBoneMap(Clip);
	const int32 NB = Clip->Bones.Num();
	const float F = FMath::Clamp(Time * Clip->FrameRate, 0.f, float(Clip->NumFrames - 1));
	const int32 F0 = FMath::FloorToInt(F);
	const int32 F1 = FMath::Min(F0 + 1, Clip->NumFrames - 1);
	for (int32 B = 0; B < NB; ++B)
	{
		const int32 M = Map[B];
		if (M < 0 || !Pose.IsValidIndex(M)) continue;
		FTransform Add;
		Add.Blend(Clip->Key(F0, B), Clip->Key(F1, B), F - F0);
		const FQuat Q = FQuat::Slerp(FQuat::Identity, Add.GetRotation(), Weight);
		Pose[M].SetRotation((Q * Pose[M].GetRotation()).GetNormalized());
		Pose[M].AddToTranslation(Add.GetLocation() * Weight);
	}
}

FQuat UMW19BodyAnimInstance::GetComponentRotation(int32 Bone) const
{
	FQuat Q = FQuat::Identity;
	for (int32 B = Bone; B >= 0 && Pose.IsValidIndex(B); B = Parents[B])
	{
		Q = Pose[B].GetRotation() * Q;
	}
	return Q;
}

void UMW19BodyAnimInstance::ApplyPitch(float PitchDeg)
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	if (!Mesh || !Owner || FMath::Abs(PitchDeg) < 0.01f) return;
	const FVector Axis = Mesh->GetComponentTransform().InverseTransformVectorNoScale(Owner->GetActorRightVector()).GetSafeNormal();
	static const TPair<const TCHAR*, float> Share[] = {
		{ TEXT("j_spinelower"), 0.2f }, { TEXT("j_spineupper"), 0.25f }, { TEXT("j_spine4"), 0.25f }, { TEXT("j_neck"), 0.15f }, { TEXT("j_head"), 0.15f },
		// Hombros: las clavículas se llevan el 30 % que le falta a la columna, así brazos y arma siguen el 100 % del pitch.
		{ TEXT("j_clavicle_le"), 0.3f }, { TEXT("j_clavicle_ri"), 0.3f } };
	const float Sign = CVarTPPitchSign.GetValueOnGameThread();
	for (const TPair<const TCHAR*, float>& S : Share)
	{
		const int32 I = Mesh->GetBoneIndex(S.Key);
		if (I <= 0) continue;
		const FQuat Parent = GetComponentRotation(Parents[I]);
		const FQuat R(Axis, Sign * FMath::DegreesToRadians(PitchDeg * S.Value));
		Pose[I].SetRotation((Parent.Inverse() * R * Parent * Pose[I].GetRotation()).GetNormalized());
	}
}

void UMW19BodyAnimInstance::StartAction(EMW19TPAction NewAction, const FString& K)
{
	const TCHAR* Suffix = nullptr;
	switch (NewAction)
	{
	case EMW19TPAction::Reload:			Suffix = TEXT("reload"); break;
	case EMW19TPAction::ReloadEmpty:	Suffix = TEXT("reload_empty"); break;
	case EMW19TPAction::Inspect:		Suffix = TEXT("inspect"); break;
	case EMW19TPAction::Raise:			Suffix = TEXT("raise"); break;
	case EMW19TPAction::Lower:			Suffix = TEXT("lower"); break;
	default: break;
	}
	if (VMSet && (NewAction == EMW19TPAction::Raise || NewAction == EMW19TPAction::Lower) && CVarTPVMRaiseClips.GetValueOnGameThread() == 2)
	{
		// Cambio de arma con la mitad de arriba del viewmodel: los clips vm_ de raise/drop sacan el arma de la pantalla girando la
		// muñeca (en TP se ve quebrada). Se usan los clips TP de bajar / subir de j_spineupper para arriba, encima del viewmodel
		// (TPSwitchW le baja el peso). Bajar se queda en el último cuadro hasta que entra subir, que arranca sin fundido desde ahí.
		const FMW19BakedClip* Clip = FindAction(Suffix, K);
		if (Clip && !Clip->Name.StartsWith(TEXT("vm_")))
		{
			VMAction = FLayer();
			VMActionKind = EMW19TPAction::None;
			const bool bFromLower = Action.Clip && CurrentAction == EMW19TPAction::Lower;
			CurrentAction = NewAction;
			Action = FLayer();
			Action.Clip = Clip;
			Action.FadeIn = NewAction == EMW19TPAction::Lower ? 0.1f : (bFromLower ? 0.f : 0.12f);
			Action.FadeOut = NewAction == EMW19TPAction::Lower ? 0.f : 0.22f;
			Action.bHoldEnd = NewAction == EMW19TPAction::Lower;
			// Mismo largo que el raise / drop de primera persona (los TP que hay son raise_first, ~1,6-1,8 s con el montaje del
			// cerrojo): se aceleran para que el arma TP llegue arriba junto con la de primera persona.
			const UAnimSequence* FPClip = NewAction == EMW19TPAction::Raise ? (VMSet->Raise.Base ? VMSet->Raise.Base.Get() : VMSet->RaiseFirst.Base.Get())
				: (VMSet->Drop.Base ? VMSet->Drop.Base.Get() : VMSet->DropQuick.Base.Get());
			const float FPLen = FPClip ? FPClip->GetPlayLength() : 0.f;
			Action.Rate = FPLen > 0.05f && CVarTPSwitchMatchFP.GetValueOnGameThread() != 0 ? FMath::Clamp(Clip->GetLength() / FPLen, 0.5f, 3.f) : 1.f;
			if (CVarTPAnimLog.GetValueOnGameThread() != 0)
			{
				UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: cambio de arma TP %s -> %s (%.2f s a x%.2f)"), *GetNameSafe(GetOwningActor()), Suffix, *Clip->Name, Clip->GetLength(), Action.Rate);
			}
			return;
		}
	}
	if (VMSet)
	{
		// La mitad de arriba sale del viewmodel: la acción es el clip vm_ del arma (ApplyUpperFromVM).
		StartVMAction(NewAction);
		Action = FLayer();
		CurrentAction = EMW19TPAction::None;
		return;
	}
	const FMW19BakedClip* Clip = Suffix ? FindAction(Suffix, K) : nullptr;
	CurrentAction = Clip ? NewAction : EMW19TPAction::None;
	Action = FLayer();
	Action.Clip = Clip;
	Action.bFingersOnly = Clip && Clip->Name.StartsWith(TEXT("vm_"));
	Action.FadeIn = NewAction == EMW19TPAction::Lower ? 0.08f : 0.15f;
	if (Clip && CVarTPAnimLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: accion %s -> %s (%.2f s)"), *GetNameSafe(GetOwningActor()), Suffix, *Clip->Name, Clip->GetLength());
	}
}

void UMW19BodyAnimInstance::StartMelee(const FMW19TPAnimState& S)
{
	const UWeaponReceiverDataAsset* W = Character ? Character->GetActiveWeaponData() : nullptr;
	const EMW19MeleeKind Kind = W ? W->Melee.Kind : EMW19MeleeKind::Gun;
	const int32 V = S.ActionVariant & 15, St = FMath::Clamp((int32)S.Stance, 0, 2);
	const bool bConnected = (S.ActionVariant >> 4) != (uint8)EMW19MeleeOutcome::Miss;
	TArray<FString> C;
	if (Kind == EMW19MeleeKind::Fists)
	{
		// Pares = izquierda, impares = derecha, como las variantes del viewmodel. No hay clips cuerpo a tierra.
		if (St < 2) C = { FString::Printf(TEXT("iw9_mp_melee_%sme_fists_%02d"), St == 1 ? TEXT("crouch_") : TEXT(""), V % 8) };
	}
	else if (Kind == EMW19MeleeKind::Knife)
	{
		static const TCHAR* P[] = { TEXT(""), TEXT("crouch_"), TEXT("prone_") };
		static const int32 Slash[] = { 0, 2, 3 }; // el 01 es la puñalada
		C = { FString::Printf(TEXT("iw9_mp_melee_%sme_knife_%02d"), P[St], bConnected ? 1 : Slash[V % 3]) };
	}
	else
	{
		static const TCHAR* P[] = { TEXT("stand"), TEXT("crouch"), TEXT("prone") };
		const FString N = W ? W->GetName() : FString();
		const TCHAR* Gun = N.Contains(TEXT("Kastov")) || N.Contains(TEXT("AK")) ? TEXT("ar_akilo47") : N.Contains(TEXT("MP5")) ? TEXT("sm_mpapa5") : TEXT("ar_mike4");
		C = { FString::Printf(TEXT("mp_%s_gun_butt_hit_%02d_%s"), P[St], V % 3 + 1, Gun), FString::Printf(TEXT("mp_%s_gun_butt_hit_%02d_ar_mike4"), P[St], V % 3 + 1) };
	}
	const FMW19BakedClip* Clip = FindClip(C);
	if (!Clip)
	{
		if (VMSet) StartVMAction(EMW19TPAction::Melee, V); // sin clip de cuerpo: los brazos del viewmodel
		return;
	}
	VMAction = FLayer();
	VMActionKind = EMW19TPAction::None;
	PrevAction = CurrentAction == EMW19TPAction::Melee ? Action : FLayer();
	Action = FLayer();
	Action.Clip = Clip;
	Action.FadeIn = 0.07f;
	Action.FadeOut = 0.25f;
	CurrentAction = EMW19TPAction::Melee;
	bActionProneClip = St == 2;
	if (CVarTPAnimLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: golpe -> %s"), *GetNameSafe(GetOwningActor()), *Clip->Name);
}

static bool IsTwoHandedEquip(uint8 Kind) { return Kind <= (uint8)EMW19EquipmentKind::ThrowingKnife; }

void UMW19BodyAnimInstance::StartEquip(const FMW19TPAnimState& S)
{
	if (S.Action == EMW19TPAction::EquipCancel)
	{
		// Guardar no tiene clip de cuerpo: el de sacar se funde desde donde esté.
		if (CurrentAction != EMW19TPAction::EquipPrepare || !Action.Clip) return;
		Action.bHoldEnd = false;
		Action.FadeOut = 0.2f;
		Action.Time = FMath::Min(Action.Time, FMath::Max(Action.Clip->GetLength() - 0.2f, 0.f));
		CurrentAction = EMW19TPAction::EquipCancel;
		return;
	}
	const int32 St = FMath::Clamp((int32)S.Stance, 0, 2);
	const bool bThrow = S.Action == EMW19TPAction::EquipThrow, bKnife = S.ActionVariant == (uint8)EMW19EquipmentKind::ThrowingKnife, bTwo = IsTwoHandedEquip(S.ActionVariant);
	static const TCHAR* P[] = { TEXT("stand"), TEXT("crouch"), TEXT("prone") };
	const TCHAR* Verb = bThrow ? TEXT("throw") : TEXT("prepare");
	const TCHAR* Item = bKnife ? TEXT("throwstar") : bTwo ? TEXT("eq_mike67") : TEXT("eq_offhand");
	const FMW19BakedClip* Clip = FindClip({ FString::Printf(TEXT("iw9_mp_%s_%s_%s"), P[St], Verb, Item), FString::Printf(TEXT("sdr_mp_%s_%s_%s"), P[St], Verb, Item) });
	if (!Clip) return;
	VMAction = FLayer();
	VMActionKind = EMW19TPAction::None;
	PrevAction = bThrow && CurrentAction == EMW19TPAction::EquipPrepare ? Action : FLayer();
	Action = FLayer();
	Action.Clip = Clip;
	Action.FadeIn = bThrow ? 0.08f : 0.12f;
	Action.FadeOut = 0.25f;
	Action.bHoldEnd = !bThrow; // apretado: se queda con el brazo listo
	Action.HoldMax = 3600.f;
	CurrentAction = S.Action;
	bActionProneClip = St == 2;
	EquipKind = S.ActionVariant;
	// Marcas grenade_on / grenade_off de los clips (cuadros a 30 por segundo).
	static const float On1[] = { 10.f, 11.f, 13.f }, Off1[] = { 10.f, 9.f, 8.f }, Off2[] = { 11.f, 11.f, 10.f };
	EquipItemTime = (bThrow ? (bKnife ? 7.f : bTwo ? Off2[St] : Off1[St]) : (bTwo ? 7.f : On1[St])) / 30.f;
	if (CVarTPAnimLog.GetValueOnGameThread() != 0) UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: equipo %s -> %s"), *GetNameSafe(GetOwningActor()), Verb, *Clip->Name);
}

void UMW19BodyAnimInstance::UpdateEquipItem()
{
	if (!Character) return;
	const bool bPrep = CurrentAction == EMW19TPAction::EquipPrepare && Action.Clip, bThrow = CurrentAction == EMW19TPAction::EquipThrow && Action.Clip;
	const bool bShow = (bPrep && Action.Time >= EquipItemTime) || (bThrow && Action.Time < EquipItemTime);
	// Con dos manos el arma no se ve: se va mientras baja el brazo y vuelve cuando el clip se está fundiendo.
	const bool bHideGun = IsTwoHandedEquip(EquipKind) && ((bPrep && Action.Time > 0.13f) || (bThrow && Action.Time < Action.Clip->GetLength() - 0.2f));
	if (bShow == bEquipShown && bHideGun == bEquipGunHidden) return;
	bEquipShown = bShow;
	bEquipGunHidden = bHideGun;
	UMW19EquipmentDataAsset* Item = nullptr;
	for (const EMW19EquipmentSlot Slot : { EMW19EquipmentSlot::Lethal, EMW19EquipmentSlot::Tactical })
	{
		UMW19EquipmentDataAsset* D = Character->GetEquipment(Slot);
		if (D && (uint8)D->Kind == EquipKind) Item = D;
	}
	Character->ShowBodyEquipment(bShow ? Item : nullptr, bHideGun);
}

void UMW19BodyAnimInstance::StartFire(bool bADS, const FString& K)
{
	if (VMSet)
	{
		StartVMFire(bADS);
		return;
	}
	const FMW19BakedClip* Clip = FindAction(bADS ? TEXT("fire_ads") : TEXT("fire"), K);
	if (!Clip) return;
	// Los iw9_mp_stand_fire_* son aditivos (golpe de retroceso sobre la pose). Cada tiro arranca el suyo y el anterior se apaga
	// en 0,1 s: un solo kick a la vez (sumarlos enteros corría el arma 13 cm en ráfaga), sin cortes.
	if (FireLayers.Num() >= 4) FireLayers.RemoveAt(0);
	for (FLayer& Old : FireLayers) { if (Old.Kill < 0.f) Old.Kill = 1.f; }
	FLayer L;
	L.Clip = Clip;
	L.FadeIn = 0.f;
	L.FadeOut = 0.25f;
	L.Weight = 1.f;
	L.bFingersOnly = Clip->Name.StartsWith(TEXT("vm_"));
	FireLayers.Add(L);
}

FString UMW19BodyAnimInstance::DescribeState() const
{
	return FString::Printf(TEXT("vel %.0f dir (%.2f %.2f) ads %.2f sprint %.2f fase %.2f accion %d (%s %.2f/%.2f peso %.2f) disparo %s %.2f"),
		SmoothedSpeed, SmoothedDir.X, SmoothedDir.Y, ADSAlpha, SprintAlpha, Stances[0].Phase, (int32)CurrentAction,
		Action.Clip ? *Action.Clip->Name : TEXT("-"), Action.Time, Action.Clip ? Action.Clip->GetLength() : 0.f, Action.Weight,
		FireLayers.Num() ? *FireLayers.Last().Clip->Name : TEXT("-"), (float)FireLayers.Num());
}

void UMW19BodyAnimInstance::SetPoseSource(UMW19BodyAnimInstance* Source)
{
	PoseSource = Source;
	bInitialized = false;
}

FTransform UMW19BodyAnimInstance::GetComponentTransformCS(int32 Bone) const
{
	FTransform T = FTransform::Identity;
	for (int32 B = Bone; B >= 0 && Pose.IsValidIndex(B); B = Parents[B])
	{
		T = T * Pose[B];
	}
	return T;
}

// Gira el hueso (en espacio de componente, sobre su propio pivote) para que apunte hacia DirCS su hijo.
void UMW19BodyAnimInstance::AimBone(int32 Bone, int32 Child, const FVector& DirCS)
{
	if (Bone <= 0 || Child <= 0) return;
	const FVector From = GetComponentTransformCS(Bone).GetLocation();
	const FVector Cur = (GetComponentTransformCS(Child).GetLocation() - From).GetSafeNormal();
	if (Cur.IsNearlyZero()) return;
	const FQuat Delta = FQuat::FindBetweenNormals(Cur, DirCS.GetSafeNormal());
	const FQuat Parent = GetComponentRotation(Parents[Bone]);
	Pose[Bone].SetRotation((Parent.Inverse() * Delta * Parent * Pose[Bone].GetRotation()).GetNormalized());
}

// Truco de IW para ver el cuerpo propio: en vez de encoger el torso (dejaba un corte hueco al mirar abajo), la columna de
// arriba se arquea hacia atrás de forma progresiva (j_spineupper un poco, j_spine4 mucho, j_neck más) y los brazos se llevan
// hacia atrás y abajo. Mirando abajo queda el abdomen y el pecho continuos; el cuello y los hombros quedan detrás y por debajo
// de la cámara (fuera del cono de visión) y los brazos cuelgan detrás de la espalda. La cabeza es otra malla (oculta al dueño).
void UMW19BodyAnimInstance::ApplyFPArch()
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	if (!Mesh || !Owner) return;
	const FTransform& CT = Mesh->GetComponentTransform();
	const FVector Right = CT.InverseTransformVectorNoScale(Owner->GetActorRightVector()).GetSafeNormal();
	const FVector Fwd = CT.InverseTransformVectorNoScale(Owner->GetActorForwardVector()).GetSafeNormal();
	const FVector Up = CT.InverseTransformVectorNoScale(Owner->GetActorUpVector()).GetSafeNormal();
	// Signo para que un ángulo positivo lleve "arriba" hacia "atrás".
	const float Sign = FVector::DotProduct(FQuat(Right, 0.5f).RotateVector(Up), Fwd) < 0.f ? 1.f : -1.f;
	auto Bend = [&](int32 I, float Deg)
	{
		if (I <= 0 || FMath::Abs(Deg) < 0.01f) return;
		const FQuat Parent = GetComponentRotation(Parents[I]);
		const FQuat R(Right, Sign * FMath::DegreesToRadians(Deg));
		Pose[I].SetRotation((Parent.Inverse() * R * Parent * Pose[I].GetRotation()).GetNormalized());
	};
	const float Chest = CVarFPArchChest.GetValueOnGameThread();
	// Slide: el clip tira el torso adelante y la malla se corre hacia adelante; arco extra abajo para que el pecho quede detrás.
	static IConsoleVariable* SlideArch = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_slideFPArch"));
	const float SlideA = Character ? Character->GetFPBodyArchAlpha() : 0.f;
	Bend(ArchSpineLower, CVarFPArchLower.GetValueOnGameThread() + (SlideArch ? SlideArch->GetFloat() : 0.f) * SlideA);
	Bend(ArchSpineUpper, CVarFPArchUpper.GetValueOnGameThread());
	Bend(ArchSpine4, Chest);
	for (const int32 H : ArchHelpers) Bend(H, Chest);
	Bend(ArchNeck, CVarFPArchNeck.GetValueOnGameThread());

	// Clavículas hacia atrás: los hombros (y con ellos los brazos) salen del cono de la cámara al mirar abajo.
	const float Clav = CVarFPClavBack.GetValueOnGameThread();
	for (int32 Side = 0; Side < 2 && Clav > 0.f; ++Side)
	{
		const int32 C = ClavBones[Side], S = ArmBones[Side][0];
		if (C <= 0 || S <= 0) continue;
		const FVector Cur = (GetComponentTransformCS(S).GetLocation() - GetComponentTransformCS(C).GetLocation()).GetSafeNormal();
		AimBone(C, S, Cur - Fwd * Clav);
	}

	const float Down = CVarFPArmDown.GetValueOnGameThread();
	if (Down >= 0.f)
	{
		const float Rad = FMath::DegreesToRadians(Down);
		const float Spread = CVarFPArmSpread.GetValueOnGameThread();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector Dir = (-Fwd * FMath::Cos(Rad) - Up * FMath::Sin(Rad) + Right * (Side == 0 ? -Spread : Spread)).GetSafeNormal();
			AimBone(ArmBones[Side][0], ArmBones[Side][1], Dir); // hombro -> codo
			AimBone(ArmBones[Side][1], ArmBones[Side][2], Dir); // codo -> muñeca (brazo estirado)
		}
	}
}

EMW19DeathZone FMW19DeathInfo::ZoneFromHit(uint8 WeaponHitZone, FName Bone)
{
	const FString B = Bone.ToString();
	const bool bLeft = B.EndsWith(TEXT("_le"));
	switch ((EWeaponHitZone)WeaponHitZone)
	{
	case EWeaponHitZone::Head:
	case EWeaponHitZone::Neck:		return EMW19DeathZone::Head;
	case EWeaponHitZone::UpperArms:
	case EWeaponHitZone::LowerArms:	return bLeft ? EMW19DeathZone::ArmLeft : EMW19DeathZone::ArmRight;
	case EWeaponHitZone::UpperLegs:
	case EWeaponHitZone::LowerLegs:	return bLeft ? EMW19DeathZone::LegLeft : EMW19DeathZone::LegRight;
	default:						return EMW19DeathZone::Torso;
	}
}

void FMW19DeathInfo::ApplyBlast(FMW19DeathInfo& I, const FVector& From, const FVector& Body)
{
	const FVector To = Body - From;
	FVector Away = To.GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = FVector(I.ShotDir).GetSafeNormal2D();
	I.ShotDir = Away;
	I.Zone = EMW19DeathZone::Torso;
	I.HitBone = NAME_None;
	I.HitPoint = Body;
	if (I.Context == EMW19DeathContext::Slide) I.Context = EMW19DeathContext::Normal;
	// En el aire no hay clip que lo levante: lo empuja la onda.
	if (I.bInAir) I.Velocity = FVector(I.Velocity) * 0.6f + (Away * 1.f + FVector(0.f, 0.f, 0.9f)) * FMath::GetMappedRangeValueClamped(FVector2f(100.f, 600.f), FVector2f(420.f, 220.f), float(To.Size()));
}

// Clips de muerte de la librería (no hay iw9_mp_ ni iw8 de cuerpo entero: los iw9 son de vehículos). Nombres:
//   de pie:    sdr_mp_exposed_stand_deathNN_{head_med_D | torso_med_D[_center] | lleg_med_D | rleg_med_D}
//   agachado:  sdr_mp_exposed_crouch_deathNN_{head_med_D | torso_med_D[_center] | leg_D | leg_left | leg_right}
//   tirado:    sdr_mp_exposed_prone_deathNN_{head_med_D | torso_med_D[_center] | leg_med}
//   corriendo: sdr_mp_strafe_jog_R_deathNN_{torso_med_D[_center] | lleg_med[_D] | rleg_med[_D]}  (R = dirección de la carrera)
//   en el aire: sdr_mp_death_inair_{head | torso}_D
// D = numpad de la dirección del tiro respecto del cuerpo. Si no hay de esa dirección se prueba la más cercana, después el torso.
const FMW19BakedClip* UMW19BodyAnimInstance::PickDeathClip(const FMW19DeathInfo& Info, int32 HitNumpad, int32 RunNumpad, int32 Side)
{
	auto DirOrder = [](int32 D) -> TArray<int32>
	{
		switch (D)
		{
		case 8: return { 8, 4, 6, 2 };
		case 2: return { 2, 4, 6, 8 };
		case 4: return { 4, 8, 2, 6 };
		default: return { 6, 8, 2, 4 };
		}
	};
	const bool bLegL = Info.Zone == EMW19DeathZone::LegLeft, bLegR = Info.Zone == EMW19DeathZone::LegRight;
	const bool bHead = Info.Zone == EMW19DeathZone::Head;
	// Nombres para una dirección (sin el prefijo de variante); la zona pedida, y si bTorso la de torso.
	auto Suffixes = [&](int32 D, bool bTorso, const TCHAR* Kind) -> TArray<FString>
	{
		TArray<FString> S;
		const FString K = Kind;
		if (!bTorso && bHead && K != TEXT("jog"))
		{
			S.Add(K == TEXT("air") ? FString::Printf(TEXT("head_%d"), D) : FString::Printf(TEXT("head_med_%d"), D));
		}
		else if (!bTorso && (bLegL || bLegR))
		{
			const TCHAR* L = bLegL ? TEXT("lleg") : TEXT("rleg");
			if (K == TEXT("stand") || K == TEXT("jog")) { S.Add(FString::Printf(TEXT("%s_med_%d"), L, D)); if (K == TEXT("jog")) S.Add(FString::Printf(TEXT("%s_med"), L)); }
			else if (K == TEXT("crouch")) { S.Add(bLegL ? TEXT("leg_left") : TEXT("leg_right")); S.Add(FString::Printf(TEXT("leg_%d"), D)); }
			else if (K == TEXT("prone")) S.Add(TEXT("leg_med"));
		}
		else
		{
			if (K == TEXT("air")) S.Add(FString::Printf(TEXT("torso_%d"), D));
			else
			{
				// Lado del torso donde pegó (-1 izquierda, 1 derecha): si no hay clip de ese lado, el del centro.
				if (Side != 0) S.Add(FString::Printf(TEXT("torso_med_%d_%s"), D, Side < 0 ? TEXT("left") : TEXT("right")));
				S.Add(FString::Printf(TEXT("torso_med_%d_center"), D));
				S.Add(FString::Printf(TEXT("torso_med_%d"), D));
			}
		}
		return S;
	};
	auto Try = [&](const TCHAR* Kind, const FString& Prefix, bool bVariants) -> const FMW19BakedClip*
	{
		for (int32 Pass = 0; Pass < 2; ++Pass) // 0 = la zona pedida, 1 = torso
		{
			if (Pass == 1 && Info.Zone == EMW19DeathZone::Torso) break;
			for (const int32 D : DirOrder(HitNumpad))
			{
				TArray<const FMW19BakedClip*> Found;
				for (const FString& Suf : Suffixes(D, Pass == 1 || Info.Zone == EMW19DeathZone::ArmLeft || Info.Zone == EMW19DeathZone::ArmRight, Kind))
				{
					for (int32 V = 1; V <= (bVariants ? 5 : 1); ++V)
					{
						const FString Name = bVariants ? FString::Printf(TEXT("%s_death%02d_%s"), *Prefix, V, *Suf) : FString::Printf(TEXT("%s_%s"), *Prefix, *Suf);
						if (const FMW19BakedClip* C = FindClip({ Name })) Found.AddUnique(C);
					}
					if (Side != 0 && Found.Num() > 0 && (Suf.EndsWith(TEXT("_left")) || Suf.EndsWith(TEXT("_right")))) break;
				}
				if (Found.Num() > 0) return Found[Info.Variant % Found.Num()];
			}
		}
		return nullptr;
	};
	const FMW19BakedClip* Clip = nullptr;
	if (Info.Kill.Kind == EMW19DamageKind::Explosive)
	{
		// El número de estos clips es hacia dónde sale el cuerpo (8 = adelante: el estallido fue atrás), al revés que HitNumpad.
		// En los de corriendo (sdr_mp_strafe_jog_8_..._explode_D) es de dónde vino, igual que HitNumpad. Medido con tag_origin.
		const int32 Away = 10 - HitNumpad;
		auto Blast = [&](const FString& Prefix, int32 Variants) -> const FMW19BakedClip*
		{
			for (const int32 D : DirOrder(Away))
			{
				TArray<const FMW19BakedClip*> Found;
				if (Variants == 0) { if (const FMW19BakedClip* C = FindClip({ FString::Printf(TEXT("%s_%d"), *Prefix, D) })) Found.Add(C); }
				for (int32 V = 1; V <= Variants; ++V) if (const FMW19BakedClip* C = FindClip({ FString::Printf(TEXT("%s_%d_%02d"), *Prefix, D, V) })) Found.Add(C);
				if (Found.Num() > 0) return Found[Info.Variant % Found.Num()];
			}
			return nullptr;
		};
		if (Info.bInAir) Clip = Blast(TEXT("sdr_mp_death_inair_explosion"), 0);
		else if (Info.Stance == EMW19TPStance::Prone) Clip = Blast(TEXT("sdr_com_exposed_prone_death_explode"), 2);
		else if (Info.Stance == EMW19TPStance::Crouch && Away == 8) Clip = Blast(TEXT("sdr_com_exposed_crouch_death_explode"), 2);
		else if (RunNumpad == 8)
		{
			TArray<const FMW19BakedClip*> Found;
			for (int32 V = 1; V <= 3; ++V) if (const FMW19BakedClip* C = FindClip({ FString::Printf(TEXT("sdr_mp_strafe_jog_8_death%02d_explode_%d"), V, HitNumpad) })) Found.Add(C);
			if (Found.Num() > 0) Clip = Found[Info.Variant % Found.Num()];
		}
		if (!Clip) Clip = Blast(TEXT("sdr_com_exposed_stand_death_explode"), 2);
		if (Clip) return Clip;
	}
	if (Info.bInAir) Clip = Try(TEXT("air"), TEXT("sdr_mp_death_inair"), false);
	if (!Clip && Info.Stance == EMW19TPStance::Prone) Clip = Try(TEXT("prone"), TEXT("sdr_mp_exposed_prone"), true);
	if (!Clip && Info.Stance == EMW19TPStance::Crouch) Clip = Try(TEXT("crouch"), TEXT("sdr_mp_exposed_crouch"), true);
	if (!Clip && RunNumpad > 0) Clip = Try(TEXT("jog"), FString::Printf(TEXT("sdr_mp_strafe_jog_%d"), RunNumpad), true);
	if (!Clip) Clip = Try(TEXT("stand"), TEXT("sdr_mp_exposed_stand"), true);
	return Clip;
}

FString UMW19BodyAnimInstance::PlayDeath(const FMW19DeathInfo& Info)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_PlayDeath);
	const AActor* Owner = GetOwningActor();
	if (!Owner) return FString();
	// Numpad desde donde vino el tiro (8 = de adelante del cuerpo, 6 = de su derecha).
	const FVector From = -FVector(Info.ShotDir);
	const float Fx = FVector::DotProduct(From, Owner->GetActorForwardVector()), Fy = FVector::DotProduct(From, Owner->GetActorRightVector());
	auto Quant = [](float X, float Y) { return FMath::Abs(X) >= FMath::Abs(Y) ? (X >= 0.f ? 8 : 2) : (Y >= 0.f ? 6 : 4); };
	int32 HitNumpad = Quant(Fx, Fy);
	if (CVarDeathDirFlip.GetValueOnGameThread() != 0) HitNumpad = 10 - HitNumpad;
	const FVector V = Info.Velocity;
	const float Speed = V.Size2D();
	const int32 RunNumpad = Speed > 250.f && Info.Stance == EMW19TPStance::Stand
		? Quant(FVector::DotProduct(V, Owner->GetActorForwardVector()), FVector::DotProduct(V, Owner->GetActorRightVector())) : 0;
	const float Lateral = FVector::DotProduct(FVector(Info.HitPoint) - Owner->GetActorLocation(), Owner->GetActorRightVector());
	const int32 Side = Info.Zone == EMW19DeathZone::ArmLeft ? -1 : Info.Zone == EMW19DeathZone::ArmRight ? 1 : FMath::Abs(Lateral) < 6.f || FMath::Abs(Lateral) > 60.f ? 0 : Lateral > 0.f ? 1 : -1;
	Death = FLayer();
	Death.Clip = PickDeathClip(Info, HitNumpad, RunNumpad, Side);
	Death.FadeIn = 0.1f;
	DeathOriginTrack = Death.Clip ? Death.Clip->Bones.IndexOfByKey(FName(TEXT("tag_origin"))) : INDEX_NONE;
	Action = FLayer();
	CurrentAction = EMW19TPAction::None;
	FireLayers.Reset();
	Land = FLayer();
	UE_LOG(LogKeeper, Display, TEXT("[DEATH] %s: postura %d zona %d tiro desde %d corriendo %d aire %d -> %s (%.2f s)"), *GetNameSafe(Owner), (int32)Info.Stance,
		(int32)Info.Zone, HitNumpad, RunNumpad, Info.bInAir, Death.Clip ? *Death.Clip->Name : TEXT("(sin clip)"), Death.Clip ? Death.Clip->GetLength() : 0.f);
	return Death.Clip ? Death.Clip->Name : FString();
}

FVector UMW19BodyAnimInstance::GetDeathClipVelocity() const
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Mesh || !Death.Clip || DeathOriginTrack == INDEX_NONE || Death.Clip->NumFrames < 2) return FVector::ZeroVector;
	const int32 F = FMath::Clamp(FMath::RoundToInt(0.2f * Death.Clip->FrameRate), 1, Death.Clip->NumFrames - 1);
	const FVector D = Death.Clip->Key(F, DeathOriginTrack).GetLocation() - Death.Clip->Key(0, DeathOriginTrack).GetLocation();
	return Mesh->GetComponentTransform().TransformVectorNoScale(D) * Death.Clip->FrameRate / float(F);
}

void UMW19BodyAnimInstance::StopDeath()
{
	Death = FLayer();
	DeathOriginTrack = INDEX_NONE;
}

const FMW19BakedClip* UMW19BodyAnimInstance::FindDirClip(const TArray<FString>& Prefixes, int32 Numpad)
{
	TArray<FString> C;
	for (const FString& P : Prefixes)
	{
		C.Add(FString::Printf(TEXT("%s_%d"), *P, Numpad));
		// iw9 no trae algunos despegues "limpios" (iw9_mp_strafe_jog_jump_takeoff_6 solo existe como _6_l, pie izquierdo).
		C.Add(FString::Printf(TEXT("%s_%d_l"), *P, Numpad));
	}
	return FindClip(C);
}

void UMW19BodyAnimInstance::LoadStance(FStanceSet& Set, const TArray<FString>& IdleNames, const TArray<FString>& GaitPrefixes, const float* FallbackSpeeds)
{
	Set = FStanceSet();
	Set.Idle = FindClip(IdleNames);
	// GaitPrefixes: un andar por entrada, con sus prefijos alternativos separados por '|' en orden de prioridad (iw9|iw8|sdr).
	Set.NumGaits = FMath::Min(GaitPrefixes.Num(), 3);
	for (int32 G = 0; G < Set.NumGaits; ++G)
	{
		TArray<FString> Prefixes;
		GaitPrefixes[G].ParseIntoArray(Prefixes, TEXT("|"), true);
		for (int32 D = 0; D < 8; ++D)
		{
			Set.Gaits[G][D] = FindDirClip(Prefixes, GNumpad[D]);
			Set.Speed[G][D] = FallbackSpeeds[G];
			if (const FMW19BakedClip* C = Set.Gaits[G][D])
			{
				const float Len = C->GetLength();
				const float Dist = FVector(C->RootMotion.X, C->RootMotion.Y, 0.f).Size();
				if (Len > 0.f && Dist > 10.f) Set.Speed[G][D] = Dist / Len;
			}
		}
	}
}

TSharedPtr<UMW19BodyAnimInstance::FClipLibrary> UMW19BodyAnimInstance::LoadClips()
{
	if (SharedLibrary) return SharedLibrary;
#if WITH_EDITOR
	// En el editor un clip se puede reimportar entre una prueba y otra: cada una arma los suyos.
	static bool bHooked = false;
	if (!bHooked) { bHooked = true; FEditorDelegates::PreBeginPIE.AddLambda([](bool) { SharedLibrary.Reset(); }); }
#endif
	SharedLibrary = MakeShared<FClipLibrary>();
	const double T0 = FPlatformTime::Seconds();
	const FString& Folder = GetDefault<UMW19BodyAnimInstance>()->ClipFolder;
	IAssetRegistry::GetChecked().ScanPathsSynchronous({ Folder }, /*bForceRescan*/ false);
	TArray<FAssetData> Assets;
	IAssetRegistry::GetChecked().GetAssetsByPath(FName(*Folder), Assets, /*bRecursive*/ false);
	double LoadTime = 0.0;
	int64 Bytes = 0;
	int32 Num = 0;
	for (const FAssetData& A : Assets)
	{
		const double L0 = FPlatformTime::Seconds();
		UAnimSequence* Seq = Cast<UAnimSequence>(A.GetAsset());
		LoadTime += FPlatformTime::Seconds() - L0;
		const FMW19BakedClip* C = Seq ? BakeSequence(*SharedLibrary, Seq, /*bAdditive*/ Seq->GetName().Contains(TEXT("_fire"))) : nullptr;
		if (!C) continue;
		SharedLibrary->Add(Folder / Seq->GetName(), SharedLibrary->FindRef(Seq->GetPathName()));
		Bytes += C->Frames.GetAllocatedSize();
		++Num;
	}
	// Y los de primera persona de cada arma y equipo: la mitad de arriba del cuerpo sale de ellos (GetVMClip).
	// Si el mapa se abre desde la línea de comandos, el registro todavía no llegó a esta carpeta: faltaban las armas y sus clips se armaban al usarlas.
	TArray<FAssetData> Items;
	IAssetRegistry::GetChecked().ScanPathsSynchronous({ TEXT("/Game/_main") }, /*bForceRescan*/ false);
	IAssetRegistry::GetChecked().GetAssetsByPath(TEXT("/Game/_main"), Items, /*bRecursive*/ false);
	for (const FAssetData& A : Items)
	{
		if (!A.AssetName.ToString().StartsWith(TEXT("DA_"))) continue;
		const UObject* Item = A.GetAsset();
		const UWeaponReceiverDataAsset* Gun = Cast<UWeaponReceiverDataAsset>(Item);
		const UMW19EquipmentDataAsset* Thrown = Cast<UMW19EquipmentDataAsset>(Item);
		const UWeaponAnimSet* Set = Gun ? Gun->ArmsAnimSet.Get() : (Thrown ? Thrown->ArmsAnimSet.Get() : nullptr);
		if (!Set) continue;
		auto Bake = [&Bytes, &Num](const FMW19AnimTriplet& T)
		{
			for (UAnimSequence* Seq : { T.Base.Get(), T.PoseL.Get(), T.PoseR.Get() })
			{
				if (!Seq || SharedLibrary->Contains(Seq->GetPathName())) continue;
				if (const FMW19BakedClip* C = BakeSequence(*SharedLibrary, Seq, false)) { Bytes += C->Frames.GetAllocatedSize(); ++Num; }
			}
		};
		for (const TArray<TObjectPtr<UAnimSequence>>* List : { &Set->Fidgets, &Set->FidgetsLarge, &Set->FidgetsADS })
		{
			for (UAnimSequence* Seq : *List) { FMW19AnimTriplet One; One.Base = Seq; Bake(One); }
		}
		for (TFieldIterator<FProperty> It(UWeaponAnimSet::StaticClass()); It; ++It)
		{
			// Sueltos y en listas (las variantes del golpe).
			const FArrayProperty* List = CastField<FArrayProperty>(*It);
			const FStructProperty* One = CastField<FStructProperty>(List ? List->Inner : *It);
			if (!One || One->Struct != FMW19AnimTriplet::StaticStruct()) continue;
			if (!List) Bake(*It->ContainerPtrToValuePtr<FMW19AnimTriplet>(Set));
			else for (const FMW19AnimTriplet& T : *It->ContainerPtrToValuePtr<TArray<FMW19AnimTriplet>>(Set)) Bake(T);
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[PRELOAD] %d clips del cuerpo: %.2f s de carga + %.2f s de armado, %.0f MB"), Num, LoadTime, FPlatformTime::Seconds() - T0 - LoadTime, Bytes / 1048576.0);
	return SharedLibrary;
}

void UMW19BodyAnimInstance::InitClips()
{
	Library = LoadClips();
	// Prioridad estricta por prefijo: wm_ -> iw9_ -> iw8_ -> sdr_ (MWIII trae casi todo lo de pie en iw9; agachado y cuerpo a
	// tierra solo existen como sdr_mp_ en la librería).
	LoadStance(Stances[0], { TEXT("wm_stand_idle"), TEXT("iw9_mp_stand_idle_pose"), TEXT("iw8_mp_stand_idle"), TEXT("sdr_mp_stand_idle01") },
		{ TEXT("iw9_mp_strafe_walk|iw8_mp_strafe_walk|sdr_mp_strafe_walk"), TEXT("iw9_mp_strafe_run|iw8_mp_strafe_run|sdr_mp_strafe_jog"),
		  TEXT("iw9_mp_strafe_sprint_ar|iw8_mp_strafe_sprint_ar|sdr_mp_strafe_sprint_ar") }, GStandFallbackSpeed);
	LoadStance(Stances[1], { TEXT("wm_crouch_idle"), TEXT("iw9_mp_crouch_idle"), TEXT("iw8_mp_crouch_idle"), TEXT("sdr_mp_crouch_idle") },
		{ TEXT("iw9_mp_strafe_crouch_walk|iw8_mp_strafe_crouch_walk|sdr_mp_strafe_crouch_walk"),
		  TEXT("iw9_mp_strafe_crouch_jog|iw8_mp_strafe_crouch_jog|sdr_mp_strafe_crouch_jog") }, GCrouchFallbackSpeed);
	LoadStance(Stances[2], { TEXT("wm_prone_idle"), TEXT("iw9_mp_prone_idle"), TEXT("iw8_mp_prone_idle"), TEXT("sdr_mp_prone_idle_1") },
		{ TEXT("iw9_mp_prone_strafe_fast|iw8_mp_prone_strafe_fast|sdr_mp_prone_strafe_fast") }, GProneFallbackSpeed);

	for (int32 D = 0; D < 8; ++D)
	{
		JumpTakeoff[D] = FindDirClip({ TEXT("iw9_mp_strafe_jog_jump_takeoff"), TEXT("iw8_mp_strafe_jog_jump_takeoff"), TEXT("sdr_mp_strafe_jog_jump_takeoff") }, GNumpad[D]);
		JumpAir[D] = FindDirClip({ TEXT("iw9_mp_strafe_jog_jump_air"), TEXT("iw8_mp_strafe_jog_jump_air"), TEXT("sdr_mp_strafe_jog_jump_air") }, GNumpad[D]);
		JumpLand[D] = FindDirClip({ TEXT("iw9_mp_strafe_jog_jump_land"), TEXT("iw8_mp_strafe_jog_jump_land"), TEXT("sdr_mp_strafe_jog_jump_land") }, GNumpad[D]);
	}
	JumpTakeoff[8] = FindClip({ TEXT("iw9_mp_stand_jump_takeoff"), TEXT("iw8_mp_stand_jump_takeoff"), TEXT("sdr_mp_stand_jump_takeoff") });
	JumpAir[8] = FindClip({ TEXT("iw9_mp_stand_jump_air"), TEXT("iw8_mp_stand_jump_air"), TEXT("sdr_mp_stand_jump_air") });
	JumpLand[8] = FindClip({ TEXT("iw9_mp_stand_jump_land"), TEXT("iw8_mp_stand_jump_land"), TEXT("sdr_mp_stand_jump_land") });

	for (int32 D = 0; D < 3; ++D)
	{
		const int32 N = 7 + D;
		SlideClips[D] = FindClip({ FString::Printf(TEXT("iw9_mp_strafe_slide_%d"), N), FString::Printf(TEXT("iw8_mp_strafe_slide_%d"), N),
			FString::Printf(TEXT("sdr_mp_strafe_slide_%d"), N) });
	}
	InitTurnClips();
	Breath = FindClip({ TEXT("sdr_mp_stand_idle04") });
	for (int32 i = 0; i < 3; ++i) LifeClips[i] = FindClip({ FString::Printf(TEXT("sdr_mp_stand_idle0%d"), i + 1) });

	auto Count = [](const FStanceSet& Set)
	{
		int32 N = 0;
		for (int32 G = 0; G < Set.NumGaits; ++G) for (int32 D = 0; D < 8; ++D) N += Set.Gaits[G][D] ? 1 : 0;
		return N;
	};
	int32 Jumps = 0;
	for (int32 D = 0; D < 9; ++D) Jumps += (JumpTakeoff[D] ? 1 : 0) + (JumpAir[D] ? 1 : 0) + (JumpLand[D] ? 1 : 0);
	UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: de pie idle=%s %d clips (walk %.0f, run %.0f, sprint %.0f cm/s) | agachado idle=%s %d clips (walk %.0f, jog %.0f) | cuerpo a tierra idle=%s %d clips (%.0f) | salto %d/27 (%s, %s, %s)"),
		*GetNameSafe(GetOwningActor()),
		Stances[0].Idle ? *Stances[0].Idle->Name : TEXT("-"), Count(Stances[0]), Stances[0].Speed[0][0], Stances[0].Speed[1][0], Stances[0].Speed[2][0],
		Stances[1].Idle ? *Stances[1].Idle->Name : TEXT("-"), Count(Stances[1]), Stances[1].Speed[0][0], Stances[1].Speed[1][0],
		Stances[2].Idle ? *Stances[2].Idle->Name : TEXT("-"), Count(Stances[2]), Stances[2].Speed[0][0], Jumps,
		JumpTakeoff[8] ? *JumpTakeoff[8]->Name : TEXT("-"), JumpAir[8] ? *JumpAir[8]->Name : TEXT("-"), JumpLand[8] ? *JumpLand[8]->Name : TEXT("-"));
}

void UMW19BodyAnimInstance::ApplyStance(FStanceSet& Set, float Dt, float SprintW, bool bAdvancePhase)
{
	const bool bStand = SprintW >= 0.f;
	struct FW { const FMW19BakedClip* Clip; float W; float Speed; };
	TArray<FW, TInlineAllocator<8>> Moving;
	const float MoveAlpha = FMath::Clamp(SmoothedSpeed / (&Set == &Stances[2] ? 30.f : 80.f), 0.f, 1.f);
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(SmoothedDir.Y, SmoothedDir.X)); // 0 adelante, +90 derecha
	const float Slot = FMath::Fmod(Angle + 360.f, 360.f) / 45.f;
	const int32 D0 = FMath::FloorToInt(Slot) % 8;
	const int32 D1 = (D0 + 1) % 8;
	const float DA = Slot - FMath::FloorToFloat(Slot);
	// Andares por velocidad (los dos primeros; de pie el tercero es el sprint y lo pesa SprintW).
	const int32 NS = FMath::Min(Set.NumGaits, bStand ? 2 : 3);
	float GaitW[3] = { 0.f, 0.f, 0.f };
	if (NS == 1)
	{
		GaitW[0] = 1.f;
	}
	else if (NS >= 2)
	{
		const float S0 = Set.Speed[0][0], S1 = FMath::Max(Set.Speed[1][0], S0 + 1.f);
		const float T = FMath::Clamp((SmoothedSpeed - S0) / (S1 - S0), 0.f, 1.f);
		GaitW[0] = 1.f - T;
		GaitW[1] = T;
	}
	if (bStand && Set.NumGaits >= 3)
	{
		// Entrada y salida del sprint con curva suave (SprintAlpha es lineal en 0,2 s) cuando van los pesos por dirección.
		const float SW = CVarTPDirWeights.GetValueOnGameThread() != 0 ? FMath::SmoothStep(0.f, 1.f, SprintW) : SprintW;
		GaitW[0] *= 1.f - SW;
		GaitW[1] *= 1.f - SW;
		GaitW[2] = SW;
	}
	const bool bDirWeights = CVarTPDirWeights.GetValueOnGameThread() != 0;
	for (int32 G = 0; G < Set.NumGaits; ++G)
	{
		if (GaitW[G] <= 0.001f) continue;
		if (bDirWeights)
		{
			// Un clip por dirección con su peso suavizado (UpdateDirWeights). Si al andar le falta una dirección (el sprint solo
			// tiene 7/8/9), ese peso va al de adelante.
			for (int32 D = 0; D < 8; ++D)
			{
				if (DirW[D] <= 0.001f) continue;
				const int32 C = Set.Gaits[G][D] ? D : 0;
				if (Set.Gaits[G][C]) Moving.Add({ Set.Gaits[G][C], GaitW[G] * DirW[D], Set.Speed[G][C] });
			}
			continue;
		}
		int32 A = D0, B = D1;
		// El sprint solo tiene 7/8/9: las otras direcciones usan el de adelante.
		if (!Set.Gaits[G][A]) A = 0;
		if (!Set.Gaits[G][B]) B = 0;
		if (Set.Gaits[G][A]) Moving.Add({ Set.Gaits[G][A], GaitW[G] * (1.f - DA), Set.Speed[G][A] });
		if (Set.Gaits[G][B]) Moving.Add({ Set.Gaits[G][B], GaitW[G] * DA, Set.Speed[G][B] });
	}
	float SumW = 0.f, SumLen = 0.f, SumSpeed = 0.f;
	for (const FW& M : Moving) { SumW += M.W; SumLen += M.W * M.Clip->GetLength(); SumSpeed += M.W * M.Speed; }
	if (SumW > 0.f && bAdvancePhase)
	{
		const float Len = FMath::Max(SumLen / SumW, 0.1f);
		const float Rate = FMath::Clamp(SmoothedSpeed / FMath::Max(SumSpeed / SumW, 1.f), 0.5f, 1.6f);
		Set.Phase = FMath::Fmod(Set.Phase + Dt * Rate / Len, 1.f);
	}
	// Idle en bucle (el de cuerpo a tierra dura 19 s: respira y se acomoda).
	if (Set.Idle)
	{
		Set.IdleTime = Set.Idle->GetLength() > 0.f ? FMath::Fmod(Set.IdleTime + Dt, Set.Idle->GetLength()) : 0.f;
	}
	ApplyClip(Set.Idle, Set.Idle && Set.Idle->Name.Contains(TEXT("pose")) ? 0.f : Set.IdleTime, 1.f);
	const int32 Chest = SpineTwistBones[2];
	if (Chest > 0 && Set.Idle && !Set.bRestChest)
	{
		Set.bRestChest = true;
		const TArray<FTransform> Now = Pose;
		ApplyClip(Set.Idle, 0.f, 1.f);
		Set.RestChest = GetComponentRotation(Chest);
		Pose = Now;
	}
	if (&Set == &Stances[0] && Breath && !bStaticIdle && CVarIdleLife.GetValueOnGameThread() != 0)
	{
		ApplyClip(Breath, FMath::Fmod(BreathTime, Breath->GetLength()), 1.f);
		ApplyClip(LifeClip, LifeTime, FMath::SmoothStep(0.f, 1.f, LifeW));
	}
	Set.ChestSway = Chest > 0 && Set.bRestChest ? FQuat::Slerp(FQuat::Identity, GetComponentRotation(Chest) * Set.RestChest.Inverse(), 1.f - MoveAlpha) : FQuat::Identity;
	float Acc = 1.f - MoveAlpha;
	for (const FW& M : Moving)
	{
		const float W = M.W / FMath::Max(SumW, 0.001f) * MoveAlpha;
		if (W <= 0.001f) continue;
		Acc += W;
		ApplyClip(M.Clip, Set.Phase * M.Clip->GetLength(), W / Acc);
	}
}

void UMW19BodyAnimInstance::UpdateIdleLife(const FMW19TPAnimState& S, float Dt, float Speed, bool bFalling)
{
	const UWorld* World = GetWorld();
	const int32 Mode = CVarIdleLife.GetValueOnGameThread();
	if (!Character || bStaticIdle || !World || Mode == 0) return;
	const APlayerState* PS = Character->GetPlayerState();
	const uint32 Seed = PS ? (uint32)PS->GetPlayerId() : GetTypeHash(Character->GetFName());
	BreathTime += Dt;
	if (BreathTime <= Dt) BreathTime = float(Seed % 97) * 0.37f; // que no respiren todos a la vez
	const bool bStill = Speed < 10.f && !bFalling && !S.bAiming && !S.bSliding && S.Stance == EMW19TPStance::Stand && StanceW[0] > 0.99f && S.FireCount == LifeFire
		&& S.ActionSeq == LifeAction && CurrentAction == EMW19TPAction::None && VMActionKind == EMW19TPAction::None && TurnW <= 0.01f && !Death.Clip && (!Character->IsLocalHuman() || Mode == 2);
	LifeFire = S.FireCount;
	LifeAction = S.ActionSeq;
	StillTime = bStill ? StillTime + Dt : 0.f;
	// Turnos de 7 s de la hora del servidor (corridos por jugador). En cada uno, según el jugador y el turno: nada, mirar, cambiar el peso o el largo.
	const AGameStateBase* GS = World->GetGameState();
	const double Clock = (GS ? GS->GetServerWorldTimeSeconds() : World->GetTimeSeconds()) + (Seed % 13) * 0.53;
	const int64 Slot = FMath::FloorToInt64(Clock / 7.0);
	if (Slot != LifeSlot || (Mode == 2 && !LifeClip))
	{
		LifeSlot = Slot;
		if (!LifeClip && StillTime > 2.5f)
		{
			const uint32 Roll = Mode == 2 ? 30 + FMath::RandHelper(70) : HashCombine(GetTypeHash(Slot), GetTypeHash(Seed * 7919u)) % 100;
			LifeClip = Roll < 30 ? nullptr : Roll < 60 ? LifeClips[1] : Roll < 88 ? LifeClips[2] : LifeClips[0];
			LifeTime = LifeW = 0.f;
			if (Mode == 2 && LifeClip) UE_LOG(LogKeeper, Display, TEXT("[IDLE] %s: %s (%.1f s)"), *GetNameSafe(Character.Get()), *LifeClip->Name, LifeClip->GetLength());
		}
	}
	if (!LifeClip) return;
	LifeTime += Dt;
	LifeW = FMath::Clamp(LifeW + (bStill ? Dt / 0.25f : -Dt / 0.2f), 0.f, FMath::Clamp((LifeClip->GetLength() - LifeTime) / 0.25f, 0.f, 1.f));
	if (LifeW <= 0.f && (!bStill || LifeTime >= LifeClip->GetLength())) LifeClip = nullptr;
}

// Pesos de las 8 direcciones: el objetivo son las dos direcciones vecinas a la pedida (mezcla lineal por ángulo) y cada peso
// llega con un resorte críticamente amortiguado (arranca y frena suave, sin rebote). Con cambios rápidos (W -> A -> S) los
// clips se funden entre sí en vez de saltar de octante en octante, y W <-> S cruza directo sin pasar por los laterales.
void UMW19BodyAnimInstance::UpdateDirWeights(float Dt)
{
	float Target[8] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(RawDir.Y, RawDir.X));
	const float Slot = FMath::Fmod(Angle + 360.f, 360.f) / 45.f;
	const int32 D0 = FMath::FloorToInt(Slot) % 8;
	const float DA = Slot - FMath::FloorToFloat(Slot);
	Target[D0] += 1.f - DA;
	Target[(D0 + 1) % 8] += DA;
	const float T = FMath::Max(CVarTPDirWeightBlend.GetValueOnGameThread(), 0.01f);
	const float W = 6.f / T; // crítico: 1 - (1 + wt) e^-wt = 98 % en t = T
	const float Step = FMath::Min(Dt, 0.05f);
	float Sum = 0.f;
	for (int32 D = 0; D < 8; ++D)
	{
		// Paso exacto del resorte crítico (estable con cualquier Dt).
		const float X0 = DirW[D] - Target[D];
		const float E = FMath::Exp(-W * Step);
		const float Tmp = (DirWVel[D] + W * X0) * Step;
		DirWVel[D] = (DirWVel[D] - W * Tmp) * E;
		DirW[D] = FMath::Max(Target[D] + (X0 + Tmp) * E, 0.f);
		Sum += DirW[D];
	}
	if (Sum > 0.f) { for (float& V : DirW) V /= Sum; }
}

// ---------------- Giro en el sitio ----------------

float UMW19BodyAnimInstance::FTurnClip::Sample(const TArray<float>& Y, float Time) const
{
	if (!Clip || Y.Num() == 0) return 0.f;
	const float F = FMath::Clamp(Time * Clip->FrameRate, 0.f, float(Y.Num() - 1));
	const int32 F0 = FMath::FloorToInt(F), F1 = FMath::Min(F0 + 1, Y.Num() - 1);
	return FMath::Lerp(Y[F0], Y[F1], F - F0);
}

// Cuánto gira el cuerpo en cada cuadro del clip (alrededor de la vertical del componente), sumando tag_origin y j_mainroot.
// La parte de j_mainroot se guarda aparte: GetBoneMap no aplica tag_origin, así que es la única que llega a la pose.
void UMW19BodyAnimInstance::MeasureTurnClip(FTurnClip& T) const
{
	T.TotalYaw.Reset();
	T.MainYaw.Reset();
	T.Total = 0.f;
	const FMW19BakedClip* C = T.Clip;
	if (!C || C->NumFrames == 0) return;
	const int32 NB = C->Bones.Num();
	const int32 TagTrack = C->Bones.IndexOfByKey(FName(TEXT("tag_origin")));
	const int32 MainTrack = C->Bones.IndexOfByKey(FName(TEXT("j_mainroot")));
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const int32 TagBone = Mesh ? Mesh->GetBoneIndex(TEXT("tag_origin")) : INDEX_NONE;
	FQuat TagParent = FQuat::Identity, TagRef = FQuat::Identity, MainRef = FQuat::Identity;
	if (RefPose.IsValidIndex(TagBone))
	{
		TagRef = RefPose[TagBone].GetRotation();
		for (int32 B = Parents[TagBone]; B >= 0; B = Parents[B]) TagParent = RefPose[B].GetRotation() * TagParent;
	}
	if (RefPose.IsValidIndex(MainRootBone)) MainRef = RefPose[MainRootBone].GetRotation();
	auto Yaw = [](const FQuat& D) { const FVector V = D.RotateVector(FVector::ForwardVector); return FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X)); };
	FQuat Q0T = FQuat::Identity, Q0M = FQuat::Identity;
	float PrevT = 0.f, PrevM = 0.f, AccT = 0.f, AccM = 0.f;
	for (int32 F = 0; F < C->NumFrames; ++F)
	{
		const FQuat Tag = TagTrack != INDEX_NONE ? C->Key(F, TagTrack).GetRotation() : TagRef;
		const FQuat Main = MainTrack != INDEX_NONE ? C->Key(F, MainTrack).GetRotation() : MainRef;
		const FQuat QT = TagParent * Tag * Main;
		const FQuat QM = TagParent * TagRef * Main;
		if (F == 0) { Q0T = QT; Q0M = QM; }
		const float YT = Yaw(QT * Q0T.Inverse()), YM = Yaw(QM * Q0M.Inverse());
		AccT += FRotator::NormalizeAxis(YT - PrevT);
		AccM += FRotator::NormalizeAxis(YM - PrevM);
		PrevT = YT;
		PrevM = YM;
		T.TotalYaw.Add(AccT);
		T.MainYaw.Add(AccM);
	}
	T.Total = T.TotalYaw.Last();
}

void UMW19BodyAnimInstance::InitTurnClips()
{
	// Prioridad iw9_ -> iw8_ -> sdr_. En la librería no hay giro de rifle en iw9_mp_ ni iw8_mp_: los de MWIII son de cuerpo a
	// cuerpo (iw9_mp_me_*) y quedan de último recurso (solo se aplica la mitad de abajo, igual que los demás).
	static const TCHAR* StanceNames[2] = { TEXT("stand"), TEXT("crouch") };
	static const TCHAR* SideNames[2] = { TEXT("l"), TEXT("r") };
	for (int32 St = 0; St < 2; ++St)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FTurnClip& T = TurnClips[St][Side];
			T = FTurnClip();
			const TCHAR* P = StanceNames[St];
			const TCHAR* D = SideNames[Side];
			T.Clip = FindClip({ FString::Printf(TEXT("iw9_mp_%s_turn_%s_90"), P, D), FString::Printf(TEXT("iw8_mp_%s_turn_%s_90"), P, D),
				FString::Printf(TEXT("sdr_mp_%s_turn_%s_90"), P, D), FString::Printf(TEXT("iw9_mp_me_%s_turn_%s_90"), P, D) });
			MeasureTurnClip(T);
		}
		// Índice 1 = el que gira a la derecha (+): se ordena por lo medido, no por el nombre.
		if (TurnClips[St][0].Total > 0.f && TurnClips[St][1].Total < 0.f) Swap(TurnClips[St][0], TurnClips[St][1]);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FTurnClip& T = TurnClips[St][Side];
			UE_LOG(LogKeeper, Display, TEXT("[TURN] %s %s: %s %.2f s, giro %.1f grados (j_mainroot %.1f, tag_origin %.1f)"), StanceNames[St], Side == 0 ? TEXT("izq") : TEXT("der"),
				T.Clip ? *T.Clip->Name : TEXT("-"), T.Clip ? T.Clip->GetLength() : 0.f, T.Total, T.MainYaw.Num() ? T.MainYaw.Last() : 0.f,
				T.Total - (T.MainYaw.Num() ? T.MainYaw.Last() : 0.f));
		}
	}
	for (int32 D = 0; D < 3; ++D)
	{
		if (SlideClips[D]) UE_LOG(LogKeeper, Display, TEXT("[TURN] slide %d: %s %.2f s"), 7 + D, *SlideClips[D]->Name, SlideClips[D]->GetLength());
	}
}

void UMW19BodyAnimInstance::UpdateTurnInPlace(float Dt, bool bCanTurn, float ActorYaw, int32 StanceIndex)
{
	const float Threshold = FMath::Clamp(CVarTurnThreshold.GetValueOnGameThread(), 5.f, 170.f);
	const float MaxOff = FMath::Clamp(CVarTurnMaxOffset.GetValueOnGameThread(), Threshold + 5.f, 175.f);
	if (!bFeetYawInit)
	{
		FeetYaw = ActorYaw;
		bFeetYawInit = true;
	}
	if (Turn && !bTurnEnding)
	{
		TurnTime += Dt * FMath::Max(CVarTurnRate.GetValueOnGameThread(), 0.1f);
		const float Len = Turn->Clip->GetLength();
		// Los pies siguen la curva de giro del clip, escalada a lo que faltaba al empezar (terminan alineados con la cámara).
		const float Frac = FMath::Abs(Turn->Total) > 1.f ? FMath::Clamp(Turn->Sample(Turn->TotalYaw, TurnTime) / Turn->Total, 0.f, 1.f)
			: FMath::Clamp(TurnTime / FMath::Max(Len, 0.01f), 0.f, 1.f);
		if (bCanTurn) FeetYaw = TurnStartFeetYaw + Frac * TurnAmount;
		if (TurnTime >= Len || !bCanTurn) bTurnEnding = true;
	}
	if (!bCanTurn)
	{
		// Caminando, en el aire, cuerpo a tierra o deslizando: los pies vuelven con el cuerpo (como al arrancar a caminar).
		FeetYaw = ActorYaw - FRotator::NormalizeAxis(ActorYaw - FeetYaw) * FMath::Exp(-Dt * 10.f);
	}
	float Off = FRotator::NormalizeAxis(ActorYaw - FeetYaw);
	if (FMath::Abs(Off) > MaxOff)
	{
		Off = FMath::Sign(Off) * MaxOff;
		FeetYaw = ActorYaw - Off;
	}
	if (bCanTurn && (!Turn || bTurnEnding) && FMath::Abs(Off) >= Threshold)
	{
		const FTurnClip& C = TurnClips[FMath::Clamp(StanceIndex, 0, 1)][Off > 0.f ? 1 : 0];
		if (C.Clip)
		{
			Turn = &C;
			TurnTime = 0.f;
			bTurnEnding = false;
			TurnStartFeetYaw = FeetYaw;
			TurnAmount = Off;
			if (CVarTurnLog.GetValueOnGameThread() != 0 || CVarTPAnimLog.GetValueOnGameThread() != 0)
			{
				UE_LOG(LogKeeper, Display, TEXT("[TURN] %s: gira %s (%.1f grados pies-cámara) -> %s"), *GetNameSafe(GetOwningActor()), Off > 0.f ? TEXT("a la derecha") : TEXT("a la izquierda"),
					Off, *C.Clip->Name);
			}
		}
	}
	TurnOffset = Off;
	const bool bTurnOn = Turn && !bTurnEnding;
	TurnW = FMath::FInterpConstantTo(TurnW, bTurnOn ? 1.f : 0.f, Dt, bTurnOn ? 1.f / 0.1f : 1.f / 0.2f);
	if (Turn && bTurnEnding && TurnW <= 0.f) Turn = nullptr;
	LockW = FMath::FInterpConstantTo(LockW, bCanTurn && !bTurnOn ? 1.f : 0.f, Dt, 1.f / 0.15f);
}

void UMW19BodyAnimInstance::TwistBone(int32 Bone, const FVector& UpCS, float Deg)
{
	if (!Pose.IsValidIndex(Bone) || FMath::Abs(Deg) < 0.001f) return;
	const FQuat Parent = GetComponentRotation(Parents[Bone]);
	const FQuat R(UpCS, FMath::DegreesToRadians(Deg));
	Pose[Bone].SetRotation((Parent.Inverse() * R * Parent * Pose[Bone].GetRotation()).GetNormalized());
}

float UMW19BodyAnimInstance::BoneYawCS(int32 Bone, const FVector& FwdCS) const
{
	// Yaw de un hueso respecto de FwdCS: el eje del hueso que en la referencia mira adelante, proyectado al piso.
	if (!Pose.IsValidIndex(Bone)) return 0.f;
	FQuat Ref = FQuat::Identity;
	for (int32 B = Bone; B >= 0; B = Parents[B]) Ref = RefPose[B].GetRotation() * Ref;
	const FVector Axis = Ref.Inverse().RotateVector(FwdCS);
	const FVector F = GetComponentRotation(Bone).RotateVector(Axis).GetSafeNormal2D();
	return FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(FwdCS, F).Z, FVector::DotProduct(FwdCS, F)));
}

void UMW19BodyAnimInstance::ClampChestYaw(const FVector& FwdCS, float Max)
{
	TPChestYawIn = TPChestYawOut = 0.f;
	if (SpineTwistBones[2] <= 0 || FwdCS.IsNearlyZero()) return;
	TPChestYawIn = TPChestYawOut = BoneYawCS(SpineTwistBones[2], FwdCS);
	if (Max < 0.f) return;
	TPChestYawOut = FMath::Clamp(TPChestYawIn, -Max, Max);
	const float Fix = TPChestYawIn - TPChestYawOut;
	if (FMath::Abs(Fix) < 0.01f) return;
	const float Sgn = FVector::CrossProduct(FwdCS, FQuat(FVector::UpVector, 0.1f).RotateVector(FwdCS)).Z > 0.f ? -1.f : 1.f;
	float Share[3];
	GetSpineYawShare(Share);
	for (int32 i = 0; i < 3; ++i) TwistBone(SpineTwistBones[i], FVector::UpVector, Sgn * Fix * Share[i]);
}

void UMW19BodyAnimInstance::ApplyTurnClip()
{
	if (!Turn || !Turn->Clip || TurnW <= 0.001f) return;
	const float W = TurnW * (1.f - StanceW[2]);
	const float T = FMath::Min(TurnTime, Turn->Clip->GetLength());
	// Solo de j_spineupper para abajo: el torso, los brazos y el arma siguen con la pose del idle/acciones.
	ApplyClip(Turn->Clip, T, W, false, false, true);
	// El giro de j_mainroot del clip se saca: la orientación de los pies la pone TurnOffset (ApplyFootLock).
	TwistBone(MainRootBone, FVector::UpVector, -Turn->Sample(Turn->MainYaw, T) * W);
}

void UMW19BodyAnimInstance::ApplyFootLock()
{
	if (!Pose.IsValidIndex(MainRootBone) || FMath::Abs(TurnOffset) < 0.01f) return;
	const FVector Up = FVector::UpVector;
	// 1. Todo el cuerpo girado alrededor del eje de la cápsula hasta donde apuntan los pies (anclados en el mundo).
	{
		const int32 P = Parents[MainRootBone];
		const FTransform ParentCS = P >= 0 ? GetComponentTransformCS(P) : FTransform::Identity;
		const FTransform MainCS = Pose[MainRootBone] * ParentCS;
		const FQuat R(Up, FMath::DegreesToRadians(-TurnOffset));
		const FTransform Rigid(R, TurnPivotCS - R.RotateVector(TurnPivotCS));
		Pose[MainRootBone] = (MainCS * Rigid).GetRelativeTransform(ParentCS);
	}
	// 2. Dónde quedan los pies (objetivo del IK) antes de girar la pelvis.
	FLegTargets Targets;
	CaptureLegTargets(Targets);
	// 3. La pelvis y la columna vuelven hacia la cámara (la parte de arriba del cuerpo queda alineada con el actor).
	const float PelvisShare = FMath::Clamp(CVarTurnPelvisShare.GetValueOnGameThread(), 0.f, 1.f);
	TwistBone(MainRootBone, Up, TurnOffset * PelvisShare);
	float SpineShare[3];
	GetSpineYawShare(SpineShare);
	for (int32 i = 0; i < 3; ++i) TwistBone(SpineTwistBones[i], Up, TurnOffset * (1.f - PelvisShare) * SpineShare[i]);
	// 4. IK de dos huesos: los tobillos vuelven a su lugar anclado y la rodilla se dobla hacia donde apunta el pie.
	SolveLegIK(Targets, LockW);
}

void UMW19BodyAnimInstance::CaptureLegTargets(FLegTargets& T) const
{
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32* L = LegBones[Side];
		if (L[0] <= 0 || L[1] <= 0 || L[2] <= 0) continue;
		T.Ankle[Side] = GetComponentTransformCS(L[2]);
		T.Knee[Side] = GetComponentTransformCS(L[1]).GetLocation();
		FVector F = L[3] > 0 ? GetComponentTransformCS(L[3]).GetLocation() - T.Ankle[Side].GetLocation() : FVector::ForwardVector;
		F.Z = 0.f;
		T.Fwd[Side] = F.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	}
}

// Corre las dos muñecas DeltaCS (espacio del componente) con IK de dos huesos; el codo se dobla hacia donde ya apuntaba.
void UMW19BodyAnimInstance::NudgeArms(const FVector& DeltaCS, float Weight)
{
	if (Weight <= 0.001f || DeltaCS.IsNearlyZero(0.001f)) return;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Sh = ArmBones[Side][0], El = ArmBones[Side][1], Wr = ArmBones[Side][2];
		if (Sh <= 0 || El <= 0 || Wr <= 0) continue;
		const FVector ShP = GetComponentTransformCS(Sh).GetLocation();
		const FVector ElP = GetComponentTransformCS(El).GetLocation();
		const FTransform WrT = GetComponentTransformCS(Wr);
		const FVector Pole = ElP + (ElP - (ShP + WrT.GetLocation()) * 0.5f).GetSafeNormal() * 30.f;
		FVector OutJoint, OutEnd;
		AnimationCore::SolveTwoBoneIK(ShP, ElP, WrT.GetLocation(), Pole, WrT.GetLocation() + DeltaCS * FMath::Min(Weight, 1.f), OutJoint, OutEnd, false, 1.0, 1.0);
		AimBone(Sh, El, OutJoint - ShP);
		AimBone(El, Wr, OutEnd - GetComponentTransformCS(El).GetLocation());
		Pose[Wr].SetRotation((GetComponentRotation(El).Inverse() * WrT.GetRotation()).GetNormalized());
	}
}

void UMW19BodyAnimInstance::SolveLegIK(const FLegTargets& T, float Weight)
{
	if (Weight <= 0.001f) return;
	const FTransform* LockAnkle = T.Ankle;
	const FVector* LockKnee = T.Knee;
	const FVector* LockFwd = T.Fwd;
	const float W = FMath::Min(Weight, 1.f);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Hip = LegBones[Side][0], Knee = LegBones[Side][1], Ankle = LegBones[Side][2];
		if (Hip <= 0 || Knee <= 0 || Ankle <= 0) continue;
		const FVector HipP = GetComponentTransformCS(Hip).GetLocation();
		const FVector KneeP = GetComponentTransformCS(Knee).GetLocation();
		const FTransform AnkleT = GetComponentTransformCS(Ankle);
		const FVector Effector = FMath::Lerp(AnkleT.GetLocation(), LockAnkle[Side].GetLocation(), W);
		const FVector Pole = LockKnee[Side] + LockFwd[Side] * 30.f;
		FVector OutJoint, OutEnd;
		AnimationCore::SolveTwoBoneIK(HipP, KneeP, AnkleT.GetLocation(), Pole, Effector, OutJoint, OutEnd, false, 1.0, 1.0);
		AimBone(Hip, Knee, OutJoint - HipP);
		AimBone(Knee, Ankle, OutEnd - GetComponentTransformCS(Knee).GetLocation());
		const FQuat Want = FQuat::Slerp(GetComponentRotation(Ankle), LockAnkle[Side].GetRotation(), W);
		Pose[Ankle].SetRotation((GetComponentRotation(Knee).Inverse() * Want).GetNormalized());
	}
}

bool UMW19BodyAnimInstance::UpdateFromSource()
{
	const UMW19BodyAnimInstance* Src = PoseSource.Get();
	if (!Src)
	{
		return false;
	}
	const TArray<FTransform>& SP = Src->GetPoseWithoutPitch();
	Pose = SP.Num() == RefPose.Num() ? SP : RefPose;
	// Giro en el sitio: la fuente giró la pose alrededor del eje del actor en SU espacio. Esta malla está corrida (FPBodyOffset),
	// así que el mismo giro alrededor de otro punto movería los pies: se corrige la traslación para que pivoteen en el mismo eje.
	const USkeletalMeshComponent* MyMesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	if (MyMesh && Owner && Pose.IsValidIndex(MainRootBone) && FMath::Abs(Src->TurnOffset) > 0.01f)
	{
		const FVector Pfp = MyMesh->GetComponentTransform().InverseTransformPosition(Owner->GetActorLocation());
		const FQuat R(FVector::UpVector, FMath::DegreesToRadians(-Src->TurnOffset));
		const FVector D0 = Pfp - Src->TurnPivotCS;
		FVector D = D0 - R.RotateVector(D0);
		D.Z = 0.f;
		Pose[MainRootBone].AddToTranslation(GetComponentRotation(Parents[MainRootBone]).Inverse().RotateVector(D));
		// En primera persona la pelvis vuelve alineada con la cámara (si no, con el cuerpo torcido entran en cámara las
		// cartucheras y el cinturón de la cadera) y la columna pierde su parte del giro; los pies siguen anclados por IK.
		const float PelvisBack = Src->TurnOffset * (1.f - FMath::Clamp(CVarTurnPelvisShare.GetValueOnGameThread(), 0.f, 1.f));
		FLegTargets Targets;
		CaptureLegTargets(Targets);
		// Tope del giro de las piernas en primera persona: mirando abajo al girar rápido, con 67,5° de desfase las piernas
		// quedaban de costado y el cinturón entraba en cuadro. Los pies se llevan (alrededor del eje del actor) hasta el tope.
		// La fuente giró el cuerpo entero alrededor del eje del actor (los pies anclados). La cintura está ~29 cm detrás del eje: con
		// 80° de giro quedaba al costado y debajo de la cámara. En primera persona la cadera vuelve a su lugar sin girar (detrás de
		// la cámara); los pies siguen anclados por el IK.
		FPHipSideInOut = FVector2D::ZeroVector;
		if (CVarFPTurnHipsStay.GetValueOnGameThread() != 0)
		{
			const FVector Hip = GetComponentTransformCS(MainRootBone).GetLocation();
			FVector P = Hip - Pfp;
			P.Z = 0.f;
			const FVector Unturned = R.Inverse().RotateVector(P);
			FPHipSideInOut = FVector2D(P.Size(), FVector::Dist(P, Unturned));
			Pose[MainRootBone].AddToTranslation(GetComponentRotation(Parents[MainRootBone]).Inverse().RotateVector(Unturned - P));
		}
		const float TurnMax = CVarFPTurnMax.GetValueOnGameThread();
		FPTurnIn = Src->TurnOffset;
		FPTurnOut = TurnMax >= 0.f ? FMath::Clamp(Src->TurnOffset, -TurnMax, TurnMax) : Src->TurnOffset;
		if (!FMath::IsNearlyEqual(FPTurnIn, FPTurnOut))
		{
			const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(FPTurnIn - FPTurnOut));
			const FVector Piv(Pfp.X, Pfp.Y, 0.f);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				Targets.Ankle[Side].SetLocation(Piv + Q.RotateVector(Targets.Ankle[Side].GetLocation() - Piv));
				Targets.Ankle[Side].SetRotation(Q * Targets.Ankle[Side].GetRotation());
				Targets.Knee[Side] = Piv + Q.RotateVector(Targets.Knee[Side] - Piv);
				Targets.Fwd[Side] = Q.RotateVector(Targets.Fwd[Side]);
			}
		}
		TwistBone(MainRootBone, FVector::UpVector, PelvisBack);
		float SpineShare[3];
		GetSpineYawShare(SpineShare);
		for (int32 i = 0; i < 3; ++i) TwistBone(SpineTwistBones[i], FVector::UpVector, -PelvisBack * SpineShare[i]);
		SolveLegIK(Targets, 1.f);
	}
	// Piernas inclinadas hacia atrás desde la cadera (cg_fpBodyPitchOffset): los tobillos se corren hacia atrás H·tan(ángulo) a la
	// misma altura y con la misma orientación (planta apoyada) y el IK de dos huesos dobla la rodilla hacia adelante.
	const float LegPitch = FMath::Clamp(CVarFPBodyPitchOffset.GetValueOnGameThread(), -30.f, 30.f);
	if (MyMesh && Owner && FMath::Abs(LegPitch) > 0.01f && !Src->IsPlayingDeath() && LegBones[0][2] > 0 && LegBones[1][2] > 0)
	{
		const FTransform& CT = MyMesh->GetComponentTransform();
		const FVector FwdCS = FQuat(FVector::UpVector, FMath::DegreesToRadians(-FPTurnOut))
			.RotateVector(CT.InverseTransformVectorNoScale(Owner->GetActorForwardVector())).GetSafeNormal2D();
		FLegTargets Targets;
		CaptureLegTargets(Targets);
		const float Tan = FMath::Tan(FMath::DegreesToRadians(LegPitch));
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float H = GetComponentTransformCS(LegBones[Side][0]).GetLocation().Z - Targets.Ankle[Side].GetLocation().Z;
			const FVector Back = -FwdCS * FMath::Max(H, 0.f) * Tan;
			Targets.Ankle[Side].AddToTranslation(Back);
			Targets.Knee[Side] += Back * 0.5f;
		}
		SolveLegIK(Targets, 1.f);
		// Si la pierna no llega (estirada), la pelvis baja lo que falta para que el pie siga apoyado.
		float Short = 0.f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Short = FMath::Max(Short, GetComponentTransformCS(LegBones[Side][2]).GetLocation().Z - Targets.Ankle[Side].GetLocation().Z);
		}
		if (Short > 0.05f && Pose.IsValidIndex(MainRootBone))
		{
			Pose[MainRootBone].AddToTranslation(GetComponentRotation(Parents[MainRootBone]).Inverse().RotateVector(FVector(0.f, 0.f, -Short)));
			SolveLegIK(Targets, 1.f);
		}
	}
	// Tope del giro lateral del pecho respecto de la cámara (los strafe giran el torso): se reparte en la columna.
	FPChestYawIn = FPChestYawOut = FPPelvisYawIn = FPPelvisYawOut = 0.f;
	if (MyMesh && Owner && ArchSpine4 > 0)
	{
		const FTransform& CT = MyMesh->GetComponentTransform();
		const FVector FwdCS = CT.InverseTransformVectorNoScale(Owner->GetActorForwardVector()).GetSafeNormal2D();
		// Yaw de un hueso respecto de la cámara: el eje del hueso que en la referencia mira adelante (la referencia mira hacia donde
		// mira el actor), proyectado al piso.
		auto BoneYaw = [&](int32 Bone)
		{
			FQuat Ref = FQuat::Identity;
			for (int32 B = Bone; B >= 0; B = Parents[B]) Ref = RefPose[B].GetRotation() * Ref;
			const FVector Axis = Ref.Inverse().RotateVector(FwdCS);
			const FVector F = GetComponentRotation(Bone).RotateVector(Axis).GetSafeNormal2D();
			return FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(FwdCS, F).Z, FVector::DotProduct(FwdCS, F)));
		};
		// Pelvis: el clip de giro en el sitio y los strafe la giran por fuera de TurnOffset (mirando abajo entraban de costado el
		// cinturón y las cartucheras). Se gira j_mainroot (con las piernas) hasta el tope; los pies patinan, solo en esta malla.
		const float PelvisMax = CVarFPPelvisYawMax.GetValueOnGameThread();
		if (MainRootBone > 0)
		{
			FPPelvisYawIn = FPPelvisYawOut = BoneYaw(MainRootBone);
			if (PelvisMax >= 0.f)
			{
				FPPelvisYawOut = FMath::Clamp(FPPelvisYawIn, -PelvisMax, PelvisMax);
				if (FMath::Abs(FPPelvisYawIn - FPPelvisYawOut) > 0.01f) TwistBone(MainRootBone, FVector::UpVector, -(FPPelvisYawIn - FPPelvisYawOut));
			}
		}
		FPChestYawIn = BoneYaw(ArchSpine4);
		const float YawMax = CVarFPTorsoYawMax.GetValueOnGameThread();
		FPChestYawOut = YawMax >= 0.f ? FMath::Clamp(FPChestYawIn, -YawMax, YawMax) : FPChestYawIn;
		const float Fix = FPChestYawIn - FPChestYawOut;
		if (FMath::Abs(Fix) > 0.01f)
		{
			// TwistBone gira con la regla de la mano derecha alrededor de Z: un yaw positivo (hacia la derecha en este cálculo) se
			// corrige con un giro negativo.
			const float Sgn = FVector::CrossProduct(FwdCS, FQuat(FVector::UpVector, 0.1f).RotateVector(FwdCS)).Z > 0.f ? -1.f : 1.f;
			float Share[3];
			GetSpineYawShare(Share);
			for (int32 i = 0; i < 3; ++i) TwistBone(SpineTwistBones[i], FVector::UpVector, Sgn * Fix * Share[i]);
		}
	}
	// Truco de IW: columna de arriba, cuello y brazos arqueados hacia atrás (la sombra y los reflejos los da la otra malla, entera).
	ApplyFPArch();
	GetProxyOnGameThread<FMW19BodyAnimInstanceProxy>().Pose = Pose;
	LogFeet(GetDeltaSeconds());
	return true;
}

void UMW19BodyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Asset) return;
	const FReferenceSkeleton& R = Asset->GetRefSkeleton();
	if (!bInitialized || RefPose.Num() != R.GetNum())
	{
		if (!Character) Character = Cast<AMW19Character>(GetOwningActor());
		RefPose = R.GetRefBonePose();
		Parents.SetNum(R.GetNum());
		FingerBones.Reset();
		UpperBody.Init(false, R.GetNum());
		const int32 UpperRoot = R.FindBoneIndex(TEXT("j_spineupper"));
		for (int32 i = 0; i < R.GetNum(); ++i)
		{
			Parents[i] = R.GetParentIndex(i);
			if (IsFingerBone(R.GetBoneName(i).ToString())) FingerBones.Add(R.GetBoneName(i));
			// Los padres van antes que los hijos en la referencia: alcanza con mirar al padre.
			UpperBody[i] = i == UpperRoot || (Parents[i] >= 0 && UpperBody[Parents[i]]);
		}
		ArchSpineUpper = R.FindBoneIndex(TEXT("j_spineupper"));
		ArchSpineLower = R.FindBoneIndex(TEXT("j_spinelower"));
		ArchSpine4 = R.FindBoneIndex(TEXT("j_spine4"));
		ArchNeck = R.FindBoneIndex(TEXT("j_neck"));
		ArchHelpers.Reset();
		auto IsUnder = [this](int32 I, int32 Anc) { for (int32 B = I; B >= 0; B = Parents[B]) { if (B == Anc) return true; } return false; };
		for (const TCHAR* H : { TEXT("j_proc_spineupperlift"), TEXT("j_proc_dummy_spinelift"), TEXT("j_sling_clavicle") })
		{
			const int32 I = R.FindBoneIndex(H);
			if (I > 0 && ArchSpine4 > 0 && !IsUnder(I, ArchSpine4)) ArchHelpers.Add(I);
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* Sfx = Side == 0 ? TEXT("le") : TEXT("ri");
			ArmBones[Side][0] = R.FindBoneIndex(*FString::Printf(TEXT("j_shoulder_%s"), Sfx));
			ArmBones[Side][1] = R.FindBoneIndex(*FString::Printf(TEXT("j_elbow_%s"), Sfx));
			ArmBones[Side][2] = R.FindBoneIndex(*FString::Printf(TEXT("j_wrist_%s"), Sfx));
			ClavBones[Side] = R.FindBoneIndex(*FString::Printf(TEXT("j_clavicle_%s"), Sfx));
		}
		if (PoseSource.IsValid())
		{
			UE_LOG(LogKeeper, Display, TEXT("[FPBODY] arco: spineupper %d spine4 %d neck %d, %d ayudantes, brazos (%d %d %d) (%d %d %d)"), ArchSpineUpper, ArchSpine4, ArchNeck,
				ArchHelpers.Num(), ArmBones[0][0], ArmBones[0][1], ArmBones[0][2], ArmBones[1][0], ArmBones[1][1], ArmBones[1][2]);
		}
		MainRootBone = R.FindBoneIndex(TEXT("j_mainroot"));
		BodyGun = R.FindBoneIndex(TEXT("j_gun"));
		BodyHead = R.FindBoneIndex(TEXT("j_head"));
		VM = FVMRig();
		VMSet = nullptr;
		VMSetTried = nullptr;
		SpineTwistBones[0] = R.FindBoneIndex(TEXT("j_spinelower"));
		SpineTwistBones[1] = R.FindBoneIndex(TEXT("j_spineupper"));
		SpineTwistBones[2] = R.FindBoneIndex(TEXT("j_spine4"));
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* Sfx = Side == 0 ? TEXT("le") : TEXT("ri");
			LegBones[Side][0] = R.FindBoneIndex(*FString::Printf(TEXT("j_hip_%s"), Sfx));
			LegBones[Side][1] = R.FindBoneIndex(*FString::Printf(TEXT("j_knee_%s"), Sfx));
			LegBones[Side][2] = R.FindBoneIndex(*FString::Printf(TEXT("j_ankle_%s"), Sfx));
			LegBones[Side][3] = R.FindBoneIndex(*FString::Printf(TEXT("j_ball_%s"), Sfx));
		}
		BoneMaps.Reset();
		if (!PoseSource.IsValid())
		{
			InitClips();
		}
		bInitialized = true;
	}
	if (UpdateFromSource())
	{
		return;
	}
	Pose = RefPose;
	const float Dt = FMath::Max(DeltaSeconds, 0.f);

	// --- Entradas ---
	FMW19TPAnimState S;
	FVector Vel = FVector::ZeroVector;
	bool bFalling = false;
	float Pitch = 0.f;
	if (Character && !bStaticIdle)
	{
		S = Character->GetTPAnimState();
		Vel = Character->GetVelocity();
		bFalling = Character->GetMovementComponent() && Character->GetMovementComponent()->IsFalling();
		// Local: la rotación de control (GetBaseAimRotation toma la vista de la cámara activa, que con una cámara de depuración o de
		// muerte no es la mira). Los demás: el pitch replicado.
		Pitch = FRotator::NormalizeAxis(Character->IsLocallyControlled() && Character->GetController() ? Character->GetControlRotation().Pitch : Character->GetBaseAimRotation().Pitch);
	}
	else if (bStaticIdle && GetOwningActor())
	{
		S = DebugState;
		Vel = GetOwningActor()->GetActorTransform().TransformVectorNoScale(DebugVelocity);
		bFalling = bDebugFalling;
	}
	const FTransform& CT = Mesh->GetComponentTransform();
	FVector VelCS = CT.InverseTransformVectorNoScale(Vel);
	VelCS.Z = 0.f;
	const FVector FwdCS = CT.InverseTransformVectorNoScale(GetOwningActor() ? GetOwningActor()->GetActorForwardVector() : FVector::ForwardVector).GetSafeNormal2D();
	const float Speed = VelCS.Size();
	// Input de movimiento (aceleración del CharacterMovement; los demás lo reciben en el estado replicado).
	FVector AccelCS = FVector::ZeroVector;
	if (Character && !bStaticIdle && Character->GetCharacterMovement())
	{
		if (Character->IsLocallyControlled() || Character->HasAuthority())
		{
			AccelCS = CT.InverseTransformVectorNoScale(Character->GetCharacterMovement()->GetCurrentAcceleration());
		}
		else if (S.InputDir > 0)
		{
			AccelCS = CT.InverseTransformVectorNoScale(Character->GetActorRotation().RotateVector(FRotator(0.f, (S.InputDir - 1) * 5.625f, 0.f).Vector()));
		}
		AccelCS.Z = 0.f;
	}
	const bool bDirInput = CVarTPDirFromInput.GetValueOnGameThread() != 0 && !bFalling && AccelCS.SizeSquared() > 0.01f; // (el remoto trae un vector unitario)
	if (bDirInput)
	{
		// Con input, la dirección es la pedida: al invertir la marcha (W -> S) la velocidad pasa por cero y su dirección giraba
		// recién cuando la física terminaba de frenar. Se gira con velocidad angular fija (180° en cg_tpDirBlend s).
		const FVector A = AccelCS.GetSafeNormal();
		const FVector Rel(FVector::DotProduct(FwdCS, A), FVector::CrossProduct(FwdCS, A).Z, 0.f);
		const float Cur = FMath::RadiansToDegrees(FMath::Atan2(SmoothedDir.Y, SmoothedDir.X));
		const float Tgt = FMath::RadiansToDegrees(FMath::Atan2(Rel.Y, Rel.X));
		const float MaxStep = 180.f / FMath::Max(CVarTPDirBlend.GetValueOnGameThread(), 0.01f) * Dt;
		const float New = FMath::DegreesToRadians(Cur + FMath::Clamp(FRotator::NormalizeAxis(Tgt - Cur), -MaxStep, MaxStep));
		SmoothedDir = FVector(FMath::Cos(New), FMath::Sin(New), 0.f);
		RawDir = Rel.GetSafeNormal2D();
	}
	else if (Speed > 20.f)
	{
		// Dirección relativa a donde mira el cuerpo: X adelante, Y derecha.
		const FVector V = VelCS / Speed;
		const FVector Rel(FVector::DotProduct(FwdCS, V), FVector::CrossProduct(FwdCS, V).Z, 0.f);
		SmoothedDir = FMath::Lerp(SmoothedDir, Rel, 1.f - FMath::Exp(-Dt * 12.f)).GetSafeNormal2D();
		if (SmoothedDir.IsNearlyZero()) SmoothedDir = Rel;
		RawDir = Rel.GetSafeNormal2D();
	}
	// Mientras la velocidad todavía no va hacia donde se pide (cambio de sentido), el andar no baja: si no, las piernas pasaban
	// por quieto en medio de la vuelta.
	float SpeedTarget = Speed;
	if (bDirInput && FVector::DotProduct(VelCS, AccelCS.GetSafeNormal()) < Speed * 0.9f) DirHoldTimer = 0.35f;
	else DirHoldTimer = bDirInput ? FMath::Max(DirHoldTimer - Dt, 0.f) : 0.f;
	if (DirHoldTimer > 0.f)
	{
		SpeedTarget = FMath::Max(Speed, SmoothedSpeed);
	}
	// Aterrizó sin input (saltó con W y la soltó al caer): la inercia que queda no mueve las piernas. Se sostiene en 0 hasta que
	// vuelva el input o el cuerpo frene (cg_tpLandNoInput).
	if (bLandNoInputHold && (bFalling || bDirInput || Speed < 20.f))
	{
		bLandNoInputHold = false;
	}
	if (bLandNoInputHold)
	{
		SpeedTarget = 0.f;
		SmoothedSpeed = 0.f;
	}
	SmoothedSpeed = FMath::FInterpTo(SmoothedSpeed, bFalling ? SmoothedSpeed : SpeedTarget, Dt, 10.f);
	if (CVarTPDirLog.GetValueOnGameThread() != 0 && Character && Character->IsLocalHuman() == (CVarTPDirLog.GetValueOnGameThread() == 1))
	{
		const FVector LV(FVector::DotProduct(FwdCS, VelCS), FVector::CrossProduct(FwdCS, VelCS).Z, 0.f);
		UE_LOG(LogKeeper, Display, TEXT("[TPDIR] %s: vel (%.0f %.0f) input %d dir %.0f° vel suav %.0f"), *GetNameSafe(GetOwningActor()), LV.X, LV.Y, bDirInput ? 1 : 0,
			FMath::RadiansToDegrees(FMath::Atan2(SmoothedDir.Y, SmoothedDir.X)), SmoothedSpeed);
	}
	UpdateDirWeights(Dt);
	ADSAlpha = FMath::FInterpConstantTo(ADSAlpha, S.bAiming ? 1.f : 0.f, Dt, 1.f / 0.2f);
	SprintAlpha = FMath::FInterpConstantTo(SprintAlpha, S.bSprinting && Speed > 100.f && S.Stance == EMW19TPStance::Stand ? 1.f : 0.f, Dt, 1.f / 0.2f);
	SmoothedPitch = FMath::FInterpTo(SmoothedPitch, FMath::Clamp(Pitch, -80.f, 80.f), Dt, 20.f);

	// --- Postura: de pie / agachado / cuerpo a tierra, fundidas (tirarse o levantarse del piso tarda más) ---
	const int32 TargetStance = FMath::Clamp((int32)S.Stance, 0, 2);
	const float StanceRate = 1.f / ((TargetStance == 2 || StanceW[2] > 0.01f) ? 0.45f : 0.22f);
	float SumStance = 0.f;
	for (int32 i = 0; i < 3; ++i)
	{
		StanceW[i] = FMath::FInterpConstantTo(StanceW[i], i == TargetStance ? 1.f : 0.f, Dt, StanceRate);
		SumStance += StanceW[i];
	}
	for (int32 i = 0; i < 3; ++i) StanceW[i] = SumStance > 0.f ? StanceW[i] / SumStance : (i == 0 ? 1.f : 0.f);

	// --- Locomoción de cada postura con peso, mezclada ---
	UpdateIdleLife(S, Dt, Speed, bFalling);
	ChestSway = FQuat::Identity;
	float AccW = 0.f;
	for (int32 i = 0; i < 3; ++i)
	{
		const float W = StanceW[i];
		if (W <= 0.001f) continue;
		// Si una postura no tiene clips, usa la de pie (mejor eso que la pose en T).
		FStanceSet& Set = (Stances[i].Idle || Stances[i].NumGaits > 0) ? Stances[i] : Stances[0];
		Pose = RefPose;
		ApplyStance(Set, Dt, &Set == &Stances[0] ? SprintAlpha : -1.f, !bFalling);
		ChestSway = FQuat::Slerp(FQuat::Identity, Set.ChestSway, W) * ChestSway;
		if (AccW <= 0.f)
		{
			StanceAcc = Pose;
		}
		else
		{
			const float A = W / (AccW + W);
			for (int32 b = 0; b < Pose.Num(); ++b) StanceAcc[b].BlendWith(Pose[b], A);
		}
		AccW += W;
	}
	if (AccW > 0.f) Pose = StanceAcc;

	// --- Slide: pierna de adelante estirada (el clip manda sobre todo el cuerpo; acciones y ADS van encima) ---
	const bool bSlideOn = S.bSliding && CVarSlideBody.GetValueOnGameThread() != 0;
	if (bSlideOn && SlideW <= 0.001f)
	{
		SlideTime = 0.f;
		SlideDir = SmoothedDir.Y < -0.38f ? 0 : (SmoothedDir.Y > 0.38f ? 2 : 1);
	}
	SlideW = FMath::FInterpConstantTo(SlideW, bSlideOn ? 1.f : 0.f, Dt, bSlideOn ? 1.f / 0.1f : 1.f / 0.2f);
	if (SlideW > 0.001f)
	{
		SlideTime += Dt;
		if (const FMW19BakedClip* SC = SlideClips[SlideDir] ? SlideClips[SlideDir] : SlideClips[1])
		{
			ApplyClip(SC, FMath::Min(SlideTime, SC->GetLength()), SlideW * (1.f - StanceW[2]));
		}
	}

	// --- Giro en el sitio: quieto en el piso, los pies anclados; pasado el umbral, clip de giro ---
	{
		const AActor* Owner = GetOwningActor();
		const bool bCanTurn = CVarTurnInPlace.GetValueOnGameThread() != 0 && Owner && !bFalling && Speed < 20.f && SmoothedSpeed < 40.f
			&& TargetStance != 2 && StanceW[2] < 0.05f && !S.bSliding && SlideW <= 0.001f && !Death.Clip;
		TurnPivotCS = Owner ? CT.InverseTransformPosition(Owner->GetActorLocation()) : FVector::ZeroVector;
		UpdateTurnInPlace(Dt, bCanTurn, Owner ? Owner->GetActorRotation().Yaw : 0.f, StanceW[1] > 0.5f ? 1 : 0);
		ApplyTurnClip();
	}

	// --- Salto: despegue -> aire (bucle) -> aterrizaje ---
	if (bFalling && !bWasFalling)
	{
		AirTime = 0.f;
		bJumped = Vel.Z > 50.f || bStaticIdle; // el maniquí (cg_dummyAir) siempre despega
		// Dirección del salto: la del movimiento si venía corriendo, si no el salto quieto.
		if (SmoothedSpeed > 150.f)
		{
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(SmoothedDir.Y, SmoothedDir.X));
			AirDir = FMath::RoundToInt(FMath::Fmod(Angle + 360.f, 360.f) / 45.f) % 8;
		}
		else
		{
			AirDir = 8;
		}
		Land = FLayer();
	}
	if (!bFalling && bWasFalling && AirTime > 0.12f)
	{
		Land = FLayer();
		// Sin input al tocar el piso: aterrizaje quieto y sin locomoción (antes el aterrizaje del jog traía pasos de salida y,
		// al cortarse, la locomoción de 8 direcciones arrancaba con la velocidad que quedaba de la caída).
		const bool bNoInputLand = CVarTPLandNoInput.GetValueOnGameThread() != 0 && AccelCS.SizeSquared() <= 0.01f && !bStaticIdle;
		if (bNoInputLand)
		{
			bLandNoInputHold = true;
			SmoothedSpeed = 0.f;
			DirHoldTimer = 0.f;
		}
		Land.Clip = (bNoInputLand && JumpLand[8]) ? JumpLand[8] : (JumpLand[AirDir] ? JumpLand[AirDir] : JumpLand[8]);
		Land.FadeIn = 0.04f;
		Land.FadeOut = 0.25f;
		if (Land.Clip && CVarTPAnimLog.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: aterriza (%s) tras %.2f s en el aire"), *GetNameSafe(GetOwningActor()), *Land.Clip->Name, AirTime);
		}
	}
	bWasFalling = bFalling;
	if (bFalling) AirTime += Dt;
	AirW = FMath::FInterpConstantTo(AirW, bFalling && StanceW[2] < 0.5f ? 1.f : 0.f, Dt, bFalling ? 1.f / 0.1f : 1.f / 0.06f);
	// Aterrizaje DEBAJO del aire (2026-12-07): antes iba encima con peso fundido de entrada (0,04 s) x (1 - AirW), y en los 3
	// cuadros en que el aire se iba se veía 16-31 % de la locomoción de 8 direcciones (las piernas corriendo un instante antes
	// del aterrizaje). Ahora el clip de aterrizaje entra entero debajo y el aire se funde encima: aire -> aterrizaje directo, y
	// la locomoción vuelve recién con la salida del aterrizaje (cg_tpLandOrder 0 = antes).
	const bool bLandUnder = CVarTPLandOrder.GetValueOnGameThread() != 0;
	float LandWApplied = 0.f;
	auto ApplyLand = [&]()
	{
		if (!Land.Clip) return;
		Land.Time += Dt;
		const float Len = Land.Clip->GetLength();
		// Corriendo, el aterrizaje del jog trae pasos de salida (1,4 s): se corta a los 0,35 s y vuelve la locomoción.
		const float End = SmoothedSpeed > 100.f ? FMath::Min(Len, 0.35f + Land.FadeOut) : Len;
		if (Land.Time >= End)
		{
			Land = FLayer();
			return;
		}
		const float Out = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((End - Land.Time) / Land.FadeOut, 0.f, 1.f));
		if (bLandUnder)
		{
			LandWApplied = Out * (1.f - StanceW[2]);
			ApplyClip(Land.Clip, Land.Time, LandWApplied);
		}
		else
		{
			const float In = FMath::Clamp(Land.Time / Land.FadeIn, 0.f, 1.f);
			LandWApplied = FMath::Min(In, Out) * (1.f - StanceW[2]) * (1.f - AirW);
			ApplyClip(Land.Clip, Land.Time, LandWApplied);
		}
	};
	if (bLandUnder) ApplyLand();
	if (AirW > 0.001f)
	{
		const FMW19BakedClip* Takeoff = bJumped ? (JumpTakeoff[AirDir] ? JumpTakeoff[AirDir] : JumpTakeoff[8]) : nullptr;
		const FMW19BakedClip* Air = JumpAir[AirDir] ? JumpAir[AirDir] : JumpAir[8];
		const float TakeoffLen = Takeoff ? Takeoff->GetLength() : 0.f;
		if (Takeoff && AirTime < TakeoffLen)
		{
			ApplyClip(Takeoff, AirTime, AirW);
		}
		else if (Air)
		{
			const float L = FMath::Max(Air->GetLength(), 0.1f);
			ApplyClip(Air, FMath::Fmod(AirTime - TakeoffLen, L), AirW);
		}
	}
	if (!bLandUnder) ApplyLand();
	// cg_tpLandLog 1: fracción de la locomoción que queda a la vista mientras aterriza (las dos capas encima de ella).
	if (CVarTPLandLog.GetValueOnGameThread() != 0 && (Land.Clip || AirW > 0.001f || bLandNoInputHold) && !bFalling && Character && Character->IsLocalHuman())
	{
		// "piernas en marcha" = lo visible x cuánto se mueven (la locomoción con velocidad suavizada < 80 es casi el idle).
		const float Visible = (1.f - AirW) * (1.f - LandWApplied);
		UE_LOG(LogKeeper, Display, TEXT("[TPLAND] %s t %.3f aire %.2f aterrizaje %.2f locomoción visible %.2f piernas en marcha %.2f vel %.0f vel loco %.0f input %d clip %s orden %s"),
			PoseSource.IsValid() ? TEXT("FP") : TEXT("TP"), Land.Time, AirW, LandWApplied, Visible, Visible * FMath::Clamp(SmoothedSpeed / 80.f, 0.f, 1.f), Speed, SmoothedSpeed,
			AccelCS.SizeSquared() > 0.01f ? 1 : 0, Land.Clip ? *Land.Clip->Name : TEXT("-"), bLandUnder ? TEXT("debajo") : TEXT("encima"));
	}

	// --- ADS (aditivo del arma) ---
	const FString Key = GetWeaponKey();
	if (Key != LastWeaponKey)
	{
		LastWeaponKey = Key;
	}
	// Mitad de arriba desde los clips vm_ del arma equipada (si el arma tiene juego de animaciones de brazos).
	{
		const UWeaponReceiverDataAsset* WD = Character && !bStaticIdle ? Character->GetActiveWeaponData() : nullptr;
		const UWeaponAnimSet* Want = CVarTPUpperVM.GetValueOnGameThread() != 0 && WD ? WD->ArmsAnimSet.Get() : nullptr;
		if (Want != VMSetTried)
		{
			VMSetTried = Want;
			if (!Want || !SetupVM(Want)) VMSet = nullptr;
		}
	}
	if (!VMSet)
	{
		const FMW19BakedClip* AdsAdd = FindClip({ FString::Printf(TEXT("iw9_mp_addoff_ar_%s_ads"), *Key), TEXT("iw9_mp_addoff_ar_mike4_ads") }, true);
		ApplyAdditive(AdsAdd, ADSAlpha * (1.f - SprintAlpha));
	}

	// --- Acciones replicadas ---
	if (S.ActionSeq != LastActionSeq)
	{
		LastActionSeq = S.ActionSeq;
		if (S.Action == EMW19TPAction::Melee)
		{
			StartMelee(S);
			if (Character && !Character->OwnsAmmoState()) Character->PlayRemoteMeleeSwing(); // el que pega (o el bot, en el servidor) lo hace sonar él
		}
		else if (S.Action == EMW19TPAction::EquipPrepare || S.Action == EMW19TPAction::EquipThrow || S.Action == EMW19TPAction::EquipCancel)
		{
			StartEquip(S);
			for (const EMW19EquipmentSlot Slot : { EMW19EquipmentSlot::Lethal, EMW19EquipmentSlot::Tactical })
			{
				UMW19EquipmentDataAsset* D = Character && !Character->OwnsAmmoState() ? Character->GetEquipment(Slot) : nullptr;
				if (D && (uint8)D->Kind == S.ActionVariant) Character->PlayRemoteEquipment(S.Action == EMW19TPAction::EquipPrepare ? EMW19EquipPhase::In : S.Action == EMW19TPAction::EquipThrow ? EMW19EquipPhase::Throw : EMW19EquipPhase::Cancel, D);
			}
		}
		else StartAction(S.Action, Key);
	}
	const bool bNewShot = S.FireCount != LastFireCount;
	LastFireCount = S.FireCount;
	// Disparar o apuntar corta el inspect (igual que en los brazos): salta al final del clip y sale con su fundido.
	if (CurrentAction == EMW19TPAction::Inspect && Action.Clip && (bNewShot || S.bAiming))
	{
		Action.Time = FMath::Max(Action.Time, Action.Clip->GetLength() - Action.FadeOut);
		CurrentAction = EMW19TPAction::None;
	}
	if (bNewShot && (!Action.Clip || CurrentAction == EMW19TPAction::None))
	{
		StartFire(S.bAiming, Key);
	}
	auto TickLayer = [Dt](FLayer& L)
	{
		if (!L.Clip) return;
		L.Time += Dt * L.Rate;
		const float Len = L.Clip->GetLength();
		if (L.bHoldEnd && L.Time >= Len)
		{
			// Bajar el arma: queda en el último cuadro hasta que entra subir (tope HoldMax, después se funde en 0,2 s).
			const float Over = L.Time - Len;
			if (Over >= L.HoldMax + 0.2f) { L = FLayer(); return; }
			L.Weight = 1.f - FMath::Clamp((Over - L.HoldMax) / 0.2f, 0.f, 1.f);
			return;
		}
		if (L.Time >= Len) { L = FLayer(); return; }
		const float In = L.FadeIn > 0.f ? FMath::Clamp(L.Time / L.FadeIn, 0.f, 1.f) : 1.f;
		const float Out = L.FadeOut > 0.f && !L.bHoldEnd ? FMath::Clamp((Len - L.Time) / L.FadeOut, 0.f, 1.f) : 1.f;
		L.Weight = FMath::Min(In, Out);
		if (L.Kill >= 0.f)
		{
			L.Kill -= Dt / 0.1f;
			if (L.Kill <= 0.f) { L = FLayer(); return; }
			L.Weight *= L.Kill;
		}
	};
	TickLayer(Action);
	if (!Action.Clip) CurrentAction = EMW19TPAction::None;
	UpdateEquipItem();
	const bool bMeleeAction = CurrentAction == EMW19TPAction::Melee && Action.Clip;
	const bool bEquipAction = Action.Clip && (CurrentAction == EMW19TPAction::EquipPrepare || CurrentAction == EMW19TPAction::EquipThrow || CurrentAction == EMW19TPAction::EquipCancel);
	const bool bOwnStance = bMeleeAction || bEquipAction; // tienen un clip por postura
	if (bOwnStance && Action.Weight < 1.f) TickLayer(PrevAction);
	else PrevAction = FLayer();
	MeleeLegsW = FMath::FInterpConstantTo(MeleeLegsW, bMeleeAction && SmoothedSpeed < 60.f && !bFalling && !S.bSliding ? 1.f : 0.f, Dt, 1.f / 0.15f);
	// Las acciones son de pie: solo mandan de j_spineupper para arriba (piernas y cadera siguen la postura y el andar). Cuerpo a
	// tierra no se aplican (los brazos de una recarga de pie sobre un torso acostado quedan en el aire).
	ActionAppliedW = !Action.Clip ? 0.f : bOwnStance ? Action.Weight * (bActionProneClip ? StanceW[2] : 1.f - StanceW[2]) : Action.Weight * (1.f - SprintAlpha * 0.5f) * (1.f - StanceW[2]);
	if (PrevAction.Clip)
	{
		const float PrevW = PrevAction.Weight * (bActionProneClip ? StanceW[2] : 1.f - StanceW[2]);
		ApplyClip(PrevAction.Clip, PrevAction.Time, PrevW, false, true);
		ApplyClip(PrevAction.Clip, PrevAction.Time, PrevW * MeleeLegsW, false, false, true);
		ApplyClip(Action.Clip, Action.Time, ActionAppliedW, Action.bFingersOnly, true);
		ApplyClip(Action.Clip, Action.Time, ActionAppliedW * MeleeLegsW, false, false, true);
		ActionAppliedW = FMath::Max(ActionAppliedW, PrevW);
	}
	else
	{
		ApplyClip(Action.Clip, Action.Time, ActionAppliedW, Action.bFingersOnly, true);
		if (bMeleeAction) ApplyClip(Action.Clip, Action.Time, ActionAppliedW * MeleeLegsW, false, false, true);
	}
	for (int32 i = FireLayers.Num() - 1; i >= 0; --i)
	{
		TickLayer(FireLayers[i]);
		if (!FireLayers[i].Clip) FireLayers.RemoveAt(i);
	}
	for (const FLayer& L : FireLayers)
	{
		if (L.Clip->bAdditive) ApplyAdditive(L.Clip, L.Weight * (1.f - Action.Weight), L.Time);
		else ApplyClip(L.Clip, L.Time, L.Weight * (1.f - Action.Weight), L.bFingersOnly, true);
	}

	// --- Mantle: el clip del componente manda sobre todo el cuerpo (la subida la hace la cápsula; tag_origin queda en la
	// referencia). Mismo reloj que el componente (en los demás equipos, el del inicio replicado). ---
	{
		const UMW19MantleComponent* MC = Character ? Character->GetMantleComponent() : nullptr;
		// Horneado anticipado (2026-12-07): el clip de cuerpo se horneaba entero (todos los huesos x cuadros, con datos crudos en el
		// editor) en el cuadro en que empezaba el primer mantle de cada tier: tirón al apretar salto. Ahora se hornean de a uno por
		// cuadro apenas la precarga del componente los tiene.
		if (MC && !MC->IsMantling() && MantlePrewarmIndex < MC->GetPreloadedBodyClips().Num())
		{
			if (UAnimSequence* Pre = MC->GetPreloadedBodyClips()[MantlePrewarmIndex].Get())
			{
				if (!Clips().Contains(Pre->GetPathName())) BakeSequence(Clips(), Pre, false);
			}
			++MantlePrewarmIndex;
		}
		const bool bMantle = CVarTPMantle.GetValueOnGameThread() != 0 && MC && MC->IsMantling() && MC->GetCurrentMantleBodyClip() && !Death.Clip;
		if (bMantle)
		{
			UAnimSequence* Seq = MC->GetCurrentMantleBodyClip();
			const TSharedPtr<FMW19BakedClip>* Cached = Clips().Find(Seq->GetPathName());
			MantleClip = Cached && Cached->IsValid() ? Cached->Get() : BakeSequence(Clips(), Seq, false);
			const float Dur = FMath::Max(MC->GetMantleDuration(), 0.05f);
			MantleClipTime = MantleClip ? FMath::Min(MC->GetMantleTimeElapsed(), Dur) * MantleClip->GetLength() / Dur : 0.f;
		}
		MantleW = FMath::FInterpConstantTo(MantleW, bMantle && MantleClip ? 1.f : 0.f, Dt,
			bMantle ? 1.f / FMath::Max(CVarTPMantleBlendIn.GetValueOnGameThread(), 0.01f) : 1.f / FMath::Max(CVarTPMantleBlendOut.GetValueOnGameThread(), 0.01f));
		// Entrada y salida con curva en S (antes lineal: el cuerpo arrancaba y terminaba el clip con un quiebre de velocidad).
		const float MantleWS = FMath::SmoothStep(0.f, 1.f, MantleW);
		if (MantleW > 0.001f && MantleClip)
		{
			ApplyClip(MantleClip, MantleClipTime, MantleWS);
			if (MC && MC->IsMantling())
			{
				// Calibración del componente: pies al ras arriba del obstáculo (cm) y manos sobre el borde mientras apoyan.
				const float A = MC->GetMantleAlpha();
				const float Plant = FMath::SmoothStep(0.05f, 0.2f, A) * (1.f - FMath::SmoothStep(0.45f, 0.65f, A));
				const FVector H = MC->GetCurrentTPHandOffset();
				const FVector Right = FVector::CrossProduct(FVector::UpVector, FwdCS);
				NudgeArms(FwdCS * H.X + Right * H.Y + FVector::UpVector * H.Z, MantleWS * Plant);
			}
		}
		// Pies al ras al terminar: en los últimos cg_tpMantleFootBlend s del clip (y mientras se desvanece) la pose baja o sube lo
		// que haga falta para que la suela del pie más bajo quede GetCurrentTPFootOffsetZ (0,1 cm) sobre el piso que tiene debajo.
		bMantleFootActive = false;
		MantleEndW = 0.f;
		if (MantleW > 0.001f && MantleClip && CVarFootFloor.GetValueOnGameThread() != 0 && Pose.IsValidIndex(MainRootBone) && MainRootBone > 0)
		{
			const float Blend = FMath::Max(CVarTPMantleFootBlend.GetValueOnGameThread(), 0.01f);
			const float Rem = MC && MC->IsMantling() ? MC->GetMantleDuration() - MC->GetMantleTimeElapsed() : 0.f;
			MantleEndW = MC && MC->IsMantling() ? 1.f - FMath::SmoothStep(0.f, Blend, Rem) : 1.f;
			if (MantleEndW > 0.001f)
			{
				const float Target = MC ? MC->GetCurrentTPFootOffsetZ() : 0.1f;
				MantleFootGap = MantleFootCorrection(CT);
				if (MantleFootGap < 1e5f)
				{
					MantleFootOffset = FMath::Clamp(-(MantleFootGap - Target), -40.f, 40.f) * MantleEndW;
					Pose[MainRootBone].AddToTranslation(GetComponentRotation(Parents[MainRootBone]).Inverse().RotateVector(FVector(0.f, 0.f, MantleFootOffset)));
					bMantleFootActive = true;
				}
			}
		}
		if (CVarTPVMLog.GetValueOnGameThread() != 0 && MantleW > 0.001f && (MantleLogTimer += Dt) >= 0.1f)
		{
			MantleLogTimer = 0.f;
			const FVector Root = MainRootBone > 0 ? GetComponentTransformCS(MainRootBone).GetLocation() : FVector::ZeroVector;
			const FVector Wl = ArmBones[0][2] > 0 ? CT.TransformPosition(GetComponentTransformCS(ArmBones[0][2]).GetLocation()) : FVector::ZeroVector;
			const FVector Al = LegBones[0][2] > 0 ? CT.TransformPosition(GetComponentTransformCS(LegBones[0][2]).GetLocation()) : FVector::ZeroVector;
			UE_LOG(LogKeeper, Display, TEXT("[TPMANTLE] %s: pies fin %.2f hueco %.2f corr %.2f | clip %s t %.2f peso %.2f | mainroot CS %s | muñeca izq %s tobillo izq %s | actor %s"), *GetNameSafe(GetOwningActor()), MantleEndW, MantleFootGap, MantleFootOffset,
				MantleClip ? *MantleClip->Name : TEXT("-"), MantleClipTime, MantleW, *Root.ToCompactString(), *Wl.ToCompactString(), *Al.ToCompactString(),
				GetOwningActor() ? *GetOwningActor()->GetActorLocation().ToCompactString() : TEXT("-"));
		}
	}

	// --- Muerte: el clip manda sobre todo el cuerpo (con el desplazamiento de tag_origin) y se queda en su último cuadro ---
	float DeathW = 0.f;
	if (Death.Clip)
	{
		Death.Time += Dt;
		const float T = FMath::Min(Death.Time, Death.Clip->GetLength());
		DeathW = FMath::Clamp(Death.Time / FMath::Max(Death.FadeIn, 0.01f), 0.f, 1.f);
		ApplyClip(Death.Clip, T, DeathW);
		const int32 Origin = Mesh->GetBoneIndex(TEXT("tag_origin"));
		if (DeathOriginTrack != INDEX_NONE && Pose.IsValidIndex(Origin) && Death.Clip->NumFrames > 1)
		{
			const float F = FMath::Clamp(T * Death.Clip->FrameRate, 0.f, float(Death.Clip->NumFrames - 1));
			const int32 F0 = FMath::FloorToInt(F), F1 = FMath::Min(F0 + 1, Death.Clip->NumFrames - 1);
			FTransform Cur;
			Cur.Blend(Death.Clip->Key(F0, DeathOriginTrack), Death.Clip->Key(F1, DeathOriginTrack), F - F0);
			const FTransform First = Death.Clip->Key(0, DeathOriginTrack);
			FTransform O = RefPose[Origin];
			O.SetRotation((First.GetRotation().Inverse() * Cur.GetRotation() * O.GetRotation()).GetNormalized());
			O.AddToTranslation((Cur.GetLocation() - First.GetLocation()) * DeathW);
			Pose[Origin] = O;
		}
	}

	// --- Pies anclados del giro en el sitio (después de las acciones: pisan j_spineupper/j_spine4) ---
	if (!Death.Clip && MantleW <= 0.001f) ApplyFootLock();
	// Tope del giro del pecho respecto del actor (después del anclaje de pies: el contra-giro ya dejó el pecho con el actor; lo
	// que queda es el giro de los strafe), repartido con más peso abajo.
	if (!Death.Clip && DeathW <= 0.f && MantleW <= 0.001f) ClampChestYaw(FwdCS, CVarTPTorsoYawMax.GetValueOnGameThread());
	else TPChestYawIn = TPChestYawOut = 0.f;
	if (CVarTurnLog.GetValueOnGameThread() != 0 && (TurnLogTimer += Dt) >= 0.1f)
	{
		TurnLogTimer = 0.f;
		FVector Ank[2] = { FVector::ZeroVector, FVector::ZeroVector };
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (LegBones[Side][2] > 0) Ank[Side] = CT.TransformPosition(GetComponentTransformCS(LegBones[Side][2]).GetLocation());
		}
		UE_LOG(LogKeeper, Display, TEXT("[TURN] %s: actor %.1f pies %.1f dif %.1f lock %.2f clip %s t %.2f peso %.2f | tobillo izq (%.1f %.1f) der (%.1f %.1f)"), *GetNameSafe(GetOwningActor()),
			GetOwningActor() ? GetOwningActor()->GetActorRotation().Yaw : 0.f, FeetYaw, TurnOffset, LockW, Turn && Turn->Clip ? *Turn->Clip->Name : TEXT("-"), TurnTime, TurnW,
			Ank[0].X, Ank[0].Y, Ank[1].X, Ank[1].Y);
	}

	// --- Pies al piso: la pose sube o baja lo que haga falta para apoyar la suela (antes del pitch: la copia FP también lo toma) ---
	ApplyFootFloor(Dt, bFalling || DeathW > 0.f || Death.Clip != nullptr || MantleW > 0.001f, Speed);

	// --- Pitch de la mira (la malla de primera persona copia la pose de antes de este paso) ---
	PoseNoPitch = Pose;
	ApplyPitch(SmoothedPitch * CVarTPPitchScale.GetValueOnGameThread() * (1.f - 0.6f * StanceW[2]) * (1.f - DeathW) * (1.f - MantleW));
	// Clavículas, brazos, manos y arma desde el viewmodel (después del pitch: la cabeza ya está donde mira).
	// Cuerpo a tierra arrastrándose: los brazos los mueve el clip de arrastre (el viewmodel los deja quietos sobre el arma). Las
	// acciones (recarga / inspect / cambio de arma) siguen saliendo del viewmodel.
	const bool bCrawl = CVarTPProneCrawlArms.GetValueOnGameThread() != 0 && TargetStance == 2 && StanceW[2] > 0.5f && Speed > 5.f
		&& VMActionKind == EMW19TPAction::None && !bFalling;
	CrawlVMW = FMath::FInterpConstantTo(CrawlVMW, bCrawl ? 0.f : 1.f, Dt, 1.f / 0.15f);
	// Cambio de arma con clips TP (cg_tpVMRaiseClips 2): mientras dura, el clip TP manda sobre la mitad de arriba del viewmodel.
	// Un golpe (culatazo, puño, cuchillo) también.
	TPSwitchW = VMSet && Action.Clip && (CurrentAction == EMW19TPAction::Raise || CurrentAction == EMW19TPAction::Lower || bOwnStance)
		? ActionAppliedW : 0.f; // el mismo peso con que se aplicó el clip
	ApplyUpperFromVM(S, Dt, (1.f - DeathW) * CrawlVMW * (1.f - MantleW) * (1.f - TPSwitchW));
	LogFeet(Dt);

	GetProxyOnGameThread<FMW19BodyAnimInstanceProxy>().Pose = Pose;

	if (CVarTPAnimLog.GetValueOnGameThread() != 0 && (LogTimer += Dt) >= 1.f)
	{
		LogTimer = 0.f;
		const int32 Gun = Mesh->GetBoneIndex(TEXT("j_gun"));
		FVector GunCS = FVector::ZeroVector;
		if (Gun > 0)
		{
			FTransform T = Pose[Gun];
			for (int32 P = Parents[Gun]; P >= 0; P = Parents[P]) T = T * Pose[P];
			GunCS = T.GetLocation();
		}
		UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: %s postura (%.2f %.2f %.2f) aire %.2f pitch %.1f j_gun cs (%.1f %.1f %.1f) adelanteCS (%.2f %.2f)"), *GetNameSafe(GetOwningActor()),
			*DescribeState(), StanceW[0], StanceW[1], StanceW[2], AirW, SmoothedPitch, GunCS.X, GunCS.Y, GunCS.Z, FwdCS.X, FwdCS.Y);
	}
}

// ===================== Mitad de arriba desde el viewmodel =====================

const FMW19BakedClip* UMW19BodyAnimInstance::GetVMClip(UAnimSequence* Seq)
{
	if (!Seq) return nullptr;
	if (const TSharedPtr<FMW19BakedClip>* Cached = Clips().Find(Seq->GetPathName())) return Cached->Get();
	UE_LOG(LogKeeper, Display, TEXT("[PRELOAD] clip armado en plena partida: %s"), *Seq->GetName());	// ~10 ms: falta en LoadClips
	return BakeSequence(Clips(), Seq, false);
}

bool UMW19BodyAnimInstance::SetupVM(const UWeaponAnimSet* Set)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_SetupVM);
	VMSet = nullptr;
	VMAction = FLayer();
	VMFire = FLayer();
	VMActionKind = EMW19TPAction::None;
	for (const FMW19AnimTriplet*& B : VMBase) B = nullptr;
	// Referencia: la malla de brazos del personaje (la misma sobre la que el ABP convierte los deltas), si no la del esqueleto.
	UAnimSequence* Probe = Set ? (Set->Idle.Base ? Set->Idle.Base.Get() : Set->ADSIdle.Base.Get()) : nullptr;
	const USkeletalMesh* ArmsAsset = Character && Character->FirstPersonArmsMesh ? Character->FirstPersonArmsMesh->GetSkeletalMeshAsset() : nullptr;
	const UObject* RigSource = ArmsAsset ? (const UObject*)ArmsAsset : (Probe ? (const UObject*)Probe->GetSkeleton() : nullptr);
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!RigSource || !Mesh || !Mesh->GetSkeletalMeshAsset()) return false;
	if (VM.Skel != RigSource)
	{
		const FReferenceSkeleton& R = ArmsAsset ? ArmsAsset->GetRefSkeleton() : Probe->GetSkeleton()->GetReferenceSkeleton();
		VM = FVMRig();
		VM.Skel = RigSource;
		VM.Ref = R.GetRefBonePose();
		VM.Names.SetNum(R.GetNum());
		for (int32 i = 0; i < R.GetNum(); ++i) VM.Names[i] = R.GetBoneName(i);
		VM.Parents.SetNum(R.GetNum());
		for (int32 i = 0; i < R.GetNum(); ++i) VM.Parents[i] = R.GetParentIndex(i);
		VM.Gun = R.FindBoneIndex(TEXT("j_gun"));
		VM.TagLeft = R.FindBoneIndex(TEXT("tag_weapon_left"));
		VM.Spine4 = R.FindBoneIndex(TEXT("j_spine4"));
		// La cámara del viewmodel: tag_camera (hijo de tag_view; en primera persona la cámara del juego coincide con él).
		for (const TCHAR* N : { TEXT("tag_camera"), TEXT("tag_view"), TEXT("j_head") })
		{
			VM.Cam = R.FindBoneIndex(N);
			if (VM.Cam != INDEX_NONE) break;
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const TCHAR* Sfx = Side == 0 ? TEXT("le") : TEXT("ri");
			VM.Wrist[Side] = R.FindBoneIndex(*FString::Printf(TEXT("j_wrist_%s"), Sfx));
			VM.Elbow[Side] = R.FindBoneIndex(*FString::Printf(TEXT("j_elbow_%s"), Sfx));
			VM.Clav[Side] = R.FindBoneIndex(*FString::Printf(TEXT("j_clavicle_%s"), Sfx));
			VM.Shoulder[Side] = R.FindBoneIndex(*FString::Printf(TEXT("j_shoulder_%s"), Sfx));
		}
		const FReferenceSkeleton& BR = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
		VM.BodyToVM.Init(INDEX_NONE, BR.GetNum());
		// Dedos y todos los ayudantes del brazo (j_shouldertwist, j_wristfronttwist1, j_elbowdq, j_proc_*): copian la rotación
		// local del viewmodel. Hombro, codo y muñeca los resuelve el IK; j_gun y los tag_ no se tocan.
		int32 NumArm = 0;
		for (int32 i = 0; i < BR.GetNum(); ++i)
		{
			const FName Name = BR.GetBoneName(i);
			bool bArm = FingerBones.Contains(Name);
			if (!bArm)
			{
				const FString S = Name.ToString();
				const bool bSkip = S.StartsWith(TEXT("tag_")) || S == TEXT("j_gun") || S.StartsWith(TEXT("j_clavicle_")) || S.StartsWith(TEXT("j_shoulder_"))
					|| S.StartsWith(TEXT("j_elbow_")) || S.StartsWith(TEXT("j_wrist_"));
				for (int32 P = BR.GetParentIndex(i); !bSkip && P >= 0; P = BR.GetParentIndex(P))
				{
					const FString PN = BR.GetBoneName(P).ToString();
					if (PN == TEXT("j_clavicle_le") || PN == TEXT("j_clavicle_ri")) { bArm = true; break; }
				}
				if (bArm && !bSkip) ++NumArm; else bArm = false;
			}
			if (bArm) VM.BodyToVM[i] = R.FindBoneIndex(Name);
		}
		UE_LOG(LogKeeper, Display, TEXT("[TPVM] ayudantes del brazo copiados del viewmodel: %d"), NumArm);
		VMBoneMaps.Reset();
		// Los dos esqueletos son del mismo rig (mike_28): las rotaciones locales de referencia tienen que coincidir.
		float MaxDeg = 0.f;
		FString Worst;
		for (const TCHAR* N : { TEXT("j_clavicle_ri"), TEXT("j_shoulder_ri"), TEXT("j_elbow_ri"), TEXT("j_wrist_ri"), TEXT("j_wrist_le"), TEXT("j_index_ri_1"), TEXT("j_gun") })
		{
			const int32 A = R.FindBoneIndex(N), B = BR.FindBoneIndex(N);
			if (A < 0 || B < 0) continue;
			const float D = FMath::RadiansToDegrees(VM.Ref[A].GetRotation().AngularDistance(BR.GetRefBonePose()[B].GetRotation()));
			if (D > MaxDeg) { MaxDeg = D; Worst = N; }
		}
		UE_LOG(LogKeeper, Display, TEXT("[TPVM] %s: esqueleto del viewmodel %s (%d huesos), dedos copiados %d, máx diferencia de rotación local de referencia %.1f° (%s)"),
			*GetNameSafe(GetOwningActor()), *RigSource->GetName(), R.GetNum(), VM.BodyToVM.FilterByPredicate([](int32 V) { return V >= 0; }).Num(), MaxDeg, *Worst);
	}
	if (VM.Gun < 0 || VM.Wrist[0] < 0 || VM.Wrist[1] < 0 || VM.Cam < 0) return false;
	VMBase[0] = GetVMClip(Set->Idle.Base) ? &Set->Idle : nullptr;
	VMBase[1] = GetVMClip(Set->ADSIdle.Base) ? &Set->ADSIdle : nullptr;
	VMBase[2] = GetVMClip(Set->SprintLoop.Base) ? &Set->SprintLoop : nullptr;
	if (!VMBase[0]) return false;
	if (CVarTPVMLog.GetValueOnGameThread() != 0)
	{
		const FMW19BakedClip* B = GetVMClip(Set->Idle.Base);
		const FMW19BakedClip* L = GetVMClip(Set->Idle.PoseL);
		const FMW19BakedClip* Rr = GetVMClip(Set->Idle.PoseR);
		UE_LOG(LogKeeper, Display, TEXT("[TPVM] idle: base %s %d pistas, pose_l %s %d, pose_r %s %d (rig %d huesos)"), B ? *B->Name : TEXT("-"), B ? B->Bones.Num() : 0,
			L ? *L->Name : TEXT("-"), L ? L->Bones.Num() : 0, Rr ? *Rr->Name : TEXT("-"), Rr ? Rr->Bones.Num() : 0, VM.Ref.Num());
	}
	VMSet = Set;
	return true;
}

const TArray<int32>& UMW19BodyAnimInstance::GetVMBoneMap(const FMW19BakedClip* Clip)
{
	if (const TArray<int32>* Found = VMBoneMaps.Find(Clip)) return *Found;
	TArray<int32>& Map = VMBoneMaps.Add(Clip);
	for (const FName& B : Clip->Bones)
	{
		int32 Idx = INDEX_NONE;
		for (int32 i = 0; i < VM.Names.Num(); ++i) { if (VM.Names[i] == B) { Idx = i; break; } }
		Map.Add(Idx);
	}
	return Map;
}

void UMW19BodyAnimInstance::SampleVM(const FMW19AnimTriplet* Trip, float Time, float Weight, bool bLoop)
{
	if (!Trip || Weight <= 0.001f || VM.Ref.Num() == 0) return;
	const int32 N = VM.Ref.Num();
	VMDLoc.Init(FVector::ZeroVector, N);
	VMDRot.Init(FQuat::Identity, N);
	VMTouched.Init(0, N);
	bool bAny = false;
	// Correr: el ciclo va sobre el offset, como en los brazos (cg_abpLoopOnOffset, MW19EditorTools.cpp).
	const bool bLoopOnOffset = Trip == VMBase[2] && Trip->PoseR;
	for (UAnimSequence* Seq : { Trip->Base.Get(), bLoopOnOffset ? Trip->PoseR.Get() : Trip->PoseL.Get(), bLoopOnOffset ? Trip->PoseL.Get() : Trip->PoseR.Get() })
	{
		const FMW19BakedClip* Clip = GetVMClip(Seq);
		if (!Clip || Clip->NumFrames == 0) continue;
		bAny = true;
		const TArray<int32>& Map = GetVMBoneMap(Clip);
		const int32 NB = Clip->Bones.Num();
		const float Len = Clip->GetLength();
		const float T = bLoop && Len > 0.01f ? FMath::Fmod(Time, Len) : FMath::Min(Time, Len);
		const float F = FMath::Clamp(T * Clip->FrameRate, 0.f, float(Clip->NumFrames - 1));
		const int32 F0 = FMath::FloorToInt(F);
		const int32 F1 = FMath::Min(F0 + 1, Clip->NumFrames - 1);
		for (int32 B = 0; B < NB; ++B)
		{
			const int32 M = Map[B];
			if (M < 0) continue;
			FTransform X;
			X.Blend(Clip->Key(F0, B), Clip->Key(F1, B), F - F0);
			VMDLoc[M] += X.GetLocation();
			VMDRot[M] = VMDRot[M] * X.GetRotation();
			VMTouched[M] = 1;
		}
	}
	if (!bAny) return;
	VMSample = VM.Ref;
	for (int32 i = 0; i < N; ++i)
	{
		if (!VMTouched[i]) continue;
		VMSample[i].AddToTranslation(VMDLoc[i]);
		const FQuat Q = VMDRot[i].GetNormalized();
		if (!Q.Equals(FQuat::Identity, 1e-5f)) VMSample[i].SetRotation(Q);
	}
	for (int32 i = 0; i < N; ++i)
	{
		if (!VMTouched[i]) continue;
		if (Weight >= 0.999f) VMLocal[i] = VMSample[i];
		else VMLocal[i].BlendWith(VMSample[i], Weight);
	}
}

void UMW19BodyAnimInstance::StartVMAction(EMW19TPAction NewAction, int32 Variant)
{
	const FMW19AnimTriplet* Trip = nullptr;
	if (VMSet)
	{
		switch (NewAction)
		{
		case EMW19TPAction::Reload:			Trip = &VMSet->Reload; break;
		case EMW19TPAction::ReloadEmpty:	Trip = VMSet->ReloadEmpty.Base ? &VMSet->ReloadEmpty : &VMSet->Reload; break;
		case EMW19TPAction::Inspect:		Trip = &VMSet->Inspect; break;
		case EMW19TPAction::Raise:			if (CVarTPVMRaiseClips.GetValueOnGameThread() != 0) Trip = VMSet->Raise.Base ? &VMSet->Raise : &VMSet->RaiseFirst; break;
		case EMW19TPAction::Lower:			if (CVarTPVMRaiseClips.GetValueOnGameThread() != 0) Trip = VMSet->Drop.Base ? &VMSet->Drop : &VMSet->DropQuick; break;
		case EMW19TPAction::Melee:			if (VMSet->MeleeHitVariants.Num() > 0) Trip = &VMSet->MeleeHitVariants[Variant % VMSet->MeleeHitVariants.Num()]; break;
		default: break;
		}
	}
	VMAction = FLayer();
	VMAction.Clip = Trip ? GetVMClip(Trip->Base) : nullptr;
	VMActionTrip = VMAction.Clip ? Trip : nullptr;
	VMAction.FadeIn = NewAction == EMW19TPAction::Lower ? 0.08f : 0.15f;
	VMAction.FadeOut = 0.2f;
	VMActionKind = VMAction.Clip ? NewAction : EMW19TPAction::None;
	if (VMAction.Clip && CVarTPAnimLog.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogKeeper, Display, TEXT("[TPANIM] %s: accion vm %d -> %s (%.2f s)"), *GetNameSafe(GetOwningActor()), (int32)NewAction, *VMAction.Clip->Name, VMAction.Clip->GetLength());
	}
}

void UMW19BodyAnimInstance::StartVMFire(bool bADS)
{
	if (!VMSet) return;
	// Disparar corta el inspect (igual que en los brazos); con una recarga o un cambio de arma en curso no se dispara.
	if (VMAction.Clip && VMActionKind == EMW19TPAction::Inspect)
	{
		VMAction.Time = FMath::Max(VMAction.Time, VMAction.Clip->GetLength() - VMAction.FadeOut);
		VMActionKind = EMW19TPAction::None;
	}
	else if (VMAction.Clip && VMActionKind != EMW19TPAction::None)
	{
		return;
	}
	const FMW19AnimTriplet* Trip = bADS ? &VMSet->ADSFire : &VMSet->Fire;
	const FMW19BakedClip* Clip = GetVMClip(Trip->Base);
	if (!Clip) return;
	VMFire = FLayer();
	VMFire.Clip = Clip;
	VMFireTrip = Trip;
	VMFire.FadeIn = 0.02f;
	VMFire.FadeOut = 0.15f;
}

void UMW19BodyAnimInstance::ApplyUpperFromVM(const FMW19TPAnimState& S, float Dt, float Weight)
{
	VMW = Weight;
	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	if (!VMSet || !Mesh || !Owner || Weight <= 0.001f || BodyGun <= 0 || BodyHead <= 0) return;
	const TArray<FTransform> Before = Weight < 0.999f ? Pose : TArray<FTransform>();

	// --- 1. Pose del viewmodel: idle / ADS / sprint en bucle, acción y disparo encima ---
	for (int32 k = 0; k < 3; ++k)
	{
		const FMW19BakedClip* B = VMBase[k] ? GetVMClip(VMBase[k]->Base) : nullptr;
		// Bucles base de pocos cuadros (el idle de los vm_ de IW dura 3 cuadros, 0,067 s, y también hace de base en ADS): en
		// bucle saltaban entre poses que difieren ~0,5° a 15 Hz y en ADS las manos y los brazos temblaban. Son poses fijas:
		// se quedan en el cuadro 0 (cg_tpVMShortLoopHold).
		if (B) VMBaseTime[k] = B->GetLength() < CVarTPVMShortLoopHold.GetValueOnGameThread() ? 0.f : FMath::Fmod(VMBaseTime[k] + Dt, FMath::Max(B->GetLength(), 0.01f));
	}
	if (VMActionKind == EMW19TPAction::Inspect && S.bAiming && VMAction.Clip)
	{
		VMAction.Time = FMath::Max(VMAction.Time, VMAction.Clip->GetLength() - VMAction.FadeOut);
		VMActionKind = EMW19TPAction::None;
	}
	auto Tick = [Dt](FLayer& L)
	{
		if (!L.Clip) return;
		L.Time += Dt;
		const float Len = L.Clip->GetLength();
		if (L.Time >= Len) { L = FLayer(); return; }
		const float In = L.FadeIn > 0.f ? FMath::Clamp(L.Time / L.FadeIn, 0.f, 1.f) : 1.f;
		const float Out = L.FadeOut > 0.f ? FMath::Clamp((Len - L.Time) / L.FadeOut, 0.f, 1.f) : 1.f;
		L.Weight = FMath::Min(In, Out);
	};
	Tick(VMAction);
	if (!VMAction.Clip) VMActionKind = EMW19TPAction::None;
	Tick(VMFire);
	VMLocal = VM.Ref;
	SampleVM(VMBase[0], VMBaseTime[0], 1.f, true);
	SampleVM(VMBase[1], VMBaseTime[1], ADSAlpha * (1.f - SprintAlpha), true);
	SampleVM(VMBase[2], VMBaseTime[2], SprintAlpha, true);
	const TArray<FTransform> VMBaseLocal = VM.Spine4 >= 0 ? VMLocal : TArray<FTransform>();
	SampleVM(VMFire.Clip ? VMFireTrip : nullptr, VMFire.Time, VMFire.Weight * (1.f - VMAction.Weight), false);
	SampleVM(VMAction.Clip ? VMActionTrip : nullptr, VMAction.Time, VMAction.Weight, false);
	VMCS.SetNum(VMLocal.Num());
	for (int32 i = 0; i < VMLocal.Num(); ++i)
	{
		VMCS[i] = VM.Parents[i] >= 0 ? VMLocal[i] * VMCS[VM.Parents[i]] : VMLocal[i];
	}

	// --- 2. Cámara del viewmodel -> cabeza del cuerpo, con la rotación de la mira (espacio del componente) ---
	const FTransform& CT = Mesh->GetComponentTransform();
	// Yaw del actor (el cuerpo mira hacia el actor; el giro en el sitio solo mueve los pies). El pitch es el de la mira (suavizado).
	const float Yaw = Owner->GetActorRotation().Yaw;
	const FQuat AimCS = CT.GetRotation().Inverse() * FRotator(SmoothedPitch, Yaw, 0.f).Quaternion();
	// Torso de la acción: el viewmodel mueve j_spine4 respecto de la cámara (recarga, inspect); los hombros (clavículas del VM)
	// van con él. Si la columna del cuerpo no lo sigue, los hombros saltan sobre un pecho quieto. Se reparte escalonado: 25 % en
	// j_spinelower, 60 % acumulado en j_spineupper y 100 % en j_spine4 (antes del marco: la cabeza se mueve con el pecho).
	VMSpineDeg = 0.f;
	const float SpineFollow = FMath::Clamp(CVarTPVMSpine.GetValueOnGameThread(), 0.f, 1.f);
	if (SpineFollow > 0.f && VM.Spine4 >= 0 && VM.Cam >= 0 && VMBaseLocal.Num() == VMLocal.Num() && SpineTwistBones[0] > 0 && SpineTwistBones[1] > 0 && SpineTwistBones[2] > 0)
	{
		auto ChainCS = [this](const TArray<FTransform>& L, int32 I)
		{
			FTransform T = FTransform::Identity;
			for (int32 B = I; B >= 0; B = VM.Parents[B]) T = T * L[B];
			return T;
		};
		auto RelToCam = [&](const TArray<FTransform>& L) { return ChainCS(L, VM.Cam).GetRotation().Inverse() * ChainCS(L, VM.Spine4).GetRotation(); };
		FQuat D = (RelToCam(VMLocal) * RelToCam(VMBaseLocal).Inverse()).GetNormalized();
		FVector Axis; float Ang;
		D.ToAxisAndAngle(Axis, Ang);
		Ang = FMath::UnwindRadians(Ang);
		const float MaxAng = FMath::DegreesToRadians(35.f);
		Ang = FMath::Clamp(Ang, -MaxAng, MaxAng) * SpineFollow;
		VMSpineDeg = FMath::RadiansToDegrees(FMath::Abs(Ang));
		if (FMath::Abs(Ang) > 0.0005f)
		{
			// Eje en el marco de la cámara -> espacio del componente (rotación de la mira).
			const FVector AxisCS = AimCS.RotateVector(Axis);
			static const float Step[3] = { 0.25f, 0.35f, 0.40f }; // acumulado 25 / 60 / 100 %
			for (int32 i = 0; i < 3; ++i)
			{
				const int32 B = SpineTwistBones[i];
				const FQuat Inc(AxisCS, Ang * Step[i]);
				const FQuat Parent = GetComponentRotation(Parents[B]);
				Pose[B].SetRotation((Parent.Inverse() * Inc * Parent * Pose[B].GetRotation()).GetNormalized());
			}
		}
	}
	const FVector Off(CVarTPVMOffX.GetValueOnGameThread(), CVarTPVMOffY.GetValueOnGameThread(), CVarTPVMOffZ.GetValueOnGameThread());
	// Parado, los brazos y el arma acompañan el vaivén del pecho (hasta 4°); apuntando, el cañón va a la mira.
	FQuat Sway = ChestSway.GetNormalized();
	Sway.EnforceShortestArcWith(FQuat::Identity);
	const float SwayW = CVarIdleGunSway.GetValueOnGameThread() * (1.f - ADSAlpha) * (1.f - AirW) * (1.f - SlideW), SwayDeg = FMath::RadiansToDegrees(Sway.GetAngle());
	const FQuat FrameRot = FQuat::Slerp(FQuat::Identity, Sway, SwayDeg > 0.01f ? FMath::Min(SwayW, 4.f / SwayDeg) : 0.f) * AimCS;
	const FTransform Frame(FrameRot, GetComponentTransformCS(BodyHead).GetLocation() + FrameRot.RotateVector(Off));
	const FTransform CamToCS = VMCS[VM.Cam].Inverse() * Frame;
	auto ToCS = [&](int32 I) { return VMCS[I] * CamToCS; };

	// --- 3. Clavículas (rotación del viewmodel), arma, brazos por IK y dedos ---
	const float ClavW = FMath::Clamp(CVarTPVMClav.GetValueOnGameThread(), 0.f, 1.f);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 C = ClavBones[Side];
		if (C <= 0 || VM.Clav[Side] < 0 || ClavW <= 0.f) continue;
		const FQuat Cur = GetComponentRotation(C);
		const FQuat Want = FQuat::Slerp(Cur, ToCS(VM.Clav[Side]).GetRotation(), ClavW);
		Pose[C].SetRotation((GetComponentRotation(Parents[C]).Inverse() * Want).GetNormalized());
	}
	const FTransform GunCS = ToCS(VM.Gun);
	Pose[BodyGun] = GunCS.GetRelativeTransform(GetComponentTransformCS(Parents[BodyGun]));
	Pose[BodyGun].SetScale3D(FVector::OneVector);

	// Mano izquierda fuera de las acciones (recarga / inspect / cambio de arma la mueven por su cuenta): el mismo agarre que el IK
	// final de primera persona, la muñeca respecto de j_gun guardada en el Data Asset del arma. En recarga la mano sigue al clip y
	// se veía bien; al volver a idle el IK la llevaba al socket tag_ik_loc_le del cañón, que no es el agarre (la mano quedaba
	// debajo del guardamanos, la palma abierta y el brazo torcido).
	VMLeftIKW = FMath::FInterpConstantTo(VMLeftIKW, VMActionKind == EMW19TPAction::None ? 1.f : 0.f, Dt, 1.f / 0.15f);
	bool bHasTag = false;
	FTransform TagTargetCS; // con el agarre del Data Asset: la muñeca; con el socket: el tag
	const int32 GripMode = CVarTPVMLeftGrip.GetValueOnGameThread();
	if (const AMW19WeaponActor* W = Character ? Character->GetThirdPersonWeapon() : nullptr)
	{
		FVector GL; FQuat GR;
		if (GripMode == 2 && W->GetLeftHandGrip(GL, GR))
		{
			TagTargetCS = FTransform(GR, GL) * GunCS;
			bHasTag = true;
		}
		else if (GripMode == 1)
		{
			const FTransform IKWorld = W->GetLeftHandIKTransform();
			const FTransform Actor = W->GetActorTransform();
			if (!IKWorld.Equals(Actor, 0.01f) && VM.TagLeft >= 0)
			{
				TagTargetCS = VMCS[VM.TagLeft].GetRelativeTransform(VMCS[VM.Wrist[0]]).Inverse() * IKWorld.GetRelativeTransform(Actor) * GunCS;
				bHasTag = true;
			}
		}
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Sh = ArmBones[Side][0], El = ArmBones[Side][1], Wr = ArmBones[Side][2];
		if (Sh <= 0 || El <= 0 || Wr <= 0) continue;
		FTransform WristT = ToCS(VM.Wrist[Side]);
		if (Side == 0 && bHasTag && VMLeftIKW > 0.001f)
		{
			// Con el socket solo se usa la posición (sus ejes no son los de tag_weapon_left); el agarre del Data Asset trae la
			// rotación de la muñeca respecto del arma, como el LeftWristFix de primera persona.
			FTransform Desired = TagTargetCS;
			VMLeftWristRotErr = FMath::RadiansToDegrees(Desired.GetRotation().AngularDistance(WristT.GetRotation()));
			if (GripMode == 1) Desired.SetRotation(WristT.GetRotation());
			WristT.SetLocation(FMath::Lerp(WristT.GetLocation(), Desired.GetLocation(), VMLeftIKW));
			WristT.SetRotation(FQuat::Slerp(WristT.GetRotation(), Desired.GetRotation(), VMLeftIKW));
		}
		const FVector Pole = VM.Elbow[Side] >= 0 ? ToCS(VM.Elbow[Side]).GetLocation() : WristT.GetLocation();
		const bool bRoll = CVarTPVMArmRoll.GetValueOnGameThread() != 0 && VM.Shoulder[Side] >= 0 && VM.Elbow[Side] >= 0;
		auto Solve = [&]()
		{
			if (bRoll)
			{
				// Hombro y codo arrancan con la rotación completa del viewmodel (incluido el roll sobre el eje del hueso); el IK
				// después solo los apunta. Sin esto el roll quedaba el del clip de locomoción y la muñeca (rotación del viewmodel)
				// giraba respecto del codo: los twist del antebrazo retorcían la malla.
				Pose[Sh].SetRotation((GetComponentRotation(Parents[Sh]).Inverse() * ToCS(VM.Shoulder[Side]).GetRotation()).GetNormalized());
				Pose[El].SetRotation((GetComponentRotation(Parents[El]).Inverse() * ToCS(VM.Elbow[Side]).GetRotation()).GetNormalized());
			}
			const FVector ShP = GetComponentTransformCS(Sh).GetLocation();
			const FVector ElP = GetComponentTransformCS(El).GetLocation();
			const FVector WrP = GetComponentTransformCS(Wr).GetLocation();
			FVector OutJoint, OutEnd;
			AnimationCore::SolveTwoBoneIK(ShP, ElP, WrP, Pole, WristT.GetLocation(), OutJoint, OutEnd, false, 1.0, 1.0);
			AimBone(Sh, El, OutJoint - ShP);
			AimBone(El, Wr, OutEnd - GetComponentTransformCS(El).GetLocation());
			Pose[Wr].SetRotation((GetComponentRotation(Parents[Wr]).Inverse() * WristT.GetRotation()).GetNormalized());
			return FVector::Dist(GetComponentTransformCS(Wr).GetLocation(), WristT.GetLocation());
		};
		VMWristErr[Side] = Solve();
		// Alcance: si el brazo estirado no llega (guardamanos largo, recarga), la clavícula adelanta el hombro lo que falta.
		const int32 C = ClavBones[Side];
		for (int32 It = 0; It < 3 && VMWristErr[Side] > 0.05f && C > 0; ++It)
		{
			const FVector ClavP = GetComponentTransformCS(C).GetLocation();
			const FVector ShP = GetComponentTransformCS(Sh).GetLocation();
			const FVector Miss = WristT.GetLocation() - GetComponentTransformCS(Wr).GetLocation();
			AimBone(C, Sh, ShP + Miss * 1.05f - ClavP);
			VMWristErr[Side] = Solve();
		}
		// Twist que queda (el IK apunta el codo a otro lado que el viewmodel porque los hombros del cuerpo no están donde los del
		// viewmodel): una parte la absorbe el codo girando sobre el eje del antebrazo (no mueve ni el codo ni la muñeca), así no se
		// junta toda la torsión en la muñeca.
		const float RollShare = FMath::Clamp(CVarTPVMElbowRollShare.GetValueOnGameThread(), 0.f, 1.f);
		if (bRoll && RollShare > 0.f)
		{
			const FQuat VF = VMCS[VM.Elbow[Side]].GetRotation().Inverse() * VMCS[VM.Wrist[Side]].GetRotation();
			const FQuat BF = GetComponentRotation(El).Inverse() * GetComponentRotation(Wr);
			const FVector AxB = Pose[Wr].GetTranslation().GetSafeNormal(), AxV = VM.Ref[VM.Wrist[Side]].GetTranslation().GetSafeNormal();
			const float Eps = FMath::DegreesToRadians(FRotator::NormalizeAxis(FMath::RadiansToDegrees(BF.GetTwistAngle(AxB) - VF.GetTwistAngle(AxV))));
			if (!AxB.IsNearlyZero() && FMath::Abs(Eps) > 0.001f)
			{
				Pose[El].SetRotation((Pose[El].GetRotation() * FQuat(AxB, Eps * RollShare)).GetNormalized());
				Pose[Wr].SetRotation((GetComponentRotation(El).Inverse() * WristT.GetRotation()).GetNormalized());
			}
		}
	}
	const bool bCopyHelpers = CVarTPVMArmRoll.GetValueOnGameThread() != 0;
	for (int32 i = 0; i < VM.BodyToVM.Num() && i < Pose.Num(); ++i)
	{
		if (VM.BodyToVM[i] >= 0 && (bCopyHelpers || FingerBones.Contains(VM.Names[VM.BodyToVM[i]]))) Pose[i].SetRotation(VMLocal[VM.BodyToVM[i]].GetRotation());
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Sh = ArmBones[Side][0], El = ArmBones[Side][1], Wr = ArmBones[Side][2];
		if (Sh <= 0 || El <= 0 || Wr <= 0 || VM.Shoulder[Side] < 0 || VM.Elbow[Side] < 0) continue;
		const FQuat BF = GetComponentRotation(El).Inverse() * GetComponentRotation(Wr), VF = VMCS[VM.Elbow[Side]].GetRotation().Inverse() * VMCS[VM.Wrist[Side]].GetRotation();
		const FQuat BU = GetComponentRotation(Sh).Inverse() * GetComponentRotation(El), VU = VMCS[VM.Shoulder[Side]].GetRotation().Inverse() * VMCS[VM.Elbow[Side]].GetRotation();
		VMForearmErr[Side] = FMath::RadiansToDegrees(BF.AngularDistance(VF));
		// Twist puro alrededor del eje del antebrazo (codo -> muñeca, en el espacio del codo): lo que retuerce la malla.
		const FVector AxB = Pose[Wr].GetTranslation().GetSafeNormal(), AxV = VM.Ref[VM.Wrist[Side]].GetTranslation().GetSafeNormal();
		VMForearmTwist[Side] = FMath::Abs(FRotator::NormalizeAxis(FMath::RadiansToDegrees(BF.GetTwistAngle(AxB) - VF.GetTwistAngle(AxV))));
		VMUpperArmErr[Side] = FMath::RadiansToDegrees(BU.AngularDistance(VU));
	}
	// El arma TP (cargador, cerrojo) toma el clip de arma de la acción que hace el tren superior, igual que la de primera persona.
	if (AMW19WeaponActor* W = Character ? Character->GetThirdPersonWeapon() : nullptr)
	{
		UAnimSequence* ArmsClip = nullptr;
		float ClipTime = 0.f;
		if (VMAction.Clip && VMActionTrip) { ArmsClip = VMActionTrip->Base; ClipTime = VMAction.Time; }
		else if (VMFire.Clip && VMFireTrip) { ArmsClip = VMFireTrip->Base; ClipTime = VMFire.Time; }
		W->SyncWeaponAnimationFromClip(ArmsClip, ClipTime, VMSet);
	}
	// Medidas: tag de la mano izquierda contra el guardamanos y cañón (X del j_gun) contra la mira.
	VMLeftTagErr = 0.f;
	// (el tag_weapon_left del cuerpo cuelga de la clavícula, no de la mano: se usa el del viewmodel respecto de la muñeca)
	if (bHasTag && ArmBones[0][2] > 0)
	{
		VMLeftTagErr = FVector::Dist(GetComponentTransformCS(ArmBones[0][2]).GetLocation(), TagTargetCS.GetLocation());
	}
	{
		const FVector Barrel = GetComponentTransformCS(BodyGun).GetRotation().GetAxisX();
		VMGunAimErr = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Barrel, AimCS.GetAxisX()), -1.f, 1.f)));
	}
	if (Weight < 0.999f && Before.Num() == Pose.Num())
	{
		for (int32 i = 0; i < Pose.Num(); ++i)
		{
			FTransform T = Before[i];
			T.BlendWith(Pose[i], Weight);
			Pose[i] = T;
		}
	}
	if (CVarTPVMLog.GetValueOnGameThread() != 0 && (VMLogTimer += Dt) >= 0.1f)
	{
		VMLogTimer = 0.f;
		UE_LOG(LogKeeper, Display, TEXT("[TPVM] %s: %s | muñeca izq %.2f cm der %.2f cm | antebrazo izq %.1f° der %.1f° (twist %.1f° %.1f°) brazo izq %.1f° der %.1f° muñeca izq vs socket %.1f° | tag izq-guardamanos %.2f cm (ik %.2f) | cañón-mira %.1f° pitch %.1f | torso vm %.1f° pecho yaw %.1f->%.1f peso %.2f"),
			*GetNameSafe(Owner), *DescribeVM(), VMWristErr[0], VMWristErr[1], VMForearmErr[0], VMForearmErr[1], VMForearmTwist[0], VMForearmTwist[1], VMUpperArmErr[0], VMUpperArmErr[1], VMLeftWristRotErr, VMLeftTagErr, VMLeftIKW, VMGunAimErr, SmoothedPitch, VMSpineDeg, TPChestYawIn, TPChestYawOut, VMW);
		if (const AMW19WeaponActor* W = Character ? Character->GetThirdPersonWeapon() : nullptr)
		{
			// Piezas del arma TP: cargador y cerrojo en el espacio del arma (tienen que moverse en la recarga / inspect).
			FString Parts;
			for (USkeletalMeshComponent* PC : W->GetAllMeshComponents())
			{
				for (const TCHAR* B : { TEXT("j_mag1"), TEXT("j_mag2"), TEXT("j_bolt") })
				{
					if (!PC || PC->GetBoneIndex(B) == INDEX_NONE) continue;
					const FVector L = W->GetActorTransform().InverseTransformPosition(PC->GetBoneLocation(B));
					Parts += FString::Printf(TEXT(" %s(%.1f %.1f %.1f)%s"), B, L.X, L.Y, L.Z, PC->IsBoneHiddenByName(B) ? TEXT("oculto") : TEXT(""));
				}
			}
			UE_LOG(LogKeeper, Display, TEXT("[TPVM]   arma TP:%s"), *Parts);
		}
		if (CVarTPVMLog.GetValueOnGameThread() >= 2)
		{
			const FTransform CamInv = VMCS[VM.Cam].Inverse();
			const FVector G = (VMCS[VM.Gun] * CamInv).GetLocation(), WR = (VMCS[VM.Wrist[1]] * CamInv).GetLocation(), WL = (VMCS[VM.Wrist[0]] * CamInv).GetLocation(), HD = Frame.GetLocation();
			const FVector SR = GetComponentTransformCS(ArmBones[1][0]).GetLocation(), SL = GetComponentTransformCS(ArmBones[0][0]).GetLocation();
			UE_LOG(LogKeeper, Display, TEXT("[TPVM]   vm gun (%.1f %.1f %.1f) muñ der (%.1f %.1f %.1f) izq (%.1f %.1f %.1f) | cabeza cs (%.1f %.1f %.1f) hombro der cs (%.1f %.1f %.1f) izq (%.1f %.1f %.1f) | raiz vm (%.1f %.1f %.1f) %s"),
				G.X, G.Y, G.Z, WR.X, WR.Y, WR.Z, WL.X, WL.Y, WL.Z, HD.X, HD.Y, HD.Z, SR.X, SR.Y, SR.Z, SL.X, SL.Y, SL.Z,
				VMCS[0].GetLocation().X, VMCS[0].GetLocation().Y, VMCS[0].GetLocation().Z, *VMCS[0].GetRotation().Rotator().ToString());
			if (const AMW19WeaponActor* W = Character ? Character->GetThirdPersonWeapon() : nullptr)
			{
				const FVector WA = Owner->GetActorTransform().InverseTransformPosition(W->GetActorLocation());
				const USceneComponent* Root = W->GetRootComponent();
				UE_LOG(LogKeeper, Display, TEXT("[TPVM]   arma TP %s en actor (%.1f %.1f %.1f) padre %s socket %s visible %d oculto %d mallas %d"), *W->GetName(), WA.X, WA.Y, WA.Z,
					Root && Root->GetAttachParent() ? *Root->GetAttachParent()->GetName() : TEXT("-"), Root ? *Root->GetAttachSocketName().ToString() : TEXT("-"),
					Root ? (int32)Root->IsVisible() : -1, (int32)W->IsHidden(), W->GetAllMeshComponents().Num());
				const FVector SockA = Owner->GetActorTransform().InverseTransformPosition(Mesh->GetSocketLocation(TEXT("j_gun")));
				const FVector WantA = Owner->GetActorTransform().InverseTransformPosition(CT.TransformPosition(GunCS.GetLocation()));
				const FVector HeadA = Owner->GetActorTransform().InverseTransformPosition(Mesh->GetSocketLocation(TEXT("j_head")));
				UE_LOG(LogKeeper, Display, TEXT("[TPVM]   socket j_gun (%.1f %.1f %.1f) buscado (%.1f %.1f %.1f) cabeza (%.1f %.1f %.1f) huesos req %d | yaw mira %.1f actor %.1f malla %s aimCS %s"), SockA.X, SockA.Y, SockA.Z, WantA.X, WantA.Y, WantA.Z,
					HeadA.X, HeadA.Y, HeadA.Z, Mesh->RequiredBones.Num(), Yaw, Owner->GetActorRotation().Yaw, *CT.Rotator().ToString(), *AimCS.Rotator().ToString());
			}
		}
	}
}

FString UMW19BodyAnimInstance::DescribeVM() const
{
	const FMW19BakedClip* AdsClip = VMBase[1] ? const_cast<UMW19BodyAnimInstance*>(this)->GetVMClip(VMBase[1]->Base) : nullptr;
	return FString::Printf(TEXT("base %s (t %.3f) clip ads %s (t %.3f de %.3f) ads %.2f sprint %.2f accion %s %.2f peso %.2f disparo %s %.2f"),
		VMBase[0] && VMBase[0]->Base ? *VMBase[0]->Base->GetName() : TEXT("-"), VMBaseTime[0], AdsClip ? *AdsClip->Name : TEXT("-"), VMBaseTime[1], AdsClip ? AdsClip->GetLength() : 0.f, ADSAlpha, SprintAlpha, VMAction.Clip ? *VMAction.Clip->Name : TEXT("-"), VMAction.Time, VMAction.Weight,
		VMFire.Clip ? *VMFire.Clip->Name : TEXT("-"), VMFire.Time);
}

// Suela sobre el piso real. La cápsula de CharacterMovement flota ~2 cm (MIN_FLOOR_DIST) y los clips no apoyan igual en cada
// postura: se mide la suela más baja (tobillo - 8,78 / bola - 1,97) contra una traza al piso y se corre j_mainroot en Z. Quieto
// se corrige todo; andando se usa un mínimo que baja rápido y sube despacio (el pie de apoyo de cada paso), así no hay rebote.
// Hueco (cm) entre la suela más baja de los dos pies y el piso que tiene cada pie justo debajo (traza desde la altura del actor).
// 1e6 = sin piso.
float UMW19BodyAnimInstance::MantleFootCorrection(const FTransform& CT)
{
	const AActor* Owner = GetOwningActor();
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	if (!World || LegBones[0][2] <= 0 || LegBones[1][2] <= 0) return 1e6f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19MantleFeet), false, Owner);
	float Best = 1e6f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Ank = CT.TransformPosition(GetComponentTransformCS(LegBones[Side][2]).GetLocation());
		const FVector Ball = LegBones[Side][3] > 0 ? CT.TransformPosition(GetComponentTransformCS(LegBones[Side][3]).GetLocation()) : Ank;
		const float Sole = FMath::Min(Ank.Z - 8.78f, Ball.Z - 1.97f);
		const FVector Mid = 0.5f * (Ank + Ball);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, FVector(Mid.X, Mid.Y, Owner->GetActorLocation().Z), FVector(Mid.X, Mid.Y, Owner->GetActorLocation().Z - 300.f), ECC_Visibility, Q))
		{
			Best = FMath::Min(Best, Sole - Hit.ImpactPoint.Z);
		}
	}
	return Best;
}

void UMW19BodyAnimInstance::ApplyFootFloor(float Dt, bool bSkip, float Speed)
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	if (CVarFootFloor.GetValueOnGameThread() == 0 || !Mesh || !World || !Pose.IsValidIndex(MainRootBone) || LegBones[0][2] <= 0 || LegBones[1][2] <= 0)
	{
		FootFloorOffset = 0.f;
		return;
	}
	if (!bSkip)
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19FootFloor), false, Owner);
		const FVector From = Owner->GetActorLocation();
		if (World->LineTraceSingleByChannel(Hit, From, From - FVector(0.f, 0.f, 200.f), ECC_Visibility, Q))
		{
			const FTransform& CT = Mesh->GetComponentTransform();
			const float FloorCS = CT.InverseTransformPosition(Hit.ImpactPoint).Z;
			float Sole = TNumericLimits<float>::Max();
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const float A = GetComponentTransformCS(LegBones[Side][2]).GetLocation().Z - 8.78f;
				const float B = LegBones[Side][3] > 0 ? GetComponentTransformCS(LegBones[Side][3]).GetLocation().Z - 1.97f : A;
				Sole = FMath::Min(Sole, FMath::Min(A, B));
			}
			const float Gap = Sole - FloorCS; // sin corrección
			if (!bFootFloorInit || Speed < 20.f) FootFloorLow = Gap;
			else FootFloorLow = Gap < FootFloorLow ? Gap : FootFloorLow + (Gap - FootFloorLow) * FMath::Min(Dt * 1.5f, 1.f);
			bFootFloorInit = true;
			FootFloorOffset = FMath::FInterpTo(FootFloorOffset, FMath::Clamp(-FootFloorLow, -8.f, 8.f), Dt, 15.f);
		}
	}
	else if (bMantleFootActive)
	{
		// Final del mantle: la corrección ya la puso el bloque del mantle; queda como punto de partida (sin salto) para cuando
		// el pie vuelva a este ajuste.
		FootFloorOffset = FMath::Clamp(MantleFootOffset, -8.f, 8.f);
		bFootFloorInit = false;
		return;
	}
	else
	{
		FootFloorOffset = FMath::FInterpTo(FootFloorOffset, 0.f, Dt, 6.f);
		bFootFloorInit = false;
	}
	if (FMath::Abs(FootFloorOffset) > 0.001f)
	{
		Pose[MainRootBone].AddToTranslation(GetComponentRotation(Parents[MainRootBone]).Inverse().RotateVector(FVector(0.f, 0.f, FootFloorOffset)));
	}
}

// [FEET]: altura sobre el piso (traza hacia abajo desde el actor) de tobillos y bolas. La suela queda a 8,78 cm del tobillo y a
// 1,97 cm de la bola (vértice más bajo del pie en la pose de referencia, cg_fitTorsoBack): "suela" = min(tobillo - 8,7, bola - 1,9) del pie más bajo, 0 = apoyado.
void UMW19BodyAnimInstance::LogFeet(float Dt)
{
	if (CVarFeetLog.GetValueOnGameThread() == 0 || (FeetLogTimer += Dt) < 0.1f) return;
	FeetLogTimer = 0.f;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const AActor* Owner = GetOwningActor();
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	if (!Mesh || !World || LegBones[0][2] <= 0 || LegBones[1][2] <= 0) return;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19Feet), false, Owner);
	const FVector From = Owner->GetActorLocation();
	if (!World->LineTraceSingleByChannel(Hit, From, From - FVector(0.f, 0.f, 400.f), ECC_Visibility, Q)) return;
	const FTransform& CT = Mesh->GetComponentTransform();
	float A[2], B[2], Sole[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		A[Side] = CT.TransformPosition(GetComponentTransformCS(LegBones[Side][2]).GetLocation()).Z - Hit.ImpactPoint.Z;
		B[Side] = LegBones[Side][3] > 0 ? CT.TransformPosition(GetComponentTransformCS(LegBones[Side][3]).GetLocation()).Z - Hit.ImpactPoint.Z : A[Side];
		Sole[Side] = FMath::Min(A[Side] - 8.78f, B[Side] - 1.97f);
	}
	const UMW19BodyAnimInstance* Src = PoseSource.IsValid() ? PoseSource.Get() : this;
	// Tobillos adelante (+) / atrás (-) de la cápsula, en el eje del actor (promedio de los dos pies).
	float AnkleFwd = 0.f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		AnkleFwd += 0.5f * FVector::DotProduct(CT.TransformPosition(GetComponentTransformCS(LegBones[Side][2]).GetLocation()) - Owner->GetActorLocation(), Owner->GetActorForwardVector());
	}
	const int32 St = Src->StanceW[1] > 0.5f ? 1 : (Src->StanceW[2] > 0.5f ? 2 : 0);
	UE_LOG(LogKeeper, Display, TEXT("[FEET] %s %s: suela %.2f | izq tobillo %.2f bola %.2f | der tobillo %.2f bola %.2f | postura %d vel %.0f giro %.1f clip %s corr %.2f tobillos adelante %.1f"),
		*GetNameSafe(Owner), PoseSource.IsValid() ? TEXT("FP") : TEXT("TP"), FMath::Min(Sole[0], Sole[1]), A[0], B[0], A[1], B[1], St, Src->SmoothedSpeed,
		Src->TurnOffset, Src->Turn && Src->Turn->Clip ? TEXT("giro") : TEXT("-"), Src->FootFloorOffset, AnkleFwd);
}
