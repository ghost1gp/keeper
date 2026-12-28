// MW19Keys.h
// Las acciones del juego y con qué tecla, botón del ratón o del mando se hacen. De esta tabla salen lo que lee el personaje
// (MW19CharacterInput.cpp), la página de controles de las opciones y las teclas de los carteles del HUD. Lo que cambia la persona queda en
// GameUserSettings.ini, [MW19.Teclas]. Las teclas de fábrica son las de MW19 en PC y en el mando (Docs/OPTIONS.md).
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class APlayerController;

/** El orden es el de la página de controles. */
enum class EMW19Key : uint8
{
	Forward, Back, Left, Right, Jump, Crouch, Prone, Sprint,
	Fire, Aim, Reload, FireMode, Inspect, Melee, Lethal, Tactical,
	NextWeapon, Weapon1, Weapon2, Weapon3, Weapon4,
	Use, Scoreboard, Num
};

namespace MW19Keys
{
	/** Cada acción tiene dos teclas y un botón del mando. */
	enum ESlot : int32 { SlotMain, SlotAlt, SlotPad, NumSlots };

	struct FDef
	{
		EMW19Key Id;
		const TCHAR* Key;			// en el .ini
		const TCHAR* Section;
		const TCHAR* Name;
		FKey Main, Alt, Pad;		// de fábrica
		const TCHAR* PadName;		// nombre en la página del mando (nulo: ahí no va)
	};
	TConstArrayView<FDef> All();

	/** En el mando, agacharse y tumbarse comparten botón (tocarlo o mantenerlo), igual que recargar y usar. */
	bool SharesPad(EMW19Key Id);
	FKey Get(EMW19Key Id, int32 Slot);
	/** La tecla se le saca a la acción que la tenía; en el mando se intercambian, así ninguna queda sin botón. */
	void Set(EMW19Key Id, int32 Slot, const FKey& Key);
	/** Las que no se pueden asignar: Esc, F3, la de la consola y el botón de menú del mando. */
	bool CanAssign(const FKey& Key, int32 Slot);
	void ResetKeyboard();

	/** Distribuciones del mando. La última es la que armó la persona. */
	TConstArrayView<const TCHAR*> PadLayouts();
	void SetPadLayout(int32 Layout);
	/** Cambia los botones de arriba por los gatillos. */
	void SetPadFlip(bool bFlip);

	/** Lee [MW19.Teclas]. Después van SetPadLayout y SetPadFlip, que salen de las opciones y dejan puestos los botones del mando. */
	void Load();

	/** bPad falso: solo el teclado y el ratón. */
	bool IsDown(const APlayerController& PC, EMW19Key Id, bool bPad = true);
	bool JustPressed(const APlayerController& PC, EMW19Key Id, bool bPad = true);

	/** Lo último que se usó es el mando: decide qué botones muestran los carteles. */
	bool UsingPad();
	void SetUsingPad(bool bPad);
	/** Tecla de una acción para un cartel, según lo que se está usando. */
	FString Label(EMW19Key Id);
	/** Nombre corto en mayúsculas ("ESPACIO", "RATÓN 5", "LB"). */
	FString KeyLabel(const FKey& Key);
}
