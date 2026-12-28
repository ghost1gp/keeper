// MW19InputRecorder.cpp
// Grabación y repetición de input para pruebas que se repiten idénticas.
//
//   Grabar:   tecla "´" (empieza / termina) o cg_record start [nombre] / cg_record stop.
//             Archivo: Saved/Recordings/<nombre>.rec (texto). Para que la repetición sea exacta, el juego tiene que estar
//             lanzado con paso de tiempo fijo: Scripts/tests/grabar_sesion.bat (-UseFixedTimeStep -FPS=60).
//   Repetir:  cg_replay <nombre>, o en una prueba: cg_autoTest replay=<nombre>+name=<etiqueta> 0 (el paso dura lo que la
//             grabación). Busca primero en Scripts/tests/recordings/ y después en Saved/Recordings/.
//
// Qué se graba: cada llamada a las funciones Input_* del personaje (mover, mirar, esprint, slide, salto, ADS, disparo,
// recarga, inspect, selector, interactuar, cambio de arma), con el número de cuadro. Al empezar se guarda posición,
// mirada, velocidad, arma, munición, si se estaba apuntando y la semilla al azar; la repetición arranca desde ahí.
// Durante la repetición el input real se ignora.

#include "MW19Character.h"
#include "keeper.h"
#include "MW19MovementComponent.h"
#include "MW19WeaponComponent.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"

static TAutoConsoleVariable<int32> CVarRecordKeyCode(TEXT("cg_recordKeyCode"), 0,
	TEXT("Código de tecla (Windows) extra que empieza/termina la grabación de input, además de la tecla \"´\". 0 = solo \"´\"."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarRecordKeyLearn(TEXT("cg_recordKeyLearn"), 0,
	TEXT("1 = muestra en pantalla el código de cada tecla que se aprieta (para configurar cg_recordKeyCode)."), ECVF_Default);

namespace
{
	const TCHAR* RecInputName(uint8 T)
	{
		static const TCHAR* Names[] = { TEXT("move"), TEXT("look"), TEXT("sprint"), TEXT("slide"), TEXT("prone"), TEXT("jump"), TEXT("aim_start"),
			TEXT("aim_stop"), TEXT("fire_start"), TEXT("fire"), TEXT("fire_release"), TEXT("reload"), TEXT("inspect"), TEXT("firemode"),
			TEXT("interact_start"), TEXT("interact_release"), TEXT("switch"), TEXT("slot1"), TEXT("slot2"),
			TEXT("melee"), TEXT("slot3"), TEXT("slot4"), TEXT("lethal_press"), TEXT("lethal_release"), TEXT("tactical_press"), TEXT("tactical_release"), TEXT("sprint_release") };
		return T < UE_ARRAY_COUNT(Names) ? Names[T] : TEXT("?");
	}

	// Procesador de teclas a nivel Slate (la "´" es una tecla
	// muerta en los teclados en español y no tiene FKey propia en Unreal).
	class FMW19RecordKeyProcessor : public IInputProcessor
	{
	public:
		explicit FMW19RecordKeyProcessor(TWeakObjectPtr<AMW19Character> InOwner) : Owner(InOwner) {}
		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			const uint32 Code = InKeyEvent.GetKeyCode();
			const uint32 Char = InKeyEvent.GetCharacter();
			if (CVarRecordKeyLearn.GetValueOnGameThread() != 0 && GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow, FString::Printf(TEXT("[TECLA] codigo=%u caracter=%u (%s) nombre=%s"),
					Code, Char, Char ? *FString::Chr((TCHAR)Char) : TEXT(""), *InKeyEvent.GetKey().ToString()));
			}
			const int32 Extra = CVarRecordKeyCode.GetValueOnGameThread();
			const bool bAcute = Char == 0x00B4 || InKeyEvent.GetKey().ToString().Contains(TEXT("´")) || (Extra > 0 && Code == (uint32)Extra);
			if (!bAcute || InKeyEvent.IsRepeat()) return false;
			if (AMW19Character* C = Owner.Get())
			{
				if (C->IsInputRecording()) C->StopInputRecording(); else C->StartInputRecording(FString());
				return true;
			}
			return false;
		}
	private:
		TWeakObjectPtr<AMW19Character> Owner;
	};

	AMW19Character* FindLocalCharacter(UWorld* World)
	{
		if (!World) return nullptr;
		if (APlayerController* PC = World->GetFirstPlayerController()) return Cast<AMW19Character>(PC->GetPawn());
		return nullptr;
	}
}

