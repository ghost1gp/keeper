// MW19AudioComponent.cpp
#include "MW19AudioComponent.h"
#include "MW19Character.h"
#include "MW19MovementComponent.h"

#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "HAL/IConsoleManager.h"

UMW19AudioComponent::UMW19AudioComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UMW19AudioComponent::BeginPlay()
{
	Super::BeginPlay();
	InitAttenuationProfiles();
}

void UMW19AudioComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SlideLoopComponent && SlideLoopComponent->IsPlaying())
	{
		SlideLoopComponent->Stop();
	}
	if (DeathsDoorLoop) DeathsDoorLoop->Stop();
	if (LastDeafness > 0.f || LastDeafTone > 0.f) SetDeafness(0.f, 0.f); // el filtro es de la salida, no de este personaje: no puede quedar puesto
	Super::EndPlay(EndPlayReason);
}

USoundAttenuation* UMW19AudioComponent::CreateLogAttenuation(
	float InnerRadius,
	float FalloffDistance,
	float LPFMin,
	float LPFMax,
	float LPFMinFreq,
	float LPFMaxFreq)
{
	USoundAttenuation* Atten = NewObject<USoundAttenuation>(this);
	if (!Atten)
	{
		return nullptr;
	}

	FSoundAttenuationSettings& S = Atten->Attenuation;
	S.bSpatialize = true;
	S.SpatializationAlgorithm = ESoundSpatializationAlgorithm::SPATIALIZATION_Default;
	S.bAttenuate = true;
	S.AttenuationShape = EAttenuationShape::Sphere;
	S.AttenuationShapeExtents = FVector(InnerRadius, 0.f, 0.f);
	S.FalloffDistance = FalloffDistance;
	S.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;

	S.bAttenuateWithLPF = true;
	S.LPFRadiusMin = LPFMin;
	S.LPFRadiusMax = LPFMax;
	S.LPFFrequencyAtMin = LPFMinFreq;
	S.LPFFrequencyAtMax = LPFMaxFreq;

	S.bEnableOcclusion = false;
	return Atten;
}

void UMW19AudioComponent::InitAttenuationProfiles()
{
	// Impactos de bala: escuchables hasta ~350 m con caída logarítmica y LPF progresivo hasta 900 Hz.
	ImpactAttenuation = CreateLogAttenuation(150.f, ImpactMaxDistanceCm, ImpactLPFMinRadiusCm, ImpactLPFMaxRadiusCm, 20000.f, 900.f);

	// Crack supersónico / whiz-by: muy cercano y agudo, cae rápido después de ~15 m.
	WhizByAttenuation = CreateLogAttenuation(80.f, 1800.f, 300.f, 1500.f, 20000.f, 3200.f);

	// Pasos en red según postura (distancia audible realista tipo MW19/MWII).
	FootstepSprintAttenuation = CreateLogAttenuation(120.f, 3200.f, 600.f, 2800.f, 20000.f, 1400.f);
	FootstepWalkAttenuation   = CreateLogAttenuation(100.f, 1800.f, 450.f, 1600.f, 20000.f, 1800.f);
	FootstepCrouchAttenuation = CreateLogAttenuation(80.f,  950.f,  300.f, 900.f,  18000.f, 2200.f);
	FootstepProneAttenuation  = CreateLogAttenuation(60.f,  600.f,  200.f, 550.f,  16000.f, 2400.f);
}

USoundAttenuation* UMW19AudioComponent::GetAttenuationForGait(EMW19AudioGait Gait) const
{
	switch (Gait)
	{
	case EMW19AudioGait::Sprint:
	case EMW19AudioGait::SuperSprint:
		return FootstepSprintAttenuation;
	case EMW19AudioGait::CrouchWalk:
	case EMW19AudioGait::WalkSlowADS:
		return FootstepCrouchAttenuation;
	case EMW19AudioGait::ProneCrawl:
		return FootstepProneAttenuation;
	case EMW19AudioGait::Walk:
	case EMW19AudioGait::Jog:
	default:
		return FootstepWalkAttenuation;
	}
}

static TAutoConsoleVariable<float> CVarHitMarkerVolume(TEXT("snd_hitMarkerVolume"), 1.f, TEXT("Volumen del sonido de hitmarker (2D, para el que dispara). 0 = mudo."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerHeadVolume(TEXT("snd_hitMarkerHeadVolume"), 0.8f, TEXT("Hitmarker crítico: volumen de la capa de headshot (mrk_headshot) respecto del tic."), ECVF_Default);
static TAutoConsoleVariable<float> CVarHitMarkerKillVolume(TEXT("snd_hitMarkerKillVolume"), 0.85f, TEXT("Baja: volumen del sonido de baja (iw8_killsound) y del acento 3D de baja por la cabeza."), ECVF_Default);
static TAutoConsoleVariable<float> CVarFleshLayerVolume(TEXT("snd_fleshLayerVolume"), 0.7f, TEXT("Impacto en carne: volumen de la capa lyr (cabeza / torso) respecto del impacto."), ECVF_Default);

USoundBase* UMW19AudioComponent::LoadSoundCached(const FString& AssetPath) const
{
	static TMap<FString, TObjectPtr<USoundBase>> Cache;
	if (const TObjectPtr<USoundBase>* Found = Cache.Find(AssetPath))
	{
		return Found->Get();
	}
	USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *AssetPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Loaded)
	{
		Loaded->AddToRoot();
	}
	Cache.Add(AssetPath, Loaded);
	return Loaded;
}

USoundBase* UMW19AudioComponent::PickRandomSound(const FString& Folder, const FString& Prefix, int32 MaxVariations, bool bTwoDigitSuffix)
{
	const FString Key = Folder + Prefix;
	static TMap<FString, TArray<TObjectPtr<USoundBase>>> PoolCache;

	TArray<TObjectPtr<USoundBase>>* Pool = PoolCache.Find(Key);
	if (!Pool)
	{
		TArray<TObjectPtr<USoundBase>> NewPool;
		for (int32 i = 1; i <= MaxVariations; ++i)
		{
			const FString AssetName = bTwoDigitSuffix
				? FString::Printf(TEXT("%s_%02d"), *Prefix, i)
				: FString::Printf(TEXT("%s_%d"), *Prefix, i);
			const FString FullPath = FString::Printf(TEXT("%s%s.%s"), *Folder, *AssetName, *AssetName);
			if (USoundBase* Snd = LoadSoundCached(FullPath))
			{
				NewPool.Add(Snd);
			}
		}
		Pool = &PoolCache.Add(Key, MoveTemp(NewPool));
	}

	if (!Pool || Pool->Num() == 0)
	{
		return nullptr;
	}

	int32& LastIdx = LastVariationMap.FindOrAdd(Key, -1);
	int32 ChosenIdx = FMath::RandRange(0, Pool->Num() - 1);
	if (Pool->Num() > 1 && ChosenIdx == LastIdx)
	{
		ChosenIdx = (ChosenIdx + 1) % Pool->Num();
	}
	LastIdx = ChosenIdx;
	return (*Pool)[ChosenIdx].Get();
}

bool UMW19AudioComponent::IsLocallyControlledOwner() const
{
	if (const APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		return Pawn->IsLocallyControlled() && Pawn->IsPlayerControlled(); // los bots del servidor también son "locales"
	}
	return false;
}

FVector UMW19AudioComponent::GetListenerLocation() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			FVector Loc, Front, Right;
			PC->GetAudioListenerPosition(Loc, Front, Right);
			return Loc;
		}
	}
	return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
}

FVector UMW19AudioComponent::GetFeetLocation() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FVector::ZeroVector;
	}
	if (const ACharacter* Char = Cast<ACharacter>(Owner))
	{
		if (const UCapsuleComponent* Cap = Char->GetCapsuleComponent())
		{
			return Char->GetActorLocation() - FVector(0.f, 0.f, Cap->GetScaledCapsuleHalfHeight());
		}
	}
	return Owner->GetActorLocation();
}

float UMW19AudioComponent::GetOwnerHorizontalSpeed() const
{
	if (const AActor* Owner = GetOwner())
	{
		return Owner->GetVelocity().Size2D();
	}
	return 0.f;
}

