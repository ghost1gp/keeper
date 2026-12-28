// MW19Keys.cpp
#include "MW19Keys.h"
#include "GameFramework/InputSettings.h"
#include "MW19Options.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/ScopeExit.h"

namespace MW19Keys
{
	static constexpr int32 NumKeys = static_cast<int32>(EMW19Key::Num);
	static const TCHAR* KeySection = TEXT("MW19.Teclas");

	TConstArrayView<FDef> All()
	{
		static const TCHAR* Move = TEXT("MOVIMIENTO"), * Fight = TEXT("COMBATE"), * Guns = TEXT("ARMAS"), * Other = TEXT("INTERFAZ");
		static const FKey No;
		static const FDef T[NumKeys] = {
			{ EMW19Key::Forward, TEXT("Avanzar"), Move, TEXT("Avanzar"), EKeys::W, No, No, nullptr },
			{ EMW19Key::Back, TEXT("Retroceder"), Move, TEXT("Retroceder"), EKeys::S, No, No, nullptr },
			{ EMW19Key::Left, TEXT("Izquierda"), Move, TEXT("Moverse a la izquierda"), EKeys::A, No, No, nullptr },
			{ EMW19Key::Right, TEXT("Derecha"), Move, TEXT("Moverse a la derecha"), EKeys::D, No, No, nullptr },
			{ EMW19Key::Jump, TEXT("Saltar"), Move, TEXT("Saltar, trepar o pararse"), EKeys::SpaceBar, No, EKeys::Gamepad_FaceButton_Bottom, TEXT("Saltar, trepar o pararse") },
			{ EMW19Key::Crouch, TEXT("Agacharse"), Move, TEXT("Agacharse o deslizarse"), EKeys::C, No, EKeys::Gamepad_FaceButton_Right, TEXT("Agacharse (mantener: cuerpo a tierra)") },
			{ EMW19Key::Prone, TEXT("CuerpoATierra"), Move, TEXT("Cuerpo a tierra"), EKeys::Z, EKeys::LeftControl, No, nullptr },
			{ EMW19Key::Sprint, TEXT("Correr"), Move, TEXT("Correr"), EKeys::LeftShift, No, EKeys::Gamepad_LeftThumbstick, TEXT("Correr") },
			{ EMW19Key::Fire, TEXT("Disparar"), Fight, TEXT("Disparar"), EKeys::LeftMouseButton, No, EKeys::Gamepad_RightTrigger, TEXT("Disparar") },
			{ EMW19Key::Aim, TEXT("Apuntar"), Fight, TEXT("Apuntar con la mira"), EKeys::RightMouseButton, No, EKeys::Gamepad_LeftTrigger, TEXT("Apuntar con la mira") },
			{ EMW19Key::Reload, TEXT("Recargar"), Fight, TEXT("Recargar"), EKeys::R, No, EKeys::Gamepad_FaceButton_Left, TEXT("Recargar (mantener: usar)") },
			{ EMW19Key::FireMode, TEXT("ModoDeDisparo"), Fight, TEXT("Cambiar el modo de disparo"), EKeys::B, No, EKeys::Gamepad_DPad_Left, TEXT("Cambiar el modo de disparo") },
			{ EMW19Key::Inspect, TEXT("Inspeccionar"), Fight, TEXT("Inspeccionar el arma"), EKeys::I, No, EKeys::Gamepad_DPad_Up, TEXT("Inspeccionar el arma") },
			{ EMW19Key::Melee, TEXT("CuerpoACuerpo"), Fight, TEXT("Cuerpo a cuerpo"), EKeys::E, EKeys::ThumbMouseButton2, EKeys::Gamepad_RightThumbstick, TEXT("Cuerpo a cuerpo") },
			{ EMW19Key::Lethal, TEXT("Letal"), Fight, TEXT("Equipo letal"), EKeys::G, EKeys::MiddleMouseButton, EKeys::Gamepad_RightShoulder, TEXT("Equipo letal") },
			{ EMW19Key::Tactical, TEXT("Tactica"), Fight, TEXT("Equipo táctico"), EKeys::Q, No, EKeys::Gamepad_LeftShoulder, TEXT("Equipo táctico") },
			{ EMW19Key::NextWeapon, TEXT("CambiarArma"), Guns, TEXT("Cambiar de arma"), EKeys::MouseScrollUp, EKeys::MouseScrollDown, EKeys::Gamepad_FaceButton_Top, TEXT("Cambiar de arma") },
			{ EMW19Key::Weapon1, TEXT("Arma1"), Guns, TEXT("Arma principal"), EKeys::One, No, No, nullptr },
			{ EMW19Key::Weapon2, TEXT("Arma2"), Guns, TEXT("Arma secundaria"), EKeys::Two, No, No, nullptr },
			{ EMW19Key::Weapon3, TEXT("Arma3"), Guns, TEXT("Cuchillo"), EKeys::Three, No, EKeys::Gamepad_DPad_Right, TEXT("Cuchillo") },
			{ EMW19Key::Weapon4, TEXT("Arma4"), Guns, TEXT("Puños"), EKeys::Four, No, EKeys::Gamepad_DPad_Down, TEXT("Puños") },
			{ EMW19Key::Use, TEXT("Usar"), Other, TEXT("Usar o recoger (mantener)"), EKeys::F, No, No, nullptr },
			{ EMW19Key::Scoreboard, TEXT("Puntuacion"), Other, TEXT("Tabla de puntuación"), EKeys::Tab, No, EKeys::Gamepad_Special_Left, TEXT("Tabla de puntuación") },
		};
		return T;
	}