static FAutoConsoleCommandWithWorldAndArgs GRecordCommand(TEXT("cg_record"),
	TEXT("Graba el input: cg_record start [nombre] | cg_record stop. Archivo: Saved/Recordings/<nombre>.rec."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AMW19Character* C = FindLocalCharacter(World);
		if (!C || Args.Num() == 0) return;
		if (Args[0].Equals(TEXT("start"), ESearchCase::IgnoreCase)) C->StartInputRecording(Args.Num() > 1 ? Args[1] : FString());
		else if (Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase)) C->StopInputRecording();
	}));

static FAutoConsoleCommandWithWorldAndArgs GReplayCommand(TEXT("cg_replay"),
	TEXT("Repite una grabación de input: cg_replay <nombre>."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AMW19Character* C = FindLocalCharacter(World)) { if (Args.Num() > 0) C->StartInputReplay(Args[0]); }
	}));

void AMW19Character::SetupInputRecorder()
{
	if (!IsLocalHuman() || !GetWorld()) return;
	TWeakObjectPtr<AMW19Character> Weak(this);
	RecPreTickHandle = FWorldDelegates::OnWorldPreActorTick.AddLambda([Weak](UWorld* World, ELevelTick, float)
	{
		if (AMW19Character* C = Weak.Get()) { if (C->GetWorld() == World) C->TickInputRecorder(); }
	});
	if (FSlateApplication::IsInitialized())
	{
		RecKeyProcessor = MakeShared<FMW19RecordKeyProcessor>(Weak);
		FSlateApplication::Get().RegisterInputPreProcessor(RecKeyProcessor);
	}
}

void AMW19Character::ShutdownInputRecorder()
{
	if (bInputRecording) StopInputRecording();
	if (RecPreTickHandle.IsValid()) { FWorldDelegates::OnWorldPreActorTick.Remove(RecPreTickHandle); RecPreTickHandle.Reset(); }
	if (RecKeyProcessor.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(RecKeyProcessor);
	RecKeyProcessor.Reset();
}

AMW19Character::FMW19RecStart AMW19Character::CaptureRecStart() const
{
	FMW19RecStart S;
	S.Location = GetActorLocation();
	S.ControlRotation = GetControlRotation();
	S.Velocity = GetVelocity();
	S.Slot = ActiveWeaponSlot;
	S.Ammo = WeaponComponent ? WeaponComponent->GetAmmoInMagazine() : -1;
	S.Reserve = WeaponComponent ? WeaponComponent->GetReserveAmmo() : -1;
	S.bAimHeld = bAimHeld;
	return S;
}

void AMW19Character::ApplyRecStart(const FMW19RecStart& S)
{
	SetActorLocation(S.Location, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = GetController()) C->SetControlRotation(S.ControlRotation);
	if (UCharacterMovementComponent* M = GetCharacterMovement()) M->Velocity = S.Velocity;
	if (WeaponComponent && S.Ammo >= 0) WeaponComponent->SetAmmoState(S.Ammo, S.Reserve);
	FMath::RandInit(S.Seed);
	FMath::SRandInit(S.Seed);
	if (S.bAimHeld && !bAimHeld) { bInputReplayDispatching = true; Input_AimStart(); bInputReplayDispatching = false; }
}

void AMW19Character::StartInputRecording(const FString& InName)
{
	if (bInputRecording || IsInputReplayBusy()) return;
	RecName = InName.IsEmpty() ? FString::Printf(TEXT("sesion_%s"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))) : InName.ToLower();
	RecEvents.Reset();
	RecFrame = 0;
	RecStart = CaptureRecStart();
	RecStart.Seed = 1 + (int32)(FDateTime::Now().GetTicks() % 100000);
	FMath::RandInit(RecStart.Seed);
	FMath::SRandInit(RecStart.Seed);
	bInputRecording = true;
	UE_LOG(LogKeeper, Display, TEXT("[RECORD] empieza %s (paso fijo %d, %.1f fps)"), *RecName, FApp::UseFixedTimeStep() ? 1 : 0, FApp::UseFixedTimeStep() ? 1.0 / FApp::GetFixedDeltaTime() : 0.0);
	if (GEngine && !FApp::UseFixedTimeStep())
	{
		GEngine->AddOnScreenDebugMessage(9310, 6.f, FColor::Orange, TEXT("Ojo: el juego no tiene paso de tiempo fijo; la repeticion no va a ser exacta. Usa Scripts/tests/grabar_sesion.bat."));
	}
}