EMW19AudioSurface UMW19AudioComponent::DetectSurfaceFromHit(const FHitResult& Hit) const
{
	// 1. Prioridad máxima: PhysicalMaterial configurado en DefaultEngine.ini (SurfaceType1..8).
	if (const UPhysicalMaterial* PhysMat = Hit.PhysMaterial.Get())
	{
		switch (PhysMat->SurfaceType)
		{
		case SurfaceType1: return EMW19AudioSurface::Concrete;
		case SurfaceType2: return EMW19AudioSurface::Dirt;
		case SurfaceType3: return EMW19AudioSurface::Grass;
		case SurfaceType4: return EMW19AudioSurface::Wood;
		case SurfaceType5: return EMW19AudioSurface::Metal;
		case SurfaceType6: return EMW19AudioSurface::Water;
		case SurfaceType7: return EMW19AudioSurface::Glass;
		case SurfaceType8: return EMW19AudioSurface::Flesh;
		default: break;
		}
	}

	// 2. Fallback: hueso de malla esquelética (dummy / jugador) o Pawn sin PhysMat asignado -> Flesh.
	if (!Hit.BoneName.IsNone() && Hit.GetComponent() && Hit.GetComponent()->IsA<USkeletalMeshComponent>())
	{
		return EMW19AudioSurface::Flesh;
	}
	if (const AActor* HitActor = Hit.GetActor())
	{
		if (HitActor->IsA(APawn::StaticClass()))
		{
			return EMW19AudioSurface::Flesh;
		}
	}

	// 3. Fallback por nombre del material o actor (compatible con mapas importados sin PhysMat).
	FString Name;
	if (const UPrimitiveComponent* Comp = Hit.GetComponent())
	{
		// Etiqueta "surf_<superficie>" del componente (la misma que lee MW19Effects::GetSurface) manda sobre el material.
		for (const FName& Tag : Comp->ComponentTags)
		{
			const FString T = Tag.ToString().ToLower();
			if (T.StartsWith(TEXT("surf_"))) { Name = T; break; }
		}
		const UMaterialInterface* Mat = Name.IsEmpty() ? Comp->GetMaterial((int32)Hit.ElementIndex) : nullptr;
		if (Mat)
		{
			Name = Mat->GetName().ToLower();
		}
		if (Name.IsEmpty() && Comp->GetOwner())
		{
			Name = Comp->GetOwner()->GetName().ToLower();
		}
	}

	auto Has = [&Name](std::initializer_list<const TCHAR*> Keys)
	{
		for (const TCHAR* K : Keys)
		{
			if (Name.Contains(K)) return true;
		}
		return false;
	};

	if (Has({ TEXT("water"), TEXT("puddle"), TEXT("river"), TEXT("lake"), TEXT("pool") })) return EMW19AudioSurface::Water;
	if (Has({ TEXT("glass"), TEXT("window") })) return EMW19AudioSurface::Glass;
	if (Has({ TEXT("metal"), TEXT("steel"), TEXT("iron"), TEXT("rust"), TEXT("barrel"), TEXT("container"), TEXT("pipe"), TEXT("chain"), TEXT("corrugated"), TEXT("tin"), TEXT("siding") })) return EMW19AudioSurface::Metal;
	if (Has({ TEXT("wood"), TEXT("plywood"), TEXT("plank"), TEXT("crate"), TEXT("pallet"), TEXT("osb"), TEXT("tree"), TEXT("bark") })) return EMW19AudioSurface::Wood;
	if (Has({ TEXT("carpet"), TEXT("rug") })) return EMW19AudioSurface::Carpet;
	if (Has({ TEXT("plaster"), TEXT("stucco"), TEXT("drywall") })) return EMW19AudioSurface::Plaster;
	if (Has({ TEXT("brick"), TEXT("cinder"), TEXT("masonry"), TEXT("block") })) return EMW19AudioSurface::Brick;
	if (Has({ TEXT("grass"), TEXT("foliage"), TEXT("leaf"), TEXT("leaves"), TEXT("weed"), TEXT("moss"), TEXT("ivy") })) return EMW19AudioSurface::Grass;
	if (Has({ TEXT("mud"), TEXT("swamp") })) return EMW19AudioSurface::Mud;
	if (Has({ TEXT("sand"), TEXT("sandbag") })) return EMW19AudioSurface::Sand;
	if (Has({ TEXT("gravel"), TEXT("pebble"), TEXT("rubble") })) return EMW19AudioSurface::Gravel;
	if (Has({ TEXT("dirt"), TEXT("soil"), TEXT("ground") })) return EMW19AudioSurface::Dirt;
	if (Has({ TEXT("canvas"), TEXT("cloth"), TEXT("tarp"), TEXT("fabric"), TEXT("tent"), TEXT("flag"), TEXT("banner") })) return EMW19AudioSurface::Cloth;

	return EMW19AudioSurface::Concrete;
}

EMW19AudioSurface UMW19AudioComponent::DetectFootSurface(FHitResult& OutHit) const
{
	const UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return EMW19AudioSurface::Concrete;
	}

	const FVector Feet = GetFeetLocation();
	const FVector Start = Feet + FVector(0.f, 0.f, 15.f);
	const FVector End = Feet - FVector(0.f, 0.f, FootTraceLengthCm);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19FootSurfaceTrace), false, Owner);
	Params.bReturnPhysicalMaterial = true;

	if (World->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params))
	{
		return DetectSurfaceFromHit(OutHit);
	}
	return EMW19AudioSurface::Concrete;
}

EMW19AudioGait UMW19AudioComponent::DetectCurrentGait() const
{
	const float Speed = GetOwnerHorizontalSpeed();
	if (const ACharacter* Char = Cast<ACharacter>(GetOwner()))
	{
		if (const UMW19MovementComponent* Move = Cast<UMW19MovementComponent>(Char->GetCharacterMovement()))
		{
			if (Move->IsProne()) return EMW19AudioGait::ProneCrawl;
			if (Move->IsCrouching()) return EMW19AudioGait::CrouchWalk;
			if (Move->GetMovementState() == EMW19MovementState::Sprinting)
			{
				return Speed > Move->SprintSpeed * 1.06f ? EMW19AudioGait::SuperSprint : EMW19AudioGait::Sprint;
			}
		}
	}
	if (Speed < 250.f) return EMW19AudioGait::WalkSlowADS;
	if (Speed < 480.f) return EMW19AudioGait::Walk;
	return EMW19AudioGait::Jog;
}

void UMW19AudioComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TickMovementAudio(DeltaTime);
}

float UMW19AudioComponent::ReadOwnerFloat(const TCHAR* PropName, float Default) const
{
	// Vida del AMW19Character por reflexión (el miembro no es público y este componente no toca el personaje).
	if (const AActor* Owner = GetOwner())
	{
		if (const FFloatProperty* P = FindFProperty<FFloatProperty>(Owner->GetClass(), PropName))
		{
			return P->GetPropertyValue_InContainer(Owner);
		}
	}
	return Default;
}

void UMW19AudioComponent::PlayBreath(const TCHAR* Prefix, int32 MaxVars, float Volume, float Pitch)
{
	UWorld* World = GetWorld();
	if (!World || Volume <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	if (USoundBase* Snd = PickRandomSound(TEXT("/Game/_main/audio/player/"), Prefix, MaxVars))
	{
		// La respiración del operador está dentro de su cabeza: 2D, sin atenuación.
		UGameplayStatics::PlaySound2D(World, Snd, Volume * BreathVolume * FMath::FRandRange(0.92f, 1.06f), Pitch * FMath::FRandRange(0.97f, 1.03f));
	}
}

UAudioComponent* UMW19AudioComponent::PlayHealth(const TCHAR* Name, float Volume, float Pitch)
{
	USoundBase* Snd = LoadSoundCached(FString::Printf(TEXT("/Game/_main/audio/health/%s.%s"), Name, Name));
	return Snd ? UGameplayStatics::SpawnSound2D(GetWorld(), Snd, Volume, Pitch) : nullptr;
}

void UMW19AudioComponent::StopDeathsDoor(float FadeSec)
{
	if (DeathsDoorLoop && DeathsDoorLoop->IsPlaying()) DeathsDoorLoop->FadeOut(FadeSec, 0.f);
	DeathsDoorLoop = nullptr;
}

void UMW19AudioComponent::PlayDamageTaken(EMW19DamageKind Kind, float Damage, bool bHead, bool bDeathsDoor)
{
	if (Kind == EMW19DamageKind::Fall || Kind == EMW19DamageKind::World) return; // la caída ya suena en PlayLand
	const TCHAR* Folder = TEXT("/Game/_main/audio/health/");
	const float K = FMath::GetMappedRangeValueClamped(FVector2f(10.f, 60.f), FVector2f(0.7f, 1.f), Damage);
	auto Play = [&](const TCHAR* Prefix, int32 Max, float Volume)
	{
		if (USoundBase* S = PickRandomSound(Folder, Prefix, Max)) UGameplayStatics::PlaySound2D(GetWorld(), S, Volume * K, FMath::FRandRange(0.96f, 1.04f));
	};
	if (bHead) Play(TEXT("bullet_flesh_plr_head"), 8, 0.5f);
	else Play(TEXT("blt_imp_flesh_plr"), 14, 0.42f);
	Play(TEXT("blt_imp_flesh_lyr_plr"), 16, 0.28f);
	PlayHealth(TEXT("blt_imp_flesh_plr_lfe"), 0.4f * K);
	if (bDeathsDoor) Play(TEXT("deaths_door_plr_impact"), 7, 0.35f);
}

static TAutoConsoleVariable<float> CVarMeleeVolume(TEXT("snd_meleeVolume"), 1.f, TEXT("Volumen de los golpes cuerpo a cuerpo (silbido, impacto en cuerpo y en el mundo)."), ECVF_Default);

void UMW19AudioComponent::PlayMeleeSwing(const FMW19MeleeStats& S, bool bFirstPerson)
{
	const float Vol = CVarMeleeVolume.GetValueOnGameThread();
	const FString Name = FString::Printf(TEXT("melee_attack_%s_%s"), *S.SoundSet, bFirstPerson ? TEXT("plr") : TEXT("npc"));
	USoundBase* Snd = PickRandomSound(TEXT("/Game/_main/audio/melee/"), Name, 8);
	if (!Snd || !GetWorld() || !GetOwner()) return;
	if (bFirstPerson) UGameplayStatics::PlaySound2D(GetWorld(), Snd, 0.34f * Vol, FMath::FRandRange(0.96f, 1.04f));
	else PlaySpatial(Snd, GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 40.f), 0.7f * Vol, FMath::FRandRange(0.96f, 1.04f), FootstepSprintAttenuation, true);
}