	static FKey Bound[NumKeys][NumSlots];
	static FKey OwnPad[NumKeys];		// los que armó la persona ("Personalizada"), aunque esté usando otra distribución
	static bool bPadFlip = false, bPadInUse = false;

	static const FDef& Def(EMW19Key Id) { return All()[static_cast<int32>(Id)]; }

	/** El que manda en el mando: a él le corresponde el botón. */
	static EMW19Key PadOwner(EMW19Key Id) { return Id == EMW19Key::Prone ? EMW19Key::Crouch : Id == EMW19Key::Use ? EMW19Key::Reload : Id; }
	bool SharesPad(EMW19Key Id) { return PadOwner(Id) != Id; }

	static FKey Flipped(const FKey& K)
	{
		if (!bPadFlip) return K;
		if (K == EKeys::Gamepad_LeftShoulder) return EKeys::Gamepad_LeftTrigger;
		if (K == EKeys::Gamepad_LeftTrigger) return EKeys::Gamepad_LeftShoulder;
		if (K == EKeys::Gamepad_RightShoulder) return EKeys::Gamepad_RightTrigger;
		if (K == EKeys::Gamepad_RightTrigger) return EKeys::Gamepad_RightShoulder;
		return K;
	}

	FKey Get(EMW19Key Id, int32 Slot)
	{
		if (Slot != SlotPad) return Bound[static_cast<int32>(Id)][Slot];
		return Flipped(Bound[static_cast<int32>(PadOwner(Id))][SlotPad]);
	}

	static void Save()
	{
		for (const FDef& D : All())
		{
			const int32 i = static_cast<int32>(D.Id);
			GConfig->SetString(KeySection, D.Key, *FString::Printf(TEXT("%s|%s|%s"), *Bound[i][SlotMain].ToString(), *Bound[i][SlotAlt].ToString(), *OwnPad[i].ToString()), GGameUserSettingsIni);
		}
	}

	bool CanAssign(const FKey& Key, int32 Slot)
	{
		if (!Key.IsValid() || Key.IsAxis1D() || Key.IsAxis2D() || Key.IsGamepadKey() != (Slot == SlotPad)) return false;
		for (const FKey& Fixed : { EKeys::Escape, EKeys::F3, EKeys::Gamepad_Special_Right }) if (Key == Fixed) return false;
		return !GetDefault<UInputSettings>()->ConsoleKeys.Contains(Key);
	}

	void Set(EMW19Key Id, int32 Slot, const FKey& InKey)
	{
		const bool bPad = Slot == SlotPad;
		FKey& Mine = Bound[static_cast<int32>(bPad ? PadOwner(Id) : Id)][Slot];
		const FKey Key = bPad ? Flipped(InKey) : InKey, Before = Mine;
		if (Key.IsValid())
		{
			for (int32 i = 0; i < NumKeys; ++i)
				for (int32 s = bPad ? SlotPad : SlotMain; s <= (bPad ? SlotPad : SlotAlt); ++s)
					if (Bound[i][s] == Key) Bound[i][s] = bPad ? Before : FKey();
		}
		Mine = Key;
		if (bPad)		// ya no es ninguna de fábrica
		{
			for (int32 i = 0; i < NumKeys; ++i) OwnPad[i] = Bound[i][SlotPad];
			MW19Options::Set(EMW19Opt::PadLayout, static_cast<float>(PadLayouts().Num() - 1));
		}
		Save();
	}

	void ResetKeyboard()
	{
		for (const FDef& D : All())
		{
			Bound[static_cast<int32>(D.Id)][SlotMain] = D.Main;
			Bound[static_cast<int32>(D.Id)][SlotAlt] = D.Alt;
		}
		Save();
	}