void AMW19Character::StopInputRecording()
{
	if (!bInputRecording) return;
	bInputRecording = false;
	FString Out;
	Out += TEXT("keeper-rec 2\n");		// 2: la mirada en grados (X derecha, Y arriba)
	Out += FString::Printf(TEXT("map %s\n"), *GetWorld()->GetMapName());
	Out += FString::Printf(TEXT("fixedstep %d %.6f\n"), FApp::UseFixedTimeStep() ? 1 : 0, FApp::GetFixedDeltaTime());
	Out += FString::Printf(TEXT("start %.4f %.4f %.4f %.5f %.5f %.5f %.4f %.4f %.4f %d %d %d %d %d\n"),
		RecStart.Location.X, RecStart.Location.Y, RecStart.Location.Z, RecStart.ControlRotation.Pitch, RecStart.ControlRotation.Yaw, RecStart.ControlRotation.Roll,
		RecStart.Velocity.X, RecStart.Velocity.Y, RecStart.Velocity.Z, RecStart.Slot, RecStart.Ammo, RecStart.Reserve, RecStart.Seed, RecStart.bAimHeld ? 1 : 0);
	for (const FMW19RecEvent& E : RecEvents)
	{
		Out += FString::Printf(TEXT("e %d %s %.6f %.6f\n"), E.Frame, RecInputName((uint8)E.Type), E.Value.X, E.Value.Y);
	}
	Out += FString::Printf(TEXT("end %d\n"), RecFrame);
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Recordings") / (RecName + TEXT(".rec"));
	const bool bOk = FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogKeeper, Display, TEXT("[RECORD] fin %s: %d cuadros, %d eventos -> %s (%s) pos final %s mira %s"), *RecName, RecFrame, RecEvents.Num(), *Path, bOk ? TEXT("ok") : TEXT("ERROR al guardar"), *GetActorLocation().ToString(), *GetControlRotation().ToString());
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9311, 8.f, bOk ? FColor::Green : FColor::Red, FString::Printf(TEXT("Grabacion guardada: %s (%d cuadros, %.1f s)"),
			*RecName, RecFrame, RecFrame * (FApp::UseFixedTimeStep() ? FApp::GetFixedDeltaTime() : 1.0 / 60.0)));
	}
}

void AMW19Character::RecordInputEvent(EMW19RecInput Type, const FVector2D& Value)
{
	if (!bInputRecording || bInputReplayDispatching) return;
	FMW19RecEvent E;
	E.Frame = RecFrame;
	E.Type = Type;
	E.Value = Value;
	RecEvents.Add(E);
}