void UMW19AudioComponent::PlayMeleeImpact(const FMW19MeleeStats& S, const FVector& Where, EMW19AudioSurface Surface, bool bFlesh, bool bFatal, bool bFirstPerson)
{
	const TCHAR* Folder = TEXT("/Game/_main/audio/melee/");
	const TCHAR* Who = bFirstPerson ? TEXT("plr") : TEXT("npc");
	const float Vol = CVarMeleeVolume.GetValueOnGameThread(), Pitch = FMath::FRandRange(0.97f, 1.03f);
	auto Play = [&](const FString& Name, int32 Max, float Volume)
	{
		USoundBase* Snd = PickRandomSound(Folder, Name, Max);
		if (!Snd) return;
		if (bFirstPerson) UGameplayStatics::PlaySound2D(GetWorld(), Snd, Volume * Vol, Pitch);
		else PlaySpatial(Snd, Where, Volume * 1.6f * Vol, Pitch, FootstepSprintAttenuation, true);
	};
	const FString Set = S.SoundMaterial.IsEmpty() ? S.SoundSet : S.SoundSet + TEXT("_") + S.SoundMaterial;
	if (bFlesh)
	{
		Play(FString::Printf(TEXT("melee_character_%s_%s"), *Set, Who), 11, 0.5f);
		if (bFatal && bFirstPerson)
		{
			// El que mata lleva una capa más (solo hay versión de primera persona).
			if (S.Kind == EMW19MeleeKind::Knife) { Play(TEXT("melee_character_knife_fatal_plr"), 5, 0.42f); Play(TEXT("melee_character_piercing_fatal_plr"), 3, 0.3f); }
			else Play(TEXT("melee_character_gun_fatal_blunt_plr"), 4, 0.36f);
		}
		return;
	}
	const TCHAR* Mat = TEXT("cement");
	switch (Surface)
	{
	case EMW19AudioSurface::Metal: Mat = TEXT("metal"); break;
	case EMW19AudioSurface::Wood: Mat = TEXT("wood"); break;
	case EMW19AudioSurface::Dirt: case EMW19AudioSurface::Grass: case EMW19AudioSurface::Sand: case EMW19AudioSurface::Mud: case EMW19AudioSurface::Water:
	case EMW19AudioSurface::Carpet: case EMW19AudioSurface::Cloth: case EMW19AudioSurface::Flesh: Mat = TEXT("soft"); break;
	default: break;
	}
	Play(FString::Printf(TEXT("melee_world_%s_%s_%s"), *Set, Mat, Who), 5, 0.42f);
}

void UMW19AudioComponent::PlayOwnDeath()
{
	StopDeathsDoor(0.05f);
	PlayHealth(TEXT("player_death"), 0.6f);
}

void UMW19AudioComponent::TickBreathAudio(float DeltaTime, const AMW19Character* Char, const UMW19MovementComponent* Move, bool bSprintingNow, bool bSuperNow)
{
	const UWorld* World = GetWorld();
	if (!World || !Char || !IsLocallyControlledOwner())
	{
		return;
	}
	const float Now = World->GetTimeSeconds();

	// ---- Fatiga por sprint: acumula (el super sprint cansa 1,6x) y se recupera caminando ----
	if (bSprintingNow)
	{
		SprintTimeSec += DeltaTime * (bSuperNow ? 1.6f : 1.f);
	}
	else
	{
		SprintTimeSec = FMath::Max(0.f, SprintTimeSec - DeltaTime * 0.6f);
	}
	const float Fatigue = FMath::Clamp(SprintTimeSec / FMath::Max(FatigueFullSec, 1.f), 0.f, 1.f);

	// Ropa de fatiga al arrancar el sprint (el super sprint tiene su propio clip).
	if (bSprintingNow && (!bPrevSprinting || (bSuperNow && !bPrevSuperSprint)))
	{
		if (USoundBase* Pre = PickRandomSound(TEXT("/Game/_main/audio/player/"), bSuperNow ? TEXT("iw9_mvmtstep_fatigue_light_plr_super_sprint_pre") : TEXT("iw9_mvmtstep_fatigue_light_plr_sprint_pre"), 12))
		{
			UGameplayStatics::PlaySound2D(World, Pre, 0.30f * MasterMovementVolume * FMath::FRandRange(0.9f, 1.1f), FMath::FRandRange(0.97f, 1.04f));
		}
		NextBreathTime = FMath::Max(NextBreathTime, Now + 1.4f);
	}

	// ---- Respiración durante el sprint: tras ~1,5 s, más rápida y más fuerte con la fatiga ----
	if (bSprintingNow && SprintTimeSec > 1.5f && Now >= NextBreathTime)
	{
		const float Vol = FMath::Lerp(0.14f, 0.62f, Fatigue);
		if (bBreathInhale) PlayBreath(TEXT("plr_breath_sprint_inh"), 8, Vol);
		else PlayBreath(TEXT("plr_breath_sprint_exh"), 6, Vol * 1.1f);
		bBreathInhale = !bBreathInhale;
		NextBreathTime = Now + FMath::Lerp(0.85f, 0.55f, Fatigue);
	}

	// ---- Recuperación al soltar el sprint: más respiraciones y más largas cuanto más cansado ----
	if (!bSprintingNow && bPrevSprinting && SprintTimeSec > 3.f)
	{
		RecoveryBreathsLeft = 2 + FMath::RoundToInt(Fatigue * 4.f);
		NextBreathTime = Now + 0.25f;
		bBreathInhale = false;
		if (USoundBase* Post = PickRandomSound(TEXT("/Game/_main/audio/player/"), TEXT("iw9_mvmtstep_fatigue_light_plr_sprint_post"), 12))
		{
			UGameplayStatics::PlaySound2D(World, Post, FMath::Lerp(0.18f, 0.4f, Fatigue) * MasterMovementVolume, FMath::FRandRange(0.97f, 1.04f));
		}
	}
	if (!bSprintingNow && RecoveryBreathsLeft > 0 && Now >= NextBreathTime)
	{
		const float Fade = static_cast<float>(RecoveryBreathsLeft) / 6.f;
		const float Vol = FMath::Clamp(0.18f + 0.45f * Fatigue * FMath::Min(Fade * 1.5f, 1.f), 0.1f, 0.65f);
		if (bBreathInhale) PlayBreath(TEXT("plr_breath_sprint_rec_inh"), 5, Vol);
		else PlayBreath(TEXT("plr_breath_sprint_rec_exh"), 5, Vol * 1.1f);
		bBreathInhale = !bBreathInhale;
		--RecoveryBreathsLeft;
		NextBreathTime = Now + FMath::Lerp(0.9f, 1.5f, 1.f - Fade * 0.6f);
	}
	if (bSprintingNow) RecoveryBreathsLeft = 0;

	// ---- Vida: dolor al recibir daño, respiración trabajosa con poca vida y alivio al recuperarse ----
	const float MaxHp = FMath::Max(ReadOwnerFloat(TEXT("MaxHealth"), 100.f), 1.f);
	const float Hp = ReadOwnerFloat(TEXT("Health"), MaxHp);
	if (PrevHealth < 0.f)
	{
		PrevHealth = Hp;
	}
	const float Lost = PrevHealth - Hp;
	if (Hp <= 0.f)
	{
		StopDeathsDoor(0.05f);
		bPainBreathing = false;
		RecoveryBreathsLeft = 0;
	}
	else
	{
		if (Lost >= 3.f && Now - LastPainInitTime > 0.35f)
		{
			LastPainInitTime = Now;
			PlayBreath(TEXT("plr_breath_pain_init"), 9, FMath::Clamp(Lost / 40.f, 0.4f, 1.f), FMath::Lerp(1.02f, 0.94f, FMath::Clamp(Lost / 60.f, 0.f, 1.f)));
			NextPainBreathTime = Now + 0.9f;
		}
		// Puertas de la muerte (healthoverlay.gsc): golpe grave y zumbido al entrar, exhalación de dolor cada 1,7 s, y al salir el alivio.
		if (Char->IsAtDeathsDoor())
		{
			if (!bPainBreathing)
			{
				bPainBreathing = true;
				NextPainBreathTime = Now + 0.5f;
				PlayHealth(TEXT("sys_deaths_door_initial_impact"), 0.5f);
				PlayHealth(TEXT("sys_deaths_door_intro_impact_low"), 0.4f);
				StopDeathsDoor(0.1f);
				DeathsDoorLoop = PlayHealth(TEXT("deaths_door_lp_01"), 0.22f);
				if (DeathsDoorLoop) DeathsDoorLoop->FadeIn(0.6f, 1.f);
			}
			if (Now >= NextPainBreathTime)
			{
				PlayBreath(TEXT("plr_breath_pain_ong_exh"), 11, FMath::GetMappedRangeValueClamped(FVector2f(0.8f, 0.2f), FVector2f(0.35f, 0.75f), Hp / MaxHp));
				NextPainBreathTime = Now + 1.7f;
			}
		}
		else if (bPainBreathing)
		{
			bPainBreathing = false;
			StopDeathsDoor(0.9f);
			PlayHealth(TEXT("deaths_door_exit_2"), 0.3f);
		}
		if (Hp >= MaxHp && PrevHealth < MaxHp && Now - LastPainInitTime > 1.f) PlayBreath(TEXT("plr_breath_better"), 7, 0.6f);
	}
	PrevHealth = Hp;
}

