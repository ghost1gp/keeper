// MW19OwnShadow.cpp
// La sombra propia en primera persona. El cuerpo, la cabeza y el arma de tercera persona están ocultos para el dueño y solo dan sombra.
// Con FirstPersonScale el motor dibuja los brazos comprimidos a menos de 10 cm de la cámara, adentro de esa cabeza y detrás de esa arma: la
// sombra que recibían era la de un cuerpo que ahí no debería estar, y barría la imagen al girar, recargar o apuntar. M_OwnShadow aplasta lo que
// queda entre la cámara y el sol en un plano a 14 cm del otro lado, moviendo cada vértice sobre la línea de la luz: la silueta en el piso y en
// las paredes es exactamente la misma, y los brazos solo reciben la sombra del mundo. Scripts/look/own_shadow.py arma el material.
#include "MW19Character.h"
#include "MW19FaceMeshComponent.h"
#include "MW19WeaponActor.h"
#include "keeper.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/StrongObjectPtr.h"

static TAutoConsoleVariable<int32> CVarOwnShadow(TEXT("cg_ownShadow"), 1,
	TEXT("Sombra del cuerpo propio en primera persona: 1 = en el piso y las paredes, sin caer sobre los brazos ni el arma; 0 = ninguna."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarVMSelfShadow(TEXT("cg_vmSelfShadow"), 1,
	TEXT("1 = los brazos y el arma en primera persona se dan sombra entre sí."), ECVF_Default);

/** Mallas propias que en primera persona son solo sombra, con lo que tenían puesto antes. */
struct FMW19OwnShadow
{
	struct FEntry
	{
		TWeakObjectPtr<UMeshComponent> Comp;
		TArray<TStrongObjectPtr<UMaterialInterface>> Old;
		float OldScale = 1.f;
	};
	TArray<FEntry> Entries;
	TStrongObjectPtr<UMaterialInstanceDynamic> Body, Gun;
	FVector Sun = FVector::ZeroVector;

	static bool Wears(const UMeshComponent& C, const UMaterialInterface* M)
	{
		const int32 N = C.GetNumMaterials();
		if (C.OverrideMaterials.Num() < N) return false;
		for (int32 i = 0; i < N; ++i) if (C.OverrideMaterials[i] != M) return false;
		return true;
	}
	void Dress(UMeshComponent& C, UMaterialInterface* M)
	{
		FEntry* E = Entries.FindByPredicate([&](const FEntry& X) { return X.Comp == &C; });
		if (E && Wears(C, M)) return;
		if (!E)
		{
			E = &Entries.AddDefaulted_GetRef();
			E->Comp = &C;
			E->OldScale = C.BoundsScale;
			// Los vértices se corren hasta un metro: sin agrandar los límites, el motor descarta la pieza.
			const float R = FMath::Max(C.Bounds.SphereRadius, 1.f);
			C.SetBoundsScale((R + 100.f) / R);
		}
		E->Old.Reset();
		for (UMaterialInterface* O : C.OverrideMaterials) E->Old.Emplace(O == Body.Get() || O == Gun.Get() ? nullptr : O);
		for (int32 i = 0; i < C.GetNumMaterials(); ++i) C.SetMaterial(i, M);
	}
	void Undress(FEntry& E)
	{
		UMeshComponent* C = E.Comp.Get();
		if (!C) return;
		for (int32 i = 0; i < C->GetNumMaterials(); ++i) C->SetMaterial(i, E.Old.IsValidIndex(i) ? E.Old[i].Get() : nullptr);
		C->SetBoundsScale(E.OldScale);
	}
};

// Los brazos y el arma en primera persona dan sombra en el lugar donde se ven (comprimidos junto a la cámara): se la dan entre ellos con la forma
// justa, y al piso no llega nada que no tape ya la cabeza.
void AMW19Character::UpdateViewmodelShadow()
{
	const bool bOn = CVarVMSelfShadow.GetValueOnGameThread() != 0;
	auto Set = [bOn](UPrimitiveComponent* C)
	{
		if (!C || C->CastShadow == bOn) return;
		C->bCastDynamicShadow = true;
		C->SetCastShadow(bOn);
	};
	Set(FirstPersonArmsMesh);
	Set(EquipViewMesh);
	if (CurrentWeapon) for (USkeletalMeshComponent* M : CurrentWeapon->GetAllMeshComponents()) Set(M);
}

void AMW19Character::UpdateOwnShadow()
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body || !IsLocalHuman()) return;
	UpdateViewmodelShadow();
	// Ocultas para el dueño, pero con sombra: el cuerpo, la cabeza y el arma de la mano (si no está guardada).
	const bool bShadow = CVarOwnShadow.GetValueOnGameThread() != 0;
	auto Hidden = [](UPrimitiveComponent* M, bool bOn)
	{
		if (!M || M->bCastHiddenShadow == bOn) return;
		M->bCastHiddenShadow = bOn;
		M->MarkRenderStateDirty();
	};
	Hidden(Body, bShadow);
	Hidden(HeadMesh, bShadow);
	if (ThirdPersonWeapon) for (USkeletalMeshComponent* M : ThirdPersonWeapon->GetAllMeshComponents()) Hidden(M, bShadow && !ThirdPersonWeapon->IsHidden());
	// Solo mientras se mira por estos ojos: una cámara suelta ve el cuerpo con sus materiales.
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const bool bWant = bShadow && !bDead && bFPBodyLinked && Body->bOwnerNoSee && PC && PC->GetViewTarget() == this;
	if (!bWant && !OwnShadow) return;
	if (!bWant)
	{
		for (FMW19OwnShadow::FEntry& E : OwnShadow->Entries) OwnShadow->Undress(E);
		OwnShadow.Reset();
		return;
	}
	if (!OwnShadow)
	{
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_main/fx/M_OwnShadow.M_OwnShadow"));
		if (!Mat) return;
		OwnShadow = MakeShared<FMW19OwnShadow>();
		OwnShadow->Body.Reset(UMaterialInstanceDynamic::Create(Mat, this));
		OwnShadow->Gun.Reset(UMaterialInstanceDynamic::Create(Mat, this));
		// Los caños tienen triángulos de 30 cm: con el radio del cuerpo cruzaban la columna sin que ninguna punta cayera adentro.
		OwnShadow->Gun->SetScalarParameterValue(TEXT("Radio"), 80.f);
	}
	OwnShadow->Entries.RemoveAll([](const FMW19OwnShadow::FEntry& E) { return !E.Comp.IsValid(); });
	OwnShadow->Dress(*Body, OwnShadow->Body.Get());
	if (HeadMesh) OwnShadow->Dress(*HeadMesh, OwnShadow->Body.Get());
	if (EquipBodyMesh) OwnShadow->Dress(*EquipBodyMesh, OwnShadow->Gun.Get());
	if (ThirdPersonWeapon) for (USkeletalMeshComponent* M : ThirdPersonWeapon->GetAllMeshComponents()) if (M) OwnShadow->Dress(*M, OwnShadow->Gun.Get());
	const ULightComponent* Sun = GetSunLight();
	const FVector ToSun = Sun && Sun->IsVisible() ? -Sun->GetForwardVector() : FVector::ZeroVector;
	if (!ToSun.Equals(OwnShadow->Sun, 1e-5))
	{
		OwnShadow->Sun = ToSun;
		for (UMaterialInstanceDynamic* M : { OwnShadow->Body.Get(), OwnShadow->Gun.Get() }) M->SetVectorParameterValue(TEXT("Sol"), FLinearColor(ToSun));
	}
}

ULightComponent* AMW19Character::GetSunLight()
{
	if (!CachedSun.IsValid())
	{
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { if (It->GetLightComponent() && It->GetLightComponent()->CastShadows) { CachedSun = It->GetLightComponent(); break; } }
	}
	return CachedSun.Get();
}

// cg_sun <elevación> [grados desde donde mira el jugador, a la derecha positivo]: mueve el sol del mapa, para revisar sombras.
static FAutoConsoleCommandWithWorldAndArgs GSunCommand(TEXT("cg_sun"), TEXT("Pruebas: cg_sun <elevación> [azimut respecto de la vista] mueve el sol del mapa."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC || Args.Num() == 0) return;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			if (!L || !L->CastShadows) continue;
			const FRotator ToSun(FCString::Atof(*Args[0]), PC->GetControlRotation().Yaw + (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f), 0.f);
			L->SetMobility(EComponentMobility::Movable);
			L->SetWorldRotation((-ToSun.Vector()).Rotation());
			UE_LOG(LogKeeper, Display, TEXT("[SUN] sol a %.0f° de altura, %.0f° de la vista"), ToSun.Pitch, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f);
			break;
		}
	}));