bool AMW19Character::StartInputReplay(const FString& InName)
{
	if (bInputRecording || IsInputReplayBusy()) return false;
	const FString Name = InName.ToLower();
	const FString Candidates[] = {
		FPaths::ProjectDir() / TEXT("Scripts/tests/recordings") / (Name + TEXT(".rec")),
		FPaths::ProjectSavedDir() / TEXT("Recordings") / (Name + TEXT(".rec")) };
	TArray<FString> Lines;
	FString Used;
	for (const FString& P : Candidates)
	{
		if (FFileHelper::LoadFileToStringArray(Lines, *P) && Lines.Num() > 0) { Used = P; break; }
	}
	if (Used.IsEmpty())
	{
		UE_LOG(LogKeeper, Warning, TEXT("[REPLAY] no encontré la grabación %s"), *Name);
		return false;
	}
	ReplayEvents.Reset();
	ReplayLastFrame = 0;
	ReplayStart = FMW19RecStart();
	// Las viejas guardaban el ratón como llegaba al personaje: 1,68 grados por unidad, con el eje vertical al revés.
	const FVector2D LookToDeg = Lines[0].TrimStartAndEnd().EndsWith(TEXT(" 1")) ? FVector2D(1.68, -1.68) : FVector2D(1.0, 1.0);
	for (const FString& L : Lines)
	{
		TArray<FString> P;
		L.ParseIntoArrayWS(P);
		if (P.Num() == 0) continue;
		if (P[0] == TEXT("start") && P.Num() >= 15)
		{
			auto F = [&P](int32 i) { return FCString::Atof(*P[i]); };
			ReplayStart.Location = FVector(F(1), F(2), F(3));
			ReplayStart.ControlRotation = FRotator(F(4), F(5), F(6));
			ReplayStart.Velocity = FVector(F(7), F(8), F(9));
			ReplayStart.Slot = FCString::Atoi(*P[10]);
			ReplayStart.Ammo = FCString::Atoi(*P[11]);
			ReplayStart.Reserve = FCString::Atoi(*P[12]);
			ReplayStart.Seed = FCString::Atoi(*P[13]);
			ReplayStart.bAimHeld = FCString::Atoi(*P[14]) != 0;
		}
		else if (P[0] == TEXT("e") && P.Num() >= 5)
		{
			FMW19RecEvent E;
			E.Frame = FCString::Atoi(*P[1]);
			int32 T = INDEX_NONE;
			for (uint8 i = 0; i < (uint8)EMW19RecInput::Num; ++i) { if (P[2] == RecInputName(i)) { T = i; break; } }
			if (T == INDEX_NONE) continue;
			E.Type = (EMW19RecInput)T;
			E.Value = FVector2D(FCString::Atof(*P[3]), FCString::Atof(*P[4]));
			if (E.Type == EMW19RecInput::Look) E.Value *= LookToDeg;
			ReplayEvents.Add(E);
		}
		else if (P[0] == TEXT("end") && P.Num() >= 2)
		{
			ReplayLastFrame = FCString::Atoi(*P[1]);
		}
		else if (P[0] == TEXT("fixedstep") && P.Num() >= 2 && FCString::Atoi(*P[1]) == 0)
		{
			UE_LOG(LogKeeper, Warning, TEXT("[REPLAY] %s se grabó sin paso de tiempo fijo: la repetición no va a ser exacta."), *Name);
		}
	}
	ReplayName = Name;
	ReplayIndex = 0;
	ReplayFrame = 0;
	bReplaySwitchRequested = false;
	bInputReplayPending = true;
	UE_LOG(LogKeeper, Display, TEXT("[REPLAY] cargada %s: %d eventos, %d cuadros (%s)"), *Name, ReplayEvents.Num(), ReplayLastFrame, *Used);
	return true;
}

