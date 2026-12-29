// MW19Effects.cpp
#include "MW19Effects.h"
#include "MW19SpriteFX.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "Engine/Texture.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"

static TAutoConsoleVariable<int32> CVarMuzzleFX(TEXT("cg_muzzleFX"), 1, TEXT("Fogonazo y humo de boca (0 = apagado)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMuzzleSmoke(TEXT("cg_muzzleSmoke"), 0.12f, TEXT("Opacidad del humo de boca en cadera (en ADS se usa un tercio)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMuzzleFlashSize(TEXT("cg_muzzleFlashSize"), 14.f, TEXT("Tamaño (cm) del fogonazo frontal."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarImpactFX(TEXT("cg_impactFX"), 1, TEXT("Efectos y sonido de impacto de bala."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMarks(TEXT("cg_marks"), 160, TEXT("Cuántas marcas (agujeros de bala y quemaduras) quedan a la vez; 0 = ninguna."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMarkLife(TEXT("cg_markLife"), 45.f, TEXT("Segundos que dura una marca antes de borrarse."), ECVF_Default);

namespace
{
	template <typename T>
	T* LoadCached(const FString& Path)
	{
		static TMap<FString, TObjectPtr<UObject>> Cache;
		if (TObjectPtr<UObject>* Found = Cache.Find(Path))
		{
			return Cast<T>(Found->Get());
		}
		T* Obj = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Obj)
		{
			Obj->AddToRoot(); // vive todo el juego (son pocos assets chicos)
		}
		Cache.Add(Path, Obj);
		return Obj;
	}

	UMaterialInterface* Mat(const TCHAR* Name) { return LoadCached<UMaterialInterface>(FString::Printf(TEXT("/Game/_main/fx/%s.%s"), Name, Name)); }
	UTexture* Tex(const TCHAR* Name) { return LoadCached<UTexture>(FString::Printf(TEXT("/Game/_main/fx/tex/%s.%s"), Name, Name)); }

	/** Calcomanía de Size cm de lado mirando a N. Pasado cg_marks se borra la más vieja. */
	void SpawnMark(UWorld* World, const FString& Set, int32 Variants, const FVector& At, const FVector& N, float Size, float Depth, USceneComponent* On, FName Bone)
	{
		static TArray<TWeakObjectPtr<UDecalComponent>> Marks;
		const int32 Max = CVarMarks.GetValueOnGameThread();
		if (!World || Max <= 0 || World->GetNetMode() == NM_DedicatedServer) return;
		const FString Name = FString::Printf(TEXT("MI_decal_%s_%d"), *Set, FMath::RandRange(1, Variants));
		UMaterialInterface* M = LoadCached<UMaterialInterface>(FString::Printf(TEXT("/Game/_main/fx/sheet/%s.%s"), *Name, *Name));
		if (!M) return;
		Marks.RemoveAll([World](const TWeakObjectPtr<UDecalComponent>& D) { return !D.IsValid() || D->GetWorld() != World; });
		while (Marks.Num() >= Max)
		{
			Marks[0]->DestroyComponent();
			Marks.RemoveAt(0);
		}
		const FQuat Face = FQuat(N, FMath::FRandRange(0.f, 2.f * PI)) * FRotationMatrix::MakeFromX(-N).ToQuat();
		const FVector Half(Depth, Size * 0.5f, Size * 0.5f);
		const float Life = FMath::Max(CVarMarkLife.GetValueOnGameThread(), 1.f);
		const bool bMoves = On && On->Mobility == EComponentMobility::Movable;
		UDecalComponent* D = bMoves ? UGameplayStatics::SpawnDecalAttached(M, Half, On, Bone, At, Face.Rotator(), EAttachLocation::KeepWorldPosition, Life)
			: UGameplayStatics::SpawnDecalAtLocation(World, M, Half, At, Face.Rotator(), Life);
		if (!D) return;
		D->SetFadeOut(Life - 2.f, 2.f, false);
		D->FadeScreenSize = 0.003f; // de lejos no se ve: no se dibuja
		Marks.Add(D);
	}
}

void MW19Effects::SpawnBulletHole(UWorld* World, const FHitResult& Hit, EMW19Surface Surface)
{
	if (Cast<USkeletalMeshComponent>(Hit.GetComponent())) return;
	const TCHAR* Set = nullptr;
	int32 N = 3;
	float Size = 10.f; // cm de la textura entera: el agujero ocupa el medio
	switch (Surface)
	{
	case EMW19Surface::Concrete: case EMW19Surface::Brick: case EMW19Surface::Gravel: Set = TEXT("concrete"); N = 4; Size = 15.f; break;
	case EMW19Surface::Plaster: Set = TEXT("plaster"); Size = 17.f; break;
	case EMW19Surface::Dirt: case EMW19Surface::Sand: case EMW19Surface::Grass: Set = TEXT("dirt"); Size = 20.f; break;
	case EMW19Surface::Wood: Set = TEXT("wood"); Size = 11.f; break;
	case EMW19Surface::Metal: Set = TEXT("metal"); Size = 9.f; break;
	case EMW19Surface::MetalThin: Set = TEXT("metal_pen"); Size = 8.f; break;
	case EMW19Surface::Glass: Set = TEXT("glass"); Size = 20.f; break;
	default: return;
	}
	SpawnMark(World, Set, N, Hit.ImpactPoint, Hit.ImpactNormal, Size * FMath::FRandRange(0.88f, 1.12f), 5.f, Hit.GetComponent(), Hit.BoneName);
}

void MW19Effects::WarmMarks(UWorld* World, const FVector& At)
{
	for (const TCHAR* Name : { TEXT("MI_decal_concrete_1"), TEXT("MI_decal_scorch_1") })
	{
		UMaterialInterface* M = LoadCached<UMaterialInterface>(FString::Printf(TEXT("/Game/_main/fx/sheet/%s.%s"), Name, Name));
		if (UDecalComponent* D = M ? UGameplayStatics::SpawnDecalAtLocation(World, M, FVector(3.f), At, FRotator::ZeroRotator, 1.5f) : nullptr) D->FadeScreenSize = 0.f;
	}
	// El polvo, las chispas y el fogonazo, igual: la primera vez no salían.
	for (const TCHAR* Name : { TEXT("M_FX_Dust"), TEXT("M_FX_Add") })
	{
		FMW19SpriteParams P;
		P.Material = Mat(Name);
		P.Life = 1.f; P.SizeStart = P.SizeEnd = 1.f; P.OpacityStart = P.OpacityEnd = 0.002f;
		AMW19SpriteFX::Spawn(World, At, P);
	}
}

void MW19Effects::SpawnScorch(UWorld* World, const FVector& At, const FVector& Normal, EMW19Surface Surface)
{
	if (Surface == EMW19Surface::Flesh || Surface == EMW19Surface::Glass) return;
	// En una pared, poca profundidad: si no, la mancha se estira por el piso de abajo.
	SpawnMark(World, TEXT("scorch"), 3, At, Normal, FMath::FRandRange(300.f, 360.f), FMath::Abs(Normal.Z) > 0.6f ? 45.f : 12.f, nullptr, NAME_None);
}

EMW19Surface MW19Effects::GetSurface(const FHitResult& Hit)
{
	FString N;
	if (const UPrimitiveComponent* C = Hit.GetComponent())
	{
		// 1) Etiqueta del componente "surf_<superficie>" (p. ej. surf_plaster, surf_sheet_metal): manda sobre todo lo demás.
		for (const FName& Tag : C->ComponentTags)
		{
			const FString T = Tag.ToString().ToLower();
			if (T.StartsWith(TEXT("surf_"))) { N = T; break; }
		}
		// 2) Material físico con nombre (PM_Wood, PM_Glass...), 3) nombre del material de render.
		if (N.IsEmpty() && Hit.PhysMaterial.IsValid() && !Hit.PhysMaterial->GetName().Contains(TEXT("Default")))
		{
			N = Hit.PhysMaterial->GetName().ToLower();
		}
		if (N.IsEmpty())
		{
			if (const UMaterialInterface* M = C->GetMaterial(FMath::Max((int32)Hit.ElementIndex, 0)))
			{
				N = M->GetName().ToLower();
			}
		}
		if (N.IsEmpty() && C->GetOwner())
		{
			N = C->GetOwner()->GetName().ToLower();
		}
	}
	if (const AActor* A = Hit.GetActor())
	{
		if (A->IsA(APawn::StaticClass())) return EMW19Surface::Flesh;
	}
	auto Has = [&N](std::initializer_list<const TCHAR*> Keys) { for (const TCHAR* K : Keys) if (N.Contains(K)) return true; return false; };
	if (Has({ TEXT("glass"), TEXT("window") })) return EMW19Surface::Glass;
	if (Has({ TEXT("corrugated"), TEXT("sheet_metal"), TEXT("tin"), TEXT("siding") })) return EMW19Surface::MetalThin;
	if (Has({ TEXT("metal"), TEXT("steel"), TEXT("iron"), TEXT("rust"), TEXT("barrel"), TEXT("container"), TEXT("pipe"), TEXT("chain") })) return EMW19Surface::Metal;
	if (Has({ TEXT("wood"), TEXT("plywood"), TEXT("plank"), TEXT("crate"), TEXT("pallet"), TEXT("osb") })) return EMW19Surface::Wood;
	if (Has({ TEXT("plaster"), TEXT("stucco"), TEXT("drywall") })) return EMW19Surface::Plaster;
	if (Has({ TEXT("brick"), TEXT("cinder"), TEXT("masonry"), TEXT("block") })) return EMW19Surface::Brick;
	if (Has({ TEXT("grass"), TEXT("foliage"), TEXT("leaf"), TEXT("leaves"), TEXT("weed"), TEXT("moss"), TEXT("ivy"), TEXT("tree") })) return EMW19Surface::Grass;
	if (Has({ TEXT("sand"), TEXT("sandbag") })) return EMW19Surface::Sand;
	if (Has({ TEXT("gravel"), TEXT("pebble"), TEXT("rubble") })) return EMW19Surface::Gravel;
	if (Has({ TEXT("dirt"), TEXT("mud"), TEXT("soil"), TEXT("ground") })) return EMW19Surface::Dirt;
	if (Has({ TEXT("canvas"), TEXT("cloth"), TEXT("tarp"), TEXT("fabric"), TEXT("tent"), TEXT("flag"), TEXT("banner") })) return EMW19Surface::Cloth;
	return EMW19Surface::Concrete;
}

USoundBase* MW19Effects::RandomSound(const TCHAR* Folder, const TCHAR* Group, int32 MaxVariations)
{
	static TMap<FString, int32> Last;
	static TMap<FString, int32> Count;
	const FString Key = FString(Folder) + Group;
	int32* NPtr = Count.Find(Key);
	if (!NPtr)
	{
		int32 N = 0;
		for (int32 i = 1; i <= MaxVariations; ++i)
		{
			const FString P = FString::Printf(TEXT("%s%s_%02d.%s_%02d"), Folder, Group, i, Group, i);
			if (!LoadCached<USoundBase>(P)) break;
			N = i;
		}
		NPtr = &Count.Add(Key, N);
	}
	if (*NPtr <= 0) return nullptr;
	int32& L = Last.FindOrAdd(Key, 0);
	int32 I = FMath::RandRange(1, *NPtr);
	if (*NPtr > 1 && I == L) I = I % *NPtr + 1;
	L = I;
	return LoadCached<USoundBase>(FString::Printf(TEXT("%s%s_%02d.%s_%02d"), Folder, Group, I, Group, I));
}

void MW19Effects::SpawnMuzzleFX(UWorld* World, const FVector& VisualMuzzle, const FVector& Forward, bool bADS, int32 ShotIndexInBurst, float Scale)
{
	if (!World || CVarMuzzleFX.GetValueOnGameThread() == 0)
	{
		return;
	}
	const FVector F = Forward.GetSafeNormal();
	const float Size = CVarMuzzleFlashSize.GetValueOnGameThread() * (bADS ? 0.7f : 1.f) * Scale;

	// Fogonazo frontal (estrella), 8 variaciones al azar, ~2 cuadros.
	FMW19SpriteParams Front;
	Front.Material = Mat(TEXT("M_FX_Add"));
	Front.Texture = Tex(TEXT("T_vfx_flash_muzzle_ar_front_sheet_1_e"));
	Front.Cols = 4; Front.Rows = 2; Front.FirstFrame = FMath::RandRange(0, 7);
	Front.Life = 0.035f;
	Front.SizeStart = Size; Front.SizeEnd = Size * 1.25f;
	Front.OpacityStart = bADS ? 0.8f : 1.f; Front.OpacityEnd = 0.6f;
	Front.Intensity = 6.f;
	Front.Color = FLinearColor(1.f, 0.85f, 0.6f);
	Front.Roll = FMath::FRandRange(0.f, 360.f);
	AMW19SpriteFX::Spawn(World, VisualMuzzle + F * 2.f, Front);

	// Llama lateral a lo largo del cañón.
	FMW19SpriteParams Side = Front;
	Side.Texture = Tex(TEXT("T_vfx_flash_muzzle_ar_side_sheet_1_e"));
	Side.FirstFrame = FMath::RandRange(0, 7);
	Side.bFaceCamera = false;
	Side.FixedForward = F;
	Side.SizeStart = Size * 0.8f; Side.SizeEnd = Size;
	Side.Aspect = 1.8f;
	AMW19SpriteFX::Spawn(World, VisualMuzzle + F * (Size * 0.8f), Side);

	// Destello de luz corto (ilumina las manos y el entorno un instante).
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APointLight* L = World->SpawnActor<APointLight>(VisualMuzzle + F * 10.f, FRotator::ZeroRotator, SP))
	{
		L->PointLightComponent->SetIntensity(bADS ? 2500.f : 4000.f);
		L->PointLightComponent->SetAttenuationRadius(350.f * FMath::Max(Scale, 1.f));
		L->PointLightComponent->SetLightColor(FLinearColor(1.f, 0.7f, 0.4f));
		L->PointLightComponent->SetCastShadows(false);
		L->PointLightComponent->SetLightingChannels(true, true, false); // el 1 es el de las piernas en primera persona
		L->SetLifeSpan(0.04f);
	}

	// Humo ligero: tenue, sube y se aleja hacia adelante; en ADS mucho más tenue y desplazado para no tapar la mira.
	const float SmokeOp = CVarMuzzleSmoke.GetValueOnGameThread() * (bADS ? 0.33f : 1.f) * FMath::Min(1.f, 0.4f + ShotIndexInBurst * 0.15f);
	if (SmokeOp > 0.005f)
	{
		FMW19SpriteParams Smoke;
		Smoke.Material = Mat(TEXT("M_FX_Dust"));
		Smoke.Texture = Tex(TEXT("T_vfx_vol_smk_muz"));
		Smoke.Life = FMath::FRandRange(0.7f, 1.1f);
		Smoke.SizeStart = 8.f; Smoke.SizeEnd = 45.f;
		Smoke.OpacityStart = SmokeOp; Smoke.OpacityEnd = 0.f;
		Smoke.Color = FLinearColor(0.55f, 0.53f, 0.5f);
		Smoke.Roll = FMath::FRandRange(0.f, 360.f);
		Smoke.Velocity = F * (bADS ? 220.f : 120.f) + FVector(0.f, 0.f, 35.f) + FMath::VRand() * 10.f;
		Smoke.Drag = 2.5f;
		AMW19SpriteFX::Spawn(World, VisualMuzzle + F * (bADS ? 25.f : 6.f), Smoke);
	}
}

void MW19Effects::SpawnImpactFX(UWorld* World, const FHitResult& Hit, const FVector& BulletDir, bool bPlaySound)
{
	if (!World || CVarImpactFX.GetValueOnGameThread() == 0)
	{
		return;
	}
	const EMW19Surface S = GetSurface(Hit);
	const FVector N = Hit.ImpactNormal;
	UE_LOG(LogTemp, Verbose, TEXT("[IMPACTFX] superficie %d en %s (mat %s)"), (int32)S, *Hit.ImpactPoint.ToCompactString(), Hit.GetComponent() && Hit.GetComponent()->GetMaterial(0) ? *Hit.GetComponent()->GetMaterial(0)->GetName() : TEXT("?"));
	const FVector P = Hit.ImpactPoint + N * 2.f;

	// Sonido de impacto por superficie.
	const TCHAR* Snd = TEXT("blt_imp_masonry_near");
	FLinearColor Dust(0.74f, 0.72f, 0.69f); // más claro que la pared: es lo de adentro, recién molido
	switch (S)
	{
	case EMW19Surface::Plaster:   Snd = TEXT("blt_imp_plaster_near"); Dust = FLinearColor(0.75f, 0.73f, 0.7f); break;
	case EMW19Surface::Brick:     Snd = TEXT("blt_imp_masonry_near"); Dust = FLinearColor(0.6f, 0.5f, 0.42f); break;
	case EMW19Surface::Dirt:
	case EMW19Surface::Sand:      Snd = TEXT("blt_imp_dirt_near"); Dust = FLinearColor(0.5f, 0.42f, 0.33f); break;
	case EMW19Surface::Gravel:    Snd = TEXT("blt_imp_gravel_near"); Dust = FLinearColor(0.5f, 0.48f, 0.45f); break;
	case EMW19Surface::Grass:     Snd = TEXT("blt_imp_foliage_near"); Dust = FLinearColor(0.45f, 0.42f, 0.32f); break;
	case EMW19Surface::Wood:      Snd = TEXT("blt_imp_wood_near"); Dust = FLinearColor(0.62f, 0.5f, 0.36f); break;
	case EMW19Surface::Metal:     Snd = TEXT("blt_imp_metal_thick_near"); break;
	case EMW19Surface::MetalThin: Snd = TEXT("blt_imp_metal_thin_near"); break;
	case EMW19Surface::Glass:     Snd = TEXT("blt_imp_glass_solid_near"); break;
	case EMW19Surface::Cloth:     Snd = TEXT("blt_imp_canvas_near"); break;
	default: break;
	}
	if (S != EMW19Surface::Flesh && bPlaySound)
	{
		if (USoundBase* Sound = RandomSound(TEXT("/Game/_main/audio/impacts/"), Snd, 8))
		{
			UGameplayStatics::PlaySoundAtLocation(World, Sound, Hit.ImpactPoint, 1.f, FMath::FRandRange(0.95f, 1.05f));
		}
	}

	SpawnBulletHole(World, Hit, S);

	if (S == EMW19Surface::Metal || S == EMW19Surface::MetalThin)
	{
		// Chispas (4 variaciones) + un poco de humo gris.
		FMW19SpriteParams Sp;
		Sp.Material = Mat(TEXT("M_FX_Add"));
		Sp.Texture = Tex(TEXT("T_vfx_metal_impact_sparks_cg"));
		Sp.Cols = 2; Sp.Rows = 2; Sp.FirstFrame = FMath::RandRange(0, 3);
		Sp.Life = 0.08f; Sp.SizeStart = 30.f; Sp.SizeEnd = 45.f; Sp.OpacityStart = 1.f; Sp.OpacityEnd = 0.f;
		Sp.Intensity = 4.f; Sp.Roll = FMath::FRandRange(0.f, 360.f);
		AMW19SpriteFX::Spawn(World, P, Sp);
	}
	if (S == EMW19Surface::Flesh || S == EMW19Surface::Glass)
	{
		return;
	}
	// Bocanada de polvo animada (8 cuadros) que sale de la superficie.
	FMW19SpriteParams D;
	D.Material = Mat(TEXT("M_FX_Dust"));
	D.Texture = Tex(TEXT("T_vfx_vol_dust_impact_anim_1_c"));
	D.Cols = 4; D.Rows = 2; D.FirstFrame = 0; D.NumFrames = 8;
	D.Life = 0.6f; D.SizeStart = 18.f; D.SizeEnd = 55.f;
	D.OpacityStart = (S == EMW19Surface::Metal || S == EMW19Surface::MetalThin) ? 0.3f : 0.85f; D.OpacityEnd = 0.f;
	D.Color = Dust; D.Gain = 1.8f;
	D.Roll = FMath::FRandRange(-20.f, 20.f);
	D.Velocity = N * 90.f + FVector(0.f, 0.f, 15.f);
	D.Drag = 4.f;
	AMW19SpriteFX::Spawn(World, P + N * 6.f, D);
	// Nube más lenta que queda flotando.
	FMW19SpriteParams D2;
	D2.Material = Mat(TEXT("M_FX_Dust"));
	D2.Texture = Tex(TEXT("T_vfx_vol_dust_wall_impact_front_anim_1_c"));
	D2.Cols = 4; D2.Rows = 4; D2.FirstFrame = 0; D2.NumFrames = 16;
	D2.Life = 1.2f; D2.SizeStart = 30.f; D2.SizeEnd = 80.f;
	D2.OpacityStart = 0.45f; D2.OpacityEnd = 0.f;
	D2.Color = Dust; D2.Gain = 1.8f; D2.bInvert = true;
	D2.Velocity = N * 30.f + FVector(0.f, 0.f, 10.f); D2.Drag = 1.5f;
	AMW19SpriteFX::Spawn(World, P + N * 10.f, D2);
}

void MW19Effects::SpawnMeleeFX(UWorld* World, const FVector& Point, const FVector& Normal, bool bSparks, bool bDust, const FLinearColor& Dust)
{
	if (!World || CVarImpactFX.GetValueOnGameThread() == 0) return;
	const FVector P = Point + Normal * 2.f;
	if (bSparks)
	{
		FMW19SpriteParams Sp;
		Sp.Material = Mat(TEXT("M_FX_Add"));
		Sp.Texture = Tex(TEXT("T_vfx_metal_impact_sparks_cg"));
		Sp.Cols = 2; Sp.Rows = 2; Sp.FirstFrame = FMath::RandRange(0, 3);
		Sp.Life = 0.07f; Sp.SizeStart = 12.f; Sp.SizeEnd = 20.f; Sp.OpacityStart = 0.9f; Sp.OpacityEnd = 0.f;
		Sp.Intensity = 3.f; Sp.Roll = FMath::FRandRange(0.f, 360.f);
		AMW19SpriteFX::Spawn(World, P, Sp);
	}
	if (!bDust) return;
	FMW19SpriteParams D;
	D.Material = Mat(TEXT("M_FX_Dust"));
	D.Texture = Tex(TEXT("T_vfx_vol_dust_impact_anim_1_c"));
	D.Cols = 4; D.Rows = 2; D.FirstFrame = 0; D.NumFrames = 8;
	D.Life = 0.45f; D.SizeStart = 8.f; D.SizeEnd = 26.f;
	D.OpacityStart = 0.4f; D.OpacityEnd = 0.f;
	D.Color = Dust; D.Gain = 1.8f;
	D.Roll = FMath::FRandRange(-20.f, 20.f);
	D.Velocity = Normal * 35.f; D.Drag = 4.f;
	AMW19SpriteFX::Spawn(World, P + Normal * 3.f, D);
}