void UMW19AudioComponent::TickMovementAudio(float DeltaTime)
{
	const AMW19Character* Char = Cast<AMW19Character>(GetOwner());
	const UMW19MovementComponent* Move = Char ? Cast<UMW19MovementComponent>(Char->GetCharacterMovement()) : nullptr;
	if (!Move || DeltaTime <= 0.f)
	{
		return;
	}
	if (Char->IsDead())
	{
		if (bSlideActive) StopSlideAudio();
		StopDeathsDoor(0.05f);
		bPainBreathing = false;
		RecoveryBreathsLeft = 0;
		SprintTimeSec = 0.f;
		PrevHealth = -1.f;
		return;
	}

	const bool bMantling = Char->IsMantling();
	const bool bOnGround = Move->IsMovingOnGround();
	const bool bFalling = Move->IsFalling();
	const bool bSliding = Move->IsSliding() && !bMantling;
	const float Speed = GetOwnerHorizontalSpeed();
	const float VelZ = Char->GetVelocity().Z;

	int32 Stance = 0;
	if (bSliding) Stance = 3;
	else if (Move->IsProne()) Stance = 2;
	else if (Move->IsCrouching()) Stance = 1;

	if (!bStateInitialized)
	{
		bStateInitialized = true;
		bPrevOnGround = bOnGround;
		bPrevFalling = bFalling;
		bPrevSliding = bSliding;
		PrevStance = Stance;
		return;
	}

	// Slide: start/loop/stop por superficie.
	if (bSliding && !bPrevSliding) StartSlideAudio();
	else if (!bSliding && bPrevSliding) StopSlideAudio();

	// Salto: salió del piso con impulso hacia arriba (caer de un borde no suena a salto).
	if (bPrevOnGround && bFalling && VelZ > 150.f && !bMantling)
	{
		PlayJump();
	}

	// Aterrizaje escalado por la velocidad de caída (pico del vuelo; la velocidad ya es 0 al tocar el piso).
	if (bFalling)
	{
		PeakFallSpeed = FMath::Max(PeakFallSpeed, -VelZ);
	}
	else
	{
		if (bPrevFalling && bOnGround && PeakFallSpeed > 160.f)
		{
			PlayLand(PeakFallSpeed);
		}
		PeakFallSpeed = 0.f;
	}

	// Cambio de postura (agacharse / cuerpo a tierra / levantarse). El slide tiene su propio audio.
	if (Stance != PrevStance && Stance != 3 && PrevStance != 3 && !bMantling)
	{
		if (Stance == 2) PlayStanceChangeAudio(true, false);
		else if (PrevStance == 2) PlayStanceChangeAudio(true, true);
		else if (Stance == 1) PlayStanceChangeAudio(false, false);
		else PlayStanceChangeAudio(false, true);
	}

	// Pasos por distancia recorrida: la cadencia sale sola de la velocidad (caminar / correr / sprint / agachado / prone).
	if (bOnGround && !bSliding && !bMantling && Speed > 25.f)
	{
		float Stride = 215.f;
		switch (DetectCurrentGait())
		{
		case EMW19AudioGait::WalkSlowADS: Stride = 120.f; break;
		case EMW19AudioGait::Walk:        Stride = 165.f; break;
		case EMW19AudioGait::Jog:         Stride = 215.f; break;
		case EMW19AudioGait::Sprint:      Stride = 250.f; break;
		case EMW19AudioGait::SuperSprint: Stride = 270.f; break;
		case EMW19AudioGait::CrouchWalk:  Stride = 105.f; break;
		case EMW19AudioGait::ProneCrawl:  Stride = 70.f; break;
		}
		StrideAccumCm += Speed * DeltaTime;
		if (StrideAccumCm >= Stride)
		{
			StrideAccumCm = FMath::Fmod(StrideAccumCm, Stride);
			PlayFootstep();
		}
	}
	else
	{
		// Parado o en el aire: el primer paso al arrancar sale rápido.
		StrideAccumCm = bOnGround ? 120.f : 0.f;
	}

	// Respiración / fatiga / dolor del operador local.
	const bool bSprintingNow = bOnGround && !bSliding && !bMantling && Move->GetMovementState() == EMW19MovementState::Sprinting && Speed > 400.f;
	const bool bSuperNow = bSprintingNow && Speed > Move->SprintSpeed * 1.06f;
	TickBreathAudio(DeltaTime, Char, Move, bSprintingNow, bSuperNow);
	bPrevSprinting = bSprintingNow;
	bPrevSuperSprint = bSuperNow;

	bPrevOnGround = bOnGround;
	bPrevFalling = bFalling;
	bPrevSliding = bSliding;
	PrevStance = Stance;
}

void UMW19AudioComponent::SpawnImpactAtPointImmediate(UWorld* World, USoundBase* Sound, const FVector& Point, float Volume, float Pitch) const
{
	if (!World || !Sound)
	{
		return;
	}
	UGameplayStatics::PlaySoundAtLocation(
		World,
		Sound,
		Point,
		FRotator::ZeroRotator,
		Volume,
		Pitch,
		0.f,
		ImpactAttenuation.Get());
}