void AMW19Character::DispatchRecordedEvent(const FMW19RecEvent& E)
{
	bInputReplayDispatching = true;
	switch (E.Type)
	{
	case EMW19RecInput::Move: Input_Move(E.Value); break;
	case EMW19RecInput::Look: Input_Look(E.Value); break;
	case EMW19RecInput::SprintPressed: Input_SprintPressed(); break;
	case EMW19RecInput::SprintReleased: Input_SprintReleased(); break;
	case EMW19RecInput::SlideOrCrouch: Input_SlideOrCrouch(); break;
	case EMW19RecInput::Prone: Input_Prone(); break;
	case EMW19RecInput::JumpOrMantle: Input_JumpOrMantle(); break;
	case EMW19RecInput::AimStart: Input_AimStart(); break;
	case EMW19RecInput::AimStop: Input_AimStop(); break;
	case EMW19RecInput::FireStarted: Input_FireStarted(); break;
	case EMW19RecInput::Fire: Input_Fire(); break;
	case EMW19RecInput::FireReleased: Input_FireReleased(); break;
	case EMW19RecInput::Reload: Input_Reload(); break;
	case EMW19RecInput::Inspect: Input_Inspect(); break;
	case EMW19RecInput::ToggleFireMode: Input_ToggleFireMode(); break;
	case EMW19RecInput::InteractStarted: Input_InteractStarted(); break;
	case EMW19RecInput::InteractReleased: Input_InteractReleased(); break;
	case EMW19RecInput::SwitchWeapon: Input_SwitchWeapon(); break;
	case EMW19RecInput::Slot1: Input_WeaponSlot1(); break;
	case EMW19RecInput::Slot2: Input_WeaponSlot2(); break;
	case EMW19RecInput::Slot3: Input_WeaponSlot3(); break;
	case EMW19RecInput::Slot4: Input_WeaponSlot4(); break;
	case EMW19RecInput::Melee: Input_Melee(); break;
	case EMW19RecInput::LethalPressed: Input_LethalPressed(); break;
	case EMW19RecInput::LethalReleased: Input_LethalReleased(); break;
	case EMW19RecInput::TacticalPressed: Input_TacticalPressed(); break;
	case EMW19RecInput::TacticalReleased: Input_TacticalReleased(); break;
	}
	bInputReplayDispatching = false;
}

void AMW19Character::TickInputRecorder()
{
	if (bInputRecording)
	{
		++RecFrame;
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(9312, 0.f, FColor::Red, FString::Printf(TEXT("GRABANDO %s  %.1f s  (´ para terminar)"),
				*RecName, RecFrame * (FApp::UseFixedTimeStep() ? FApp::GetFixedDeltaTime() : 1.0 / 60.0)));
		}
	}
	if (bInputReplayPending)
	{
		// Primero el arma de la grabación (con su animación de cambio), después todo lo demás de una.
		if (ActiveWeaponSlot != ReplayStart.Slot)
		{
			if (!bReplaySwitchRequested && !bSwitchingWeapon) { bInputReplayDispatching = true; RequestSwitchWeapon(ReplayStart.Slot); bInputReplayDispatching = false; bReplaySwitchRequested = true; }
			return;
		}
		if (bSwitchingWeapon) return;
		ApplyRecStart(ReplayStart);
		bInputReplayPending = false;
		bInputReplayActive = true;
		ReplayFrame = 0;
		ReplayIndex = 0;
		UE_LOG(LogKeeper, Display, TEXT("[REPLAY] empieza %s"), *ReplayName);
	}
	if (bInputReplayActive)
	{
		++ReplayFrame;
		while (ReplayIndex < ReplayEvents.Num() && ReplayEvents[ReplayIndex].Frame <= ReplayFrame)
		{
			DispatchRecordedEvent(ReplayEvents[ReplayIndex]);
			++ReplayIndex;
		}
		if (ReplayFrame >= ReplayLastFrame)
		{
			bInputReplayActive = false;
			// Lo que quedó apretado al terminar la grabación se suelta (si no, el ADS o el gatillo seguirían).
			bInputReplayDispatching = true;
			if (bAimHeld) Input_AimStop();
			int32 LastFireStart = INDEX_NONE, LastFireRelease = INDEX_NONE;
			for (int32 i = 0; i < ReplayEvents.Num(); ++i)
			{
				if (ReplayEvents[i].Type == EMW19RecInput::FireStarted) LastFireStart = i;
				if (ReplayEvents[i].Type == EMW19RecInput::FireReleased) LastFireRelease = i;
			}
			if (LastFireStart > LastFireRelease) Input_FireReleased();
			if (UMW19MovementComponent* M = GetMW19Movement()) M->SetForwardInputValue(0.f);
			bInputReplayDispatching = false;
			UE_LOG(LogKeeper, Display, TEXT("[REPLAY] fin %s (%d cuadros) pos final %s mira %s"), *ReplayName, ReplayFrame, *GetActorLocation().ToString(), *GetControlRotation().ToString());
		}
	}
}
