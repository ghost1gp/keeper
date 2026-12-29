// Prueba automática por consola: simula input real para poder probar el movimiento del arma sin jugar.
//
//   cg_autoTest <acciones> [segundos=2] [grados_por_segundo=90]
//
// Cada llamada agrega un PASO a una cola; los pasos corren uno tras otro. Varias acciones a la vez
// en el mismo paso se unen con '+'. Acciones:
//   walk_forward / walk_back / walk_left / walk_right   moverse (input completo)
//   sprint / super_sprint                               sprint (con walk_forward implícito)
//   turn_left / turn_right / look_up / look_down        girar a [grados_por_segundo]
//   ads                                                 mantener apuntar
//   fire                                                mantener el gatillo
//   crouch / jump / prone                               una pulsación al empezar el paso
//   shot                                                captura de pantalla al empezar el paso
//   idle                                                no hacer nada (esperar)
//   quit                                                cerrar el juego
//   stop                                                vaciar la cola
// Ejemplo (-ExecCmds o consola):
//   cg_weaponMotionDebug 2; cg_autoTest idle 2; cg_autoTest walk_forward+shot 3; cg_autoTest turn_right 2 90; cg_autoTest quit
// Con cg_weaponMotionDebug 2 cada paso deja en el log los valores del arma.

#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "AudioDevice.h"
#include "MW19Character.h"
#include "Components/CapsuleComponent.h"
#include "keeper.h"
#include "MW19WeaponPickup.h"
#include "Components/BoxComponent.h"
#include "MW19WeaponActor.h"
#include "MW19WeaponComponent.h"
#include "WeaponReceiverDataAsset.h"
#include "Engine/Engine.h"
#include "MW19MovementComponent.h"
#include "MW19WeaponAnimInstance.h"
#include "WeaponAnimSet.h"
#include "MW19CameraComponent.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/DirectionalLight.h"
#include "GameFramework/InputSettings.h"

static TArray<TArray<FString>> GPendingAutoTest;
// Vigilante (2026-12-27): si una prueba que termina en "quit" deja de avanzar (el personaje murió y se llevó la cola, por ejemplo), el
// juego quedaba abierto sin hacer nada hasta que alguien lo cerraba.
static bool GAutoTestWantsQuit = false;
static double GAutoTestLastTick = 0.0;
static FTSTicker::FDelegateHandle GAutoTestWatchdog;
static bool AutoTestWatchdog(float)
{
	// Mientras se carga un mapa el juego está detenido: ese rato no cuenta.
	static double LastCall = 0.0;
	const double Now = FPlatformTime::Seconds();
	if (LastCall > 0.0 && Now - LastCall > 1.0) GAutoTestLastTick += Now - LastCall;
	LastCall = Now;
	if (!GAutoTestWantsQuit || GAutoTestLastTick <= 0.0 || Now - GAutoTestLastTick < 15.0) return true;
	UE_LOG(LogKeeper, Warning, TEXT("[AUTOTEST] 15 s sin avanzar: se cierra el juego."));
	GAutoTestWantsQuit = false;
	FGenericPlatformMisc::RequestExit(false);
	return false;
}

static FAutoConsoleCommandWithWorldAndArgs GGoToCommand(
	TEXT("cg_goTo"),
	TEXT("Lleva al jugador a un punto del mapa: cg_goTo <x> <y> <z> <yaw> [pitch]. Para comparar siempre la misma vista."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
		APawn* P = PC ? PC->GetPawn() : nullptr;
		if (!P || A.Num() < 4) return;
		const FRotator R(A.Num() > 4 ? FCString::Atof(*A[4]) : 0.f, FCString::Atof(*A[3]), 0.f);
		P->TeleportTo(FVector(FCString::Atof(*A[0]), FCString::Atof(*A[1]), FCString::Atof(*A[2])), FRotator(0.f, R.Yaw, 0.f), false, true);
		PC->SetControlRotation(R);
	}));

static FAutoConsoleCommandWithWorldAndArgs GAutoTestCommand(
	TEXT("cg_autoTest"),
	TEXT("Simula input: cg_autoTest <acción[+acción]> [segundos=2] [°/s=90]. Acciones: walk_forward, walk_back, walk_left, ")
	TEXT("walk_right, sprint, super_sprint, turn_left, turn_right, look_up, look_down, ads, fire, crouch, jump, shot, idle, quit, stop."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World) return;
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			if (It->IsLocalHuman())
			{
				It->QueueAutoTest(Args);
				return;
			}
		}
		// Todavía no hay personaje (cliente conectándose): se guarda y lo toma el primero que aparezca.
		GPendingAutoTest.Add(Args);
		UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] Sin personaje local todavía: paso en espera."));
	}));

void AMW19Character::QueueAutoTest(const TArray<FString>& Args)
{
	if (Args.Num() == 0) return;

	FMW19AutoTestStep Step;
	Args[0].ToLower().ParseIntoArray(Step.Actions, TEXT("+"));
	if (Step.Actions.Contains(TEXT("stop")))
	{
		AutoTestQueue.Reset();
		bAutoTestStepStarted = false;
		UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] Cola vaciada."));
		return;
	}
	if (Step.Actions.Contains(TEXT("quit")))
	{
		GAutoTestWantsQuit = true;
		if (!GAutoTestWatchdog.IsValid()) GAutoTestWatchdog = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&AutoTestWatchdog), 1.f);
	}
	if (Args.Num() > 1) Step.Duration = FMath::Max(FCString::Atof(*Args[1]), 0.f);
	if (Args.Num() > 2) Step.Rate = FCString::Atof(*Args[2]);
	AutoTestQueue.Add(Step);
}

// "axis=<eje>:<valor>": mouse (cuentas por segundo: axis=mousex:600) o palanca y gatillo del mando (de -1 a 1: axis=gamepad_rightx:0.5), por el
// mismo camino que el aparato. La palanca queda donde está hasta que se la suelta; el mouse, no.
static void AutoTestAxes(APlayerController* PC, const TArray<FString>& Actions, float DeltaTime)
{
	static TArray<FKey> Pushed;		// palancas que dejó corridas el paso anterior
	TArray<FKey> Now;
	if (!PC) return;
	for (const FString& A : Actions)
	{
		FString Name, Value;
		if (!A.StartsWith(TEXT("axis=")) || !A.RightChop(5).Split(TEXT(":"), &Name, &Value)) continue;
		const FKey Key(*Name);
		if (!Key.IsValid()) continue;
		const bool bPad = Key.IsGamepadKey();
		if (bPad) Now.AddUnique(Key);
		PC->InputKey(FInputKeyParams(Key, FCString::Atod(*Value) * (bPad ? 1.0 : DeltaTime), DeltaTime, 1, bPad));
	}
	for (const FKey& K : Pushed) if (!Now.Contains(K)) PC->InputKey(FInputKeyParams(K, 0.0, DeltaTime, 1, true));
	Pushed = MoveTemp(Now);
}

static void AutoTestTimedKeys(APlayerController* PC, const TArray<FString>& Actions, float Now, float DeltaTime);

TArray<AMW19Character::FMW19AutoTestStep> AMW19Character::CarriedAutoTest;

void AMW19Character::CarryAutoTest()
{
	if (AutoTestQueue.Num() < 2) return;
	AutoTestQueue.RemoveAt(0);
	CarriedAutoTest = MoveTemp(AutoTestQueue);
	AutoTestQueue.Reset();
}

