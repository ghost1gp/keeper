// MW19Ragdoll.cpp — ver el header.
#include "MW19Ragdoll.h"
#include "keeper.h"
#include "Components/SkeletalMeshComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "HAL/IConsoleManager.h"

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

namespace MW19Ragdoll
{
	void LogSettle(const USkeletalMeshComponent* Mesh, float Time, const TCHAR* Who)
	{
		UWorld* World = Mesh ? Mesh->GetWorld() : nullptr;
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!World || !Asset) return;
		const FVector Hip = Mesh->GetBoneLocation(TEXT("j_mainroot"));
		FHitResult Floor;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19RagdollFloor), false, Mesh->GetOwner());
		Q.AddIgnoredComponent(Mesh);
		if (!World->LineTraceSingleByChannel(Floor, Hip + FVector(0, 0, 50.f), Hip - FVector(0, 0, 500.f), ECC_Visibility, Q)) return;
		const float FZ = Floor.ImpactPoint.Z;
		float MaxV = 0.f, MinGap = TNumericLimits<float>::Max();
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
				MinGap = FMath::Min(MinGap, float(ET.GetLocation().Z - FZ - E.Radius - FMath::Abs(ET.GetRotation().GetAxisZ().Z) * E.Length * 0.5f));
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
		UE_LOG(LogKeeper, Display, TEXT("[RAGDOLL] %s t=%.2f cadera %.1f pecho %.1f cabeza %.1f | hueco min %.1f | %s (frente z %.2f) | j_spine4 ref x %.1f | vmax %.0f"), Who, Time,
			Hip.Z - FZ, Chest, Mesh->GetBoneLocation(TEXT("j_head")).Z - FZ, MinGap, FrontZ > 0.5f ? TEXT("boca arriba") : (FrontZ < -0.5f ? TEXT("boca abajo") : TEXT("de costado")),
			FrontZ, RefBackX, MaxV);
	}

	void Start(USkeletalMeshComponent* Mesh, const FMW19RagdollTracker* Tracker, const FVector& ShotDir, const FVector& HitPoint, FName HitBone)
	{
		if (!Mesh) return;
		Mesh->SetCollisionObjectType(ECC_PhysicsBody);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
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
				const FVector V = Tracker->Velocity[I].GetClampedToMaxSize(600.f) * Inherit;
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
		Mesh->SetSimulatePhysics(false);
		Mesh->SetAllBodiesSimulatePhysics(false);
		Mesh->bBlendPhysics = false;
	}
}
