// MW19MenuInput.cpp
#include "MW19MenuInput.h"
#include "MW19Keys.h"
#include "MW19ViewportClient.h"
#include "Engine/Console.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/StrongObjectPtr.h"

namespace MW19MenuRead
{
	/** Al mantener una flecha: espera antes de repetir y cada cuánto. */
	static constexpr float RepeatWait = 0.35f, RepeatEvery = 0.08f;

	/** Escape cierra la prueba dentro del editor: F3 hace lo mismo que Escape en todos los menús. */
	static const TArray<FKey>& KeysOf(EMW19MenuKey K)
	{
		static const TArray<FKey> T[] = {
			{ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom },
			{ EKeys::Escape, EKeys::F3, EKeys::BackSpace, EKeys::RightMouseButton, EKeys::Gamepad_FaceButton_Right },
			{ EKeys::G, EKeys::Gamepad_FaceButton_Top },
			{ EKeys::Delete, EKeys::X, EKeys::Gamepad_FaceButton_Left },
			{ EKeys::C, EKeys::Gamepad_Special_Left },
			{ EKeys::T, EKeys::Gamepad_RightThumbstick },
			{ EKeys::R, EKeys::Gamepad_FaceButton_Top },
			{ EKeys::V, EKeys::Gamepad_FaceButton_Top },
			{ EKeys::I, EKeys::Gamepad_LeftThumbstick },
			{ EKeys::F, EKeys::Gamepad_FaceButton_Left } };
		static_assert(UE_ARRAY_COUNT(T) == static_cast<int32>(EMW19MenuKey::Num));
		return T[static_cast<int32>(K)];
	}

	/** Puntero de prueba (cg_menuMouse), en px a 1080p: hace de ratón en las capturas. */
	struct FPointer { bool bOn = false, bClick = false; FVector2D At = FVector2D::ZeroVector, Speed = FVector2D::ZeroVector; };
	static FPointer Pointer;

	static FAutoConsoleCommand GMenuMouseCommand(TEXT("cg_menuMouse"), TEXT("Prueba: maneja el puntero de los menús (px a 1080p). cg_menuMouse <x> <y> [clic] ; cg_menuMouse clic ; cg_menuMouse arrastrar <dx> <dy> (px por segundo; 0 0 suelta) ; sin nada vuelve el ratón de verdad."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
	{
		if (A.Num() == 0) { Pointer = FPointer(); return; }
		Pointer.bOn = true;
		if (A[0] == TEXT("clic")) { Pointer.bClick = true; return; }
		const bool bDrag = A[0] == TEXT("arrastrar");
		const FVector2D V(A.Num() > (bDrag ? 1 : 0) ? FCString::Atof(*A[bDrag ? 1 : 0]) : 0.f, A.Num() > (bDrag ? 2 : 1) ? FCString::Atof(*A[bDrag ? 2 : 1]) : 0.f);
		if (bDrag) { Pointer.bClick = Pointer.Speed.IsZero() && !V.IsZero(); Pointer.Speed = V; }
		else { Pointer.At = V; Pointer.bClick = A.Last() == TEXT("clic"); }
	}));
	static FAutoConsoleCommand GMenuTypeCommand(TEXT("cg_menuType"), TEXT("Prueba: escribe en el renglón abierto de un menú."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { for (const TCHAR L : FString::Join(A, TEXT(" "))) MW19Text::Type(L); }));
}

int32 FMW19MenuInput::FRepeat::Step(int32 Want, bool bNew, float DeltaTime)
{
	if (Want == 0) { *this = FRepeat(); return 0; }
	if (bNew || Want != Dir) { Dir = Want; Time = 0.f; Next = MW19MenuRead::RepeatWait; return Want; }
	Time += DeltaTime;
	if (Time < Next) return 0;
	Next = FMath::Max(Next + MW19MenuRead::RepeatEvery, Time);
	return Want;
}

bool FMW19MenuInput::Pressed(const APlayerController& PC, EMW19MenuKey Key)
{
	return MW19MenuRead::KeysOf(Key).ContainsByPredicate([&PC](const FKey& K) { return PC.WasInputKeyJustPressed(K); });
}

FString FMW19MenuInput::Label(EMW19MenuKey Key)
{
	const TArray<FKey>& K = MW19MenuRead::KeysOf(Key);
	return MW19Keys::KeyLabel(MW19Keys::UsingPad() ? K.Last() : K[0]);
}

FString FMW19MenuInput::TabLabel(int32 Dir)
{
	return MW19Keys::UsingPad() ? (Dir < 0 ? TEXT("LB") : TEXT("RB")) : (Dir < 0 ? TEXT("Q") : TEXT("E"));
}