void AMW19Character::TickAutoTest(float DeltaTime)
{
	if (CarriedAutoTest.Num() > 0 && IsLocalHuman())
	{
		AutoTestQueue.Append(MoveTemp(CarriedAutoTest));
		CarriedAutoTest.Reset();
	}
	if (GPendingAutoTest.Num() > 0 && IsLocalHuman())
	{
		for (const TArray<FString>& Pending : GPendingAutoTest) QueueAutoTest(Pending);
		GPendingAutoTest.Reset();
	}
	if (AutoTestQueue.Num() == 0) return;
	// En un cliente, lo que falta sigue en el cuerpo nuevo al reaparecer (en el servidor lo pasa Respawn).
	if (bDead && !HasAuthority() && !IsLocalHuman())
	{
		for (TActorIterator<AMW19Character> It(GetWorld()); It; ++It)
		{
			if (*It == this || !It->IsLocalHuman() || It->IsDead()) continue;
			AutoTestQueue.RemoveAt(0);
			It->AutoTestQueue = MoveTemp(AutoTestQueue);
			AutoTestQueue.Reset();
			break;
		}
		return;
	}
	GAutoTestLastTick = FPlatformTime::Seconds();

	const FMW19AutoTestStep& Step = AutoTestQueue[0];
	auto Has = [&Step](const TCHAR* A) { return Step.Actions.Contains(A); };

	// "waitplayers=<n>": el paso no arranca hasta que haya n jugadores con cuerpo (pruebas en red: el anfitrión espera al cliente).
	for (const FString& A : Step.Actions)
	{
		if (bAutoTestStepStarted || !A.StartsWith(TEXT("waitplayers="))) continue;
		int32 NPlayers = 0;
		for (TActorIterator<AMW19Character> It(GetWorld()); It; ++It) NPlayers += It->IsPlayerControlled() ? 1 : 0;
		if (NPlayers < FCString::Atoi(*A.RightChop(12))) return;
	}

	// "signal=<nombre>" avisa a la otra instancia de esta máquina y "waitsignal=<nombre>" la espera (cada una carga a su ritmo).
	auto SignalFile = [](const FString& Name) { return FPaths::ProjectSavedDir() / TEXT("AutoTest_") + Name + TEXT(".flag"); };
	for (const FString& A : Step.Actions)
	{
		if (bAutoTestStepStarted) break;
		if (A.StartsWith(TEXT("signal="))) FFileHelper::SaveStringToFile(TEXT("1"), *SignalFile(A.RightChop(7)));
		if (!A.StartsWith(TEXT("waitsignal="))) continue;
		if (!IFileManager::Get().FileExists(*SignalFile(A.RightChop(11)))) return;
		IFileManager::Get().Delete(*SignalFile(A.RightChop(11)));
	}

	if (!bAutoTestStepStarted)
	{
		bAutoTestStepStarted = true;
		AutoTestStepElapsed = 0.f;
		UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] Paso: %s, %.1f s, %.0f °/s"),
			*FString::Join(Step.Actions, TEXT("+")), Step.Duration, Step.Rate);
		ResetStepMetrics();
		// "seed=<n>": semilla al azar fija (retroceso, dispersión, sonidos): con paso de tiempo fijo las corridas dan lo mismo.
		// "replay=<nombre>": repite una grabación de input (MW19InputRecorder.cpp); el paso dura hasta que termina.
		for (const FString& A : Step.Actions)
		{
			if (A.StartsWith(TEXT("seed=")))
			{
				const int32 Seed = FCString::Atoi(*A.RightChop(5));
				FMath::RandInit(Seed);
				FMath::SRandInit(Seed);
				UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] semilla %d"), Seed);
			}
			if (A.StartsWith(TEXT("replay=")))
			{
				StartInputReplay(A.RightChop(7));
			}
		}

		if (Has(TEXT("quit")))
		{
			AutoTestQueue.Reset();
			FGenericPlatformMisc::RequestExit(false);
			return;
		}
		// "set=<cvar>=<valor>": cambia una variable de consola al empezar el paso (sin espacios).
		for (const FString& A : Step.Actions)
		{
			TArray<FString> Parts;
			if (A.StartsWith(TEXT("set=")) && A.ParseIntoArray(Parts, TEXT("="), true) == 3)
			{
				if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*Parts[1]))
				{
					V->Set(*Parts[2], ECVF_SetByConsole);
					UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] %s = %s"), *Parts[1], *Parts[2]);
				}
			}
		}
		// "exec=<comando>": ejecuta un comando de consola al empezar el paso ('~' = espacio), p. ej. exec=BugItGo~100~0~200~0~90~0.
		for (const FString& A : Step.Actions)
		{
			if (A.StartsWith(TEXT("exec=")))
			{
				const FString Cmd = A.RightChop(5).Replace(TEXT("~"), TEXT(" "));
				if (APlayerController* PCExec = Cast<APlayerController>(GetController()))
				{
					PCExec->ConsoleCommand(Cmd, true);
					UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] exec %s"), *Cmd);
				}
			}
		}
		// "sunleak=x0~x1~y0~y1~xplano": busca puntos de piso con sol directo en ese rectángulo (trazas hacia el sol) y
		// dice por dónde cruza cada rayo el plano x = xplano (para encontrar huecos en paredes).
		for (const FString& A : Step.Actions)
		{
			TArray<FString> P;
			if (A.StartsWith(TEXT("sunleak=")) && A.RightChop(8).ParseIntoArray(P, TEXT("~"), true) == 5)
			{
				const float X0 = FCString::Atof(*P[0]), X1 = FCString::Atof(*P[1]), Y0 = FCString::Atof(*P[2]), Y1 = FCString::Atof(*P[3]), XP = FCString::Atof(*P[4]);
				FVector ToSun = FVector::UpVector;
				for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { ToSun = -It->GetActorForwardVector(); break; }
				FCollisionQueryParams Q(SCENE_QUERY_STAT(SunLeak), true, this);
				int32 NLit = 0, NFloor = 0;
				for (float X = X0; X <= X1; X += 10.f)
				{
					for (float Y = Y0; Y <= Y1; Y += 10.f)
					{
						FHitResult Floor;
						if (!GetWorld()->LineTraceSingleByChannel(Floor, FVector(X, Y, 600.f), FVector(X, Y, -300.f), ECC_Visibility, Q)) continue;
						++NFloor;
						const FVector S = Floor.ImpactPoint + FVector(0, 0, 3);
						FHitResult Block;
						if (GetWorld()->LineTraceSingleByChannel(Block, S, S + ToSun * 8000.f, ECC_Visibility, Q))
						{
							const UPrimitiveComponent* BC = Block.GetComponent();
							UE_LOG(LogKeeper, Display, TEXT("[SUNBLOCK] piso (%.0f, %.0f) tapado por %s a %.0f cm en (%.0f, %.0f, %.0f) sombra=%d visible=%d"), S.X, S.Y,
								Block.GetActor() ? *Block.GetActor()->GetActorNameOrLabel() : TEXT("?"), Block.Distance, Block.ImpactPoint.X, Block.ImpactPoint.Y, Block.ImpactPoint.Z,
								BC ? (int32)BC->CastShadow : -1, BC ? (int32)BC->IsVisible() : -1);
							continue;
						}
						++NLit;
						const float K = FMath::Abs(ToSun.X) > 1e-3f ? (XP - S.X) / ToSun.X : 0.f;
						const FVector C = S + ToSun * K;
						UE_LOG(LogKeeper, Display, TEXT("[SUNLEAK] piso (%.0f, %.0f, %.0f) %s -> cruza x=%.0f en y=%.0f z=%.0f"), S.X, S.Y, S.Z,
							Floor.GetActor() ? *Floor.GetActor()->GetActorNameOrLabel() : TEXT("?"), XP, C.Y, C.Z);
					}
				}
				UE_LOG(LogKeeper, Display, TEXT("[SUNLEAK] sol hacia (%.2f, %.2f, %.2f): %d de %d puntos de piso con sol"), ToSun.X, ToSun.Y, ToSun.Z, NLit, NFloor);
			}
		}
		// "arec": empieza a grabar la salida de audio; "arecstop=<nombre>": la guarda en Saved/AudioRec/<nombre>.wav.
		if (Has(TEXT("arec")))
		{
			// El submix principal se "auto-desactiva" en silencio y en ese estado no agrega nada a la grabación
			// (AudioMixerSubmix.cpp: el Append está después del early-out): los silencios entre disparos desaparecían y la
			// línea de tiempo quedaba comprimida. Mientras se graba, el submix principal no se desactiva.
			if (FAudioDeviceHandle Dev = GetWorld()->GetAudioDevice())
			{
				Dev->SetSubmixAutoDisable(&Dev->GetMainSubmixObject(), false);
			}
			UAudioMixerBlueprintLibrary::StartRecordingOutput(this, 0.f);
		}
		for (const FString& A : Step.Actions)
		{
			if (A.StartsWith(TEXT("arecstop=")))
			{
				const FString Name = A.RightChop(9);
				const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AudioRec"));
				UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile, Name, Dir);
				if (FAudioDeviceHandle Dev = GetWorld()->GetAudioDevice())
				{
					Dev->SetSubmixAutoDisable(&Dev->GetMainSubmixObject(), true);
				}
				UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] audio grabado en %s/%s.wav"), *Dir, *Name);
			}
		}
		// "key=<Tecla>": mantiene una tecla real durante el paso (p. ej. key=w+key=leftshift). Hace el mismo camino que el teclado (TickInput),
		// así que prueba también lo que pasa al SOLTAR (las otras acciones no).
		AutoTestKeys(Step, true);
		if (Has(TEXT("shot"))) FScreenshotRequest::RequestScreenshot(FString(), false, true);
		// "face_other": apunta al pecho del otro jugador más cercano (pruebas en red: el cliente le dispara al del servidor).
		if (Has(TEXT("face_other")) && Controller && FirstPersonCamera)
		{
			const AMW19Character* Best = nullptr;
			for (TActorIterator<AMW19Character> It(GetWorld()); It; ++It)
			{
				if (*It != this && !It->IsDead() && (!Best || FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FVector::DistSquared(Best->GetActorLocation(), GetActorLocation()))) Best = *It;
			}
			if (Best)
			{
				const FVector Eye = FirstPersonCamera->GetComponentLocation();
				const FVector Aim = Best->GetActorLocation() + FVector(0.f, 0.f, 25.f);
				Controller->SetControlRotation((Aim - Eye).Rotation());
				UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] face_other: %s a %.1f m"), *Best->GetName(), FVector::Dist(Aim, Eye) / 100.f);
			}
		}
		if (Has(TEXT("ads")) && !bAimHeld) Input_AimStart();
		if (Has(TEXT("fire"))) Input_FireStarted();
		if (Has(TEXT("release"))) Input_FireReleased();
		if (Has(TEXT("firemode"))) Input_ToggleFireMode();
		if (Has(TEXT("crouch"))) Input_SlideOrCrouch();
		if (Has(TEXT("prone"))) Input_Prone();
		if (Has(TEXT("jump"))) Input_JumpOrMantle();
		if (Has(TEXT("reload"))) Input_Reload();
		if (Has(TEXT("inspect"))) Input_Inspect();
		// Inventario: "interact" mantiene F todo el paso; "switch" / "slot1" / "slot2" cambian de arma;
		// "spawn=<AR15|Kastov762>[:dist]" pone esa arma en el piso delante; "inv" loguea el inventario.
		if (Has(TEXT("interact"))) SetInteractHeld(true);
		if (Has(TEXT("switch"))) RequestSwitchWeapon(-1);
		if (Has(TEXT("slot1"))) RequestSwitchWeapon(0);
		if (Has(TEXT("slot2"))) RequestSwitchWeapon(1);
		if (Has(TEXT("slot3"))) RequestSwitchWeapon(MeleeWeaponSlot);
		if (Has(TEXT("slot4"))) RequestSwitchWeapon(FistsSlot);
		if (Has(TEXT("melee"))) RequestMelee(false);
		if (Has(TEXT("melee_alt"))) RequestMelee(true);
		// "lethal" / "tactical" mantienen la tecla todo el paso (se suelta al terminar); "lethal@0.3" es un toque.
		if (Has(TEXT("lethal"))) RequestEquipment(EMW19EquipmentSlot::Lethal);
		if (Has(TEXT("tactical"))) RequestEquipment(EMW19EquipmentSlot::Tactical);
		for (const FString& A : Step.Actions)
		{
			if (A.StartsWith(TEXT("spawn=")))
			{
				// spawn=<arma>[:dist][:all] (all = una delante de cada jugador, para probar en red).
				TArray<FString> P;
				A.RightChop(6).ParseIntoArray(P, TEXT(":"), true);
				if (P.Num() > 0)
				{
					GEngine->Exec(GetWorld(), *FString::Printf(TEXT("cg_spawnWeapon %s %s -1 -1 %s"), *P[0], P.Num() > 1 ? *P[1] : TEXT("120"), P.Num() > 2 ? *P[2] : TEXT("one")));
				}
			}
		}
		if (Has(TEXT("pos")))
		{
			const UMW19MovementComponent* MoveP = GetMW19Movement();
			UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] pos=%s vel=%s estado=%d agachado=%d cayendo=%d"), *GetActorLocation().ToCompactString(), *GetVelocity().ToCompactString(),
				MoveP ? (int32)MoveP->GetMovementState() : -1, bIsCrouched ? 1 : 0, MoveP && MoveP->IsFalling() ? 1 : 0);
		}
		if (Has(TEXT("inv")))
		{
			for (int32 i = 0; i < WeaponSlots.Num(); ++i)
			{
				UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] inventario slot %d%s: %s (guardado %d + %d)"), i, i == ActiveWeaponSlot ? TEXT(" (en la mano)") : TEXT(""),
					WeaponSlots[i].Weapon ? *WeaponSlots[i].Weapon->WeaponName.ToString() : TEXT("vacio"), WeaponSlots[i].AmmoInMagazine, WeaponSlots[i].ReserveAmmo);
			}
			if (WeaponComponent) UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] municion en la mano: %d + %d | arma enfocada: %s"), WeaponComponent->GetAmmoInMagazine(), WeaponComponent->GetReserveAmmo(),
				FocusedPickup.IsValid() ? *FocusedPickup->GetWeaponDisplayName().ToString() : TEXT("ninguna"));
			for (TActorIterator<AMW19WeaponPickup> It(GetWorld()); It; ++It)
			{
				UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] arma en el piso: %s %s en %s (dist %.0f cm, fisica %d, balas %d + %d)"), *It->GetName(),
					*It->GetWeaponDisplayName().ToString(), *It->GetActorLocation().ToCompactString(), FVector::Dist(It->GetActorLocation(), GetActorLocation()),
					It->CollisionBox->IsSimulatingPhysics() ? 1 : 0, It->AmmoInMagazine, It->ReserveAmmo);
			}
		}
	}

	AutoTestStepElapsed += DeltaTime;

	// Medición de cortes de animación: cuánto se mueve la muñeca en espacio de los brazos (solo la
	// animación, sin el movimiento procedural) frame a frame. Un corte = un salto mucho mayor que el resto.
	if (FirstPersonArmsMesh)
	{
		static const FName Bones[] = { TEXT("j_wrist_ri"), TEXT("j_wrist_le"), TEXT("j_wristtwist_ri") };
		for (const FName& Bone : Bones)
		{
			if (FirstPersonArmsMesh->GetBoneIndex(Bone) != INDEX_NONE)
			{
				const FVector Pos = FirstPersonArmsMesh->GetSocketTransform(Bone, RTS_Component).GetLocation();
				if (bAutoTestHasPrevPose)
				{
					const float D = FVector::Dist(Pos, AutoTestPrevPose);
					AutoTestPoseDeltaSum += D;
					++AutoTestPoseFrames;
					if (D > AutoTestPoseDeltaMax) { AutoTestPoseDeltaMax = D; AutoTestPoseDeltaMaxTime = AutoTestStepElapsed; }
					const float AvgSoFar = AutoTestPoseFrames > 1 ? AutoTestPoseDeltaSum / AutoTestPoseFrames : D;
					if (D > 0.3f && D > AvgSoFar * 6.f)
					{
						const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
						UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] Corte %.2f cm (dt %.1f ms) en t=%.2f | loco=%d action=%d prev=%d blend=%.2f actW=%.2f speed=%.0f"),
							D, DeltaTime * 1000.f, AutoTestStepElapsed, AI ? (int32)AI->LocomotionState : -1, AI ? (int32)AI->CurrentAction : -1,
							AI ? (int32)AI->PreviousAction : -1, AI ? AI->ActionBlendAlpha : -1.f, AI ? AI->GetActionWeight() : -1.f,
							GetVelocity().Size2D());
					}
				}
				AutoTestPrevPose = Pos;
				if (Step.Actions.Contains(TEXT("trace")))
				{
					// Traza por frame: posición de la muñeca (espacio de brazos) + estado de animación.
					const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
					UE_LOG(LogKeeper, Display, TEXT("[TRACE] t=%.3f wrist=(%.2f,%.2f,%.2f) ads=%.2f aiming=%d action=%d at=%.3f actW=%.2f loco=%d"),
						AutoTestStepElapsed, Pos.X, Pos.Y, Pos.Z,
						FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : -1.f, AI ? (int32)AI->bIsAiming : -1,
						AI ? (int32)AI->CurrentAction : -1, AI ? AI->ActionTimeElapsed : -1.f, AI ? AI->GetActionWeight() : -1.f,
						AI ? (int32)AI->LocomotionState : -1);
				}
				bAutoTestHasPrevPose = true;
				break;
			}
		}
	}

	// ---- Movimiento: por el mismo camino que el teclado ----
	FVector2D MoveInput = FVector2D::ZeroVector;
	const bool bSprint = Has(TEXT("sprint")) || Has(TEXT("super_sprint"));
	if (Has(TEXT("walk_forward")) || bSprint) MoveInput.Y += 1.f;
	if (Has(TEXT("walk_back"))) MoveInput.Y -= 1.f;
	if (Has(TEXT("walk_right"))) MoveInput.X += 1.f;
	if (Has(TEXT("walk_left"))) MoveInput.X -= 1.f;
	if (!MoveInput.IsZero())
	{
		Input_Move(MoveInput);
	}
	// Sprint: una pulsación al ya estar moviéndose; super sprint, una segunda un poco después.
	if (bSprint && AutoTestStepElapsed - DeltaTime < 0.1f && AutoTestStepElapsed >= 0.1f) Input_SprintPressed();
	if (Has(TEXT("super_sprint")) && AutoTestStepElapsed - DeltaTime < 0.3f && AutoTestStepElapsed >= 0.3f) Input_SprintPressed();
	// Acciones puntuales dentro del paso: "<acción>@<segundos>" (crouch, jump, sprintpress, pos). Ej: sprint+crouch@1.2+jump@1.6
	for (const FString& A : Step.Actions)
	{
		FString Name, When;
		if (!A.Split(TEXT("@"), &Name, &When)) continue;
		const float T = FCString::Atof(*When);
		if (!(AutoTestStepElapsed - DeltaTime < T && AutoTestStepElapsed >= T)) continue;
		if (Name == TEXT("crouch")) Input_SlideOrCrouch();
		else if (Name == TEXT("jump")) Input_JumpOrMantle();
		else if (Name == TEXT("sprintpress")) Input_SprintPressed();
		else if (Name == TEXT("fire")) Input_FireStarted(); // sigue apretado hasta el final del paso, o hasta release@t
		else if (Name == TEXT("release")) Input_FireReleased();
		else if (Name == TEXT("melee")) RequestMelee(false);
		else if (Name == TEXT("melee_alt")) RequestMelee(true);
		else if (Name == TEXT("lethal")) { RequestEquipment(EMW19EquipmentSlot::Lethal); ReleaseEquipment(EMW19EquipmentSlot::Lethal); }
		else if (Name == TEXT("tactical")) { RequestEquipment(EMW19EquipmentSlot::Tactical); ReleaseEquipment(EMW19EquipmentSlot::Tactical); }
		else if (Name == TEXT("switch")) RequestSwitchWeapon(-1);
		else if (Name == TEXT("shot")) FScreenshotRequest::RequestScreenshot(FString(), false, true);
		if (Name == TEXT("pos") || true)
		{
			const UMW19MovementComponent* MoveP = GetMW19Movement();
			UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] %s t=%.2f pos=%s vel=%.0f velZ=%.0f pitch=%.1f estado=%d agachado=%d cayendo=%d"), *Name, AutoTestStepElapsed, *GetActorLocation().ToCompactString(),
				GetVelocity().Size2D(), GetVelocity().Z, FRotator::NormalizeAxis(GetControlRotation().Pitch), MoveP ? (int32)MoveP->GetMovementState() : -1, bIsCrouched ? 1 : 0, MoveP && MoveP->IsFalling() ? 1 : 0);
		}
	}

	// ---- Giro: por Input_Look, así el sway ve el mismo input que con el mouse ----
	FVector2D TurnDegPerSec = FVector2D::ZeroVector;
	if (Has(TEXT("turn_right"))) TurnDegPerSec.X += Step.Rate;
	if (Has(TEXT("turn_left"))) TurnDegPerSec.X -= Step.Rate;
	if (Has(TEXT("look_up"))) TurnDegPerSec.Y += Step.Rate;
	if (Has(TEXT("look_down"))) TurnDegPerSec.Y -= Step.Rate;
	if (!TurnDegPerSec.IsZero()) Input_Look(TurnDegPerSec * DeltaTime);

	AutoTestAxes(Cast<APlayerController>(GetController()), Step.Actions, DeltaTime);
	AutoTestTimedKeys(Cast<APlayerController>(GetController()), Step.Actions, AutoTestStepElapsed, DeltaTime);
	// "looklog": hacia dónde se mira, por cuadro (respuesta del mouse y de la palanca).
	if (Has(TEXT("looklog")))
	{
		const FRotator R = GetControlRotation().GetNormalized();
		UE_LOG(LogKeeper, Display, TEXT("[LOOKLOG] t=%.4f yaw=%.4f pitch=%.4f fov=%.2f ads=%.2f"), AutoTestStepElapsed, R.Yaw, R.Pitch, FirstPersonCamera ? FirstPersonCamera->FieldOfView : 0.f,
			FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f);
	}

	// "sprintlog": estado de sprint (movimiento) y de locomoción (animación) por cuadro.
	if (Has(TEXT("sprintlog")))
	{
		const UMW19MovementComponent* M = GetMW19Movement();
		const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
		UE_LOG(LogKeeper, Display, TEXT("[SPRINTLOG] t=%.3f vel=%.0f mov=%d fwd=%.2f super=%d loco=%d action=%d at=%.2f spread=%.3f"), AutoTestStepElapsed,
			GetVelocity().Size2D(), M ? (int32)M->GetMovementState() : -1, M ? M->GetForwardInputValue() : 0.f, M && M->IsSuperSprinting() ? 1 : 0,
			AI ? (int32)AI->LocomotionState : -1, AI ? (int32)AI->CurrentAction : -1, AI ? AI->ActionTimeElapsed : 0.f,
			WeaponComponent ? WeaponComponent->GetCurrentSpreadDeg() : 0.f);
	}

	// "gunline": punta del cañón en pantalla (px en 640x360), ángulo del cañón y a cuántos px pasa del centro.
	if (Has(TEXT("gunline")))
	{
		FVector2D F; float Ang = 0.f, Miss = 0.f;
		if (GetGunScreenLine(F, Ang, Miss))
		{
			UE_LOG(LogKeeper, Display, TEXT("[GUNLINE] t=%.2f pitch=%.1f punta=(%.0f,%.0f) angulo=%.1f desvio_centro=%.1f"), AutoTestStepElapsed, FRotator::NormalizeAxis(GetControlRotation().Pitch), F.X, F.Y, Ang, Miss);
			// Guión (tag_weapon_focus) y alza (tag_align_gun) en pantalla, misma proyección (640x360, FOV del viewmodel).
			const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus"));
			const USkeletalMeshComponent* RC = FindViewmodelBoneComponent(TEXT("tag_align_gun"));
			if (FC && RC && FirstPersonCamera)
			{
				const FTransform Cam = FirstPersonCamera->GetComponentTransform();
				const float Fov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
				const float Focal = 320.f / FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
				auto Proj = [&](const FVector& W) { const FVector P = Cam.InverseTransformPosition(W); return FVector2D(320.f + P.Y / FMath::Max(P.X, 0.1f) * Focal, 180.f - P.Z / FMath::Max(P.X, 0.1f) * Focal); };
				const FVector2D G = Proj(FC->GetSocketLocation(TEXT("tag_weapon_focus")));
				const FVector2D A = Proj(RC->GetSocketLocation(TEXT("tag_align_gun")));
				const USkeletalMeshComponent* JC = FindViewmodelBoneComponent(TEXT("tag_flash"));
				const FVector2D M = JC ? Proj(JC->GetSocketLocation(TEXT("tag_flash"))) : FVector2D::ZeroVector;
				UE_LOG(LogKeeper, Display, TEXT("[GUNLINE] guion=(%.0f,%.0f) alza=(%.0f,%.0f) boca=(%.0f,%.0f)"), G.X, G.Y, A.X, A.Y, M.X, M.Y);
			}
		}
	}
	// "grip": muñecas respecto del arma que se ve (componente del receiver), para ver si el arma "flota".
	if (Has(TEXT("grip")) && FirstPersonArmsMesh)
	{
		if (const USkeletalMeshComponent* Rec = (CurrentWeapon ? CurrentWeapon->ReceiverMeshComp.Get() : nullptr))
		{
			const FTransform G = Rec->GetComponentTransform();
			const FVector R = G.InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_ri")));
			const FVector L = G.InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_le")));
			const FVector JG = G.InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_gun")));
			{
				const float DBolt = FVector::Dist(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_ri")), Rec->GetSocketLocation(TEXT("j_boltcarrier")));
				const USkeletalMeshComponent* Mag = FindViewmodelBoneComponent(TEXT("j_mag1"));
				const float DMag = Mag ? FVector::Dist(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_le")), Mag->GetSocketLocation(TEXT("j_mag1"))) : -1.f;
				UE_LOG(LogKeeper, Display, TEXT("[GRIP2] t=%.2f mano_der-cerrojo=%.1f mano_izq-cargador=%.1f"), AutoTestStepElapsed, DBolt, DMag);
				if (FirstPersonCamera)
				{
					const FTransform Cam = FirstPersonCamera->GetComponentTransform();
					const FVector GP = Cam.InverseTransformPosition(Rec->GetComponentLocation());
					const FRotator GR = (Cam.GetRotation().Inverse() * Rec->GetComponentQuat()).Rotator();
					const FVector LP = Cam.InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_le")));
					UE_LOG(LogKeeper, Display, TEXT("[GUNCAM] t=%.3f arma=(%.2f,%.2f,%.2f) rot=(%.2f,%.2f,%.2f) mano_izq=(%.2f,%.2f,%.2f)"), AutoTestStepElapsed, GP.X, GP.Y, GP.Z, GR.Pitch, GR.Yaw, GR.Roll, LP.X, LP.Y, LP.Z);
				}
			}
			const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
			UE_LOG(LogKeeper, Display, TEXT("[GRIP] t=%.2f accion=%d clip=%.2f ri=(%.1f,%.1f,%.1f) le=(%.1f,%.1f,%.1f) jgun_brazos=(%.1f,%.1f,%.1f) ik=%.2f"), AutoTestStepElapsed,
				AI ? (int32)AI->GetCurrentAction() : -1, AI ? AI->ActionTimeElapsed : 0.f, R.X, R.Y, R.Z, L.X, L.Y, L.Z, JG.X, JG.Y, JG.Z, AI ? AI->GetHandIKAlpha() : 0.f);
		}
	}

	// "lhand": muñeca izquierda en espacio de j_gun (cm) por cuadro. Con la mano en el guardamanos no se mueve; si se
	// corre, la mano se despegó del arma. Junto con la acción, el IK, si está recogida contra la pared y la velocidad.
	if (Has(TEXT("lhand")) && FirstPersonArmsMesh && FirstPersonArmsMesh->GetBoneIndex(TEXT("j_gun")) != INDEX_NONE)
	{
		const FTransform Gun = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_gun"), RTS_Component);
		const FVector W = Gun.InverseTransformPosition(FirstPersonArmsMesh->GetSocketTransform(TEXT("j_wrist_le"), RTS_Component).GetLocation());
		const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
		// Objetivo del IK (muñeca deseada, de tag_ik_loc_le del arma) en el mismo espacio de j_gun.
		const FVector E = AI ? Gun.InverseTransformPosition(FirstPersonArmsMesh->GetComponentTransform().InverseTransformPosition(AI->GetLeftHandIKEffectorTransform().GetLocation())) : FVector::ZeroVector;
		// Muñeca y arma en espacio de cámara (para ver saltos de un cuadro a otro) y estado de movimiento.
		const FTransform ToCam = FirstPersonArmsMesh->GetComponentTransform().GetRelativeTransform(FirstPersonCamera ? FirstPersonCamera->GetComponentTransform() : FTransform::Identity);
		const FVector WC = ToCam.TransformPosition(FirstPersonArmsMesh->GetSocketTransform(TEXT("j_wrist_le"), RTS_Component).GetLocation());
		const FVector GC = ToCam.TransformPosition(Gun.GetLocation());
		const UMW19MovementComponent* MoveL = GetMW19Movement();
		const FVector ArmsRel = FirstPersonArmsMesh->GetRelativeLocation();
		UE_LOG(LogKeeper, Display, TEXT("[LHAND] t=%.3f muneca_en_jgun=(%.2f,%.2f,%.2f) objetivo_ik=(%.2f,%.2f,%.2f) accion=%d corriendo=%d ik=%.2f pared=%.2f retraida=%d vel=%.0f muneca_cam=(%.2f,%.2f,%.2f) arma_cam=(%.2f,%.2f,%.2f) mov=%d aire=%d ads=%d adsa=%.3f brazos=(%.2f,%.2f,%.2f) loco=%d"), AutoTestStepElapsed,
			W.X, W.Y, W.Z, E.X, E.Y, E.Z, AI ? (int32)AI->GetCurrentAction() : -1, AI ? (int32)AI->IsActionRunningPublic() : 0, AI ? AI->GetHandIKAlpha() : 0.f,
			WallObstructionAlpha, (int32)bWeaponRetracted, GetVelocity().Size2D(), WC.X, WC.Y, WC.Z, GC.X, GC.Y, GC.Z,
			MoveL ? (int32)MoveL->GetMovementState() : -1, MoveL && MoveL->IsFalling() ? 1 : 0, bCommittedAimState ? 1 : 0,
			FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f, ArmsRel.X, ArmsRel.Y, ArmsRel.Z, AI ? (int32)AI->LocomotionState : -1);
	}

	// "sight": ángulo en pantalla (grados) del guión y el alza respecto del centro (para ADS en movimiento).
	// "barrel": distancia por cuadro entre el encastre del cañón en el receiver y el del propio cañón (0 = lo acompaña).
	if (Has(TEXT("barrel")) && CurrentWeapon)
	{
		const USkeletalMeshComponent* Rec = CurrentWeapon->ReceiverMeshComp;
		const USkeletalMeshComponent* Bar = FindViewmodelBoneComponent(TEXT("tag_ik_loc_le"));
		if (Rec && Bar && Rec->DoesSocketExist(TEXT("tag_barrel_attach")))
		{
			const FTransform R = Rec->GetSocketTransform(TEXT("tag_barrel_attach"));
			const FTransform B = Bar->GetSocketTransform(TEXT("tag_barrel_attach"));
			const FTransform G = Rec->GetSocketTransform(TEXT("j_gun"));
			const FVector Tip = G.InverseTransformPosition(Bar->GetSocketLocation(TEXT("tag_weapon_focus")));
			UE_LOG(LogKeeper, Display, TEXT("[BARREL] t=%.2f separacion=%.3f cm giro=%.2f grados guion_en_jgun=(%.2f,%.2f,%.2f) recv_anim=%d"), AutoTestStepElapsed,
				FVector::Dist(R.GetLocation(), B.GetLocation()), FMath::RadiansToDegrees(R.GetRotation().AngularDistance(B.GetRotation())), Tip.X, Tip.Y, Tip.Z, (int32)Rec->GetAnimationMode());
		}
	}
	if (Has(TEXT("sight")) && FirstPersonCamera)
	{
		const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus"));
		const UWeaponReceiverDataAsset* SD = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
		const FName RearName = (SD && !SD->ADSRearSightBone.IsNone()) ? SD->ADSRearSightBone : FName(TEXT("tag_reflex"));
		const USkeletalMeshComponent* RC = FindViewmodelBoneComponent(RearName);
		if (FC && RC)
		{
			const FTransform Cam = FirstPersonCamera->GetComponentTransform();
			auto Ang = [&](const FVector& W) { const FVector P = Cam.InverseTransformPosition(W); return FVector2D(FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X)), FMath::RadiansToDegrees(FMath::Atan2(P.Z, P.X))); };
			const FVector2D F = Ang(FC->GetSocketLocation(TEXT("tag_weapon_focus")));
			const FVector2D R = Ang(RC->GetSocketLocation(RearName));
			const FVector V = GetActorTransform().InverseTransformVector(GetVelocity());
			// px a 1920 de ancho con el FOV del viewmodel (el arma se dibuja con esa proyección).
			const float VFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
			const float PxPerDeg = 960.f / FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f)) * FMath::DegreesToRadians(1.f);
			{ const FVector PF = Cam.InverseTransformPosition(FC->GetSocketLocation(TEXT("tag_weapon_focus"))); const FVector PR = Cam.InverseTransformPosition(RC->GetSocketLocation(RearName));
			  UE_LOG(LogKeeper, Display, TEXT("[SIGHT] profundidad guion=%.2f cm alza=%.2f cm, FOV viewmodel=%.1f, FOV mundo=%.1f"), PF.X, PR.X, VFov, FirstPersonCamera->FieldOfView); }
			UE_LOG(LogKeeper, Display, TEXT("[SIGHT] t=%.2f vel=(%.0f,%.0f) rear=%s front=(%.3f,%.3f) rear=(%.3f,%.3f) diff=(%.3f,%.3f) grados = (%.1f,%.1f) px a 1080p"), AutoTestStepElapsed, V.X, V.Y, *RearName.ToString(), F.X, F.Y, R.X, R.Y, F.X - R.X, F.Y - R.Y, (F.X - R.X) * PxPerDeg, (F.Y - R.Y) * PxPerDeg);
		}
	}

	// "handmag": distancia mano izquierda <-> cargador (para ver si la mano agarra bien el cargador).
	if (Has(TEXT("handmag")) && FirstPersonArmsMesh)
	{
		const USkeletalMeshComponent* MagComp = FindViewmodelBoneComponent(TEXT("j_mag1"));
		static const FName HandBone(TEXT("j_wrist_le"));
		if (MagComp && FirstPersonArmsMesh->GetBoneIndex(HandBone) != INDEX_NONE)
		{
			const FTransform HandT = FirstPersonArmsMesh->GetSocketTransform(HandBone);
			auto LocalOf = [&](const TCHAR* Bone, const FVector& P) { return HandT.InverseTransformPosition(MagComp->GetSocketTransform(Bone).TransformPosition(P)); };
			const FVector A1 = LocalOf(TEXT("j_mag1"), FVector::ZeroVector), B1 = LocalOf(TEXT("j_mag1"), FVector(0, 0, -15));
			const FVector A2 = LocalOf(TEXT("j_mag2"), FVector::ZeroVector), B2 = LocalOf(TEXT("j_mag2"), FVector(0, 0, -15));
			UE_LOG(LogKeeper, Display, TEXT("[HANDMAG] t=%.2f m1=(%.1f,%.1f,%.1f) m1tip=(%.1f,%.1f,%.1f) m2=(%.1f,%.1f,%.1f) m2tip=(%.1f,%.1f,%.1f)"), AutoTestStepElapsed,
				A1.X, A1.Y, A1.Z, B1.X, B1.Y, B1.Z, A2.X, A2.Y, A2.Z, B2.X, B2.Y, B2.Z);
			{
				const FTransform TW = FirstPersonArmsMesh->GetSocketTransform(TEXT("tag_weapon"));
				const FTransform JG = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_gun"));
				const FTransform Rel = JG.GetRelativeTransform(TW);
				const FTransform TWc = FirstPersonArmsMesh->GetSocketTransform(TEXT("tag_weapon"), RTS_Component);
				{ const FVector R = TW.InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_ri"))); const FVector L = TW.InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_le")));
				  { const FVector MW = TW.InverseTransformPosition(MagComp->GetSocketLocation(TEXT("tag_mag_attach"))); const FVector M2 = TW.InverseTransformPosition(MagComp->GetSocketLocation(TEXT("j_mag2"))); UE_LOG(LogKeeper, Display, TEXT("[MAGWELL] t=%.2f magattach=(%.1f,%.1f,%.1f) mag2=(%.1f,%.1f,%.1f) twscale=%.3f"), AutoTestStepElapsed, MW.X, MW.Y, MW.Z, M2.X, M2.Y, M2.Z, TW.GetScale3D().X); }
				  if (const USkeletalMeshComponent* Rec = FindViewmodelBoneComponent(TEXT("j_boltcarrier"))) { const FVector A = TW.InverseTransformPosition(Rec->GetSocketLocation(TEXT("tag_mag_attach"))); const FVector B = TW.InverseTransformPosition(Rec->GetSocketLocation(TEXT("j_boltcarrier"))); const FVector C = TW.InverseTransformPosition(Rec->GetSocketLocation(TEXT("tag_sling"))); const FVector G = TW.InverseTransformPosition(Rec->GetSocketLocation(TEXT("j_gun"))); UE_LOG(LogKeeper, Display, TEXT("[RECV] t=%.2f %s magattach=(%.1f,%.1f,%.1f) bolt=(%.1f,%.1f,%.1f) sling=(%.1f,%.1f,%.1f) jgun=(%.1f,%.1f,%.1f) mode=%d"), AutoTestStepElapsed, *Rec->GetName(), A.X, A.Y, A.Z, B.X, B.Y, B.Z, C.X, C.Y, C.Z, G.X, G.Y, G.Z, (int32)Rec->GetAnimationMode()); }
				  UE_LOG(LogKeeper, Display, TEXT("[WRISTS] t=%.2f ri=(%.1f,%.1f,%.1f) le=(%.1f,%.1f,%.1f)"), AutoTestStepElapsed, R.X, R.Y, R.Z, L.X, L.Y, L.Z); }
				UE_LOG(LogKeeper, Display, TEXT("[GUNTAG] t=%.2f jgun_in_tagweapon loc=(%.2f,%.2f,%.2f) rot=%s scale=%.3f | tagweapon_comp=(%.1f,%.1f,%.1f)"), AutoTestStepElapsed,
					Rel.GetLocation().X, Rel.GetLocation().Y, Rel.GetLocation().Z, *Rel.Rotator().ToCompactString(), TW.GetScale3D().X, TWc.GetLocation().X, TWc.GetLocation().Y, TWc.GetLocation().Z);
			}
		}
	}

	const bool bTimedFire = Step.Actions.ContainsByPredicate([](const FString& A) { return A.StartsWith(TEXT("fire@")); });
	if (Has(TEXT("fire")) || (bTimedFire && bFireHeld)) Input_Fire();
	// "rec": captura en cada frame (usar con -benchmark -fps=N para que el tiempo avance fijo).
	if (Has(TEXT("rec"))) FScreenshotRequest::RequestScreenshot(FString(), false, true);

	const bool bNamed = Step.Actions.ContainsByPredicate([](const FString& A) { return A.StartsWith(TEXT("name=")); });
	if (bNamed) UpdateStepMetrics(DeltaTime);
	const bool bWaitReplay = IsInputReplayBusy() && Step.Actions.ContainsByPredicate([](const FString& A) { return A.StartsWith(TEXT("replay=")); });
	if (AutoTestStepElapsed >= Step.Duration && !bWaitReplay)
	{
		const FMW19AutoTestStep Finished = Step;
		AutoTestQueue.RemoveAt(0);
		bAutoTestStepStarted = false;
		EndAutoTestStep(Finished);
	}
}