void UMW19AudioComponent::PlayBulletImpactAtLocation(const FHitResult& Hit, FVector MuzzleLocation)
{
	UWorld* World = GetWorld();
	if (!World || !ImpactAttenuation)
	{
		return;
	}

	const EMW19AudioSurface Surface = DetectSurfaceFromHit(Hit);
	const FVector ImpactPoint = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : FVector(Hit.Location);

	// Selección del grupo de sonidos según material impactado.
	FString Prefix = TEXT("blt_imp_masonry_near");
	int32 MaxVars = 8;
	float BaseVolume = 1.f;
	// Carne (IW8): capa que suena junto con el impacto, y set de respaldo si el principal no está importado.
	FString FleshLayer, FleshFallback;
	int32 FleshLayerVars = 0, FleshFallbackVars = 0;

	switch (Surface)
	{
	case EMW19AudioSurface::Plaster:   Prefix = TEXT("blt_imp_plaster_near"); break;
	case EMW19AudioSurface::Brick:
	case EMW19AudioSurface::Concrete:  Prefix = TEXT("blt_imp_masonry_near"); break;
	case EMW19AudioSurface::Dirt:
	case EMW19AudioSurface::Sand:
	case EMW19AudioSurface::Mud:       Prefix = TEXT("blt_imp_dirt_near"); break;
	case EMW19AudioSurface::Gravel:    Prefix = TEXT("blt_imp_gravel_near"); MaxVars = 6; break;
	case EMW19AudioSurface::Grass:     Prefix = TEXT("blt_imp_foliage_near"); MaxVars = 10; break;
	case EMW19AudioSurface::Wood:      Prefix = TEXT("blt_imp_wood_near"); break;
	case EMW19AudioSurface::Metal:     Prefix = TEXT("blt_imp_metal_thick_near"); break;
	case EMW19AudioSurface::Glass:     Prefix = TEXT("blt_imp_glass_solid_near"); break;
	case EMW19AudioSurface::Cloth:
	case EMW19AudioSurface::Carpet:    Prefix = TEXT("blt_imp_canvas_near"); break;
	case EMW19AudioSurface::Water:     Prefix = TEXT("blt_water_impact_v1"); MaxVars = 60; BaseVolume = 1.05f; break;
	case EMW19AudioSurface::Flesh:
	{
		const FString BoneStr = Hit.BoneName.ToString().ToLower();
		if (BoneStr.Contains(TEXT("head")) || BoneStr.Contains(TEXT("neck")))
		{
			// IW8: blt_imp_flesh_npc_head (+ capa lyr_head abajo); si no está importado, el set viejo.
			Prefix = TEXT("blt_imp_flesh_npc_head");
			MaxVars = 12;
			BaseVolume = 1.15f;
			FleshLayer = TEXT("blt_imp_flesh_npc_lyr_head");
			FleshLayerVars = 12;
			FleshFallback = TEXT("bullet_large_flesh_head_cls_npc");
			FleshFallbackVars = 9;
		}
		else if (BoneStr.Contains(TEXT("arm")) || BoneStr.Contains(TEXT("hand")) || BoneStr.Contains(TEXT("leg")) || BoneStr.Contains(TEXT("foot"))
			|| BoneStr.Contains(TEXT("thigh")) || BoneStr.Contains(TEXT("calf")) || BoneStr.Contains(TEXT("shoulder")) || BoneStr.Contains(TEXT("knee")) || BoneStr.Contains(TEXT("elbow")))
		{
			Prefix = TEXT("bullet_large_flesh_limb_cls_npc");
			MaxVars = 14;
		}
		else
		{
			Prefix = TEXT("blt_imp_flesh_npc_torso");
			MaxVars = 6;
			FleshLayer = TEXT("blt_imp_flesh_npc_lyr_torso");
			FleshLayerVars = 6;
			FleshFallback = TEXT("bullet_large_flesh_torso_cls_npc");
			FleshFallbackVars = 10;
		}
		break;
	}
	default: break;
	}

	USoundBase* ImpactSound = PickRandomSound(TEXT("/Game/_main/audio/impacts/"), Prefix, MaxVars);
	if (!ImpactSound && !FleshFallback.IsEmpty())
	{
		ImpactSound = PickRandomSound(TEXT("/Game/_main/audio/impacts/"), FleshFallback, FleshFallbackVars);
		FleshLayer.Reset();
	}
	if (!ImpactSound && Surface == EMW19AudioSurface::Flesh)
	{
		// Fallback por si aún no se importó flesh.
		ImpactSound = PickRandomSound(TEXT("/Game/_main/audio/impacts/"), TEXT("blt_imp_canvas_near"), 8);
	}
	if (!ImpactSound)
	{
		return;
	}

	// Distancia acústica desde el punto de impacto hasta el oyente local (fallback a MuzzleLocation).
	const FVector ListenerLoc = World->GetFirstPlayerController() ? GetListenerLocation() : MuzzleLocation;
	const float DistCm = FVector::Dist(ImpactPoint, ListenerLoc);
	if (DistCm > ImpactMaxDistanceCm)
	{
		return;
	}
	const float DelaySec = (SpeedOfSoundCmPerSec > 1.f) ? (DistCm / SpeedOfSoundCmPerSec) : 0.f;

	// Leve variación de pitch y reducción de pitch en distancias extremas para reforzar el carácter apagado.
	const float DistAlpha = FMath::Clamp(DistCm / ImpactMaxDistanceCm, 0.f, 1.f);
	const float Pitch = FMath::FRandRange(0.94f, 1.06f) * FMath::Lerp(1.0f, 0.90f, DistAlpha);
	const float Volume = BaseVolume * FMath::FRandRange(0.92f, 1.05f);

	// Retardo físico por velocidad del sonido (ej: 300 m = 30000 cm -> 30000 / 34300 = ~0.875 s). La oclusión se evalúa
	// al sonar (el oyente puede haberse movido), con una traza de visibilidad acústica contra la geometría.
	const FVector SourcePoint = ImpactPoint + FVector(Hit.ImpactNormal) * 6.f;
	ScheduleImpactSound(ImpactSound, SourcePoint, Volume, Pitch, DelaySec, true);
	if (!FleshLayer.IsEmpty())
	{
		if (USoundBase* Layer = PickRandomSound(TEXT("/Game/_main/audio/impacts/"), FleshLayer, FleshLayerVars))
		{
			ScheduleImpactSound(Layer, SourcePoint, Volume * FMath::Max(CVarFleshLayerVolume.GetValueOnGameThread(), 0.f), Pitch, DelaySec, true);
		}
	}

	// Eco de la sala según el entorno del oyente: interior = eco cercano corto; exterior encajonado (cañón urbano) y
	// fuente lejana = eco lejano. Campo abierto sin paredes = sin eco.
	const FMW19AcousticEnv Env = QueryAcousticEnvironment(ListenerLoc);
	if (Env.bIndoor && DistCm < 4000.f)
	{
		const float EchoVol = Volume * ImpactEchoVolume * Env.EchoGain;
		if (EchoVol > 0.02f)
		{
			ScheduleImpactSound(ImpactSound, SourcePoint, EchoVol, Pitch * 0.93f, DelaySec + FMath::Max(Env.EchoDelaySec, 0.03f), true);
		}
	}
	else if (!Env.bIndoor && Env.Openness < 0.7f && DistCm > 2500.f)
	{
		const float EchoVol = Volume * ImpactEchoVolume * 0.6f * (1.f - Env.Openness);
		if (EchoVol > 0.02f)
		{
			ScheduleImpactSound(ImpactSound, SourcePoint, EchoVol, Pitch * 0.88f, DelaySec + FMath::Clamp(Env.EchoDelaySec * 2.f, 0.18f, 0.5f), true);
		}
	}
}

void UMW19AudioComponent::ScheduleImpactSound(USoundBase* Sound, const FVector& Point, float Volume, float Pitch, float DelaySec, bool bOcclude)
{
	UWorld* World = GetWorld();
	if (!World || !Sound)
	{
		return;
	}
	if (DelaySec <= 0.015f)
	{
		PlaySpatial(Sound, Point, Volume, Pitch, ImpactAttenuation.Get(), bOcclude);
		return;
	}
	TWeakObjectPtr<UMW19AudioComponent> WeakThis(this);
	TWeakObjectPtr<USoundBase> WeakSound(Sound);
	FTimerHandle TimerHandle;
	World->GetTimerManager().SetTimer(
		TimerHandle,
		FTimerDelegate::CreateLambda([WeakThis, WeakSound, Point, Volume, Pitch, bOcclude]()
		{
			if (UMW19AudioComponent* Self = WeakThis.Get())
			{
				if (USoundBase* S = WeakSound.Get())
				{
					Self->PlaySpatial(S, Point, Volume, Pitch, Self->ImpactAttenuation.Get(), bOcclude);
				}
			}
		}),
		DelaySec,
		false);
}

UAudioComponent* UMW19AudioComponent::PlaySpatial(USoundBase* Sound, const FVector& Loc, float Volume, float Pitch, USoundAttenuation* Attenuation, bool bOcclude) const
{
	UWorld* World = GetWorld();
	if (!World || !Sound || Volume <= KINDA_SMALL_NUMBER)
	{
		return nullptr;
	}
	float Gain = 1.f, LpfHz = 0.f;
	if (bOcclude)
	{
		ComputeAcousticObstruction(Loc, Gain, LpfHz);
	}
	UAudioComponent* AC = UGameplayStatics::SpawnSoundAtLocation(World, Sound, Loc, FRotator::ZeroRotator, Volume * Gain, Pitch, 0.f, Attenuation, nullptr, true);
	if (AC && LpfHz > 0.f)
	{
		// LPF extra por componente: se combina con el de la atenuación (manda el más bajo).
		AC->SetLowPassFilterEnabled(true);
		AC->SetLowPassFilterFrequency(LpfHz);
	}
	return AC;
}

bool UMW19AudioComponent::ComputeAcousticObstruction(const FVector& SourceLoc, float& OutGain, float& OutLPFHz, int32* OutBlockers) const
{
	OutGain = 1.f;
	OutLPFHz = 0.f;
	if (OutBlockers) *OutBlockers = 0;
	const UWorld* World = GetWorld();
	if (!World || !World->GetFirstPlayerController())
	{
		return false;
	}
	const FVector Listener = GetListenerLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19AcousticOcclusion), false, GetOwner());
	if (const APawn* LP = World->GetFirstPlayerController()->GetPawn())
	{
		Params.AddIgnoredActor(LP);
	}

	// Hasta 3 paredes: tras cada choque se sigue desde justo detrás del punto (las paredes finas no cuentan doble).
	FVector Cur = SourceLoc;
	int32 Blockers = 0;
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector Dir = (Listener - Cur);
		const float Len = Dir.Size();
		if (Len < 120.f)
		{
			break;
		}
		const FVector N = Dir / Len;
		FHitResult H;
		if (!World->LineTraceSingleByChannel(H, Cur + N * 8.f, Listener, ECC_Visibility, Params))
		{
			break;
		}
		++Blockers;
		Cur = FVector(H.ImpactPoint) + N * 30.f;
	}
	if (Blockers == 0)
	{
		return false;
	}
	if (OutBlockers) *OutBlockers = Blockers;
	const float T = FMath::Clamp((Blockers - 1) / 2.f, 0.f, 1.f);
	const float Db = FMath::Lerp(OcclusionGainDbMin, OcclusionGainDbMax, T);
	OutGain = FMath::Pow(10.f, -Db / 20.f);
	OutLPFHz = FMath::Lerp(OcclusionLPFMaxHz, OcclusionLPFMinHz, T);
	return true;
}