void FMW19MenuInput::SetMenuMode(APlayerController& PC, bool bMenu)
{
	PC.bShowMouseCursor = bMenu && !MW19Keys::UsingPad();
	if (bMenu) { FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); PC.SetInputMode(M); }
	else PC.SetInputMode(FInputModeGameOnly());
}

void FMW19MenuInput::Read(APlayerController& PC, float DeltaTime, bool bTyping)
{
	using namespace MW19MenuRead;
	auto Hit = [&PC](std::initializer_list<FKey> Keys) { for (const FKey& K : Keys) if (PC.WasInputKeyJustPressed(K)) return true; return false; };
	auto Down = [&PC](std::initializer_list<FKey> Keys) { for (const FKey& K : Keys) if (PC.IsInputKeyDown(K)) return true; return false; };

	// ---- Ratón ----
	int32 VX = 0, VY = 0;
	PC.GetViewportSize(VX, VY);
	const FVector2D Before = Mouse;
	bClick = bDown = false;
	if (Pointer.bOn)
	{
		Pointer.At += Pointer.Speed * DeltaTime;
		Mouse = Pointer.At;
		bClick = Pointer.bClick;
		bDown = bClick || !Pointer.Speed.IsZero();
		Pointer.bClick = false;
	}
	else
	{
		float X = 0.f, Y = 0.f;
		Mouse = VY > 0 && PC.GetMousePosition(X, Y) ? FVector2D(X, Y) * (1080.0 / VY) : FVector2D(-1.0, -1.0);
		if (Mouse.X >= 0.0) { bClick = Hit({ EKeys::LeftMouseButton }); bDown = Down({ EKeys::LeftMouseButton }); }
	}
	const bool bBoth = bPlaced && Before.X >= 0.0 && Mouse.X >= 0.0;
	Drag = bBoth ? Mouse - Before : FVector2D::ZeroVector;
	bMoved = bBoth && Drag.SizeSquared() > 0.5;
	bPlaced = true;
	// Con el mando el puntero se esconde; vuelve al mover el ratón.
	if (bMoved && !Pointer.bOn) MW19Keys::SetUsingPad(false);
	const bool bCursor = !MW19Keys::UsingPad();
	if (PC.bShowMouseCursor != bCursor) PC.bShowMouseCursor = bCursor;

	// ---- Flechas ----
	const FVector2D Stick = PC.PlayerInput ? FVector2D(PC.PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftX), -PC.PlayerInput->GetRawKeyValue(EKeys::Gamepad_LeftY)) : FVector2D::ZeroVector;
	auto Lean = [](double V, double Other, int32 Was) { return FMath::Abs(V) > (Was ? 0.35 : 0.5) && FMath::Abs(V) >= FMath::Abs(Other) ? (V > 0.0 ? 1 : -1) : 0; };
	StickX = Lean(Stick.X, Stick.Y, StickX);
	StickY = Lean(Stick.Y, Stick.X, StickY);
	const TArray<FKey> Way[4] = { { EKeys::Left, EKeys::Gamepad_DPad_Left }, { EKeys::Right, EKeys::Gamepad_DPad_Right }, { EKeys::Up, EKeys::Gamepad_DPad_Up }, { EKeys::Down, EKeys::Gamepad_DPad_Down } };
	const FKey Letters[4] = { EKeys::A, EKeys::D, EKeys::W, EKeys::S };
	bool bNew[4], bHold[4];
	for (int32 i = 0; i < 4; ++i)
	{
		bNew[i] = !bTyping && PC.WasInputKeyJustPressed(Letters[i]);
		bHold[i] = !bTyping && PC.IsInputKeyDown(Letters[i]);
		for (const FKey& K : Way[i]) { bNew[i] |= PC.WasInputKeyJustPressed(K); bHold[i] |= PC.IsInputKeyDown(K); }
		bHold[i] |= bNew[i];
	}
	const int32 WantX = StickX ? StickX : (bHold[1] ? 1 : 0) - (bHold[0] ? 1 : 0), WantY = StickY ? StickY : (bHold[3] ? 1 : 0) - (bHold[2] ? 1 : 0);
	DX = RepeatX.Step(WantX, bNew[0] || bNew[1], DeltaTime);
	DY = RepeatY.Step(WantY, bNew[2] || bNew[3], DeltaTime);
	HeldX = RepeatX.Time;

	// ---- Lo demás ----
	Wheel = (Hit({ EKeys::MouseScrollUp }) ? 1 : 0) - (Hit({ EKeys::MouseScrollDown }) ? 1 : 0);
	Tab = (Hit({ EKeys::Gamepad_RightShoulder }) || (!bTyping && Hit({ EKeys::E })) ? 1 : 0) - (Hit({ EKeys::Gamepad_LeftShoulder }) || (!bTyping && Hit({ EKeys::Q })) ? 1 : 0);
	bAccept = bTyping ? Hit({ EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom }) : Pressed(PC, EMW19MenuKey::Accept);
	bBack = bTyping ? Hit({ EKeys::Escape, EKeys::F3, EKeys::Gamepad_FaceButton_Right }) : Pressed(PC, EMW19MenuKey::Back);
}