void AMW19Character::AutoTestKeys(const FMW19AutoTestStep& Step, bool bPressed)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	for (const FString& A : Step.Actions)
	{
		if (!A.StartsWith(TEXT("key=")) || (bPressed && A.Contains(TEXT("@")))) continue;		// las que tienen hora van en AutoTestTimedKeys
		FString Name = A.RightChop(4), Times;
		Name.Split(TEXT("@"), &Name, &Times);
		const FKey Key(*Name);
		if (Key.IsValid() && (bPressed || PC->IsInputKeyDown(Key))) PC->InputKey(FInputKeyParams(Key, bPressed ? IE_Pressed : IE_Released, bPressed ? 1.0 : 0.0, false));
	}
}

// "key=<Tecla>@0.8" la toca a los 0,8 s; "key=<Tecla>@0.8-1.5" la mantiene entre esos momentos.
static void AutoTestTimedKeys(APlayerController* PC, const TArray<FString>& Actions, float Now, float DeltaTime)
{
	for (const FString& A : Actions)
	{
		FString Name, Times, From, To;
		if (!PC || !A.StartsWith(TEXT("key=")) || !A.RightChop(4).Split(TEXT("@"), &Name, &Times)) continue;
		if (!Times.Split(TEXT("-"), &From, &To)) From = Times;
		const float T0 = FCString::Atof(*From), T1 = To.IsEmpty() ? T0 + 0.05f : FCString::Atof(*To);
		const FKey Key(*Name);
		if (!Key.IsValid()) continue;
		if (Now - DeltaTime < T0 && Now >= T0) PC->InputKey(FInputKeyParams(Key, IE_Pressed, 1.0, false));
		if (Now - DeltaTime < T1 && Now >= T1) PC->InputKey(FInputKeyParams(Key, IE_Released, 0.0, false));
	}
}