FMW19AcousticEnv UMW19AudioComponent::QueryAcousticEnvironment(const FVector& Origin, bool bForceRefresh)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return FMW19AcousticEnv();
	}
	const double Now = World->GetTimeSeconds();
	if (!bForceRefresh && Now - CachedEnvTime < EnvCacheSec && FVector::DistSquared(Origin, CachedEnvOrigin) < FMath::Square(100.f))
	{
		return CachedEnv;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19AcousticEnv), false, GetOwner());
	if (const APawn* LP = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr)
	{
		Params.AddIgnoredActor(LP);
	}

	FMW19AcousticEnv Env;
	FHitResult H;
	if (World->LineTraceSingleByChannel(H, Origin, Origin + FVector::UpVector * IndoorCeilingDistanceCm, ECC_Visibility, Params))
	{
		Env.bIndoor = true;
		Env.CeilingDistCm = H.Distance;
	}

	int32 Open = 0;
	float SumWall = 0.f;
	int32 WallCount = 0;
	float Nearest = EnvRayLengthCm;
	for (int32 i = 0; i < 8; ++i)
	{
		const FVector Dir = FRotator(0.f, i * 45.f, 0.f).Vector();
		if (World->LineTraceSingleByChannel(H, Origin, Origin + Dir * EnvRayLengthCm, ECC_Visibility, Params))
		{
			SumWall += H.Distance;
			++WallCount;
			Nearest = FMath::Min(Nearest, H.Distance);
		}
		else
		{
			++Open;
		}
	}
	Env.Openness = Env.bIndoor ? (Open / 8.f) * 0.5f : Open / 8.f;
	Env.NearestWallCm = WallCount > 0 ? Nearest : 99999.f;
	Env.MeanWallCm = WallCount > 0 ? SumWall / WallCount : 99999.f;
	// Eco de sala: ida y vuelta a la pared media (limitado a lo que suena a eco, no a reverberación).
	Env.EchoDelaySec = WallCount > 0 ? FMath::Clamp(2.f * Env.MeanWallCm / SpeedOfSoundCmPerSec, 0.03f, 0.35f) : 0.f;
	Env.EchoGain = FMath::Clamp((1.f - Env.Openness) * 1.2f, 0.f, 1.f);

	CachedEnv = Env;
	CachedEnvOrigin = Origin;
	CachedEnvTime = Now;
	return Env;
}

void UMW19AudioComponent::CheckAndPlayBulletWhizBy(const FVector& SegmentStart, const FVector& SegmentEnd, float MaxDetectRadius)
{
	UWorld* World = GetWorld();
	if (!World || !World->GetFirstPlayerController())
	{
		return;
	}

	const float Radius = (MaxDetectRadius > 0.f) ? MaxDetectRadius : WhizByDetectRadiusCm;
	const FVector ListenerLoc = GetListenerLocation();
	const FVector ClosestPt = FMath::ClosestPointOnSegment(ListenerLoc, SegmentStart, SegmentEnd);
	const float DistCm = FVector::Dist(ListenerLoc, ClosestPt);

	if (DistCm > Radius)
	{
		return;
	}

	// Evita disparar whiz-by si el proyectil salió prácticamente desde la cámara del propio oyente.
	if (FVector::DistSquared(SegmentStart, ListenerLoc) < FMath::Square(150.f))
	{
		return;
	}

	PlayBulletCrackAtLocation(ClosestPt, DistCm);
}

void UMW19AudioComponent::PlayBulletCrackAtLocation(const FVector& Location, float ClosestDistanceCm)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const bool bNear = ClosestDistanceCm <= 250.f;
	const FString Prefix = bNear ? TEXT("ar_bullet_crack_near") : TEXT("ar_bullet_crack_med");
	USoundBase* CrackSound = PickRandomSound(TEXT("/Game/_main/audio/whizby/"), Prefix, 8);
	if (!CrackSound)
	{
		return;
	}

	const float ProximityAlpha = 1.f - FMath::Clamp(ClosestDistanceCm / FMath::Max(WhizByDetectRadiusCm, 1.f), 0.f, 1.f);
	const float Volume = FMath::Lerp(0.45f, 1.0f, ProximityAlpha) * FMath::FRandRange(0.92f, 1.06f);
	const float Pitch = FMath::FRandRange(0.95f, 1.07f);

	// Con un muro entre el punto de paso y el oyente el crack suena amortiguado (LPF + menos ganancia).
	PlaySpatial(CrackSound, Location, Volume, Pitch, WhizByAttenuation.Get(), true);
}

namespace
{
	void GetSurfaceFootstepNames(EMW19AudioSurface Surface, FString& OutFolder, FString& OutPrefix)
	{
		switch (Surface)
		{
		case EMW19AudioSurface::Dirt:     OutFolder = TEXT("dirt");     OutPrefix = TEXT("dirt"); break;
		case EMW19AudioSurface::Grass:    OutFolder = TEXT("grass");    OutPrefix = TEXT("grass_short"); break;
		case EMW19AudioSurface::Wood:     OutFolder = TEXT("wood");     OutPrefix = TEXT("wood_floor"); break;
		case EMW19AudioSurface::Metal:    OutFolder = TEXT("metal");    OutPrefix = TEXT("metal_thick"); break;
		case EMW19AudioSurface::Water:    OutFolder = TEXT("water");    OutPrefix = TEXT("water_puddle"); break;
		case EMW19AudioSurface::Glass:    OutFolder = TEXT("glass");    OutPrefix = TEXT("glass_solid"); break;
		case EMW19AudioSurface::Gravel:   OutFolder = TEXT("gravel");   OutPrefix = TEXT("gravel"); break;
		case EMW19AudioSurface::Sand:     OutFolder = TEXT("sand");     OutPrefix = TEXT("sand"); break;
		case EMW19AudioSurface::Mud:      OutFolder = TEXT("mud");      OutPrefix = TEXT("mud"); break;
		case EMW19AudioSurface::Carpet:
		case EMW19AudioSurface::Cloth:    OutFolder = TEXT("carpet");   OutPrefix = TEXT("carpet_solid"); break;
		case EMW19AudioSurface::Concrete:
		case EMW19AudioSurface::Brick:
		case EMW19AudioSurface::Plaster:
		case EMW19AudioSurface::Flesh:
		default:                          OutFolder = TEXT("concrete"); OutPrefix = TEXT("concrete"); break;
		}
	}

	FString GetSurfaceSlidePrefix(EMW19AudioSurface Surface)
	{
		switch (Surface)
		{
		case EMW19AudioSurface::Dirt:   return TEXT("dirt");
		case EMW19AudioSurface::Grass:  return TEXT("grass");
		case EMW19AudioSurface::Wood:   return TEXT("wood_hollow");
		case EMW19AudioSurface::Metal:  return TEXT("metal_thick");
		case EMW19AudioSurface::Gravel: return TEXT("gravel");
		case EMW19AudioSurface::Sand:   return TEXT("sand");
		case EMW19AudioSurface::Mud:    return TEXT("mud");
		case EMW19AudioSurface::Carpet:
		case EMW19AudioSurface::Cloth:  return TEXT("carpet");
		default:                        return TEXT("concrete");
		}
	}
}

