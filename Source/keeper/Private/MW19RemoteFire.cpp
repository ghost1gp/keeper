// MW19RemoteFire.cpp
// El disparo de los demás (otra persona o un bot) en esta máquina: fogonazo, casquillo, trazadora y el arma sonando según la distancia. Donde la
// bala de verdad no se simula, además una bala sin daño que silba y pega. Todo sale del contador de tiros que ya se replica (TPAnimState.FireCount).
#include "MW19Character.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "keeper.h"
#include "MW19AudioComponent.h"
#include "MW19Effects.h"
#include "MW19Match.h"
#include "MW19Tracer.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundSubmix.h"

static TAutoConsoleVariable<float> CVarRemoteFireVolume(TEXT("snd_remoteFireVolume"), 1.f, TEXT("Volumen de los disparos de los demás."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarRemoteFireLog(TEXT("snd_remoteFireLog"), 0, TEXT("1 = [SHOTSND] cada disparo ajeno: distancia, capas y volumen."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarRemoteFire(TEXT("cg_remoteFire"), 1, TEXT("0 = los disparos de los demás no se ven ni se oyen (pruebas)."), ECVF_Default);

namespace
{
	/** Hasta dónde oyen los bots un disparo (cm). */
	constexpr float ShotReachCm = 5500.f;
	/** Casquillos y luz del fogonazo, solo cerca de la cámara (cm). */
	constexpr float ShotDetailCm = 2500.f;

	/** 0 antes de A, 1 entre B y C, 0 después de D (metros). En potencia, así el cruce entre dos capas no hace un pozo. */
	float ShotWindow(float M, float A, float B, float C, float D) { return FMath::Sqrt(FMath::SmoothStep(A, B, M) * (1.f - FMath::SmoothStep(C, D, M))); }
	/** Empuje del bus: un disparo ajeno a 5 m queda unos 4 dB abajo del propio (snd_testShot contra la grabación del propio). */
	constexpr float ShotDrive = 4.f;
}

// ---------------- Lo que se ve ----------------
void AMW19Character::TickRemoteFire(float DeltaTime)
{
	const uint8 Count = TPAnimState.FireCount;
	const int32 New = bFireSeenInit ? static_cast<uint8>(Count - LastFireSeen) : 0;
	bFireSeenInit = true;
	LastFireSeen = Count;
	if (New > 0 && HasAuthority())
	{
		if (AMW19GameMode* G = AMW19GameMode::Get(this)) G->NotifyNoise(GetPawnViewLocation(), this, ShotReachCm);
		if (AMW19PlayerState* P = GetPlayerState<AMW19PlayerState>()) P->Shots += New;
	}
	if (IsLocalHuman() || GetNetMode() == NM_DedicatedServer || CVarRemoteFire.GetValueOnGameThread() == 0)
	{
		RemoteShotsLeft = 0;
		return;
	}
	// Un paquete puede traer dos tiros juntos: se sueltan con la separación del arma. Los muy atrasados se descartan.
	RemoteShotsLeft = FMath::Min(RemoteShotsLeft + New, 4);
	const float Now = GetWorld()->GetTimeSeconds();
	if (RemoteShotsLeft <= 0 || Now < NextRemoteShot) return;
	const AMW19WeaponActor* Gun = ThirdPersonWeapon ? ThirdPersonWeapon : CurrentWeapon;
	const float Gap = 60.f / FMath::Max(Gun ? Gun->GetAggregatedStats().RoundsPerMinute : 600.f, 60.f);
	const bool bFirst = Now - LastRemoteShot > 0.25f;
	RemoteBurst = bFirst ? 1 : RemoteBurst + 1;
	--RemoteShotsLeft;
	LastRemoteShot = Now;
	NextRemoteShot = Now + Gap * 0.8f;
	ShowRemoteShot(bFirst);
}

void AMW19Character::ShowRemoteShot(bool bFirstOfBurst)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_ShowRemoteShot);
	UWorld* World = GetWorld();
	const APlayerController* PC = World->GetFirstPlayerController();
	const FVector View = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const FVector Eye = GetPawnViewLocation();

	// Hacia dónde: un bot de esta máquina, por donde salió su bala; los demás, adonde miran con un cono chico.
	FVector Dir = LastShotDir;
	if (!OwnsAmmoState())
	{
		Dir = FMath::VRandCone(GetBaseAimRotation().Vector(), FMath::DegreesToRadians(TPAnimState.bAiming ? 0.15f : 1.6f));
	}

	FVector Muzzle = Eye + Dir * 60.f - FVector(0.f, 0.f, 12.f), Brass = Eye + Dir * 25.f;
	AMW19WeaponActor* Gun = ThirdPersonWeapon;
	if (Gun)
	{
		for (const USkeletalMeshComponent* M : Gun->GetAllMeshComponents())
		{
			if (!M || !M->GetSkeletalMeshAsset()) continue;
			if (M->DoesSocketExist(TEXT("tag_flash"))) Muzzle = M->GetSocketLocation(TEXT("tag_flash"));
			if (M->DoesSocketExist(TEXT("tag_brass"))) Brass = M->GetSocketLocation(TEXT("tag_brass"));
		}
	}
	const UWeaponReceiverDataAsset* Data = Gun ? Gun->GetReceiverData() : nullptr;
	const float Far = static_cast<float>(FVector::Dist(View, Muzzle));

	MW19Effects::SpawnMuzzleFX(World, Muzzle, Dir, false, RemoteBurst, 2.2f);
	if (Far < ShotDetailCm)
	{
		static const IConsoleVariable* Casings = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_casings"));
		if (!Casings || Casings->GetInt() != 0) EjectCasing(Brass, Dir.Rotation(), Gun);
	}

	// La bala: donde la verdadera no se simula, una sin daño (silba al pasar, marca la pared).
	if (!OwnsAmmoState())
	{
		FMW19Bullet B = MakeBullet(Eye, Dir, Eye);
		B.bCosmetic = true;
		if (!StepBullet(B, World->GetDeltaSeconds())) ActiveBullets.Add(B);
	}

	// Trazadora: del cañón a lo primero que hay en el camino.
	static const IConsoleVariable* Tracers = IConsoleManager::Get().FindConsoleVariable(TEXT("cg_tracers"));
	if (!Tracers || Tracers->GetInt() > 0)
	{
		FHitResult Hit;
		const FVector End = TraceBulletSegment(Eye, Eye + Dir * 30000.f, Hit) ? FVector(Hit.ImpactPoint) : Eye + Dir * 300000.f;
		const FVector Way = End - Muzzle;
		const float Len = static_cast<float>(Way.Size());
		if (Len > 300.f)
		{
			const FVector N = Way / Len;
			const float Speed = CurrentWeapon ? FMath::Max(CurrentWeapon->GetAggregatedStats().Full.BulletVelocity, 300.f) * 100.f : 70000.f;
			FActorSpawnParameters SP;
			SP.Owner = this;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AMW19Tracer* T = World->SpawnActor<AMW19Tracer>(AMW19Tracer::StaticClass(), Muzzle, N.Rotation(), SP))
			{
				T->Launch(Muzzle + N * 120.f, End, FMath::Min(Speed, Len / 0.07f), 410.f, true);
			}
		}
	}

	if (UMW19AudioComponent* A = UMW19AudioComponent::Local(World)) A->PlayRemoteShot(Data, Muzzle);
}

// ---------------- Lo que se oye ----------------
void UMW19AudioComponent::PlayRemoteShot(const UWeaponReceiverDataAsset* Gun, const FVector& Where)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MW19_PlayRemoteShot);
	UWorld* World = GetWorld();
	if (!World || !Gun || Gun->IsMelee()) return;
	if (!RemoteNearAttenuation)
	{
		// La caída por distancia la pone Air (abajo); la atenuación solo ubica el sonido y le saca agudos.
		RemoteNearAttenuation = CreateLogAttenuation(3000.f, 60000.f, 2500.f, 9000.f, 20000.f, 5000.f);
		RemoteFarAttenuation = CreateLogAttenuation(9000.f, 160000.f, 12000.f, 40000.f, 20000.f, 4000.f);
		RemoteShotLimit = NewObject<USoundConcurrency>(this);
		RemoteTailLimit = NewObject<USoundConcurrency>(this);
		for (USoundConcurrency* C : { RemoteShotLimit.Get(), RemoteTailLimit.Get() })
		{
			C->Concurrency.MaxCount = C == RemoteTailLimit ? 14 : 36;
			C->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
			C->Concurrency.VoiceStealReleaseTime = 0.08f;
		}
	}
	const bool bSmg = Gun->WeaponClass == EMW19WeaponClass::SMG;
	const FString Group = !Gun->RemoteFireSounds.IsEmpty() ? Gun->RemoteFireSounds : bSmg ? TEXT("mpapa5") : TEXT("mike4");
	// Los archivos traen 20 ms antes del golpe: se descuentan de lo que tarda el sonido en llegar.
	const float M = static_cast<float>(FVector::Dist(GetListenerLocation(), Where)) / 100.f, Travel = FMath::Max(M / 343.f - 0.02f, 0.f);
	float Gain = 1.f, Lpf = 0.f;
	ComputeAcousticObstruction(Where, Gain, Lpf);
	FHitResult Roof;
	const bool bIndoor = World->LineTraceSingleByChannel(Roof, Where, Where + FVector::UpVector * IndoorCeilingDistanceCm, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(MW19ShotRoof), false));
	const float Air = FMath::Pow(6.f / FMath::Max(M, 6.f), 0.75f) * CVarRemoteFireVolume.GetValueOnGameThread(), Pitch = FMath::FRandRange(0.98f, 1.02f);
	USoundSubmix* Bus = GetLimitedBus(TEXT("SMX_RemoteFire"), RemoteLimiter, RemoteBusDevice, 0.8f, ShotDrive, 0.35f);
	const bool bLog = CVarRemoteFireLog.GetValueOnGameThread() != 0;
	FString Said;
	// Through: cuánto de la capa pasa igual aunque haya paredes (las colas doblan la esquina).
	auto Layer = [&](const FString& Name, float Vol, bool bFar, float Through, bool bTail)
	{
		const float V = Vol * Air * FMath::Lerp(Gain, 1.f, Through);
		if (V < 0.004f) return;
		USoundBase* S = PickRandomSound(TEXT("/Game/_main/audio/npcfire/"), Name, 6);
		if (!S) return;
		if (Bus) { S->bEnableBaseSubmix = true; S->SoundSubmixObject = Bus; }
		SpawnWorldSound(S, Where, V, Pitch, Travel, bFar ? RemoteFarAttenuation : RemoteNearAttenuation, Lpf > 0.f ? FMath::Lerp(Lpf, 9000.f, Through) : 0.f, bTail ? RemoteTailLimit : RemoteShotLimit);
		if (bLog) Said += FString::Printf(TEXT(" %s %.2f"), *Name, V);
	};
	// Los archivos están igualados a -20 dB (Scripts/match/npc_fire_stage.py): 2 = -14, y el bus empuja 4 veces más.
	Layer(Group + TEXT("_cls"), 2.0f * ShotWindow(M, -2.f, -1.f, 20.f, 38.f), false, 0.f, false);
	Layer(Group + TEXT("_mech"), 0.8f * ShotWindow(M, -2.f, -1.f, 8.f, 22.f), false, 0.f, false);
	Layer(Group + TEXT("_med"), 2.0f * ShotWindow(M, 20.f, 38.f, 60.f, 85.f), true, 0.15f, false);
	Layer(Group + TEXT("_far"), 1.7f * ShotWindow(M, 60.f, 85.f, 130.f, 180.f), true, 0.3f, false);
	Layer(Group + TEXT("_dist"), 1.6f * ShotWindow(M, 130.f, 180.f, 9998.f, 9999.f), true, 0.4f, false);
	const FString Atmo = FString::Printf(TEXT("atmo_%s_%s"), bSmg ? TEXT("smg") : TEXT("ar"), bIndoor ? TEXT("int") : TEXT("ext"));
	Layer(Atmo + TEXT("_cls"), 0.7f * ShotWindow(M, -2.f, -1.f, 22.f, 40.f), false, 0.5f, true);
	Layer(Atmo + TEXT("_med"), 0.9f * ShotWindow(M, 22.f, 40.f, 65.f, 90.f), true, 0.6f, true);
	Layer(Atmo + TEXT("_far"), 0.9f * ShotWindow(M, 65.f, 90.f, 140.f, 190.f), true, 0.7f, true);
	Layer(Atmo + TEXT("_dist"), 1.0f * ShotWindow(M, 140.f, 190.f, 9998.f, 9999.f), true, 0.8f, true);
	if (bLog) UE_LOG(LogKeeper, Display, TEXT("[SHOTSND] %.1f m, llega a los %.0f ms, obstrucción %.2f, %s:%s"), M, Travel * 1000.f, Gain, bIndoor ? TEXT("adentro") : TEXT("afuera"), *Said);
}

// snd_testShot <metros> [arma=Kastov762] [grados=0]: un disparo ajeno a esa distancia y hacia ese lado de donde se mira, para medir niveles.
static FAutoConsoleCommandWithWorldAndArgs GTestShotCommand(TEXT("snd_testShot"), TEXT("Pruebas: un disparo ajeno: snd_testShot <metros> [arma] [grados]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		UMW19AudioComponent* A = UMW19AudioComponent::Local(World);
		if (!PC || !PC->PlayerCameraManager || !A || Args.Num() < 1) return;
		const FString Name = Args.Num() > 1 ? Args[1] : TEXT("Kastov762");
		const UWeaponReceiverDataAsset* Gun = LoadObject<UWeaponReceiverDataAsset>(nullptr, *FString::Printf(TEXT("/Game/_main/DA_Weapon_%s.DA_Weapon_%s"), *Name, *Name));
		const FRotator Way(0.f, PC->PlayerCameraManager->GetCameraRotation().Yaw + (Args.Num() > 2 ? FCString::Atof(*Args[2]) : 0.f), 0.f);
		A->PlayRemoteShot(Gun, PC->PlayerCameraManager->GetCameraLocation() + Way.Vector() * FCString::Atof(*Args[0]) * 100.f);
	}));