void AMW19Character::EndAutoTestStep(const FMW19AutoTestStep& Step)
{
	AutoTestKeys(Step, false);
	for (const FString& A : Step.Actions)
	{
		// Un paso que dispara suelta el gatillo al terminar, salvo que el siguiente siga disparando: con el gatillo apretado no se puede correr.
		const bool bNextFires = A == TEXT("fire") && AutoTestQueue.Num() > 0 && AutoTestQueue[0].Actions.Contains(TEXT("fire"));
		if ((A == TEXT("fire") || A.StartsWith(TEXT("fire@"))) && bFireHeld && !bNextFires) Input_FireReleased();
		if (A.StartsWith(TEXT("name="))) PrintStepMetrics(A.RightChop(5));
	}
	// Si el próximo paso también apunta, se mantiene el botón (no se suelta entre pasos).
	const bool bNextAims = AutoTestQueue.Num() > 0 && AutoTestQueue[0].Actions.Contains(TEXT("ads"));
	if (Step.Actions.Contains(TEXT("ads")) && !bNextAims) Input_AimStop();
	if (Step.Actions.Contains(TEXT("interact"))) SetInteractHeld(false);
	for (const TPair<const TCHAR*, EMW19EquipmentSlot>& E : { MakeTuple(TEXT("lethal"), EMW19EquipmentSlot::Lethal), MakeTuple(TEXT("tactical"), EMW19EquipmentSlot::Tactical) })
	{
		if (Step.Actions.Contains(E.Key) && !(AutoTestQueue.Num() > 0 && AutoTestQueue[0].Actions.Contains(E.Key))) ReleaseEquipment(E.Value);
	}
	if (Step.Actions.Contains(TEXT("walk_forward")) || Step.Actions.Contains(TEXT("sprint")) || Step.Actions.Contains(TEXT("super_sprint")))
	{
		if (UMW19MovementComponent* Move = GetMW19Movement())
		{
			Move->SetForwardInputValue(0.f);
		}
	}
	const float Avg = AutoTestPoseFrames > 0 ? AutoTestPoseDeltaSum / AutoTestPoseFrames : 0.f;
	UE_LOG(LogKeeper, Display, TEXT("[AUTOTEST] Fin del paso: %s | muñeca: salto máx %.2f cm/frame en t=%.2f s, promedio %.2f (relación %.1fx)"),
		*FString::Join(Step.Actions, TEXT("+")), AutoTestPoseDeltaMax, AutoTestPoseDeltaMaxTime, Avg,
		Avg > KINDA_SMALL_NUMBER ? AutoTestPoseDeltaMax / Avg : 0.f);
	AutoTestPoseDeltaMax = 0.f;
	AutoTestPoseDeltaSum = 0.f;
	AutoTestPoseFrames = 0;
}