void UMW19AudioComponent::PlayMovementSound(USoundBase* Sound, const FVector& Location, float Volume, float Pitch, USoundAttenuation* Attenuation, bool bForce3D) const
{
	UWorld* World = GetWorld();
	if (!World || !Sound || Volume <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// Para el jugador local: audio nítido en primera persona salvo que se fuerce 3D;
	// para otros jugadores en red: siempre con curva de atenuación 3D según postura/distancia.
	const bool bRemote = !IsLocallyControlledOwner();
	USoundAttenuation* UsedAtten = (bForce3D || bRemote) ? Attenuation : nullptr;
	// Pasos / foley de otros jugadores lejos del oyente: traza de visibilidad acústica (amortiguado tras paredes).
	const bool bOcclude = bRemote && FVector::DistSquared(Location, GetListenerLocation()) > FMath::Square(FarFootstepOcclusionCm);
	PlaySpatial(Sound, Location, Volume * MasterMovementVolume, Pitch, UsedAtten, bOcclude);
}

void UMW19AudioComponent::PlayGearFoleyLayer(EMW19AudioGait Gait, float IntensityMultiplier)
{
	if (GearFoleyVolume <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const float SpeedRatio = FMath::Clamp(GetOwnerHorizontalSpeed() / 920.f, 0.15f, 1.f);
	FString Prefix = TEXT("gear_rattle_walk_cloth");
	int32 MaxVars = 5;
	float BaseVol = 0.40f;

	switch (Gait)
	{
	case EMW19AudioGait::WalkSlowADS:
	case EMW19AudioGait::CrouchWalk:
	case EMW19AudioGait::ProneCrawl:
		Prefix = TEXT("iw9_mvmtstep_cloth_plr_creep_pre");
		MaxVars = 6;
		BaseVol = 0.28f;
		break;
	case EMW19AudioGait::Sprint:
	case EMW19AudioGait::SuperSprint:
		Prefix = TEXT("gear_rattle_sprint_cloth");
		MaxVars = 5;
		BaseVol = 0.72f;
		break;
	case EMW19AudioGait::Jog:
		Prefix = TEXT("gear_rattle_walk_cloth");
		MaxVars = 5;
		BaseVol = 0.52f;
		break;
	case EMW19AudioGait::Walk:
	default:
		Prefix = TEXT("gear_rattle_walk_cloth");
		MaxVars = 5;
		BaseVol = 0.38f;
		break;
	}

	if (USoundBase* GearSound = PickRandomSound(TEXT("/Game/_main/audio/foley/"), Prefix, MaxVars))
	{
		const float Vol = BaseVol * SpeedRatio * IntensityMultiplier * GearFoleyVolume * FMath::FRandRange(0.90f, 1.10f);
		const float Pitch = FMath::FRandRange(0.94f, 1.06f);
		PlayMovementSound(GearSound, GetFeetLocation(), Vol, Pitch, GetAttenuationForGait(Gait));
	}
}

void UMW19AudioComponent::PlayFootstep()
{
	const EMW19AudioGait Gait = DetectCurrentGait();
	PlayFootstepWithGait(Gait, bNextFootLeft);
	bNextFootLeft = !bNextFootLeft;
}

void UMW19AudioComponent::PlayFootstepWithGait(EMW19AudioGait Gait, bool bLeftFoot)
{
	FHitResult Hit;
	const EMW19AudioSurface Surface = DetectFootSurface(Hit);
	const FVector FeetLoc = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : GetFeetLocation();

	FString SurfFolder, SurfPrefix;
	GetSurfaceFootstepNames(Surface, SurfFolder, SurfPrefix);
	const FString FolderPath = FString::Printf(TEXT("/Game/_main/audio/footsteps/%s/"), *SurfFolder);
	const TCHAR* FootChar = bLeftFoot ? TEXT("l") : TEXT("r");

	// Prone crawl usa archivos dedicados prone_<surf>_XX.
	if (Gait == EMW19AudioGait::ProneCrawl)
	{
		const FString PronePrefix = FString::Printf(TEXT("prone_%s"), *SurfPrefix);
		USoundBase* ProneSnd = PickRandomSound(FolderPath, PronePrefix, 4);
		if (!ProneSnd)
		{
			ProneSnd = PickRandomSound(TEXT("/Game/_main/audio/footsteps/concrete/"), TEXT("prone_concrete"), 4);
		}
		if (ProneSnd)
		{
			PlayMovementSound(ProneSnd, FeetLoc, 0.35f * FMath::FRandRange(0.90f, 1.10f), FMath::FRandRange(0.92f, 1.05f), FootstepProneAttenuation);
		}
		PlayGearFoleyLayer(Gait, 0.8f);
		return;
	}

	FString GaitToken = TEXT("walk");
	float BaseVol = 0.55f;
	float PitchCenter = 1.0f;

	switch (Gait)
	{
	case EMW19AudioGait::WalkSlowADS:
		GaitToken = TEXT("walk");
		BaseVol = 0.28f;
		PitchCenter = 1.03f;
		break;
	case EMW19AudioGait::CrouchWalk:
		GaitToken = TEXT("walk");
		BaseVol = 0.34f;
		PitchCenter = 0.98f;
		break;
	case EMW19AudioGait::Walk:
		GaitToken = TEXT("walk");
		BaseVol = 0.55f;
		break;
	case EMW19AudioGait::Jog:
		GaitToken = TEXT("run");
		BaseVol = 0.78f;
		break;
	case EMW19AudioGait::Sprint:
		GaitToken = TEXT("sprint");
		BaseVol = 0.95f;
		PitchCenter = 0.97f;
		break;
	case EMW19AudioGait::SuperSprint:
		GaitToken = TEXT("sprint");
		BaseVol = 1.08f;
		PitchCenter = 0.95f;
		break;
	default:
		break;
	}

	const FString Prefix = FString::Printf(TEXT("step_%s_%s_%s"), *GaitToken, *SurfPrefix, FootChar);
	USoundBase* StepSnd = PickRandomSound(FolderPath, Prefix, 6);
	if (!StepSnd)
	{
		// Fallback a walk o concrete si falta alguna variante.
		StepSnd = PickRandomSound(FolderPath, FString::Printf(TEXT("step_walk_%s_%s"), *SurfPrefix, FootChar), 6);
	}
	if (!StepSnd)
	{
		StepSnd = PickRandomSound(TEXT("/Game/_main/audio/footsteps/concrete/"), FString::Printf(TEXT("step_%s_concrete_%s"), *GaitToken, FootChar), 6);
	}

	if (StepSnd)
	{
		const float Vol = BaseVol * FMath::FRandRange(0.90f, 1.10f);
		const float Pitch = PitchCenter * FMath::FRandRange(0.93f, 1.07f);
		PlayMovementSound(StepSnd, FeetLoc, Vol, Pitch, GetAttenuationForGait(Gait));
	}

	PlayGearFoleyLayer(Gait, 1.0f);
}

void UMW19AudioComponent::PlayJump()
{
	FHitResult Hit;
	const EMW19AudioSurface Surface = DetectFootSurface(Hit);
	const FVector FeetLoc = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : GetFeetLocation();

	FString SurfFolder, SurfPrefix;
	GetSurfaceFootstepNames(Surface, SurfFolder, SurfPrefix);
	const FString FolderPath = FString::Printf(TEXT("/Game/_main/audio/footsteps/%s/"), *SurfFolder);

	USoundBase* JumpSnd = PickRandomSound(FolderPath, FString::Printf(TEXT("step_jump_%s"), *SurfPrefix), 5);
	if (!JumpSnd)
	{
		JumpSnd = PickRandomSound(TEXT("/Game/_main/audio/footsteps/concrete/"), TEXT("step_jump_concrete"), 5);
	}

	if (JumpSnd)
	{
		PlayMovementSound(JumpSnd, FeetLoc, 0.78f * FMath::FRandRange(0.92f, 1.08f), FMath::FRandRange(0.95f, 1.05f), FootstepWalkAttenuation);
	}

	if (IsLocallyControlledOwner()) PlayBreath(TEXT("plr_breath_jump"), 5, 0.3f);
	if (USoundBase* GearJump = PickRandomSound(TEXT("/Game/_main/audio/foley/"), TEXT("iw9_mvmtstep_gear_military_light_plr_jumpland"), 9))
	{
		PlayMovementSound(GearJump, FeetLoc, 0.55f * GearFoleyVolume, FMath::FRandRange(0.96f, 1.06f), FootstepWalkAttenuation);
	}
}

void UMW19AudioComponent::PlayLand(float FallSpeed)
{
	FHitResult Hit;
	const EMW19AudioSurface Surface = DetectFootSurface(Hit);
	const FVector FeetLoc = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : GetFeetLocation();

	FString SurfFolder, SurfPrefix;
	GetSurfaceFootstepNames(Surface, SurfFolder, SurfPrefix);
	const FString FolderPath = FString::Printf(TEXT("/Game/_main/audio/footsteps/%s/"), *SurfFolder);

	// Escalado realista según velocidad de caída (200 cm/s = caída leve, 950+ cm/s = caída fuerte).
	const float AbsFall = FMath::Abs(FallSpeed);
	const float FallAlpha = FMath::Clamp((AbsFall - 180.f) / 750.f, 0.15f, 1.f);
	const float LandVol = FMath::Lerp(0.45f, 1.25f, FallAlpha) * FMath::FRandRange(0.93f, 1.07f);
	const float LandPitch = FMath::Lerp(1.06f, 0.88f, FallAlpha) * FMath::FRandRange(0.96f, 1.04f);

	USoundBase* LandSnd = PickRandomSound(FolderPath, FString::Printf(TEXT("step_land_%s"), *SurfPrefix), 5);
	if (!LandSnd)
	{
		LandSnd = PickRandomSound(TEXT("/Game/_main/audio/footsteps/concrete/"), TEXT("step_land_concrete"), 5);
	}

	// Aterrizajes fuertes: el operador suelta el aire (hi desde ~650 cm/s, lo desde ~380 cm/s).
	if (IsLocallyControlledOwner())
	{
		if (AbsFall > 650.f) PlayBreath(TEXT("plr_breath_land_hi"), 8, FMath::Lerp(0.6f, 1.0f, FMath::Clamp((AbsFall - 650.f) / 600.f, 0.f, 1.f)));
		else if (AbsFall > 380.f) PlayBreath(TEXT("plr_breath_land_lo"), 8, 0.55f);
	}

	USoundAttenuation* LandAtten = (FallAlpha > 0.5f) ? FootstepSprintAttenuation.Get() : FootstepWalkAttenuation.Get();
	if (LandSnd)
	{
		PlayMovementSound(LandSnd, FeetLoc, LandVol, LandPitch, LandAtten);
	}

	if (USoundBase* GearLand = PickRandomSound(TEXT("/Game/_main/audio/foley/"), TEXT("iw9_mvmtstep_gear_military_light_plr_jumpland"), 9))
	{
		const float GearVol = FMath::Lerp(0.35f, 0.95f, FallAlpha) * GearFoleyVolume;
		PlayMovementSound(GearLand, FeetLoc, GearVol, FMath::FRandRange(0.92f, 1.03f), LandAtten);
	}
}

void UMW19AudioComponent::StartSlideAudio()
{
	FHitResult Hit;
	const EMW19AudioSurface Surface = DetectFootSurface(Hit);
	const FVector FeetLoc = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : GetFeetLocation();
	const FString SlideSurf = GetSurfaceSlidePrefix(Surface);

	// 1. Disparo de inicio del slide.
	USoundBase* StartSnd = PickRandomSound(TEXT("/Game/_main/audio/slide/"), FString::Printf(TEXT("%s_slide_start"), *SlideSurf), 3);
	if (!StartSnd)
	{
		StartSnd = PickRandomSound(TEXT("/Game/_main/audio/slide/"), TEXT("concrete_slide_start"), 3);
	}
	if (StartSnd)
	{
		PlayMovementSound(StartSnd, FeetLoc, 0.90f * FMath::FRandRange(0.94f, 1.06f), FMath::FRandRange(0.95f, 1.05f), FootstepSprintAttenuation);
	}

	// 2. Loop continuo espacializado mientras dura el deslizamiento.
	if (SlideLoopComponent && SlideLoopComponent->IsPlaying())
	{
		SlideLoopComponent->Stop();
	}

	FString LoopAssetName = FString::Printf(TEXT("plr_slide_%s_lp"), *SlideSurf);
	if (Surface == EMW19AudioSurface::Metal) LoopAssetName = TEXT("plr_slide_metal_thick");
	else if (Surface == EMW19AudioSurface::Carpet || Surface == EMW19AudioSurface::Cloth) LoopAssetName = TEXT("plr_slide_carpet");
	else if (Surface == EMW19AudioSurface::Wood) LoopAssetName = TEXT("plr_slide_wood_solid_lp");

	USoundBase* LoopSnd = LoadSoundCached(FString::Printf(TEXT("/Game/_main/audio/slide/%s.%s"), *LoopAssetName, *LoopAssetName));
	if (!LoopSnd)
	{
		LoopSnd = LoadSoundCached(TEXT("/Game/_main/audio/slide/plr_slide_concrete_lp.plr_slide_concrete_lp"));
	}

	if (LoopSnd && GetOwner())
	{
		USoundAttenuation* Atten = IsLocallyControlledOwner() ? nullptr : FootstepSprintAttenuation.Get();
		SlideLoopComponent = UGameplayStatics::SpawnSoundAttached(
			LoopSnd,
			GetOwner()->GetRootComponent(),
			NAME_None,
			FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset,
			true,
			0.70f * MasterMovementVolume,
			FMath::FRandRange(0.96f, 1.04f),
			0.f,
			Atten);
	}

	// 3. Capa de equipo táctico.
	PlayGearFoleyLayer(EMW19AudioGait::Sprint, 1.1f);
	bSlideActive = true;
}

void UMW19AudioComponent::StopSlideAudio()
{
	if (SlideLoopComponent && SlideLoopComponent->IsPlaying())
	{
		SlideLoopComponent->FadeOut(0.15f, 0.f);
	}

	if (!bSlideActive)
	{
		return;
	}
	bSlideActive = false;

	FHitResult Hit;
	const EMW19AudioSurface Surface = DetectFootSurface(Hit);
	const FVector FeetLoc = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : GetFeetLocation();
	FString SlideSurf = GetSurfaceSlidePrefix(Surface);
	if (Surface == EMW19AudioSurface::Metal)
	{
		SlideSurf = TEXT("metal_thin");
	}

	USoundBase* StopSnd = PickRandomSound(TEXT("/Game/_main/audio/slide/"), FString::Printf(TEXT("%s_slide_stop"), *SlideSurf), 3);
	if (!StopSnd)
	{
		StopSnd = PickRandomSound(TEXT("/Game/_main/audio/slide/"), TEXT("concrete_slide_stop"), 3);
	}
	if (StopSnd)
	{
		PlayMovementSound(StopSnd, FeetLoc, 0.78f * FMath::FRandRange(0.93f, 1.07f), FMath::FRandRange(0.95f, 1.05f), FootstepWalkAttenuation);
	}

	PlayGearFoleyLayer(EMW19AudioGait::Walk, 0.85f);
}

void UMW19AudioComponent::PlayMantleAudio(int32 Tier)
{
	const FVector Loc = GetFeetLocation();
	const TCHAR* TierStr = TEXT("32over");
	float Vol = 0.78f;

	if (Tier == 2)
	{
		TierStr = TEXT("48over");
		Vol = 0.88f;
	}
	else if (Tier >= 3)
	{
		TierStr = TEXT("56over");
		Vol = 0.98f;
	}

	if (IsLocallyControlledOwner()) PlayBreath(TEXT("plr_breath_mantle"), 7, Tier >= 2 ? 0.7f : 0.45f);

	const FString GearPrefix = FString::Printf(TEXT("iw9_mantle_gear_mil_med_%s"), TierStr);
	const FString ClothPrefix = FString::Printf(TEXT("iw9_mantle_cloth_%s"), TierStr);

	if (USoundBase* GearSnd = PickRandomSound(TEXT("/Game/_main/audio/mantle/"), GearPrefix, 2))
	{
		PlayMovementSound(GearSnd, Loc, Vol * GearFoleyVolume * FMath::FRandRange(0.93f, 1.07f), FMath::FRandRange(0.95f, 1.05f), FootstepWalkAttenuation);
	}

	if (USoundBase* ClothSnd = PickRandomSound(TEXT("/Game/_main/audio/mantle/"), ClothPrefix, 2))
	{
		PlayMovementSound(ClothSnd, Loc, Vol * 0.85f * FMath::FRandRange(0.93f, 1.07f), FMath::FRandRange(0.95f, 1.05f), FootstepWalkAttenuation);
	}
}

void UMW19AudioComponent::PlayStanceChangeAudio(bool bToProne, bool bStandingUp)
{
	FString AssetName = TEXT("mvmt_vestheavy_plr_stance_01");
	if (bToProne)
	{
		AssetName = bStandingUp ? TEXT("mvmt_vestheavy_plr_stance_prone_up_01") : TEXT("mvmt_vestheavy_plr_stance_prone_01");
	}
	else if (bStandingUp)
	{
		AssetName = TEXT("mvmt_vestheavy_plr_stance_up_01");
	}

	if (USoundBase* Snd = LoadSoundCached(FString::Printf(TEXT("/Game/_main/audio/foley/%s.%s"), *AssetName, *AssetName)))
	{
		PlayMovementSound(Snd, GetFeetLocation(), 0.55f * GearFoleyVolume, FMath::FRandRange(0.95f, 1.05f), FootstepCrouchAttenuation);
	}
}

// ---------------- Hitmarkers ----------------
static TArray<USoundBase*> LoadHitSet(const UMW19AudioComponent* Self, std::initializer_list<const TCHAR*> Names, TFunctionRef<USoundBase*(const FString&)> Load)
{
	TArray<USoundBase*> Out;
	for (const TCHAR* N : Names)
	{
		if (USoundBase* S = Load(FString::Printf(TEXT("/Game/_main/audio/hitmarkers/%s.%s"), N, N)))
		{
			// Prioridad alta: en ráfaga, con capas de disparo, colas y casquillos sonando, nunca se lo roba otra voz.
			S->Priority = FMath::Max(S->Priority, 4.f);
			Out.Add(S);
		}
	}
	return Out;
}

int32 UMW19AudioComponent::PlayHitMarker(EMW19HitMarker Type)
{
	if (Type == EMW19HitMarker::None || !GetWorld())
	{
		return 0;
	}
	const float Vol = FMath::Max(CVarHitMarkerVolume.GetValueOnGameThread(), 0.f);
	if (Vol <= 0.f)
	{
		return 0;
	}
	auto Load = [this](const FString& P) { return LoadSoundCached(P); };
	static TArray<USoundBase*> Tick, Head, Kill;
	if (Tick.Num() == 0) Tick = LoadHitSet(this, { TEXT("mp_hit_marker_v2a"), TEXT("mp_hit_marker_v2c") }, Load);
	if (Head.Num() == 0) Head = LoadHitSet(this, { TEXT("mrk_headshot_5"), TEXT("mrk_headshot_6") }, Load);
	if (Kill.Num() == 0) Kill = LoadHitSet(this, { TEXT("iw8_killsound_test_141") }, Load);
	int32 Played = 0;
	auto Play = [this, &Played](const TArray<USoundBase*>& Set, float V, int32& Last)
	{
		if (Set.Num() == 0 || V <= 0.f) return;
		++Played;
		int32 I = FMath::RandRange(0, Set.Num() - 1);
		if (Set.Num() > 1 && I == Last) I = (I + 1) % Set.Num();
		Last = I;
		// 2D para el que disparó, leve variación de pitch para no sonar robótico.
		UGameplayStatics::PlaySound2D(this, Set[I], V, FMath::FRandRange(0.98f, 1.02f));
	};
	const bool bHead = Type == EMW19HitMarker::Headshot || Type == EMW19HitMarker::KillHeadshot;
	const bool bKill = Type == EMW19HitMarker::Kill || Type == EMW19HitMarker::KillHeadshot;
	static int32 LastTick = -1, LastHead = -1, LastKill = -1;
	Play(Tick, Vol, LastTick);
	if (bHead) Play(Head, Vol * FMath::Max(CVarHitMarkerHeadVolume.GetValueOnGameThread(), 0.f), LastHead);
	if (bKill) Play(Kill, Vol * FMath::Max(CVarHitMarkerKillVolume.GetValueOnGameThread(), 0.f), LastKill);
	return Played;
}

void UMW19AudioComponent::PlayKillHeadAccent(const FVector& Where)
{
	if (USoundBase* S = PickRandomSound(TEXT("/Game/_main/audio/impacts/"), TEXT("blt_imp_flesh_kill_head_accent"), 7))
	{
		const FVector Listener = GetListenerLocation();
		const float Dist = FVector::Dist(Where, Listener);
		ScheduleImpactSound(S, Where, FMath::Max(CVarHitMarkerKillVolume.GetValueOnGameThread(), 0.f), FMath::FRandRange(0.97f, 1.03f),
			SpeedOfSoundCmPerSec > 1.f ? Dist / SpeedOfSoundCmPerSec : 0.f, true);
	}
}
