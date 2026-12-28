// MW19Pause.h
// La pausa: la lista de MW19 con el mapa al lado, elegir armamento, las opciones y las preguntas de irse. El mundo sigue andando; el
// personaje no escucha mientras está abierta (AMW19HUD::IsMenuOpen). También los recuadros de telemetría y el aviso de armamento cambiado.
// Medidas: video 2026-12-26 22-41-39, 142,2-147,5 s (Docs/OPTIONS.md).
#pragma once

#include "CoreMinimal.h"
#include "MW19Loadout.h"
#include "MW19MenuInput.h"
#include "MW19OptionsPage.h"
#include "UObject/StrongObjectPtr.h"

class AMW19GameState;
class AMW19HUD;
class UCanvas;
struct FMW19MenuPaint;

class FMW19Pause
{
public:
	explicit FMW19Pause(AMW19HUD& InHUD) : H(InHUD) {}
	~FMW19Pause() { MW19Text::Close(); }

	bool IsOpen() const { return Page != EPage::Closed; }
	void Tick(float DeltaTime);
	void Draw(UCanvas& C) const;
	/** Lo que va sobre el juego: "Tu armamento cambiará en la próxima aparición." */
	void DrawNotice(UCanvas& C) const;
	/** FPS, latencia y pérdida de datos, los que estén activados en las opciones. */
	void DrawTelemetry(UCanvas& C) const;

private:
	enum class EPage : uint8 { Closed, Main, Loadout, Options };
	enum class EItem : uint8 { Loadout, Team, Options, Resume, Leave, Menu, Quit };
	enum EHit : uint8 { HitItem, HitTab, HitButton, HitDialog };
	enum EButton : int32 { ButtonBack, ButtonAccept, ButtonHide };

	void Open();
	void Close(bool bSound = true);
	void GoTo(EPage NewPage);
	void SetFocus(int32 NewFocus);
	void ShowClass(int32 Class);
	void Accept();
	void Choose(EItem Item);
	void Confirm(EItem Item);
	void PickClass();
	TArray<EItem> Items() const;
	const TCHAR* NameOf(EItem Item) const;
	const AMW19GameState* Match() const;
	bool InRange() const;
	void Play(EMW19MenuSound Sound) const;
	/** Primera fila de la pestaña de armamentos abierta y cuántas tiene. */
	int32 FirstClass() const { return ClassTab ? FMW19Loadout::NumCustom : 0; }
	int32 NumClasses() const { return ClassTab ? FMW19Loadout::NumPresets : FMW19Loadout::NumCustom; }

	void DrawMain(const FMW19MenuPaint& P, float W) const;
	void DrawMap(const FMW19MenuPaint& P) const;
	void DrawClasses(const FMW19MenuPaint& P, float W) const;

	AMW19HUD& H;
	EPage Page = EPage::Closed;
	FMW19MenuInput In;
	FMW19OptionsPage Options;
	int32 Focus = 0, MainFocus = 0, ClassTab = 0;
	/** Lo que se está preguntando ("¿Abandonar la partida?"); Num de EItem no hace falta: bAsk dice si hay pregunta. */
	bool bAsk = false;
	EItem Asking = EItem::Quit;
	int32 AskFocus = 1;
	float Time = 0.f;
	/** El armamento que se ve en la ficha de la derecha, con lo suyo retenido en memoria. */
	FMW19Loadout Shown;
	TArray<TStrongObjectPtr<UObject>> Keep;
	/** Aviso sobre el juego y desde cuándo. */
	FString NoticeTitle;
	float NoticeTime = -1.f;
	float FpsNow = 0.f, FpsShown = 0.f, FpsWait = 0.f;
	mutable TArray<FMW19MenuHit> Hits;
};