// ---------------- Experimentos de animación en vivo (no guarda nada en disco) ----------------
// cg_animClearLayer <Triplete> <Base|PoseL|PoseR|Recoil>
//   Vacía una capa de un triplete del AnimSet del arma EN UNA COPIA en memoria (la del disco no se
//   toca). Sirve para aislar qué clip rompe una pose. Ej: cg_animClearLayer SprintLoop PoseR
static FAutoConsoleCommandWithWorldAndArgs GAnimClearLayerCommand(
	TEXT("cg_animClearLayer"),
	TEXT("Prueba: vacía una capa de un triplete del AnimSet en una copia en memoria. cg_animClearLayer <Triplete> <Base|PoseL|PoseR|Recoil>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 2) return;
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			UMW19WeaponAnimInstance* AI = It->GetArmsAnimInstance();
			UWeaponAnimSet* Set = AI ? AI->GetAnimSet() : nullptr;
			if (!Set) continue;
			if (!Set->HasAnyFlags(RF_Transient))
			{
				Set = DuplicateObject<UWeaponAnimSet>(Set, GetTransientPackage());
				Set->SetFlags(RF_Transient);
				AI->SetAnimSet(Set);
			}
			const FStructProperty* TripletProp = FindFProperty<FStructProperty>(UWeaponAnimSet::StaticClass(), FName(*Args[0]));
			if (!TripletProp || TripletProp->Struct != FMW19AnimTriplet::StaticStruct())
			{
				UE_LOG(LogKeeper, Warning, TEXT("[ANIMTEST] No existe el triplete %s"), *Args[0]);
				return;
			}
			FMW19AnimTriplet* Triplet = TripletProp->ContainerPtrToValuePtr<FMW19AnimTriplet>(Set);
			const FString Layer = Args[1].ToLower();
			if (Layer == TEXT("base")) Triplet->Base = nullptr;
			else if (Layer == TEXT("posel")) Triplet->PoseL = nullptr;
			else if (Layer == TEXT("poser")) Triplet->PoseR = nullptr;
			else if (Layer == TEXT("recoil")) Triplet->Recoil = nullptr;
			UE_LOG(LogKeeper, Display, TEXT("[ANIMTEST] %s.%s vaciado (solo en memoria)"), *Args[0], *Args[1]);
			return;
		}
	}));

// cg_animCopyLayer <TripleteDestino> <Capa> <TripleteOrigen> <Capa>: copia un clip de un triplete a otro
// (en la misma copia en memoria). Ej: cg_animCopyLayer SprintLoop PoseL JogLoop PoseL
static FAutoConsoleCommandWithWorldAndArgs GAnimCopyLayerCommand(
	TEXT("cg_animCopyLayer"),
	TEXT("Prueba: copia una capa de un triplete a otro en una copia en memoria del AnimSet."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 4) return;
		for (TActorIterator<AMW19Character> It(World); It; ++It)
		{
			UMW19WeaponAnimInstance* AI = It->GetArmsAnimInstance();
			UWeaponAnimSet* Set = AI ? AI->GetAnimSet() : nullptr;
			if (!Set) continue;
			if (!Set->HasAnyFlags(RF_Transient))
			{
				Set = DuplicateObject<UWeaponAnimSet>(Set, GetTransientPackage());
				Set->SetFlags(RF_Transient);
				AI->SetAnimSet(Set);
			}
			auto Find = [Set](const FString& Name) -> FMW19AnimTriplet*
			{
				const FStructProperty* P = FindFProperty<FStructProperty>(UWeaponAnimSet::StaticClass(), FName(*Name));
				return (P && P->Struct == FMW19AnimTriplet::StaticStruct()) ? P->ContainerPtrToValuePtr<FMW19AnimTriplet>(Set) : nullptr;
			};
			auto Layer = [](FMW19AnimTriplet* T, const FString& L) -> TObjectPtr<UAnimSequence>*
			{
				const FString S = L.ToLower();
				return S == TEXT("base") ? &T->Base : S == TEXT("posel") ? &T->PoseL : S == TEXT("poser") ? &T->PoseR : &T->Recoil;
			};
			FMW19AnimTriplet* Dst = Find(Args[0]);
			FMW19AnimTriplet* Src = Find(Args[2]);
			if (!Dst || !Src) { UE_LOG(LogKeeper, Warning, TEXT("[ANIMTEST] triplete no encontrado")); return; }
			*Layer(Dst, Args[1]) = *Layer(Src, Args[3]);
			UE_LOG(LogKeeper, Display, TEXT("[ANIMTEST] %s.%s = %s.%s"), *Args[0], *Args[1], *Args[2], *Args[3]);
			return;
		}
	}));

