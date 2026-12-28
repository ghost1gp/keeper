// MW19OptionsPage.h
// La página de opciones, la misma en la pausa y en el menú: pestañas, una lista con lo que se puede cambiar (MW19Options), las teclas y los
// botones (MW19Keys) y el perfil, y a la derecha qué hace cada cosa. Medidas: Docs/OPTIONS.md.
#pragma once

#include "CoreMinimal.h"
#include "MW19MenuInput.h"
#include "MW19Options.h"

struct FMW19MenuPaint;

class FMW19OptionsPage
{
public:
	void Open() { SelectTab(Tab); }
	/** Falso: la persona salió de la página (lo cambiado ya está guardado). */
	bool Tick(const FMW19MenuInput& In, APlayerController& PC, float DeltaTime);
	void Draw(const FMW19MenuPaint& Base, float ScreenW) const;
	/** Se está escribiendo, o esperando la tecla que se va a asignar: lo demás del menú no escucha. */
	bool WantsRawKeys() const { return bCapture || MW19Text::IsOpen(); }

private:
	enum class ERow : uint8 { Section, Option, Key, PadKey, Name, Card };
	enum EHit : uint8 { HitTab, HitRow, HitLess, HitMore, HitBar, HitNumber, HitSlot, HitButton, HitDialog };
	enum EButton : int32 { ButtonBack, ButtonAccept, ButtonClear, ButtonReset };
	/** Y: desde el principio de la lista. */
	struct FRow { ERow Kind; int32 Id; const TCHAR* Name; float Y; float H; };

	void SelectTab(EMW19OptTab InTab);
	void SetFocus(int32 Row, bool bShow);
	void MoveFocus(int32 Dir);
	void Accept(APlayerController& PC, bool bWrap = true);
	void Step(APlayerController& PC, int32 Dir, float Big);
	void Clear(APlayerController& PC);
	void TickCapture(APlayerController& PC);
	void EndTyping(APlayerController& PC, bool bKeep);
	void DragBar(float MouseX);
	void Say(const FString& Text) { Notice = Text; NoticeTime = 4.f; }

	const FRow* Row() const { return Rows.IsValidIndex(Focus) ? &Rows[Focus] : nullptr; }
	/** La opción de la fila; Num si la fila es otra cosa. */
	EMW19Opt OptOf(const FRow* R) const { return R && R->Kind == ERow::Option ? static_cast<EMW19Opt>(R->Id) : EMW19Opt::Num; }
	/** El valor que se ve: el elegido y todavía sin aplicar, o el que vale. */
	float Shown(EMW19Opt O) const { return O == PendingOpt ? Pending : MW19Options::Get(O); }
	bool IsVideoAsk() const { return MW19Options::VideoConfirmLeft() > 0.f; }
	void DrawRow(const FMW19MenuPaint& P, int32 Index, float Y) const;
	void DrawAbout(const FMW19MenuPaint& P, float X, float W) const;

	EMW19OptTab Tab = EMW19OptTab::General;
	TArray<FRow> Rows;
	float Total = 0.f, Scroll = 0.f, ScrollTo = 0.f, Time = 0.f, NoticeTime = 0.f;
	int32 Focus = 1, Slot = 0;
	EMW19Opt PendingOpt = EMW19Opt::Num;
	float Pending = 0.f;
	int32 DragRow = -1;
	bool bCapture = false, bCaptureReady = false, bAskReset = false, bAskShown = false;
	int32 AskFocus = 1;
	FString Notice;
	mutable TArray<FMW19MenuHit> Hits;
};