	TConstArrayView<const TCHAR*> PadLayouts()
	{
		// Las de MW19 que cambian botones; las demás solo se distinguen en cosas que keeper no tiene.
		static const TCHAR* const Names[] = { TEXT("Predeterminada"), TEXT("Táctica"), TEXT("Salto en LB"), TEXT("Salto en LB táctica"), TEXT("Golpear y moverse"), TEXT("Zurda"), TEXT("Personalizada") };
		return Names;
	}

	void SetPadLayout(int32 Layout)
	{
		if (Layout >= PadLayouts().Num() - 1)
		{
			for (int32 i = 0; i < NumKeys; ++i) Bound[i][SlotPad] = OwnPad[i];
			return;
		}
		enum { Tactical = 1, Bumper, BumperTactical, StickMove, Lefty };
		for (const FDef& D : All()) Bound[static_cast<int32>(D.Id)][SlotPad] = D.Pad;
		auto Put = [](EMW19Key Id, const FKey& K) { Bound[static_cast<int32>(Id)][SlotPad] = K; };
		if (Layout == Tactical || Layout == BumperTactical)
		{
			Put(EMW19Key::Melee, EKeys::Gamepad_FaceButton_Right);
			Put(EMW19Key::Crouch, EKeys::Gamepad_RightThumbstick);
		}
		if (Layout == Bumper || Layout == BumperTactical)
		{
			Put(EMW19Key::Jump, EKeys::Gamepad_LeftShoulder);
			Put(EMW19Key::Tactical, EKeys::Gamepad_FaceButton_Bottom);
		}
		if (Layout == StickMove)
		{
			Put(EMW19Key::Jump, EKeys::Gamepad_RightThumbstick);
			Put(EMW19Key::Melee, EKeys::Gamepad_FaceButton_Bottom);
		}
		if (Layout == Lefty)
		{
			Put(EMW19Key::Fire, EKeys::Gamepad_LeftTrigger);
			Put(EMW19Key::Aim, EKeys::Gamepad_RightTrigger);
			Put(EMW19Key::Lethal, EKeys::Gamepad_LeftShoulder);
			Put(EMW19Key::Tactical, EKeys::Gamepad_RightShoulder);
			Put(EMW19Key::Sprint, EKeys::Gamepad_RightThumbstick);
			Put(EMW19Key::Melee, EKeys::Gamepad_LeftThumbstick);
		}
	}

	void SetPadFlip(bool bFlip) { bPadFlip = bFlip; }

	void Load()
	{
		// La consola también abre con la tecla "¿" del teclado latinoamericano (en el de España, "¡"): Windows las nombra por su carácter.
		UInputSettings* Engine = GetMutableDefault<UInputSettings>();
		Engine->ConsoleKeys.AddUnique(FKey(TEXT("¿")));
		Engine->ConsoleKeys.AddUnique(FKey(TEXT("¡")));
		for (const FDef& D : All())
		{
			FKey K[NumSlots] = { D.Main, D.Alt, D.Pad };
			ON_SCOPE_EXIT
			{
				const int32 i = static_cast<int32>(D.Id);
				Bound[i][SlotMain] = K[SlotMain];
				Bound[i][SlotAlt] = K[SlotAlt];
				OwnPad[i] = K[SlotPad];
			};
			FString Line;
			TArray<FString> P;
			if (!GConfig->GetString(KeySection, D.Key, Line, GGameUserSettingsIni) || Line.ParseIntoArray(P, TEXT("|"), false) != NumSlots) continue;
			for (int32 s = 0; s < NumSlots; ++s)
			{
				const FKey Read(*P[s]);
				K[s] = CanAssign(Read, s) ? Read : FKey();
			}
		}
	}

	bool IsDown(const APlayerController& PC, EMW19Key Id, bool bPad)
	{
		for (int32 s = 0; s < (bPad ? SlotPad + 1 : SlotPad); ++s) if (const FKey K = Get(Id, s); K.IsValid() && PC.IsInputKeyDown(K)) return true;
		return false;
	}

	bool JustPressed(const APlayerController& PC, EMW19Key Id, bool bPad)
	{
		for (int32 s = 0; s < (bPad ? SlotPad + 1 : SlotPad); ++s) if (const FKey K = Get(Id, s); K.IsValid() && PC.WasInputKeyJustPressed(K)) return true;
		return false;
	}

	bool UsingPad() { return bPadInUse; }
	void SetUsingPad(bool bPad) { bPadInUse = bPad; }