// cg_listBones [filtro]: lista los huesos del arma y de los brazos (para buscar tags de miras, etc.).
static FAutoConsoleCommandWithWorldAndArgs GListBonesCommand(
	TEXT("cg_listBones"),
	TEXT("Lista los huesos de las mallas del viewmodel. cg_listBones [filtro]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World) return;
		const FString Filter = Args.Num() > 0 ? Args[0].ToLower() : FString();
		for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() != World || !It->GetSkeletalMeshAsset()) continue;
			FString Line;
			for (int32 i = 0; i < It->GetNumBones(); ++i)
			{
				const FString N = It->GetBoneName(i).ToString();
				if (Filter.IsEmpty() || N.ToLower().Contains(Filter))
				{
					Line += N + TEXT(" ");
					if (!Filter.IsEmpty())
					{
						const FReferenceSkeleton& RS = It->GetSkeletalMeshAsset()->GetRefSkeleton();
						const FTransform& T = RS.GetRefBonePose()[i];
						const int32 Par = RS.GetParentIndex(i);
						UE_LOG(LogKeeper, Display, TEXT("[BONEREF] %s.%s parent=%s loc=%s rot=%s"), *It->GetSkeletalMeshAsset()->GetName(), *N,
							Par >= 0 ? *RS.GetBoneName(Par).ToString() : TEXT("-"), *T.GetTranslation().ToString(), *T.Rotator().ToString());
					}
				}
			}
			UE_LOG(LogKeeper, Display, TEXT("[BONES] %s (%s): %s"), *It->GetName(), *It->GetSkeletalMeshAsset()->GetName(), *Line);
		}
	}));