const FMW19MenuHit* FMW19MenuInput::Over(const TArray<FMW19MenuHit>& Hits) const
{
	if (Mouse.X < 0.0) return nullptr;
	for (int32 i = Hits.Num() - 1; i >= 0; --i) if (Hits[i].Rect.IsInside(Mouse)) return &Hits[i];
	return nullptr;
}

// ---------------- Sonidos ----------------
void MW19MenuSound::Play(const UWorld* World, EMW19MenuSound Sound)
{
	// Cuál es cada uno y a qué volumen: por correlación con la pista de 2026-12-26 22-41-39 (142-150 s). Los de Tab, Back, Deny y Adjust no salen en
	// ese tramo: su volumen es estimado, parejo con los otros.
	struct FEntry { const TCHAR* Name; int32 Variants; float Volume; };
	static const FEntry T[] = {
		{ TEXT("iw8_general_updownmovement6_v1_subtle"), 0, 0.26f }, { TEXT("iw8_mainmenu_adjust_a_v1"), 0, 0.27f }, { TEXT("iw8_mpmenu_tabsmove%d_v1"), 6, 0.35f },
		{ TEXT("iw8_general_select_v1"), 0, 0.385f }, { TEXT("iw8_general_purchase_confirm_v1"), 0, 0.4f }, { TEXT("iw8_mainmenu_backoutsound_v1"), 0, 0.35f },
		{ TEXT("iw8_mainmenu_deny_v1"), 0, 0.35f }, { TEXT("iw8_mainmenu_adjust_screen_deny_v1"), 0, 0.27f } };
	static_assert(UE_ARRAY_COUNT(T) == static_cast<int32>(EMW19MenuSound::Num));
	static TMap<FString, TStrongObjectPtr<USoundBase>> Cache;
	const FEntry& E = T[static_cast<int32>(Sound)];
	const FString Name = E.Variants ? FString(E.Name).Replace(TEXT("%d"), *FString::FromInt(1 + FMath::RandHelper(E.Variants))) : FString(E.Name);
	TStrongObjectPtr<USoundBase>& S = Cache.FindOrAdd(Name);
	if (!S.IsValid()) S.Reset(LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/_main/audio/ui/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (S.IsValid() && World) UGameplayStatics::PlaySound2D(World, S.Get(), E.Volume);
}

// ---------------- Texto ----------------
namespace MW19Text
{
	static FString Line;
	static int32 Max = 0;
	static bool bOpen = false, bNumbers = false, bFresh = false;

	void Open(const FString& Start, int32 MaxLength, bool bNumber) { Line = Start; Max = MaxLength; bNumbers = bNumber; bOpen = true; bFresh = bNumber; }
	void Close() { bOpen = false; }
	bool IsOpen() { return bOpen; }
	const FString& Get() { return Line; }
	bool IsFresh() { return bFresh; }

	bool Type(TCHAR L)
	{
		if (!bOpen) return false;
		if (L == 8) { if (bFresh) Line.Reset(); else Line.LeftChopInline(1); bFresh = false; return true; }
		if (L < 32 || L == 127) return true;
		if (bNumbers)
		{
			if (L == TEXT('.')) L = TEXT(',');
			if (!FChar::IsDigit(L) && !(L == TEXT(',') && (bFresh || !Line.Contains(TEXT(","))))) return true;
		}
		if (bFresh) { Line.Reset(); bFresh = false; }
		if (Line.Len() < Max) Line.AppendChar(L);
		return true;
	}
}

// En las pruebas automáticas las teclas las pone la prueba: un clic de verdad al aparecer la ventana le sacaba una bala al cargador (2026-12-28).
static bool IsScriptedRun()
{
	static const bool bScripted = FString(FCommandLine::Get()).Contains(TEXT("cg_autoTest"));
	return bScripted;
}

bool UMW19ViewportClient::InputKey(const FInputKeyEventArgs& Args)
{
	return IsScriptedRun() || Super::InputKey(Args);
}

bool UMW19ViewportClient::InputAxis(FViewport* InViewport, const FInputDeviceId Device, const FKey Key, const float Delta, const float DeltaTime, const int32 NumSamples, const bool bGamepad)
{
	return IsScriptedRun() || Super::InputAxis(InViewport, Device, Key, Delta, DeltaTime, NumSamples, bGamepad);
}

bool UMW19ViewportClient::InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character)
{
	if (MW19Text::IsOpen() && !(ViewportConsole && ViewportConsole->ConsoleActive())) return MW19Text::Type(Character);
	return Super::InputChar(InViewport, ControllerId, Character);
}
