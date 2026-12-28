// MW19Ragdoll.cpp — ver el header.
#include "MW19Ragdoll.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "keeper.h"
#include "MW19BodyAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UObject/StrongObjectPtr.h"

static TAutoConsoleVariable<float> CVarRagdollHitImpulse(TEXT("cg_ragdollHitImpulse"), 320.f,
	TEXT("Ragdoll: cambio de velocidad (cm/s) del cuerpo impactado en la dirección de la bala."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollPush(TEXT("cg_ragdollPush"), 70.f,
	TEXT("Ragdoll: empujón general (cm/s) de todo el cuerpo en la dirección de la bala."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollInherit(TEXT("cg_ragdollInherit"), 1.f,
	TEXT("Ragdoll: cuánto de la velocidad de la animación de muerte heredan los cuerpos (0-1)."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarRagdollLimitLog(TEXT("cg_ragdollLimitLog"), 0,
	TEXT("1 = al soltar el ragdoll escribe el ángulo de cada articulación contra su límite ([RAGDOLL] FUERA = arranca violando el límite)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDeathAnimTime(TEXT("cg_deathAnimTime"), 0.6f,
	TEXT("Segundos del clip de muerte antes de pasar a ragdoll (0 = ragdoll directo)."), ECVF_Default);

// ---------------- Peso del ragdoll (2026-12-09) ----------------
// Al terminar el clip de muerte el cuerpo caía liviano y blando: gravedad x1, articulaciones solo con un freno de velocidad
// (sin tono: las extremidades colgaban hasta el límite como trapos), material por defecto (rebote y patinada) y la misma
// amortiguación en el aire que en el piso. Se agrega, solo mientras dura el ragdoll y sin tocar los Physics Assets:
//   - gravedad extra (cg_ragdollGravityScale) y masa x cg_ragdollMassScale;
//   - tono muscular residual: drive SLERP de cada articulación hacia la pose del momento en que se soltó el ragdoll, que se
//     afloja en cg_ragdollMuscleDecay s (de cg_ragdollMuscleStiff a cg_ragdollMuscleStiffEnd) con fricción articular;
//   - material sin rebote (restitución 0, combinación mínima) y con agarre (fricción, combinación máxima);
//   - al tocar el piso cada cuerpo pasa a amortiguación alta y pierde la velocidad hacia arriba (impacto seco, sin rebote).
static TAutoConsoleVariable<int32> CVarRagdollWeight(TEXT("cg_ragdollWeight"), 1,
	TEXT("1 = ragdoll con peso (gravedad extra, tono muscular que se afloja, material sin rebote, frenado al tocar el piso). 0 = como antes."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollGravityScale(TEXT("cg_ragdollGravityScale"), 1.6f,
	TEXT("Ragdoll: escala de la gravedad del cuerpo muerto (1 = la del mundo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollMassScale(TEXT("cg_ragdollMassScale"), 1.25f,
	TEXT("Ragdoll: escala de la masa de todos los cuerpos (Physics Asset ~80 kg; 1,25 = ~100 kg con equipo)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollMuscleStiff(TEXT("cg_ragdollMuscleStiff"), 140.f,
	TEXT("Ragdoll: rigidez (1/s², modo aceleración) del tono muscular al soltar el ragdoll. 0 = sin tono."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollMuscleStiffEnd(TEXT("cg_ragdollMuscleStiffEnd"), 25.f,
	TEXT("Ragdoll: rigidez residual que queda después de cg_ragdollMuscleDecay."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollMuscleDamp(TEXT("cg_ragdollMuscleDamp"), 12.f,
	TEXT("Ragdoll: fricción articular (amortiguación del drive, 1/s) al soltar el ragdoll; baja a la mitad con el tono."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollMuscleDecay(TEXT("cg_ragdollMuscleDecay"), 1.2f,
	TEXT("Ragdoll: segundos en que el tono muscular pasa de cg_ragdollMuscleStiff a cg_ragdollMuscleStiffEnd (curva en S)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollArmDecay(TEXT("cg_ragdollArmDecay"), 0.4f,
	TEXT("Ragdoll: segundos en que los brazos pierden todo el tono (si no, un cuerpo boca abajo queda apoyado en los codos como si apuntara)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollArmSplay(TEXT("cg_ragdollArmSplay"), 110.f,
	TEXT("Ragdoll: cm/s con que un brazo vertical debajo del pecho se abre hacia afuera y adelante (0 = el cuerpo puede quedar apoyado en los codos)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarRagdollMuscleInvert(TEXT("cg_ragdollMuscleInvert"), 0,
	TEXT("Ragdoll (diagnóstico): 1 = invierte la convención del objetivo del drive (padre->hijo en vez de hijo respecto del padre)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollFriction(TEXT("cg_ragdollFriction"), 1.1f,
	TEXT("Ragdoll: fricción del material del cuerpo (combinación máxima con el piso)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollGroundLinDamp(TEXT("cg_ragdollGroundLinDamp"), 1.2f,
	TEXT("Ragdoll: amortiguación lineal de un cuerpo apoyado en el piso (en el aire queda la del Physics Asset, 0,05)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollGroundAngDamp(TEXT("cg_ragdollGroundAngDamp"), 2.5f,
	TEXT("Ragdoll: amortiguación angular de un cuerpo apoyado en el piso (en el aire 0,35)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarRagdollGroundBounce(TEXT("cg_ragdollGroundBounce"), 0.2f,
	TEXT("Ragdoll: fracción de la velocidad hacia arriba que conserva un cuerpo al tocar el piso (0 = nada de rebote)."), ECVF_Default);

namespace
{
	struct FRagdollWeightState
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		float Time = 0.f;
		TArray<FQuat> Targets;      // por restricción (Mesh->Constraints), relativo hijo/padre en sus marcos
		TArray<uint8> Grounded;     // por cuerpo (Mesh->Bodies)
		TArray<uint8> Arm;          // por restricción: hombro, codo o muñeca
		float NextLog = 0.1f;
		int32 Rescued = 0;          // cuadros-cuerpo sacados del piso
	};
	TArray<FRagdollWeightState> GRagdollStates;
	FTSTicker::FDelegateHandle GRagdollTicker;
	TStrongObjectPtr<UPhysicalMaterial> GRagdollMaterial;

	FQuat RelativeJoint(const USkeletalMeshComponent* Mesh, const FConstraintInstance* CI, bool& bOk)
	{
		const FBodyInstance* Child = Mesh->GetBodyInstance(CI->ConstraintBone1);
		const FBodyInstance* Parent = Mesh->GetBodyInstance(CI->ConstraintBone2);
		bOk = Child && Parent && Child->IsValidBodyInstance() && Parent->IsValidBodyInstance();
		if (!bOk) return FQuat::Identity;
		const FQuat F1 = (CI->GetRefFrame(EConstraintFrame::Frame1) * Child->GetUnrealWorldTransform()).GetRotation();
		const FQuat F2 = (CI->GetRefFrame(EConstraintFrame::Frame2) * Parent->GetUnrealWorldTransform()).GetRotation();
		return CVarRagdollMuscleInvert.GetValueOnGameThread() != 0 ? (F1.Inverse() * F2).GetNormalized() : (F2.Inverse() * F1).GetNormalized();
	}

	// Hueco entre el punto más bajo de las cápsulas del cuerpo y el piso justo debajo de cada una (negativo = metida).
	// El AABB del cuerpo no sirve: incluye formas de solo-impacto y se agranda al rotar la cápsula.
	float CapsuleFloorGap(UWorld* World, const FBodyInstance* BI, const FCollisionQueryParams& Q)
	{
		const UBodySetup* Setup = BI->GetBodySetup();
		if (!Setup || BI->GetCollisionEnabled() == ECollisionEnabled::QueryOnly || BI->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return 1e9f;
		const FTransform BT = BI->GetUnrealWorldTransform();
		float MinGap = 1e9f;
		for (const FKSphylElem& E : Setup->AggGeom.SphylElems)
		{
			const FTransform ET = E.GetTransform() * BT;
			FHitResult F;
			// Solo el mapa: con el canal Visibility otro cuerpo encima contaba como piso y el rescate lo empujaba para arriba.
			if (!World->LineTraceSingleByObjectType(F, ET.GetLocation() + FVector(0, 0, 60.f), ET.GetLocation() - FVector(0, 0, 300.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
			if (F.bStartPenetrating) continue; // el rayo arranca adentro de una pared: no es piso (daba -77 cm y el rescate empujaba para siempre)
			MinGap = FMath::Min(MinGap, float(ET.GetLocation().Z - F.ImpactPoint.Z - E.Radius - FMath::Abs(ET.GetRotation().GetAxisZ().Z) * E.Length * 0.5f));
		}
		return MinGap;
	}

	bool TickRagdollWeight(float RealDelta)
	{
		for (int32 s = GRagdollStates.Num() - 1; s >= 0; --s)
		{
			FRagdollWeightState& St = GRagdollStates[s];
			USkeletalMeshComponent* Mesh = St.Mesh.Get();
			UWorld* World = Mesh ? Mesh->GetWorld() : nullptr;
			if (!Mesh || !World || !Mesh->IsSimulatingPhysics() || St.Time > 8.f)
			{
				GRagdollStates.RemoveAtSwap(s);
				continue;
			}
			if (World->IsPaused()) continue;
			const float Dt = World->GetDeltaSeconds();
			St.Time += Dt;

			// Tono muscular que se afloja (curva en S).
			const float Decay = FMath::Max(CVarRagdollMuscleDecay.GetValueOnGameThread(), 0.01f);
			const float A = FMath::Clamp(St.Time / Decay, 0.f, 1.f);
			const float S = A * A * (3.f - 2.f * A);
			const float Stiff = FMath::Lerp(CVarRagdollMuscleStiff.GetValueOnGameThread(), CVarRagdollMuscleStiffEnd.GetValueOnGameThread(), S);
			const float Damp = FMath::Lerp(CVarRagdollMuscleDamp.GetValueOnGameThread(), CVarRagdollMuscleDamp.GetValueOnGameThread() * 0.5f, S);
			if (St.Time - Dt < Decay + 0.1f)
			{
				const float ArmA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(St.Time / FMath::Max(CVarRagdollArmDecay.GetValueOnGameThread(), 0.01f), 0.f, 1.f));
				for (int32 c = 0; c < Mesh->Constraints.Num(); ++c)
				{
					FConstraintInstance* CI = Mesh->Constraints[c];
					if (!CI) continue;
					const bool bArm = St.Arm.IsValidIndex(c) && St.Arm[c] != 0;
					CI->SetAngularDriveParams(bArm ? Stiff * 0.5f * (1.f - ArmA) : Stiff, bArm ? FMath::Lerp(Damp, 3.f, ArmA) : Damp, 0.f);
				}
			}

			// Piso bajo cada cuerpo (no bajo la cadera: con un cordón o desnivel la pierna quedaba "adentro" del piso de la cadera).
			FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19RagdollWeightFloor), false, Mesh->GetOwner());
			Q.AddIgnoredComponent(Mesh);

			const float GravZ = World->GetGravityZ() * (FMath::Max(CVarRagdollGravityScale.GetValueOnGameThread(), 0.f) - 1.f);
			const float LinG = CVarRagdollGroundLinDamp.GetValueOnGameThread(), AngG = CVarRagdollGroundAngDamp.GetValueOnGameThread();
			const float Bounce = FMath::Clamp(CVarRagdollGroundBounce.GetValueOnGameThread(), 0.f, 1.f);
			St.Grounded.SetNumZeroed(Mesh->Bodies.Num());
			int32 NumGround = 0;
			float MaxUp = 0.f;
			for (int32 i = 0; i < Mesh->Bodies.Num(); ++i)
			{
				FBodyInstance* BI = Mesh->Bodies[i];
				if (!BI || !BI->IsValidBodyInstance() || !BI->IsInstanceSimulatingPhysics()) continue;
				const float Gap = CapsuleFloorGap(World, BI, Q);
				const bool bOn = Gap < 3.f;
				// Gravedad extra solo en el aire: apoyado, sumada al tono muscular, empujaba tobillos/muñecas a través del piso.
				if (!bOn && !FMath::IsNearlyZero(GravZ)) BI->AddForce(FVector(0.f, 0.f, GravZ), false, true);
				if (bOn) ++NumGround;
				// Rescate: el tono muscular puede sostener un pie metido en el piso (el solver lo empuja y la articulación lo vuelve a
				// meter). Si una cápsula queda más de 3 cm adentro, se le da la velocidad justa para salir.
				if (Gap < -3.f)
				{
					FVector V = BI->GetUnrealWorldVelocity();
					const float Out = FMath::Min(-Gap * 10.f, 150.f);
					if (V.Z < Out) { V.Z = Out; BI->SetLinearVelocity(V, false); ++St.Rescued; }
				}
				// Rebote: solo en el cuadro en que el cuerpo toca el piso y si no está metido en él (la velocidad hacia arriba de un
				// cuerpo metido es la que usa el solver para sacarlo: cortarla lo dejaba 17 cm adentro).
				if (bOn && St.Grounded[i] == 0 && Gap > -1.f)
				{
					FVector V = BI->GetUnrealWorldVelocity();
					if (V.Z > 15.f) { MaxUp = FMath::Max(MaxUp, (float)V.Z); V.Z *= Bounce; BI->SetLinearVelocity(V, false); }
				}
				if (bOn != (St.Grounded[i] != 0))
				{
					// Apoyado: frena seco. En el aire vuelve a la amortiguación del Physics Asset (la caída la manda la gravedad).
					const UBodySetup* BS = BI->GetBodySetup();
					BI->LinearDamping = bOn ? LinG : (BS ? BS->DefaultInstance.LinearDamping : 0.05f);
					BI->AngularDamping = bOn ? AngG : (BS ? BS->DefaultInstance.AngularDamping : 0.35f);
					BI->UpdateDampingProperties();
					St.Grounded[i] = bOn ? 1 : 0;
				}
			}

			// Boca abajo con el brazo parado bajo el pecho: la fricción del codo aguanta el torso y el cuerpo queda como apuntando. El
			// brazo resbala hacia afuera y adelante hasta que el pecho baja.
			const float Splay = CVarRagdollArmSplay.GetValueOnGameThread();
			if (Splay > 0.f && St.Time > 0.05f && St.Time < 1.8f)
			{
				const FVector Chest = Mesh->GetBoneLocation(TEXT("j_spine4")), Hip = Mesh->GetBoneLocation(TEXT("j_mainroot"));
				const FVector Up2 = (Chest - Hip).GetSafeNormal2D();
				for (const TCHAR* Side : { TEXT("_le"), TEXT("_ri") })
				{
					FBodyInstance* El = Mesh->GetBodyInstance(FName(*(FString(TEXT("j_elbow")) + Side)));
					if (!El || !El->IsValidBodyInstance() || Up2.IsNearlyZero()) continue;
					const FVector Sh = Mesh->GetBoneLocation(FName(*(FString(TEXT("j_shoulder")) + Side))), Eb = Mesh->GetBoneLocation(FName(*(FString(TEXT("j_elbow")) + Side)));
					const int32 Idx = Mesh->Bodies.Find(El);
					const float Steep = -(Eb - Sh).GetSafeNormal().Z;
					if (Steep < 0.4f || !St.Grounded.IsValidIndex(Idx) || St.Grounded[Idx] == 0) continue;
					FVector Lat = (Sh - Chest) - Up2 * FVector::DotProduct(Sh - Chest, Up2);
					Lat = (Lat.GetSafeNormal2D() * 0.85f + Up2 * 0.5f).GetSafeNormal2D();
					if (Lat.IsNearlyZero()) continue;
					const float Want = Splay * FMath::Clamp((Steep - 0.4f) / 0.25f, 0.f, 1.f);
					FVector V = El->GetUnrealWorldVelocity();
					const float Has = FVector::DotProduct(V, Lat);
					if (Has < Want) El->SetLinearVelocity(V + Lat * (Want - Has), false);
				}
			}

			// Ya asentado: se duerme (si no, una mano o un tobillo apoyado seguía temblando 10-25 cm/s). Un tiro lo despierta.
			if (St.Time > 3.f && NumGround >= 6)
			{
				float VMax = 0.f;
				for (const FBodyInstance* BI : Mesh->Bodies) if (BI && BI->IsValidBodyInstance()) VMax = FMath::Max(VMax, (float)BI->GetUnrealWorldVelocity().Size());
				if (VMax < 35.f) { Mesh->PutAllRigidBodiesToSleep(); GRagdollStates.RemoveAtSwap(s); continue; }
			}

			// cg_ragdollLog: error medio de las articulaciones contra la pose objetivo (si crece, la convención está al revés).
			static IConsoleVariable* LogVar = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_ragdollLog"));
			if (LogVar && LogVar->GetInt() != 0 && St.Time >= St.NextLog && St.Time < 3.f)
			{
				St.NextLog += St.Time < 1.f ? 0.1f : 0.5f;
				float Sum = 0.f, Max = 0.f, WMax = 0.f; int32 N = 0;
				for (int32 c = 0; c < Mesh->Constraints.Num() && c < St.Targets.Num(); ++c)
				{
					bool bOk = false;
					const FQuat R = Mesh->Constraints[c] ? RelativeJoint(Mesh, Mesh->Constraints[c], bOk) : FQuat::Identity;
					if (!bOk) continue;
					const float E = FMath::RadiansToDegrees(R.AngularDistance(St.Targets[c]));
					Sum += E; Max = FMath::Max(Max, E); ++N;
				}
				for (const FBodyInstance* BI : Mesh->Bodies) if (BI && BI->IsValidBodyInstance()) WMax = FMath::Max(WMax, FMath::RadiansToDegrees((float)BI->GetUnrealWorldAngularVelocityInRadians().Size()));
				UE_LOG(LogKeeper, Display, TEXT("[RAGWEIGHT] %s t=%.2f tono %.0f/%.1f | articulaciones vs pose de muerte: media %.1f° max %.1f° | en el piso %d/%d | rebote cortado %.0f cm/s | rescates %d | giro max %.0f°/s"),
					*GetNameSafe(Mesh->GetOwner()), St.Time, Stiff, Damp, N > 0 ? Sum / N : 0.f, Max, NumGround, Mesh->Bodies.Num(), MaxUp, St.Rescued, WMax);
			}
		}
		if (GRagdollStates.Num() == 0)
		{
			GRagdollTicker.Reset();
			return false;
		}
		return true;
	}

	void StartRagdollWeight(USkeletalMeshComponent* Mesh)
	{
		GRagdollStates.RemoveAll([Mesh](const FRagdollWeightState& S) { return !S.Mesh.IsValid() || S.Mesh.Get() == Mesh; });
		if (CVarRagdollWeight.GetValueOnGameThread() == 0) return;
		if (!GRagdollMaterial.IsValid())
		{
			UPhysicalMaterial* PM = NewObject<UPhysicalMaterial>(GetTransientPackage(), TEXT("PM_MW19Ragdoll"));
			PM->Friction = CVarRagdollFriction.GetValueOnGameThread();
			PM->StaticFriction = PM->Friction * 1.2f;
			PM->Restitution = 0.f;
			PM->bOverrideFrictionCombineMode = true;
			PM->FrictionCombineMode = EFrictionCombineMode::Max;
			PM->bOverrideRestitutionCombineMode = true;
			PM->RestitutionCombineMode = EFrictionCombineMode::Min;
			GRagdollMaterial.Reset(PM);
		}
		Mesh->SetPhysMaterialOverride(GRagdollMaterial.Get());
		const float MassScale = FMath::Max(CVarRagdollMassScale.GetValueOnGameThread(), 0.1f);
		for (FBodyInstance* BI : Mesh->Bodies)
		{
			if (!BI || !BI->IsValidBodyInstance()) continue;
			BI->SetMassScale(MassScale);
			BI->SetUseCCD(true); // extremidades rápidas + gravedad extra: sin CCD el tobillo atravesaba el piso
			const UBodySetup* BS = BI->GetBodySetup();
			BI->LinearDamping = BS ? BS->DefaultInstance.LinearDamping : 0.05f;
			BI->AngularDamping = BS ? BS->DefaultInstance.AngularDamping : 0.35f;
			BI->UpdateDampingProperties();
		}
		FRagdollWeightState St;
		St.Mesh = Mesh;
		St.Targets.SetNum(Mesh->Constraints.Num());
		St.Arm.SetNumZeroed(Mesh->Constraints.Num());
		const float Stiff = CVarRagdollMuscleStiff.GetValueOnGameThread(), Damp = CVarRagdollMuscleDamp.GetValueOnGameThread();
		int32 Driven = 0;
		for (int32 c = 0; c < Mesh->Constraints.Num(); ++c)
		{
			FConstraintInstance* CI = Mesh->Constraints[c];
			if (!CI) continue;
			const FString Bone = CI->ConstraintBone1.ToString();
			St.Arm[c] = Bone.Contains(TEXT("shoulder")) || Bone.Contains(TEXT("elbow")) || Bone.Contains(TEXT("wrist"));
			bool bOk = false;
			St.Targets[c] = RelativeJoint(Mesh, CI, bOk);
			if (!bOk) continue;
			// Tono: vuelve hacia la pose con que murió (no hacia la de referencia en T), con fricción articular.
			CI->SetAngularDriveMode(EAngularDriveMode::SLERP);
			CI->SetAngularDriveAccelerationMode(true);
			CI->SetOrientationDriveSLERP(Stiff > 0.f);
			CI->SetAngularVelocityDriveSLERP(true);
			CI->SetAngularOrientationTarget(St.Targets[c]);
			CI->SetAngularVelocityTarget(FVector::ZeroVector);
			CI->SetAngularDriveParams(Stiff, Damp, 0.f);
			++Driven;
		}
		GRagdollStates.Add(MoveTemp(St));
		if (!GRagdollTicker.IsValid())
		{
			GRagdollTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickRagdollWeight));
		}
		UE_LOG(LogKeeper, Display, TEXT("[RAGWEIGHT] %s: gravedad x%.2f, masa x%.2f, tono %.0f -> %.0f en %.1f s en %d articulaciones, friccion %.2f sin rebote"),
			*GetNameSafe(Mesh->GetOwner()), CVarRagdollGravityScale.GetValueOnGameThread(), MassScale, Stiff, CVarRagdollMuscleStiffEnd.GetValueOnGameThread(),
			CVarRagdollMuscleDecay.GetValueOnGameThread(), Driven, CVarRagdollFriction.GetValueOnGameThread());
	}

	void StopRagdollWeight(USkeletalMeshComponent* Mesh)
	{
		GRagdollStates.RemoveAll([Mesh](const FRagdollWeightState& S) { return !S.Mesh.IsValid() || S.Mesh.Get() == Mesh; });
		Mesh->SetPhysMaterialOverride(nullptr);
		for (FBodyInstance* BI : Mesh->Bodies)
		{
			if (BI && BI->IsValidBodyInstance()) { BI->SetMassScale(1.f); BI->SetUseCCD(false); }
		}
		for (FConstraintInstance* CI : Mesh->Constraints)
		{
			if (!CI) continue;
			CI->SetOrientationDriveSLERP(false);
		}
	}
}

void FMW19RagdollTracker::Sample(const USkeletalMeshComponent* Mesh, float DeltaSeconds)
{
	if (!Mesh) return;
	if (Bones.Num() == 0)
	{
		for (const FBodyInstance* BI : Mesh->Bodies)
		{
			const UBodySetup* BS = BI ? BI->GetBodySetup() : nullptr;
			if (BS) Bones.Add(BS->BoneName);
		}
		Prev.SetNum(Bones.Num());
		Velocity.Init(FVector::ZeroVector, Bones.Num());
		bValid = false;
	}
	for (int32 i = 0; i < Bones.Num(); ++i)
	{
		const FVector P = Mesh->GetBoneLocation(Bones[i]);
		if (bValid && DeltaSeconds > KINDA_SMALL_NUMBER)
		{
			// Suavizado corto: un cuadro suelto con salto de pose no dispara el cuerpo.
			Velocity[i] = FMath::Lerp(Velocity[i], (P - Prev[i]) / DeltaSeconds, 0.6f);
		}
		Prev[i] = P;
	}
	bValid = true;
}

static TAutoConsoleVariable<float> CVarDeathProneTime(TEXT("cg_deathProneTime"), 0.7f,
	TEXT("Muerte cuerpo a tierra: segundos del clip antes del ragdoll (los clips duran 2,2-2,9 s y es el clip el que saca los brazos de abajo del pecho)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarDeathCarry(TEXT("cg_deathCarry"), 1,
	TEXT("1 = al morir el cuerpo sigue con su velocidad (cae si estaba en el aire, patina si corría o hacía slide); 0 = se frena en seco."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDeathFriction(TEXT("cg_deathFriction"), 750.f,
	TEXT("Muerte en el piso: frenado (cm/s²) de la velocidad que traía el cuerpo mientras corre el clip."), ECVF_Default);
static TAutoConsoleVariable<float> CVarCorpseImpulse(TEXT("cg_corpseImpulse"), 190.f,
	TEXT("Tiro a un cuerpo en ragdoll: cambio de velocidad (cm/s) del hueso impactado. 0 = no reacciona."), ECVF_Default);

void FMW19DeathMotion::Begin(const AActor* Owner, const USkeletalMeshComponent* Mesh, const FMW19DeathInfo& Info, float ClipLength, const FVector& ClipVelocity, float InGravityZ)
{
	*this = FMW19DeathMotion();
	GravityZ = InGravityZ;
	const UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	if (!World || !Mesh) return;
	const bool bCarry = CVarDeathCarry.GetValueOnGameThread() != 0;
	const FVector V = Info.Velocity;
	bAir = Info.bInAir && bCarry;
	const float Full = MW19Ragdoll::GetDeathAnimTime(ClipLength);
	if (Info.Context == EMW19DeathContext::Mantle)
	{
		// Colgado del borde: ningún clip sirve, se suelta casi enseguida y cae para atrás.
		Velocity = bCarry ? -Owner->GetActorForwardVector() * 70.f : FVector::ZeroVector;
		bAir = bCarry;
		AnimTime = FMath::Min(Full, 0.1f);
	}
	else if (bAir)
	{
		Velocity = V;
		// El ragdoll arranca un poco antes de tocar el piso: el golpe lo hace la física, no el clip.
		float TGround = 0.6f;
		FHitResult Floor;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19DeathFloor), false, Owner);
		const FVector Hip = Mesh->GetBoneLocation(TEXT("j_mainroot"));
		if (World->LineTraceSingleByObjectType(Floor, Hip, Hip - FVector(0, 0, 2000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
		{
			const float H = FMath::Max(float(Hip.Z - Floor.ImpactPoint.Z) - 60.f, 0.f), G = FMath::Max(-GravityZ, 1.f);
			TGround = (V.Z + FMath::Sqrt(V.Z * V.Z + 2.f * G * H)) / G;
		}
		AnimTime = FMath::Min(Full, FMath::Clamp(TGround - 0.08f, 0.1f, 0.45f));
	}
	else if (Info.Kill.Kind == EMW19DamageKind::Explosive)
	{
		// Los clips de explosión traen el vuelo entero (4 a 6 m): el ragdoll entra cuando ya viene cayendo y el golpe lo hace la física.
		AnimTime = ClipLength * 0.55f;
	}
	else
	{
		// En el piso el clip ya avanza (tag_origin): el actor sigue solo con lo que le falta.
		if (bCarry)
		{
			const FVector H(V.X, V.Y, 0.f);
			const FVector Dir = H.GetSafeNormal();
			Velocity = Dir * FMath::Max(H.Size() - FMath::Max(FVector::DotProduct(ClipVelocity, Dir), 0.), 0.);
		}
		AnimTime = Info.Context == EMW19DeathContext::Slide ? FMath::Min(Full, 0.22f)
			: Info.Stance == EMW19TPStance::Prone ? FMath::Min(ClipLength * 0.7f, CVarDeathProneTime.GetValueOnGameThread()) : Info.Stance == EMW19TPStance::Crouch ? FMath::Min(Full, 0.5f) : Full;
	}
	StartHipZ = Mesh->GetBoneLocation(TEXT("j_mainroot")).Z;
}

bool FMW19DeathMotion::Tick(AActor* Owner, const USkeletalMeshComponent* Mesh, float Dt)
{
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	if (!World || !Mesh) return true;
	Time += Dt;
	const FVector Hip = Mesh->GetBoneLocation(TEXT("j_mainroot"));
	if (CVarDeathCarry.GetValueOnGameThread() != 0)
	{
		// Murió con una parte del otro lado de una pared (tirado con las piernas en el muro): el ragdoll quedaba trabado ahí, temblando.
		// Mientras corre el clip el cuerpo entero sale hacia este lado, y recién después se suelta.
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19DeathEmbed), false, Owner);
		const FVector From = Mesh->GetBoneLocation(TEXT("j_spine4")) + FVector(0, 0, 8.f);
		FVector Out = FVector::ZeroVector;
		float Depth = 0.f;
		for (const TCHAR* Bone : { TEXT("j_mainroot"), TEXT("j_hip_le"), TEXT("j_hip_ri"), TEXT("j_knee_le"), TEXT("j_knee_ri"), TEXT("j_ankle_le"), TEXT("j_ankle_ri"), TEXT("j_head") })
		{
			const FVector At = Mesh->GetBoneLocation(Bone) + FVector(0, 0, 8.f);
			FHitResult W;
			if (!World->LineTraceSingleByObjectType(W, From, At, FCollisionObjectQueryParams(ECC_WorldStatic), Q) || W.bStartPenetrating || FMath::Abs(W.ImpactNormal.Z) > 0.5f) continue;
			const FVector N = FVector(W.ImpactNormal.X, W.ImpactNormal.Y, 0.f).GetSafeNormal();
			const float D = float(FVector::DotProduct(W.ImpactPoint - At, N)) + 12.f;
			if (D > Depth) { Depth = D; Out = N; }
		}
		if (Depth > 0.f && Time < AnimTime + 0.6f)
		{
			FHitResult Block;
			const FVector Step = Out * FMath::Min(Depth, 260.f * Dt);
			if (!World->LineTraceSingleByObjectType(Block, From, From + Out * 40.f, FCollisionObjectQueryParams(ECC_WorldStatic), Q))
			{
				Owner->AddActorWorldOffset(Step);
				Velocity -= Out * FMath::Min(float(FVector::DotProduct(Velocity, Out)), 0.f);
				if (bAir) Velocity.Z += GravityZ * Dt;
				Owner->AddActorWorldOffset(Velocity * Dt);
				bPrev = false;
				Embed = FMath::Max(Embed, Depth);
				return false;
			}
		}
	}
	if (Time >= AnimTime) { Reason = Embed > 0.f ? TEXT("fin del clip, sacado de una pared") : TEXT("fin del clip"); return true; }
	if (CVarDeathCarry.GetValueOnGameThread() != 0)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19DeathMotion), false, Owner);
		const FCollisionObjectQueryParams Static(ECC_WorldStatic); // solo el mapa: otros cuerpos o maniquíes no cuentan
		FHitResult H;
		// Pared: el clip (o la inercia) lleva la cadera o el pecho a través de algo.
		if (bPrev && !PrevHip.Equals(Hip, 0.5f) && World->SweepSingleByObjectType(H, PrevHip, Hip + (Hip - PrevHip) + Velocity * Dt, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(12.f), Q) && H.ImpactNormal.Z < 0.6f)
		{
			Reason = TEXT("pared");
			return true;
		}
		const FVector Chest = Mesh->GetBoneLocation(TEXT("j_spine4")), Head = Mesh->GetBoneLocation(TEXT("j_head"));
		if (World->LineTraceSingleByObjectType(H, Hip, Chest, Static, Q) || World->LineTraceSingleByObjectType(H, Chest, Head, Static, Q))
		{
			Reason = TEXT("torso contra algo");
			return true;
		}
		if (!bAir)
		{
			// Sin piso debajo (borde) o con el piso subiendo (escalera, pendiente): sigue la física.
			const bool bFloor = World->LineTraceSingleByObjectType(H, Hip + FVector(0, 0, 10.f), Hip - FVector(0, 0, 400.f), Static, Q);
			if (!bFloor || H.ImpactPoint.Z < Mesh->GetComponentLocation().Z - 35.f) { Reason = TEXT("sin piso"); return true; }
		}
	}
	PrevHip = Hip;
	bPrev = true;
	if (bAir) Velocity.Z += GravityZ * Dt;
	else if (!Velocity.IsNearlyZero())
	{
		const float S = Velocity.Size();
		Velocity *= FMath::Max(S - CVarDeathFriction.GetValueOnGameThread() * Dt, 0.f) / S;
	}
	if (!Velocity.IsNearlyZero())
	{
		Owner->AddActorWorldOffset(Velocity * Dt);
		PrevHip += Velocity * Dt;
	}
	return false;
}

namespace MW19Ragdoll
{
	bool HitCorpse(const FHitResult& Hit, const FVector& Dir)
	{
		USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Hit.GetComponent());
		if (!Mesh || !Mesh->IsSimulatingPhysics()) return false;
		const float Kick = CVarCorpseImpulse.GetValueOnGameThread();
		FBodyInstance* BI = Hit.BoneName.IsNone() ? nullptr : Mesh->GetBodyInstance(Hit.BoneName);
		if (!BI || Kick <= 0.f) return true;
		// En el punto del impacto (gira el miembro); un poco para arriba, si no la fricción del piso se lo come.
		const FVector D = (Dir.GetSafeNormal() + FVector(0, 0, 0.25f)).GetSafeNormal();
		BI->AddImpulseAtPosition(D * Kick * BI->GetBodyMass(), Hit.ImpactPoint);
		if (FBodyInstance* Core = Mesh->GetBodyInstance(TEXT("j_spine4"))) if (Core != BI) Core->AddImpulse(D * Kick * 0.2f, true);
		UE_LOG(LogKeeper, Display, TEXT("[RAGDOLL] tiro al cuerpo de %s en %s"), *GetNameSafe(Mesh->GetOwner()), *Hit.BoneName.ToString());
		return true;
	}

	void LogSettle(const USkeletalMeshComponent* Mesh, float Time, const TCHAR* Who)
	{
		UWorld* World = Mesh ? Mesh->GetWorld() : nullptr;
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!World || !Asset) return;
		const FVector Hip = Mesh->GetBoneLocation(TEXT("j_mainroot"));
		FHitResult Floor;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19RagdollFloor), false, Mesh->GetOwner());
		Q.AddIgnoredComponent(Mesh);
		if (!World->LineTraceSingleByObjectType(Floor, Hip + FVector(0, 0, 50.f), Hip - FVector(0, 0, 500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return;
		const float FZ = Floor.ImpactPoint.Z;
		float MaxV = 0.f, MinGap = TNumericLimits<float>::Max();
		FName MinGapBone;
		for (const FBodyInstance* BI : Mesh->Bodies)
		{
			if (!BI || !BI->IsValidBodyInstance()) continue;
			MaxV = FMath::Max(MaxV, (float)BI->GetUnrealWorldVelocity().Size());
			// Punto más bajo de cada cápsula que choca con el mundo (los cuerpos solo de impacto no cuentan).
			const UBodySetup* Setup = Cast<UBodySetup>(BI->BodySetup.Get());
			if (!Setup || BI->GetCollisionEnabled() == ECollisionEnabled::QueryOnly || BI->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
			const FTransform BT = BI->GetUnrealWorldTransform();
			for (const FKSphylElem& E : Setup->AggGeom.SphylElems)
			{
				const FTransform ET = E.GetTransform() * BT;
				// Piso bajo la propia cápsula (un cordón o desnivel bajo la pierna no es una penetración).
				float LocalFZ = FZ;
				FHitResult LF;
				if (World->LineTraceSingleByObjectType(LF, ET.GetLocation() + FVector(0, 0, 60.f), ET.GetLocation() - FVector(0, 0, 300.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) && !LF.bStartPenetrating) LocalFZ = LF.ImpactPoint.Z;
				const float G = float(ET.GetLocation().Z - LocalFZ - E.Radius - FMath::Abs(ET.GetRotation().GetAxisZ().Z) * E.Length * 0.5f);
				if (G < MinGap) { MinGap = G; MinGapBone = Setup->BoneName; }
			}
		}
		// Frente del pecho: el eje local de j_spine4 que en la pose de referencia apunta a +X (adelante) del componente.
		const FReferenceSkeleton& R = Asset->GetRefSkeleton();
		const int32 S4 = R.FindBoneIndex(TEXT("j_spine4"));
		float FrontZ = 0.f, RefBackX = 0.f;
		if (S4 != INDEX_NONE)
		{
			FTransform RefCS = R.GetRefBonePose()[S4];
			for (int32 P = R.GetParentIndex(S4); P != INDEX_NONE; P = R.GetParentIndex(P)) RefCS = RefCS * R.GetRefBonePose()[P];
			const FVector LocalFwd = RefCS.InverseTransformVectorNoScale(FVector::ForwardVector);
			FrontZ = Mesh->GetBoneQuaternion(TEXT("j_spine4")).RotateVector(LocalFwd).Z;
			RefBackX = RefCS.GetLocation().X;
		}
		const float Chest = Mesh->GetBoneLocation(TEXT("j_spine4")).Z - FZ;
		UE_LOG(LogKeeper, Display, TEXT("[RAGDOLL] %s t=%.2f cadera %.1f pecho %.1f cabeza %.1f | hueco min %.1f (%s) | %s (frente z %.2f) | j_spine4 ref x %.1f | vmax %.0f"), Who, Time,
			Hip.Z - FZ, Chest, Mesh->GetBoneLocation(TEXT("j_head")).Z - FZ, MinGap, *MinGapBone.ToString(), FrontZ > 0.5f ? TEXT("boca arriba") : (FrontZ < -0.5f ? TEXT("boca abajo") : TEXT("de costado")),
			FrontZ, RefBackX, MaxV);
	}

	void Start(USkeletalMeshComponent* Mesh, const FMW19RagdollTracker* Tracker, const FVector& ShotDir, const FVector& HitPoint, FName HitBone, const FVector& BaseVelocity)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(MW19_RagdollStart);
		if (!Mesh) return;
		Mesh->SetCollisionObjectType(ECC_PhysicsBody);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		// Los cuerpos no chocan entre sí: morir encima de otro cadáver los encimaba y el solver los despedía por el aire.
		Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Mesh->SetAllBodiesSimulatePhysics(true);
		Mesh->SetSimulatePhysics(true);
		Mesh->WakeAllRigidBodies();
		Mesh->bBlendPhysics = true;

		// Diagnóstico: articulaciones que arrancan fuera de su límite (el solver las corrige de golpe y lanza el cuerpo).
		if (CVarRagdollLimitLog.GetValueOnGameThread() != 0)
		{
			for (const FConstraintInstance* CI : Mesh->Constraints)
			{
				if (!CI) continue;
				const float S1 = FMath::RadiansToDegrees(CI->GetCurrentSwing1()), S2 = FMath::RadiansToDegrees(CI->GetCurrentSwing2());
				const float Tw = FMath::RadiansToDegrees(CI->GetCurrentTwist());
				const bool bOut = FMath::Abs(S1) > CI->GetAngularSwing1Limit() + 3.f || FMath::Abs(S2) > CI->GetAngularSwing2Limit() + 3.f
					|| FMath::Abs(Tw) > CI->GetAngularTwistLimit() + 3.f;
				UE_LOG(LogKeeper, Display, TEXT("[RAGDOLL] %s %-22s swing1 %6.1f/%4.0f swing2 %6.1f/%4.0f twist %6.1f/%4.0f"), bOut ? TEXT("FUERA") : TEXT("ok   "),
					*CI->ConstraintBone1.ToString(), S1, CI->GetAngularSwing1Limit(), S2, CI->GetAngularSwing2Limit(), Tw, CI->GetAngularTwistLimit());
			}
		}

		// Velocidad heredada del clip de muerte.
		const float Inherit = FMath::Clamp(CVarRagdollInherit.GetValueOnGameThread(), 0.f, 1.f);
		int32 Inherited = 0;
		float MaxInherited = 0.f;
		FName MaxBone;
		if (Tracker && Tracker->bValid && Inherit > 0.f)
		{
			for (FBodyInstance* BI : Mesh->Bodies)
			{
				const UBodySetup* BS = BI ? BI->GetBodySetup() : nullptr;
				const int32 I = BS ? Tracker->Bones.IndexOfByKey(BS->BoneName) : INDEX_NONE;
				if (I == INDEX_NONE) continue;
				// El tope es sobre el movimiento del clip: la velocidad propia del cuerpo (caída, slide) pasa entera.
				const FVector V = BaseVelocity + (Tracker->Velocity[I] - BaseVelocity).GetClampedToMaxSize(600.f) * Inherit;
				BI->SetLinearVelocity(V, false);
				if (V.Size() > MaxInherited) { MaxInherited = V.Size(); MaxBone = BS->BoneName; }
				++Inherited;
			}
		}

		// Impulso de la bala: el cuerpo del hueso impactado (o el más cercano al punto) y un empujón general.
		const FVector Dir = ShotDir.GetSafeNormal();
		FBodyInstance* Hit = HitBone.IsNone() ? nullptr : Mesh->GetBodyInstance(HitBone);
		if (!Hit)
		{
			float Best = TNumericLimits<float>::Max();
			for (FBodyInstance* BI : Mesh->Bodies)
			{
				const UBodySetup* BS = BI ? BI->GetBodySetup() : nullptr;
				if (!BS) continue;
				const float D = FVector::DistSquared(Mesh->GetBoneLocation(BS->BoneName), HitPoint);
				if (D < Best) { Best = D; Hit = BI; }
			}
		}
		const float Push = CVarRagdollPush.GetValueOnGameThread();
		for (FBodyInstance* BI : Mesh->Bodies)
		{
			if (BI) BI->AddImpulse(Dir * Push, true);
		}
		if (Hit) Hit->AddImpulse(Dir * CVarRagdollHitImpulse.GetValueOnGameThread(), true);
		StartRagdollWeight(Mesh);
		UE_LOG(LogKeeper, Display, TEXT("[RAGDOLL] %s: %d cuerpos, %d con velocidad heredada (máx %.0f cm/s en %s), impulso en %s"), *GetNameSafe(Mesh->GetOwner()),
			Mesh->Bodies.Num(), Inherited, MaxInherited, *MaxBone.ToString(), Hit && Hit->GetBodySetup() ? *Hit->GetBodySetup()->BoneName.ToString() : TEXT("-"));
	}

	float GetDeathAnimTime(float ClipLength)
	{
		return ClipLength > 0.f ? FMath::Clamp(CVarDeathAnimTime.GetValueOnGameThread(), 0.f, ClipLength * 0.7f) : 0.f;
	}

	void Stop(USkeletalMeshComponent* Mesh)
	{
		if (!Mesh) return;
		StopRagdollWeight(Mesh);
		Mesh->SetSimulatePhysics(false);
		Mesh->SetAllBodiesSimulatePhysics(false);
		Mesh->bBlendPhysics = false;
	}
}