// ---------------- Métricas por paso para la batería de pruebas (Scripts/tests/run_tests.ps1) ----------------
// Un paso con "name=<etiqueta>" mide todo esto cuadro a cuadro y al terminar imprime [METRIC] <etiqueta>.<clave>=<valor>:
//   hand_mean / hand_max   cm de la muñeca izquierda a su agarre guardado (solo con la mano en el arma)
//   hand_pop / gun_pop     salto máximo de un cuadro a otro de la muñeca / del arma, en espacio de cámara (cm)
//   rel_pop                salto máximo de la muñeca respecto del arma en un cuadro (la mano se despega)
//   anim_pop               salto máximo de la muñeca del detector de cortes de la prueba (cm/cuadro)
//   ads_first / ads_peak / ads_trough   alza en reposo / distancia mínima tras el primer tiro, mínima, máxima en la
//                          segunda mitad del paso (relación de tamaño en pantalla, como en Docs/GUN_FEEL.md)
//   shots, recoil_pitch_peak, recoil_pitch_end, recoil_yaw_end   tiros y giro de la mira (grados, desde el inicio)
//   move_speed_max, move_dist, move_rise, move_slide_time, move_air_time
//   snd_shots, snd_first, snd_lastfire, snd_lastclick, snd_dry, snd_atmo   capas de sonido que sonaron
//   audio_maxch            voces del motor de audio
//   sight_x / sight_y / sight_osc_x / sight_osc_y   alza en pantalla en ADS (px a 1080p) y su oscilación p10-p90
//   spread_px / spread_px_max   apertura de la cruz de cadera (radio del cono, px a 1080p como el HUD): media y máximo
static TAutoConsoleVariable<float> CVarTestSightDepth(TEXT("cg_testSightDepth"), 17.7f,
	TEXT("Pruebas: profundidad (cm) del alza visible en armas sin hueso de alza (Kastov: 17,7). Ver MW19AutoTest.cpp."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTestRearFrac(TEXT("cg_testRearFrac"), 0.59f,
	TEXT("Pruebas: dónde está el alza visible entre tag_reflex (0) y el poste (1) para [POSELOG]. Kastov 0,59."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTestRearDist(TEXT("cg_testRearDist"), 50.3f,
	TEXT("Pruebas: distancia (cm) del poste al alza por el eje del arma para rear2 de [POSELOG]. M4 64,9 - 14,6 = 50,3."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTestCamLog(TEXT("cg_testCamLog"), 0,
	TEXT("Pruebas: 1 = escribe [CAMLOG] por cuadro (altura de cámara, poste delantero en pantalla, giro del arma y de la cámara, ADS)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTestSightLog(TEXT("cg_testSightLog"), 0,
	TEXT("Pruebas: 1 = escribe [SIGHTLOG] por cuadro en ADS (t, mira x/y en px a 1080p, yaw/pitch de la cámara, FOV del mundo)."), ECVF_Default);

void AMW19Character::ResetStepMetrics()
{
	StepMetrics = FMW19StepMetrics();
	StepMetrics.StartRot = GetControlRotation();
	StepMetrics.StartPos = GetActorLocation();
	StepMetrics.PrevPos = StepMetrics.StartPos;
	StepMetrics.StartAmmo = WeaponComponent ? WeaponComponent->GetAmmoInMagazine() : -1;
	StepMetrics.LastAmmo = StepMetrics.StartAmmo;
	const int32 S[6] = { TestSndShots, TestSndFirst, TestSndLastFire, TestSndLastClick, TestSndDry, TestSndAtmo };
	for (int32 i = 0; i < 6; ++i) StepMetrics.Snd[i] = S[i];
	AutoTestPoseDeltaMax = 0.f;
}

void AMW19Character::UpdateStepMetrics(float DeltaTime)
{
	FMW19StepMetrics& M = StepMetrics;
	++M.Frames;
	const float T = AutoTestStepElapsed;

	// Mano izquierda y arma.
	if (FirstPersonArmsMesh && FirstPersonArmsMesh->GetBoneIndex(TEXT("j_gun")) != INDEX_NONE && FirstPersonCamera)
	{
		const FTransform Gun = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_gun"), RTS_Component);
		const FVector WristComp = FirstPersonArmsMesh->GetSocketTransform(TEXT("j_wrist_le"), RTS_Component).GetLocation();
		const FTransform ToCam = FirstPersonArmsMesh->GetComponentTransform().GetRelativeTransform(FirstPersonCamera->GetComponentTransform());
		const FVector WC = ToCam.TransformPosition(WristComp);
		const FVector GC = ToCam.TransformPosition(Gun.GetLocation());
		if (M.bHasPrev)
		{
			const FVector DW = WC - M.PrevWrist, DG = GC - M.PrevGun;
			M.HandPop = FMath::Max(M.HandPop, (float)DW.Size());
			M.GunPop = FMath::Max(M.GunPop, (float)DG.Size());
			M.RelPop = FMath::Max(M.RelPop, (float)(DW - DG).Size());
		}
		M.PrevWrist = WC; M.PrevGun = GC; M.bHasPrev = true;
		const UMW19WeaponAnimInstance* AI = GetArmsAnimInstance();
		FVector Grip;
		bool bHandsOff = false;
		if (AI && AI->IsActionRunningPublic())
		{
			switch (AI->GetCurrentAction())
			{
			case EMW19WeaponAction::Reload: case EMW19WeaponAction::ReloadEmpty: case EMW19WeaponAction::Inspect: case EMW19WeaponAction::MeleeHit:
			case EMW19WeaponAction::MeleeMiss: case EMW19WeaponAction::MeleeFatal:
			case EMW19WeaponAction::Raise: case EMW19WeaponAction::RaiseFirst: case EMW19WeaponAction::RaiseQuick: case EMW19WeaponAction::Drop:
			case EMW19WeaponAction::DropQuick: bHandsOff = true; break;
			default: break;
			}
		}
		if (AI && !bHandsOff && !bSwitchingWeapon && AI->GetLeftHandGrip(Grip))
		{
			const float D = (float)FVector::Dist(Gun.InverseTransformPosition(WristComp), Grip);
			M.HandSum += D; ++M.HandFrames; M.HandMax = FMath::Max(M.HandMax, D);
		}
	}

	// Distancia de la mira trasera al ojo (ADS).
	if (FirstPersonCamera && FirstPersonCamera->GetADSAlpha() > 0.99f)
	{
		const UWeaponReceiverDataAsset* SD = CurrentWeapon ? CurrentWeapon->GetReceiverData() : nullptr;
		const FName RearName = (SD && !SD->ADSRearSightBone.IsNone()) ? SD->ADSRearSightBone : FName(TEXT("tag_reflex")); // igual que la medición [SIGHT]
		if (const USkeletalMeshComponent* RC = FindViewmodelBoneComponent(RearName))
		{
			FVector PR = FirstPersonCamera->GetComponentTransform().InverseTransformPosition(RC->GetSocketLocation(RearName));
			// Sin hueso de alza propio (Kastov), el alza visible no es ningún hueso: se usa un punto fijo al arma sobre la línea
			// del hueso trasero al guión, a la profundidad del alza real (cg_testSightDepth, 17,7 cm en la Kastov, medida en
			// Docs/GUN_FEEL.md). Antes caía en la tapa del cajón, 151 px debajo del centro.
			if (!(SD && !SD->ADSRearSightBone.IsNone()))
			{
				if (const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus")))
				{
					const FVector PF = FirstPersonCamera->GetComponentTransform().InverseTransformPosition(FC->GetSocketLocation(TEXT("tag_weapon_focus")));
					// La fracción sobre la línea se fija en el primer cuadro con ADS del paso y queda pegada al arma: si se
					// recalculara cada cuadro el punto quedaría siempre a 17,7 cm y el golpe hacia el ojo no se vería.
					if (M.SightProbeAlpha < 0.f && PF.X - PR.X > 1.f)
					{
						M.SightProbeAlpha = FMath::Clamp((CVarTestSightDepth.GetValueOnGameThread() - PR.X) / (PF.X - PR.X), 0.f, 1.f);
					}
					if (M.SightProbeAlpha >= 0.f)
					{
						PR = FMath::Lerp(PR, PF, M.SightProbeAlpha);
					}
				}
			}
			M.CurDepth = (float)PR.X;
			// Alza en pantalla como la ve el jugador (proyección con el FOV del viewmodel), en px de 1080p desde el centro
			// (x + = derecha, y + = abajo). Se saltea el primer 0,6 s del paso (entrada a ADS, arranque al caminar).
			if (T >= 0.6f && PR.X > 1.f)
			{
				const float VFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
				const float K = 960.f / FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f));
				M.SightPxX.Add((float)(PR.Y / PR.X) * K);
				M.SightPxY.Add((float)(-PR.Z / PR.X) * K);
				if (CVarTestSightLog.GetValueOnGameThread() != 0)
				{
					// Serie para comparar con un video (Scripts/video/sway_fit.awk): mira en px, rotación de la cámara y FOV del mundo.
					const FRotator CR = FirstPersonCamera->GetComponentRotation();
					UE_LOG(LogTemp, Log, TEXT("[SIGHTLOG] %.4f %.3f %.3f %.5f %.5f %.3f %.3f"), T, M.SightPxX.Last(), M.SightPxY.Last(), CR.Yaw, CR.Pitch, FirstPersonCamera->FieldOfView, VmKickPos.X);
				}
			}
		}
	}

	// Serie por cuadro para comparar con un video (agacharse, pose del arma): altura de la cámara, poste delantero en
	// pantalla (px a 1080p, FOV del viewmodel) y giro del arma (tag_weapon) respecto de la cámara.
	if (CVarTestCamLog.GetValueOnGameThread() != 0 && FirstPersonCamera)
	{
		const FTransform CamT = FirstPersonCamera->GetComponentTransform();
		const float VFov = (FirstPersonCamera->bEnableFirstPersonFieldOfView && FirstPersonCamera->FirstPersonFieldOfView > 0.f) ? FirstPersonCamera->FirstPersonFieldOfView : FirstPersonCamera->FieldOfView;
		const float K = 960.f / FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f));
		float FX = 0.f, FY = 0.f; FRotator GR = FRotator::ZeroRotator;
		if (const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus")))
		{
			const FVector P = CamT.InverseTransformPosition(FC->GetSocketLocation(TEXT("tag_weapon_focus")));
			if (P.X > 1.f) { FX = (float)(P.Y / P.X) * K; FY = (float)(-P.Z / P.X) * K; }
		}
		if (const USkeletalMeshComponent* WC = FindViewmodelBoneComponent(TEXT("tag_weapon")))
		{
			GR = CamT.InverseTransformRotation(WC->GetSocketQuaternion(TEXT("tag_weapon"))).Rotator();
		}
		// Alza (tag_reflex) y muñeca izquierda (j_wrist_le, el reloj en el video) en pantalla.
		auto Px = [&](const TCHAR* Bone, float& OX, float& OY)
		{
			OX = OY = 0.f;
			if (const USkeletalMeshComponent* C = FindViewmodelBoneComponent(Bone))
			{
				const FVector P = CamT.InverseTransformPosition(C->GetSocketLocation(Bone));
				if (P.X > 1.f) { OX = (float)(P.Y / P.X) * K; OY = (float)(-P.Z / P.X) * K; }
			}
		};
		float RX, RY, WX, WY;
		Px(TEXT("tag_reflex"), RX, RY);
		Px(TEXT("j_wrist_le"), WX, WY);
		// Alza visible: punto fijo entre tag_reflex y el poste (cg_testRearFrac; Kastov 0,59, medido en una captura).
		{
			const USkeletalMeshComponent* RC = FindViewmodelBoneComponent(TEXT("tag_reflex"));
			const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus"));
			if (RC && FC)
			{
				const FVector P = CamT.InverseTransformPosition(FMath::Lerp(RC->GetSocketLocation(TEXT("tag_reflex")), FC->GetSocketLocation(TEXT("tag_weapon_focus")), CVarTestRearFrac.GetValueOnGameThread()));
				if (P.X > 1.f) { RX = (float)(P.Y / P.X) * K; RY = (float)(-P.Z / P.X) * K; }
			}
		}
		// Alza sobre el eje del arma: el poste corrido cg_testRearDist cm hacia atrás por el eje X de tag_weapon. El desfase
		// alza-poste en pantalla sale del giro real del arma, no de un hueso que puede estar fuera de la línea de mira.
		float R2X = 0.f, R2Y = 0.f;
		{
			const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus"));
			const USkeletalMeshComponent* WC = FindViewmodelBoneComponent(TEXT("tag_weapon"));
			if (FC && WC)
			{
				const FVector Fwd = WC->GetSocketQuaternion(TEXT("tag_weapon")).GetForwardVector();
				const FVector P = CamT.InverseTransformPosition(FC->GetSocketLocation(TEXT("tag_weapon_focus")) - Fwd * CVarTestRearDist.GetValueOnGameThread());
				if (P.X > 1.f) { R2X = (float)(P.Y / P.X) * K; R2Y = (float)(-P.Z / P.X) * K; }
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[POSELOG] %.4f post %.1f %.1f rear %.1f %.1f wrist %.1f %.1f rear2 %.1f %.1f"), T, FX, FY, RX, RY, WX, WY, R2X, R2Y);
		// Recarga en ADS: cargador (j_mag1) en pantalla, distancia del poste al ojo, pesos de la recarga y acción del arma.
		{
			float MX = 0.f, MY = 0.f, PD = 0.f;
			Px(TEXT("j_mag1"), MX, MY);
			if (const USkeletalMeshComponent* FC = FindViewmodelBoneComponent(TEXT("tag_weapon_focus"))) PD = (float)CamT.InverseTransformPosition(FC->GetSocketLocation(TEXT("tag_weapon_focus"))).X;
			const UMW19WeaponAnimInstance* RA = GetArmsAnimInstance();
			UE_LOG(LogTemp, Log, TEXT("[RELADS] %.4f post %.1f %.1f rear %.1f %.1f mag %.1f %.1f wrist %.1f %.1f gun %.2f %.2f %.2f depth %.2f w %.2f tilt %.2f ads %.2f act %d %.2f"), T, FX, FY, RX, RY, MX, MY, WX, WY,
				GR.Pitch, GR.Yaw, GR.Roll, PD, ReloadADSDepthWeight, ReloadADSTiltWeight, FirstPersonCamera->GetADSAlpha(), RA ? (int32)RA->CurrentAction : -1, RA ? RA->ActionTimeElapsed : 0.f);
		}
		UE_LOG(LogTemp, Log, TEXT("[CAMLOG] %.4f z %.2f post %.1f %.1f gun %.2f %.2f %.2f cam %.2f %.2f %.2f ads %.2f actor %.2f cap %.2f camrel %.2f fov %.2f"), T, CamT.GetLocation().Z, FX, FY,
			GR.Pitch, GR.Yaw, GR.Roll, CamT.Rotator().Pitch, CamT.Rotator().Yaw, CamT.Rotator().Roll, FirstPersonCamera->GetADSAlpha(),
			GetActorLocation().Z, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), (float)(CamT.GetLocation().Z - GetActorLocation().Z), FirstPersonCamera->FieldOfView);
	}

	// Apertura de la cruz de cadera (radio del cono en pantalla, px a 1080p; misma cuenta que AMW19HUD).
	if (WeaponComponent && FirstPersonCamera)
	{
		const float Gap = FMath::Tan(FMath::DegreesToRadians(WeaponComponent->GetCurrentSpreadDeg())) / FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FirstPersonCamera->FieldOfView, 1.f, 170.f) * 0.5f)) * 960.f;
		if (T >= 0.6f) M.SpreadPx.Add(Gap);
		if (CVarTestSightLog.GetValueOnGameThread() != 0) UE_LOG(LogTemp, Log, TEXT("[SPREADLOG] %.4f %.2f %.3f %.2f"), T, Gap, WeaponComponent->GetCurrentSpreadDeg(), (float)GetVelocity().Size2D());
	}

	// Tiros y giro de la mira.
	if (WeaponComponent)
	{
		const int32 Ammo = WeaponComponent->GetAmmoInMagazine();
		if (M.LastAmmo >= 0 && Ammo < M.LastAmmo)
		{
			M.Shots += M.LastAmmo - Ammo;
			// Reposo = la distancia del cuadro anterior al primer tiro (el primer cuadro con ADS entero todavía puede no tener la pose final).
			if (M.FirstShotTime < 0.f) { M.FirstShotTime = T; M.SightRest = M.PrevDepth > 0.f ? M.PrevDepth : M.CurDepth; }
		}
		M.LastAmmo = Ammo;
	}
	if (M.CurDepth > 0.f && M.FirstShotTime >= 0.f)
	{
		M.SightMin = FMath::Min(M.SightMin, M.CurDepth);
		if (T - M.FirstShotTime <= 0.1f) M.SightFirst = FMath::Min(M.SightFirst, M.CurDepth);
		const float StepDur = AutoTestQueue.Num() > 0 ? AutoTestQueue[0].Duration : 0.f;
		if (T > 0.5f * FMath::Max(StepDur, 0.2f)) M.SightLateMax = FMath::Max(M.SightLateMax, M.CurDepth);
	}
	M.PrevDepth = M.CurDepth;
	M.CurDepth = -1.f;
	const FRotator R = GetControlRotation();
	const float DP = FRotator::NormalizeAxis(R.Pitch - M.StartRot.Pitch);
	const float DY = FRotator::NormalizeAxis(R.Yaw - M.StartRot.Yaw);
	if (FMath::Abs(DP) > FMath::Abs(M.PitchPeak)) M.PitchPeak = DP;
	if (FMath::Abs(DY) > FMath::Abs(M.YawPeak)) M.YawPeak = DY;

	// Movimiento.
	const FVector P = GetActorLocation();
	M.MaxSpeed = FMath::Max(M.MaxSpeed, (float)GetVelocity().Size2D());
	M.Dist += (float)FVector::Dist2D(P, M.PrevPos);
	M.MaxRise = FMath::Max(M.MaxRise, (float)(P.Z - M.StartPos.Z));
	M.PrevPos = P;
	if (const UMW19MovementComponent* Move = GetMW19Movement())
	{
		if (Move->GetMovementState() == EMW19MovementState::Sliding) M.SlideTime += DeltaTime;
		if (Move->IsFalling()) M.AirTime += DeltaTime;
	}
}

void AMW19Character::PrintStepMetrics(const FString& Name)
{
	const FMW19StepMetrics& M = StepMetrics;
	auto Out = [&Name](const TCHAR* Key, double V) { UE_LOG(LogKeeper, Display, TEXT("[METRIC] %s.%s=%.4f"), *Name, Key, V); };
	Out(TEXT("frames"), M.Frames);
	if (M.HandFrames > 0) { Out(TEXT("hand_mean"), M.HandSum / M.HandFrames); Out(TEXT("hand_max"), M.HandMax); }
	Out(TEXT("hand_pop"), M.HandPop);
	Out(TEXT("gun_pop"), M.GunPop);
	Out(TEXT("rel_pop"), M.RelPop);
	Out(TEXT("anim_pop"), AutoTestPoseDeltaMax);
	if (M.SightRest > 0.f && M.Shots > 0)
	{
		if (M.SightFirst < 1e8f) Out(TEXT("ads_first"), M.SightRest / FMath::Max(M.SightFirst, 0.1f));
		if (M.SightMin < 1e8f) Out(TEXT("ads_peak"), M.SightRest / FMath::Max(M.SightMin, 0.1f));
		if (M.SightLateMax > 0.f) Out(TEXT("ads_trough"), M.SightRest / FMath::Max(M.SightLateMax, 0.1f));
	}
	if (M.SpreadPx.Num() > 5)
	{
		double S = 0.0; float Mx = 0.f; for (float V : M.SpreadPx) { S += V; Mx = FMath::Max(Mx, V); }
		Out(TEXT("spread_px"), S / M.SpreadPx.Num());
		Out(TEXT("spread_px_max"), Mx);
	}
	if (M.SightPxX.Num() > 5)
	{
		auto Pct = [](TArray<float> A, float P) { A.Sort(); return A[FMath::Clamp(FMath::FloorToInt(P * (A.Num() - 1)), 0, A.Num() - 1)]; };
		double SX = 0.0, SY = 0.0;
		for (int32 i = 0; i < M.SightPxX.Num(); ++i) { SX += M.SightPxX[i]; SY += M.SightPxY[i]; }
		Out(TEXT("sight_x"), SX / M.SightPxX.Num());
		Out(TEXT("sight_y"), SY / M.SightPxY.Num());
		Out(TEXT("sight_osc_x"), Pct(M.SightPxX, 0.9f) - Pct(M.SightPxX, 0.1f));
		Out(TEXT("sight_osc_y"), Pct(M.SightPxY, 0.9f) - Pct(M.SightPxY, 0.1f));
	}
	Out(TEXT("shots"), M.Shots);
	if (M.Shots > 0)
	{
		Out(TEXT("recoil_pitch_peak"), M.PitchPeak);
		Out(TEXT("recoil_pitch_end"), FRotator::NormalizeAxis(GetControlRotation().Pitch - M.StartRot.Pitch));
		Out(TEXT("recoil_yaw_end"), FRotator::NormalizeAxis(GetControlRotation().Yaw - M.StartRot.Yaw));
	}
	Out(TEXT("move_speed_max"), M.MaxSpeed);
	Out(TEXT("move_dist"), M.Dist);
	Out(TEXT("move_rise"), M.MaxRise);
	Out(TEXT("move_slide_time"), M.SlideTime);
	Out(TEXT("move_air_time"), M.AirTime);
	const int32 S[6] = { TestSndShots, TestSndFirst, TestSndLastFire, TestSndLastClick, TestSndDry, TestSndAtmo };
	const TCHAR* SN[6] = { TEXT("snd_shots"), TEXT("snd_first"), TEXT("snd_lastfire"), TEXT("snd_lastclick"), TEXT("snd_dry"), TEXT("snd_atmo") };
	for (int32 i = 0; i < 6; ++i) Out(SN[i], S[i] - M.Snd[i]);
	if (UWorld* W = GetWorld())
	{
		FAudioDeviceHandle AD = W->GetAudioDevice();
		if (AD.IsValid()) Out(TEXT("audio_maxch"), AD->GetMaxChannels());
	}
}

// cg_physDump: qué cuerpos físicos están despiertos ahora, por clase de actor (para saber quién gasta la simulación).
static FAutoConsoleCommandWithWorld GPhysDumpCommand(TEXT("cg_physDump"), TEXT("Pruebas: [PHYS] cuerpos que se están simulando, por clase de actor y componente."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		TMap<FString, FIntVector> By; // componentes, cuerpos despiertos, cuerpos
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			if (It->GetWorld() != World || !It->IsRegistered()) continue;
			TArray<FBodyInstance*> Bodies;
			if (const USkeletalMeshComponent* Skel = Cast<USkeletalMeshComponent>(*It)) Bodies = Skel->Bodies;
			else if (FBodyInstance* B = It->GetBodyInstance()) Bodies.Add(B);
			FIntVector N(1, 0, 0);
			bool bSim = false, bKin = false;
			for (const FBodyInstance* B : Bodies)
			{
				if (!B || !B->IsValidBodyInstance()) continue;
				++N.Z;
				bSim |= B->IsInstanceSimulatingPhysics();
				bKin |= !B->IsInstanceSimulatingPhysics();
				if (B->IsInstanceSimulatingPhysics() && B->IsInstanceAwake()) ++N.Y;
			}
			if (N.Z == 0 || It->Mobility == EComponentMobility::Static) continue;
			By.FindOrAdd(FString::Printf(TEXT("%s.%s %s%s col=%d"), It->GetOwner() ? *It->GetOwner()->GetClass()->GetName() : TEXT("-"), *It->GetName().Left(18),
				bSim ? TEXT("simula") : TEXT(""), bKin ? TEXT("cinematico") : TEXT(""), (int32)It->GetCollisionEnabled())) += N;
		}
		By.ValueSort([](const FIntVector& A, const FIntVector& B) { return A.Y != B.Y ? A.Y > B.Y : A.Z > B.Z; });
		int32 Shown = 0;
		for (const TPair<FString, FIntVector>& P : By) if (Shown++ < 24) UE_LOG(LogKeeper, Display, TEXT("[PHYS] %3d comp  %3d despiertos de %4d  %s"), P.Value.X, P.Value.Y, P.Value.Z, *P.Key);
	}));

// cg_photoCam x y z yaw [pitch=0] [fov=70]: cámara suelta en el mapa, para sacar fotos (pantalla de carga, revisión del mapa). Sin datos vuelve al jugador.
// cg_photoCam yo dist angulo alto mira [fov=70] [corrido=0]: alrededor del jugador (0 = detrás, 90 = a su derecha), con las alturas desde sus pies; "corrido" mueve
// el punto de mira a la derecha del cuadro, para dejarlo a un costado.
static TWeakObjectPtr<ACameraActor> GPhotoCam;
static FAutoConsoleCommandWithWorldAndArgs GPhotoCamCommand(TEXT("cg_photoCam"),
	TEXT("cg_photoCam <x> <y> <z> <yaw> [pitch=0] [fov=70]: cámara fija en el mundo (cm y grados). Sin datos, vuelve a la vista del jugador."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC) return;
		if (Args.Num() < 4)
		{
			if (GPhotoCam.IsValid()) GPhotoCam->Destroy();
			if (PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
			return;
		}
		auto V = [&Args](int32 i, float Def) { return Args.IsValidIndex(i) ? FCString::Atof(*Args[i]) : Def; };
		FVector Loc(V(0, 0.f), V(1, 0.f), V(2, 0.f));
		FRotator Rot(V(4, 0.f), V(3, 0.f), 0.f);
		float Fov = V(5, 70.f);
		if (Args[0] == TEXT("yo"))
		{
			const AMW19Character* Me = Cast<AMW19Character>(PC->GetPawn());
			if (!Me) return;
			const FVector Feet = Me->GetActorLocation() - FVector(0.f, 0.f, Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const FVector Back = FRotator(0.f, Me->GetActorRotation().Yaw + 180.f - V(2, 0.f), 0.f).Vector();
			Loc = Feet + Back * V(1, 200.f) + FVector(0.f, 0.f, V(3, 150.f));
			Rot = (Feet + FVector(0.f, 0.f, V(4, 120.f)) - Loc).Rotation();
			const FVector Side = FRotationMatrix(Rot).GetUnitAxis(EAxis::Y) * V(6, 0.f);
			Loc += Side;
			Fov = V(5, 70.f);
		}
		if (!GPhotoCam.IsValid())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			GPhotoCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Loc, Rot, Params);
		}
		if (!GPhotoCam.IsValid()) return;
		GPhotoCam->SetActorLocationAndRotation(Loc, Rot);
		GPhotoCam->GetCameraComponent()->SetFieldOfView(Fov);
		GPhotoCam->GetCameraComponent()->bConstrainAspectRatio = false;
		PC->SetViewTarget(GPhotoCam.Get());
	}));

