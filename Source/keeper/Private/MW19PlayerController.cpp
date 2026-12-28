// MW19PlayerController.cpp
#include "MW19PlayerController.h"
#include "MW19Match.h"
#include "GameFramework/PlayerInput.h"
#include "MW19Character.h"
#include "MW19Keys.h"

bool AMW19PlayerController::InputKey(const FInputKeyParams& P)
{
	// Una palanca gastada o un ratón apoyado mandan movimientos mínimos todo el tiempo: esos no cuentan como usarlos.
	const bool bPad = P.IsGamepad(), bAxis = P.Key.IsAxis1D() || P.Key.IsAxis2D();
	if (bAxis ? P.Delta.Size() > (bPad ? 0.35 : 2.0) : P.Event == IE_Pressed) MW19Keys::SetUsingPad(bPad);
	return Super::InputKey(P);
}

void AMW19PlayerController::PostProcessInput(const float DeltaTime, const bool bGamePaused)
{
	if (AMW19Character* C = GetPawn<AMW19Character>()) C->TickInput(DeltaTime);
	Super::PostProcessInput(DeltaTime, bGamePaused);
}

void AMW19PlayerController::Server_ChangeTeam_Implementation()
{
	if (AMW19GameMode* Mode = AMW19GameMode::Get(this)) Mode->ChangeTeam(this);
}

void AMW19PlayerController::Server_SetLoadout_Implementation(const FMW19Loadout& Loadout)
{
	AMW19PlayerState* S = GetPlayerState<AMW19PlayerState>();
	const AMW19GameState* G = AMW19GameState::Get(this);
	if (!S) return;
	S->Loadout = Loadout;
	S->Loadout.Sanitize();
	AMW19Character* C = GetPawn<AMW19Character>();
	if (C && !C->IsDead() && (!G || !G->IsMatch() || G->Phase == EMW19Phase::Prematch)) C->ApplyLoadout(S->Loadout);
}