	FString Label(EMW19Key Id)
	{
		if (bPadInUse) return KeyLabel(Get(Id, SlotPad));
		const FKey Main = Get(Id, SlotMain);
		return KeyLabel(Main.IsValid() ? Main : Get(Id, SlotAlt));
	}

	FString KeyLabel(const FKey& Key)
	{
		static const TMap<FKey, const TCHAR*> Names = {
			{ EKeys::LeftMouseButton, TEXT("CLIC IZQ.") }, { EKeys::RightMouseButton, TEXT("CLIC DER.") }, { EKeys::MiddleMouseButton, TEXT("RUEDA") }, { EKeys::ThumbMouseButton, TEXT("RATÓN 4") },
			{ EKeys::ThumbMouseButton2, TEXT("RATÓN 5") }, { EKeys::MouseScrollUp, TEXT("RUEDA ARRIBA") }, { EKeys::MouseScrollDown, TEXT("RUEDA ABAJO") },
			{ EKeys::SpaceBar, TEXT("ESPACIO") }, { EKeys::LeftShift, TEXT("MAYÚS") }, { EKeys::RightShift, TEXT("MAYÚS DER.") }, { EKeys::LeftControl, TEXT("CTRL") }, { EKeys::RightControl, TEXT("CTRL DER.") },
			{ EKeys::LeftAlt, TEXT("ALT") }, { EKeys::RightAlt, TEXT("ALT GR") }, { EKeys::Enter, TEXT("ENTER") }, { EKeys::Escape, TEXT("ESC") }, { EKeys::Tab, TEXT("TAB") }, { EKeys::CapsLock, TEXT("BLOQ MAYÚS") },
			{ EKeys::BackSpace, TEXT("RETROCESO") }, { EKeys::Delete, TEXT("SUPR") }, { EKeys::Insert, TEXT("INSERT") }, { EKeys::Home, TEXT("INICIO") }, { EKeys::End, TEXT("FIN") }, { EKeys::PageUp, TEXT("RE PÁG") }, { EKeys::PageDown, TEXT("AV PÁG") },
			{ EKeys::Up, TEXT("ARRIBA") }, { EKeys::Down, TEXT("ABAJO") }, { EKeys::Left, TEXT("IZQUIERDA") }, { EKeys::Right, TEXT("DERECHA") },
			{ EKeys::One, TEXT("1") }, { EKeys::Two, TEXT("2") }, { EKeys::Three, TEXT("3") }, { EKeys::Four, TEXT("4") }, { EKeys::Five, TEXT("5") }, { EKeys::Six, TEXT("6") }, { EKeys::Seven, TEXT("7") }, { EKeys::Eight, TEXT("8") }, { EKeys::Nine, TEXT("9") }, { EKeys::Zero, TEXT("0") },
			{ EKeys::NumPadZero, TEXT("NUM 0") }, { EKeys::NumPadOne, TEXT("NUM 1") }, { EKeys::NumPadTwo, TEXT("NUM 2") }, { EKeys::NumPadThree, TEXT("NUM 3") }, { EKeys::NumPadFour, TEXT("NUM 4") }, { EKeys::NumPadFive, TEXT("NUM 5") },
			{ EKeys::NumPadSix, TEXT("NUM 6") }, { EKeys::NumPadSeven, TEXT("NUM 7") }, { EKeys::NumPadEight, TEXT("NUM 8") }, { EKeys::NumPadNine, TEXT("NUM 9") }, { EKeys::Add, TEXT("NUM +") }, { EKeys::Subtract, TEXT("NUM -") }, { EKeys::Multiply, TEXT("NUM *") }, { EKeys::Divide, TEXT("NUM /") }, { EKeys::Decimal, TEXT("NUM .") },
			{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") }, { EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
			{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") }, { EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") },
			{ EKeys::Gamepad_LeftThumbstick, TEXT("L3") }, { EKeys::Gamepad_RightThumbstick, TEXT("R3") }, { EKeys::Gamepad_Special_Left, TEXT("VISTA") }, { EKeys::Gamepad_Special_Right, TEXT("MENÚ") },
			{ EKeys::Gamepad_DPad_Up, TEXT("CRUCETA ARRIBA") }, { EKeys::Gamepad_DPad_Down, TEXT("CRUCETA ABAJO") }, { EKeys::Gamepad_DPad_Left, TEXT("CRUCETA IZQ.") }, { EKeys::Gamepad_DPad_Right, TEXT("CRUCETA DER.") } };
		if (!Key.IsValid()) return TEXT("-");
		if (const TCHAR* const* N = Names.Find(Key)) return *N;
		return Key.GetDisplayName(false).ToUpper().ToString();
	}
}