// ---------------- Estado en una línea: lo que no puede quedar trabado después de cortar una acción con otra ----------------

void AMW19Character::DumpState(const TCHAR* Label) const
{
	const UMW19MovementComponent* M = GetMW19Movement();
	const UMW19WeaponAnimInstance* A = const_cast<AMW19Character*>(this)->GetArmsAnimInstance();
	const UMW19WeaponComponent* W = WeaponComponent;
	const FVector Gun = CurrentWeapon && FirstPersonCamera ? FirstPersonCamera->GetComponentTransform().InverseTransformPosition(CurrentWeapon->GetActorLocation()) : FVector::ZeroVector;
	const FVector Wrist = FirstPersonCamera && FirstPersonArmsMesh ? FirstPersonCamera->GetComponentTransform().InverseTransformPosition(FirstPersonArmsMesh->GetSocketLocation(TEXT("j_wrist_ri"))) : FVector::ZeroVector;
	bool bGunShown = false;
	if (CurrentWeapon) for (const USkeletalMeshComponent* C : CurrentWeapon->GetAllMeshComponents()) bGunShown |= C && C->IsVisible() && !C->bHiddenInGame;
	UE_LOG(LogKeeper, Display, TEXT("[ESTADO] %s | mov=%d agachado=%d aire=%d capsula=%.0f vel=%.0f correr=%d | slot=%d arma=%s visible=%d cambiando=%d | accion=%d corriendo=%d loco=%d recarga=%d cuerpo=%d equipo=%d apuntar=%d ads=%.2f gatillo=%d puede=%d | balas=%d+%d dispersion=%.2f | arma=(%.1f %.1f %.1f) mano=(%.1f %.1f %.1f) roll=%.1f fov=%.1f ojo=%.1f"),
		Label, M ? (int32)M->GetMovementState() : -1, bIsCrouched, M && M->IsFalling(), GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), GetVelocity().Size2D(), M && M->IsSprintWanted(),
		ActiveWeaponSlot, WeaponSlots.IsValidIndex(ActiveWeaponSlot) && WeaponSlots[ActiveWeaponSlot].Weapon ? *WeaponSlots[ActiveWeaponSlot].Weapon->GetName() : TEXT("-"), bGunShown, bSwitchingWeapon,
		A ? (int32)A->CurrentAction : -1, A && A->IsActionRunningPublic(), A ? (int32)A->LocomotionState : -1, W && W->IsReloading(), Melee.bActive, (int32)Equip.Phase, bCommittedAimState,
		FirstPersonCamera ? FirstPersonCamera->GetADSAlpha() : 0.f, bFireHeld, W && W->CanFire(), W ? W->GetAmmoInMagazine() : -1, W ? W->GetReserveAmmo() : -1, W ? W->GetCurrentSpreadDeg() : 0.f,
		Gun.X, Gun.Y, Gun.Z, Wrist.X, Wrist.Y, Wrist.Z, FirstPersonCamera ? FRotator::NormalizeAxis(FirstPersonCamera->GetComponentRotation().Roll) : 0.f, FirstPersonCamera ? FirstPersonCamera->FieldOfView : 0.f,
		FirstPersonCamera ? FirstPersonCamera->GetComponentLocation().Z - (GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) : 0.f);
}

static FAutoConsoleCommandWithWorldAndArgs GStateDumpCommand(TEXT("cg_stateDump"), TEXT("[ESTADO]: una línea con todo lo que puede quedar trabado. cg_stateDump [nombre]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (const AMW19Character* C = PC ? Cast<AMW19Character>(PC->GetPawn()) : nullptr) C->DumpState(Args.Num() ? *Args[0] : TEXT("-"));
	}));

// Los pasos de una prueba larga no entran en la línea de comandos: un archivo con un comando por renglón.
static FAutoConsoleCommandWithWorldAndArgs GAutoTestFileCommand(TEXT("cg_autoTestFile"), TEXT("Ejecuta los comandos de un archivo, uno por renglón: cg_autoTestFile <ruta>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		TArray<FString> Lines;
		if (Args.Num() < 1 || !FFileHelper::LoadFileToStringArray(Lines, *Args[0])) { UE_LOG(LogKeeper, Warning, TEXT("[AUTOTEST] no se pudo leer %s"), Args.Num() ? *Args[0] : TEXT("(falta la ruta)")); return; }
		for (const FString& Line : Lines) if (!Line.TrimStartAndEnd().IsEmpty()) GEngine->Exec(World, *Line);
	}));
