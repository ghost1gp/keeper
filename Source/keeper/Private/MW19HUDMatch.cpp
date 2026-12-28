// MW19HUDMatch.cpp
// Lo que el HUD muestra de la partida. Medido cuadro a cuadro a 1080p: marcador, lista de bajas, "N.ª BAJA" con su franja y la tarjeta del caído,
// y el cartel de arriba a la derecha, en 2026-12-26 21-04-33 (MW19); el cartel del comienzo, en 2026-12-09 01-00-02 (MWII). La cuenta regresiva,
// la tabla, el final, la carga y el aviso de fuera de zona no salen en ningún video: están hechos con las texturas y los sonidos de MW19, y los
// tiempos de sus scripts (gamelogic.gsc, outofbounds.gsc, deathicons.gsc). Ver Docs/MATCH.md.
#include "MW19HUDMatch.h"
#include "MW19Keys.h"
#include "MW19MatchSetup.h"
#include "MW19LoadingScreen.h"
#include "MW19HUD.h"
#include "MW19UIPaint.h"
#include "MW19CameraComponent.h"
#include "MW19Character.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

static TAutoConsoleVariable<int32> CVarTeamNames(TEXT("cg_teamNames"), 1, TEXT("Partida: 1 = nombre y marca de los compañeros sobre la cabeza; 0 = no."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMatchScreen(TEXT("cg_matchScreen"), 0, TEXT("Prueba del HUD de partida: 1 = deja puesta la pantalla de carga."), ECVF_Cheat);
static TAutoConsoleVariable<int32> CVarShowBoard(TEXT("cg_scoreboard"), 0, TEXT("Partida: 1 = deja la tabla puesta (como con Tab)."), ECVF_Default);

namespace MW19MatchUI
{
	using MW19UI::Bar;
	using MW19UI::Col;
	using MW19UI::Dots;
	using MW19UI::Load;
	using MW19UI::Tile;

	void Fill(UCanvas& C, float X, float Y, float W, float H, const FLinearColor& K) { MW19UI::Rect(C, X, Y, W, H, K); }

	/** Del golpe a los avisos: puntos, caja y lista salen juntos (medido: 12 cuadros). */
	constexpr float Late = 0.2f;
	/** El cartel entra 0,78 s después de los puntos y se queda ~2,75 s. */
	constexpr float SplashDelay = Late + 0.78f, SplashLife = 2.75f;
	constexpr float BannerLife = 3.6f;

	FLinearColor Mine(float A = 1.f) { return Col(86, 173, 238, A); }
	FLinearColor Theirs(float A = 1.f) { return Col(224, 60, 60, A); }
	FLinearColor Gold(float A = 1.f) { return Col(236, 190, 84, A); }
	FLinearColor Light(float A = 1.f) { return Col(236, 236, 232, A); }

	/** Valor entre puntos medidos (tiempo, valor). */
	template <int32 N> float Keys(float T, const float (&At)[N], const float (&V)[N])
	{
		for (int32 i = 1; i < N; ++i) if (T < At[i]) return FMath::Lerp(V[i - 1], V[i], FMath::Clamp((T - At[i - 1]) / (At[i] - At[i - 1]), 0.f, 1.f));
		return V[N - 1];
	}

	FString Clock(float Seconds) { const int32 T = FMath::Max(FMath::CeilToInt(Seconds), 0); return FString::Printf(TEXT("%d:%02d"), T / 60, T % 60); }

	FString MapTitle(const UWorld& W)
	{
		const FMW19MapInfo* M = FMW19MatchSetup::FindMap(W.GetMapName());
		return FText::FromString(M ? FString(M->Title) : W.GetMapName()).ToUpper().ToString();
	}

	UTexture2D* Faction(uint8 Team, bool bFriend)
	{
		return Load(*FString::Printf(TEXT("/Game/_main/ui/match/icon_faction_%s%s_large"), Team == 1 ? TEXT("east") : TEXT("west"), bFriend ? TEXT("_friendly") : TEXT("_enemy")));
	}
	UTexture2D* ModeBadge(EMW19Mode M) { return FMW19MatchSetup::ModeBadge(M); }

	/** Medio degradé: 1 en el centro de la franja, 0 en el borde de arriba y de abajo. */
	void Belly(UCanvas& C, float X, float Y, float W, float H, const FLinearColor& K)
	{
		Tile(C, MW19UI::Grad(false), X, Y, W, H * 0.5f, K);
		FCanvasTileItem I(FVector2D(X, Y + H * 0.5f), MW19UI::Grad(false)->GetResource(), FVector2D(W, H * 0.5f), FVector2D(0.f, 1.f), FVector2D(1.f, 0.f), K);
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	}
	/** Franja a lo ancho que se apaga hacia las puntas. */
	void Ribbon(UCanvas& C, float X, float Y, float W, float H, const FLinearColor& K)
	{
		UTexture2D* T = MW19UI::GradX();
		Tile(C, T, X + W * 0.5f, Y, W * 0.5f, H, K);
		FCanvasTileItem I(FVector2D(X, Y), T->GetResource(), FVector2D(W * 0.5f, H), FVector2D(1.f, 0.f), FVector2D(0.f, 1.f), K);
		I.BlendMode = SE_BLEND_Translucent;
		C.DrawItem(I);
	}
	void Frame(UCanvas& C, float X, float Y, float W, float H, float T, const FLinearColor& K)
	{
		Fill(C, X, Y, W, T, K);
		Fill(C, X, Y + H - T, W, T, K);
		Fill(C, X, Y + T, T, H - 2.f * T, K);
		Fill(C, X + W - T, Y + T, T, H - 2.f * T, K);
	}
	/** Textura entera centrada en (X, Y). */
	void Icon(UCanvas& C, UTexture2D* T, float X, float Y, float Side, const FLinearColor& K) { Tile(C, T, X - Side * 0.5f, Y - Side * 0.5f, Side, Side, K); }
}

float FMW19MatchHUD::Text(const FString& T, float X, float Y, float Cap, const FLinearColor& K, float Align, const TCHAR* Face, float Wide) const
{
	using namespace MW19MatchUI;
	return H.DrawUIText(T, PX(X), Y * S, Cap, K, S, Face, Align, 0.5f, Wide);
}

void FMW19MatchHUD::Play(const TCHAR* Name, float Volume) const
{
	using namespace MW19MatchUI;
	static TMap<FString, TStrongObjectPtr<USoundBase>> Cache;
	TStrongObjectPtr<USoundBase>& Snd = Cache.FindOrAdd(Name);
	if (!Snd.IsValid()) Snd.Reset(LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/_main/audio/ui/match/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (Snd.IsValid()) UGameplayStatics::PlaySound2D(H.GetWorld(), Snd.Get(), Volume);
}

FLinearColor FMW19MatchHUD::NameColor(const APlayerState* P, float A) const
{
	using namespace MW19MatchUI;
	return P && P == Me ? Col(208, 178, 78, A) : IsFriend(P) ? Col(112, 178, 226, A) : Col(204, 62, 62, A);
}

void FMW19MatchHUD::GetScores(int32& Mine, int32& Theirs) const
{
	using namespace MW19MatchUI;
	Mine = Theirs = 0;
	if (G->IsTeamMode())
	{
		const uint8 T = Me && Me->Team < 2 ? Me->Team : 0;
		Mine = G->TeamScore[T];
		Theirs = G->TeamScore[1 - T];
		return;
	}
	Mine = Me ? Me->Kills : 0;
	for (const AMW19PlayerState* P : G->GetRanking()) if (P != Me) { Theirs = P->Kills; break; }
}

// ---------------- Avisos ----------------
void FMW19MatchHUD::AddSplash(const FString& Title, const AMW19PlayerState* Who)
{
	using namespace MW19MatchUI;
	if (Splashes.Num() > 3) return;
	FSplash& N = Splashes.AddDefaulted_GetRef();
	N.At = Splashes.Num() > 1 ? 0.f : Now + SplashDelay;		// los que esperan salen cuando se va el de adelante
	N.Title = Title;
	N.Name = Who->GetPlayerName();
	N.Card = Who->Card;
	N.bFriend = Who == Me || IsFriend(Who);
}

void FMW19MatchHUD::ReadEvents()
{
	using namespace MW19MatchUI;
	const int32 New = FMath::Min(G->FeedCount - SeenEvents, G->Feed.Num());
	SeenEvents = G->FeedCount;
	for (int32 i = G->Feed.Num() - New; i < G->Feed.Num(); ++i)
	{
		const FMW19KillEvent& E = G->Feed[i];
		const int32 Help = Me ? E.Assists.IndexOfByPredicate([this](const TObjectPtr<AMW19PlayerState>& P) { return P == Me; }) : INDEX_NONE;
		if (Me && E.Killer == Me)
		{
			AMW19HUD::FPendingScore& P = H.PendingScores.AddDefaulted_GetRef();
			P.At = E.Time + Late;
			P.Points = E.Points;
			for (const MW19Medal::FInfo& M : MW19Medal::All()) if (E.Medals & M.Bit) P.Lines.Add(M.Text);
			P.Lines.Add(TEXT("ELIMINACIÓN"));
			KillAt = E.Time + Late;
			KillNumber = E.LifeKills;
			VictimName = E.Victim ? E.Victim->GetPlayerName() : FString();
			VictimCard = E.Victim ? E.Victim->Card : 0;
		}
		else if (E.AssistPoints.IsValidIndex(Help))
		{
			AMW19HUD::FPendingScore& P = H.PendingScores.AddDefaulted_GetRef();
			P.At = E.Time + Late;
			P.Points = E.AssistPoints[Help];
			P.Lines.Add(TEXT("ASISTENCIA"));
		}
		// Los que ven todos (teamplayercardsplash de events.gsc): la primera sangre, tres o más encadenadas y cada cinco sin morir.
		if (E.Killer)
		{
			if (E.Medals & MW19Medal::FirstBlood) AddSplash(TEXT("Primera sangre"), E.Killer);
			if (E.Medals & MW19Medal::Triple) AddSplash(TEXT("Baja triple"), E.Killer);
			if (E.Medals & MW19Medal::Quad) AddSplash(TEXT("Baja cuádruple"), E.Killer);
			if (E.Medals & MW19Medal::Multi) AddSplash(TEXT("Multibaja"), E.Killer);
			if (E.LifeKills > 0 && E.LifeKills % 5 == 0) AddSplash(FString::Printf(TEXT("Racha de %d bajas"), E.LifeKills), E.Killer);
		}
		// El lugar donde cayó un compañero queda marcado 5 s.
		const APawn* Down = E.Victim ? E.Victim->GetPawn() : nullptr;
		if (Down && E.Victim != Me && G->IsTeamMode() && IsFriend(E.Victim)) Fallen.Add({ Down->GetActorLocation() + FVector(0.f, 0.f, 13.f), Now });
	}
	Fallen.RemoveAll([this](const FFallen& F) { return Now - F.Time > 5.f; });
}

void FMW19MatchHUD::Sounds()
{
	using namespace MW19MatchUI;
	// Al cambiar de fase.
	if (!bKnowPhase || LastPhase != G->Phase)
	{
		const bool bFirst = !bKnowPhase;
		bKnowPhase = true;
		LastPhase = G->Phase;
		LastTick = -1;
		if (G->Phase == EMW19Phase::Prematch) { KillAt = -100.f; Splashes.Reset(); Fallen.Reset(); H.PendingScores.Reset(); SeenEvents = G->FeedCount; }
		if (G->Phase == EMW19Phase::Playing && !bFirst) Play(TEXT("mp_ui_splash_notify_01"), 0.3f);
		if (G->Phase == EMW19Phase::Ended && !bFirst) { Play(TEXT("iw8_matchend_v2"), 0.7f); StingAt = Now + 0.35f; }
		if (G->Phase == EMW19Phase::Results && !bFirst) Play(TEXT("iw8_scoreboard_popup_extra"), 0.6f);
	}
	if (StingAt > 0.f && Now >= StingAt)
	{
		StingAt = -1.f;
		const bool bDraw = G->IsTeamMode() && G->WinnerTeam == AMW19PlayerState::NoTeam, bWon = G->IsWinner(Me);
		Play(bDraw ? TEXT("ui_mp_splash_draw") : bWon ? TEXT("ui_mp_splash_victory") : TEXT("ui_mp_splash_defeat"), 0.4f);
		Play(bDraw ? TEXT("ui_mp_splash_draw_core") : bWon ? TEXT("ui_mp_splash_victory_core") : TEXT("ui_mp_splash_defeat_core"), 0.45f);
	}
	// Cuenta regresiva (gamelogic.gsc): los últimos cinco segundos antes de empezar; al final, cada dos desde los 30 y cada uno desde los 10.
	const int32 Left = FMath::CeilToInt(G->GetTimeLeft());
	if (Left != LastTick && G->PhaseEnd > 0.f)
	{
		LastTick = Left;
		if (G->Phase == EMW19Phase::Prematch && Left >= 1 && Left <= 5) Play(Left > 3 ? TEXT("iw8_mp_countdown_matchstart_ingame") : TEXT("iw8_mp_countdown_matchstart_ingame_3_1"), 0.7f);
		if (G->Phase == EMW19Phase::Playing && Left >= 1 && Left <= 30 && (Left <= 10 || Left % 2 == 0))
			Play(Left > 10 ? TEXT("iw8_mp_countdown_matchend_11") : Left > 5 ? TEXT("iw8_mp_countdown_matchend_10_6") : TEXT("iw8_mp_countdown_matchend_5_1"), 1.4f);
	}
	// Fuera de zona.
	const float Out = Body && !Body->IsDead() && Body->OutOfBoundsEnd > 0.f && G->Phase == EMW19Phase::Playing ? Body->OutOfBoundsEnd - static_cast<float>(G->GetServerWorldTimeSeconds()) : -1.f;
	const int32 OutTick = Out > 0.f ? FMath::CeilToInt(Out) : -1;
	if (OutTick != LastBoundsTick)
	{
		if (OutTick > 0) Play(LastBoundsTick < 0 ? TEXT("iw8_outofbounds_popup") : TEXT("iw8_mp_countdown_outofbounds_v1"), 0.55f);
		LastBoundsTick = OutTick;
	}
}

bool FMW19MatchHUD::Begin(const AMW19GameState& Game)
{
	using namespace MW19MatchUI;
	const APlayerController* PC = H.GetOwningPlayerController();
	C = H.Canvas;
	G = &Game;
	Me = PC ? PC->GetPlayerState<AMW19PlayerState>() : nullptr;
	Body = Cast<AMW19Character>(H.GetOwningPawn());
	S = C->ClipY / 1080.f;
	CX = C->ClipX * 0.5f;
	Now = H.GetWorld()->GetTimeSeconds();
	ReadEvents();
	Sounds();
	if (G->Phase == EMW19Phase::Loading || (G->Phase == EMW19Phase::Prematch && !Body) || CVarMatchScreen.GetValueOnGameThread() == 1) { DrawLoading(H, *C, G->Mode); return false; }
	if (G->Phase >= EMW19Phase::Ended) { Ending(); return false; }
	if (!Body)
	{
		// Esperando aparecer.
		Fill(*C, 0.f, 0.f, C->ClipX, C->ClipY, FLinearColor::Black);
		Draw(false);
		DrawBoard();
		return false;
	}
	return true;
}

void FMW19MatchHUD::Draw(bool bAlive)
{
	using namespace MW19MatchUI;
	if (!IsBoardOpen()) Teammates();
	if (G->Phase == EMW19Phase::Playing) { ScoreBlock(); KillFeed(); }
	KillNotice();
	Splash();
	if (G->Phase == EMW19Phase::Playing && !(Body && Body->OutOfBoundsEnd > 0.f)) Banner();
	if (!bAlive) return;
	if (G->Phase == EMW19Phase::Prematch) Countdown();
	Bounds();
}

// ---------------- Marcador ----------------
void FMW19MatchHUD::ScoreBlock() const
{
	using namespace MW19MatchUI;
	int32 A = 0, B = 0;
	GetScores(A, B);
	const float Top = FMath::Max(G->ScoreLimit > 0 ? G->ScoreLimit : FMath::Max(A, B), 1), W = 150.5f;
	H.DrawUIText(FString::FromInt(A), 98.f * S, 961.8f * S, 28.f, Col(240, 240, 236), S, TEXT("Bold"), 1.f, 0.5f, 1.1f);
	H.DrawUIText(FString::FromInt(B), 97.f * S, 991.6f * S, 16.f, Col(168, 168, 166), S, TEXT("Default"), 1.f, 0.5f, 1.1f);
	Bar(*C, 105.f * S, 970.f * S, W * S, 8.f * S, Col(62, 62, 62), S);
	Bar(*C, 105.f * S, 983.f * S, W * S, 8.f * S, Col(62, 62, 62), S);
	Fill(*C, 105.f * S, 970.f * S, W * S * FMath::Min(A / Top, 1.f), 8.f * S, Mine());
	Fill(*C, 105.f * S, 983.f * S, W * S * FMath::Min(B / Top, 1.f), 8.f * S, Theirs());
	if (G->PhaseEnd <= 0.f) return;
	const float Left = G->GetTimeLeft();
	H.DrawUIText(Clock(Left), 115.4f * S, 1030.2f * S, 14.5f, Left <= 30.f ? Col(232, 78, 56) : Col(236, 236, 232), S, TEXT("Default"), 0.5f, 0.5f, 1.2f);
}

// Una fila por baja: el que mató, el arma apuntando a la víctima y la víctima. Entra desde abajo en 0,1 s y empuja a las otras; brilla 2 s, queda al
// 70 % y se va a los 10,1 s.
void FMW19MatchHUD::KillFeed() const
{
	using namespace MW19MatchUI;
	float Row = 0.f;
	int32 N = 0;
	for (int32 i = G->Feed.Num() - 1; i >= 0 && N < 6; --i)
	{
		const FMW19KillEvent& E = G->Feed[i];
		const float T = Now - E.Time - Late;
		if (T < 0.f || !E.Victim) continue;
		if (T > 10.8f) break;
		const float In = FMath::Clamp(T / 0.1f, 0.f, 1.f), A = FMath::Lerp(1.f, 0.7f, FMath::Clamp((T - 2.f) / 0.3f, 0.f, 1.f)) * (1.f - FMath::Clamp((T - 10.1f) / 0.7f, 0.f, 1.f)) * In;
		const float Y = (634.f - Row * 27.f + (1.f - In) * 24.f) * S;
		Row += In;
		++N;
		float X = 64.f * S;
		if (E.Killer) X += H.DrawUIText(E.Killer->GetPlayerName(), X, Y, 11.f, NameColor(E.Killer, A), S) + 8.4f * S;
		// Las armas miran a la izquierda en su textura (así van en la munición); acá, a la derecha.
		UTexture2D* T2 = E.Killer ? AMW19HUD::KillIcon(E.Weapon, E.Kind) : nullptr;
		if (!T2) T2 = Load(TEXT("/Game/_main/ui/match/icon_skull_small"));
		if (T2 && T2->GetResource())
		{
			const bool bLong = T2->GetSizeX() > T2->GetSizeY();
			const float W = (bLong ? 58.f : 25.f) * S, HH = W * T2->GetSizeY() / FMath::Max(T2->GetSizeX(), 1);
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				const float O = Pass == 0 ? FMath::Max(1.f, S) : 0.f;
				FCanvasTileItem I(FVector2D(X + O, Y - HH * 0.5f - S + O), T2->GetResource(), FVector2D(W, HH), FVector2D(bLong ? 1.f : 0.f, 0.f), FVector2D(bLong ? 0.f : 1.f, 1.f),
					Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, 0.45f * A) : Col(214, 212, 208, A));
				I.BlendMode = SE_BLEND_Translucent;
				C->DrawItem(I);
			}
			X += W + 9.f * S;
		}
		if (E.bHeadshot) { Icon(*C, Load(TEXT("/Game/_main/ui/match/icon_obit_headshot")), X + 9.f * S, Y, 20.f * S, Col(214, 212, 208, A)); X += 24.f * S; }
		H.DrawUIText(E.Victim->GetPlayerName(), X, Y, 11.f, NameColor(E.Victim, A), S);
	}
}

// ---------------- Mi baja ----------------
void FMW19MatchHUD::KillNotice() const
{
	using namespace MW19MatchUI;
	const float T = Now - KillAt;
	if (T < 0.f || T > 2.8f) return;
	// Franja roja que se abre desde el medio y, encima, la tarjeta del caído.
	const float B = T - 0.3f;
	if (B >= 0.f && B < 0.32f)
	{
		const float W = FMath::Min((130.f + 7470.f * B) * S, C->ClipX), X = CX - W * 0.5f, A = 1.f - FMath::Clamp((B - 0.17f) / 0.15f, 0.f, 1.f);
		Fill(*C, X, 936.f * S, W, 125.f * S, Col(196, 48, 52, 0.55f * A));
		Belly(*C, X, 936.f * S, W, 125.f * S, Col(226, 84, 84, 0.45f * A));
		Dots(*C, X, 936.f * S, W, 125.f * S, S, 0.35f * A);
		Fill(*C, X, 934.f * S, W, 2.f * S, Col(244, 128, 116, 0.9f * A));
	}
	if (B >= 0.f && B < 2.35f)
	{
		static const float At[] = { 0.f, 0.075f, 0.1f, 0.133f, 0.167f }, Zoom[] = { 1.5f, 1.5f, 1.43f, 1.265f, 1.f };
		H.DrawCard(FString(), VictimName, VictimCard, CX, S, FMath::Clamp(B / 0.05f, 0.3f, 1.f) * (1.f - FMath::Clamp((B - 2.25f) / 0.1f, 0.f, 1.f)), 700.f, Keys(B, At, Zoom));
	}
	// Destello de cuadraditos a los costados de la caja: se cierra sobre ella.
	if (T < 0.4f)
	{
		const float W = T < 0.12f ? 530.f : T < 0.17f ? 390.f : T < 0.25f ? 320.f : 230.f, A = 0.85f * FMath::Clamp(T / 0.03f, 0.3f, 1.f) * (1.f - FMath::Clamp((T - 0.15f) / 0.25f, 0.f, 1.f));
		const int32 GW = FMath::RoundToInt(W * S), GH = FMath::RoundToInt(58.f * S);
		Tile(*C, MW19UI::Glow(GW, GH, MW19UI::CellPx(S), 0.5f, false, 1.f, 1.f, false), FMath::RoundToFloat(CX - GW * 0.5f), FMath::RoundToFloat(912.f * S - GH * 0.5f), GW, GH, Col(226, 48, 40, A));
	}
	// Caja "N.ª BAJA": cae de grande a chica en 0,4 s y al irse titila dos veces.
	if (T > 2.175f || (T > 2.075f && T < 2.125f)) return;
	static const float At[] = { 0.f, 0.05f, 0.1f, 0.15f, 0.2f, 0.25f, 0.3f, 0.4f };
	static const float BW[] = { 197.f, 212.f, 208.f, 147.f, 136.f, 127.f, 118.f, 108.4f }, BH[] = { 42.f, 53.f, 57.f, 43.7f, 43.7f, 43.7f, 43.7f, 43.7f }, BT[] = { 1.1f, 1.25f, 1.3f, 1.f, 1.f, 1.f, 1.f, 1.f };
	const FString Line = FString::Printf(TEXT("%d.ª BAJA"), KillNumber);
	const float Thin = H.MeasureUIText(Line, 15.3f, S, TEXT("Light")) * 1.1f, Wide = Thin / FMath::Max(H.MeasureUIText(Line, 15.3f, S), 1.f), Need = Thin / S + 20.f, W = (Keys(T, At, BW) - 108.4f + FMath::Max(Need, 108.4f)) * S, HH = Keys(T, At, BH) * S;
	const float X = PX(959.5f) - W * 0.5f, Y = 911.85f * S - HH * 0.5f, A = T < 0.02f ? 0.6f : 1.f;
	Fill(*C, X, Y, W, HH, FLinearColor(0.f, 0.f, 0.f, 0.44f * A));
	Dots(*C, X, Y, W, HH, S, 0.25f * A);
	Frame(*C, X, Y, W, HH, FMath::Max(1.f, FMath::RoundToFloat(2.f * S)), Col(216, 52, 36, A));
	H.DrawUIText(Line, PX(959.5f), 912.7f * S, 15.3f * Keys(T, At, BT), Col(240, 90, 90, A), S, TEXT("Default"), 0.5f, 0.5f, Wide);
}

// ---------------- Cartel de arriba a la derecha ----------------
void FMW19MatchHUD::Splash()
{
	using namespace MW19MatchUI;
	if (Splashes.Num() == 0) return;
	if (Splashes[0].At <= 0.f) Splashes[0].At = Now;
	const float T = Now - Splashes[0].At;
	if (T < 0.f) return;
	if (T >= SplashLife) { Splashes.RemoveAt(0); return; }
	const FSplash& N = Splashes[0];
	const float In = FMath::Pow(1.f - FMath::Clamp(T / 0.13f, 0.f, 1.f), 1.6f), Out = FMath::Square(FMath::Clamp((T - SplashLife + 0.15f) / 0.15f, 0.f, 1.f));
	const float X = C->ClipX - 470.f * S * (1.f - FMath::Max(In, Out)), W = 470.f * S;
	// Encabezado azul (rojo si es de un enemigo) con su filete; debajo, una tira negra con el nombre y la tarjeta.
	Fill(*C, X, 9.f * S, W, 33.f * S, N.bFriend ? Col(12, 52, 78, 0.9f) : Col(78, 16, 18, 0.9f));
	Tile(*C, MW19UI::Grad(false), X, 9.f * S, W, 33.f * S, N.bFriend ? Col(8, 66, 104, 0.6f) : Col(112, 22, 22, 0.6f));
	Dots(*C, X, 9.f * S, W, 33.f * S, S, 0.16f);
	Fill(*C, X, 42.f * S, W, 2.3f * S, N.bFriend ? Col(56, 140, 200) : Col(212, 60, 52));
	Fill(*C, X, 44.3f * S, W, 27.7f * S, FLinearColor(0.f, 0.f, 0.f, 0.85f));
	Fill(*C, X, 72.f * S, W, 94.f * S, FLinearColor(0.f, 0.f, 0.f, 0.28f));
	const float Show = FMath::Clamp((T - 0.13f) / 0.25f, 0.f, 1.f);
	if (T > 0.18f && (T < 0.23f || T > 0.28f)) H.DrawUIText(N.Title, X + 228.7f * S, 27.3f * S, 12.7f, Col(200, 225, 235), S, TEXT("Default"), 0.5f, 0.4f, 1.12f);
	if (Show > 0.4f) H.DrawUIText(N.Name, X + 6.7f * S, 58.3f * S, 11.7f, Col(222, 222, 218), S);
	if (Show > 0.f) H.DrawEmblemAndCard(N.Card, X + 6.f * S, 73.f * S, S, 1.f, Show);
}

// ---------------- Compañeros ----------------
void FMW19MatchHUD::Teammates()
{
	using namespace MW19MatchUI;
	const APlayerController* PC = H.GetOwningPlayerController();
	if (!G->IsTeamMode() || CVarTeamNames.GetValueOnGameThread() == 0 || !PC || !PC->PlayerCameraManager) return;
	UWorld* W = H.GetWorld();
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const float ADS = Body && !Body->IsDead() && Body->FirstPersonCamera ? Body->FirstPersonCamera->GetADSAlpha() : 0.f;
	for (const FFallen& F : Fallen)
	{
		const FVector P = C->Project(F.Where + FVector(0.f, 0.f, 40.f));
		if (P.Z <= 0.f || ((F.Where - Eye) | Look) <= 0.f) continue;
		Icon(*C, Load(TEXT("/Game/_main/ui/match/hud_icon_death_spawn")), P.X, P.Y, 84.f * S, Col(112, 190, 250, 0.9f * (1.f - FMath::Clamp((Now - F.Time - 4.6f) / 0.4f, 0.f, 1.f))));
	}
	// Primero los más cercanos: el que queda pisado por un nombre ya puesto muestra solo la marca.
	TArray<TPair<float, const AMW19Character*>, TInlineAllocator<16>> Near;
	for (FMW19Characters It(W); It; ++It)
	{
		const AMW19Character* E = *It;
		if (E != Body && !E->IsDead() && E->GetPlayerState() && IsFriend(E->GetPlayerState())) Near.Emplace(FVector::DistSquared(Eye, E->GetActorLocation()), E);
	}
	Near.Sort([](const TPair<float, const AMW19Character*>& A, const TPair<float, const AMW19Character*>& B) { return A.Key < B.Key; });
	TArray<FBox2D, TInlineAllocator<16>> Taken;
	for (const TPair<float, const AMW19Character*>& It : Near)
	{
		const AMW19Character* E = It.Value;
		const FVector Head = E->GetMesh()->GetSocketLocation(TEXT("j_head")) + FVector(0.f, 0.f, 26.f);
		if (((Head - Eye) | Look) <= 20.f) continue;
		FPlate& Q = Plates.FindOrAdd(E);
		if (Now >= Q.Next)
		{
			Q.Next = Now + FMath::FRandRange(0.16f, 0.24f);
			FCollisionQueryParams Params(SCENE_QUERY_STAT(MW19Plate), false);
			Q.bSeen = !W->LineTraceTestByObjectType(Eye, Head, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		}
		Q.Seen = FMath::FInterpConstantTo(Q.Seen, Q.bSeen ? 1.f : 0.f, W->GetDeltaSeconds(), 6.f);
		const FVector P = C->Project(Head);
		if (P.Z <= 0.f || P.X < 0.f || P.Y < 0.f || P.X > C->ClipX || P.Y > C->ClipY) continue;
		// Detrás de una pared queda solo la marca. Lo que está bajo la mira se aclara al apuntar.
		const float M = FVector::Dist(Head, Eye) / 100.f, Mid = FVector2D(P.X - CX, P.Y - C->ClipY * 0.5f).Size() / S;
		const float Clear = 1.f - 0.65f * ADS * (1.f - FMath::SmoothStep(120.f, 260.f, Mid));
		const float MarkA = FMath::Lerp(0.5f, 0.95f, Q.Seen) * FMath::Lerp(1.f, 0.6f, FMath::SmoothStep(30.f, 90.f, M)) * Clear, Side = FMath::Lerp(19.f, 14.f, FMath::SmoothStep(8.f, 50.f, M)) * S;
		const FString Name = E->GetPlayerState()->GetPlayerName();
		const float NW = H.MeasureUIText(Name, 10.5f, S, TEXT("Default")), Y = P.Y - 9.f * S, Left = P.X - (NW + Side + 4.f * S) * 0.5f;
		const FBox2D Plate(FVector2D(Left, Y - 9.f * S), FVector2D(Left + Side + 4.f * S + NW, Y + 9.f * S));
		const bool bFree = !Taken.ContainsByPredicate([&Plate](const FBox2D& B) { return B.Intersect(Plate); });
		Q.Free = FMath::FInterpConstantTo(Q.Free, bFree ? 1.f : 0.f, W->GetDeltaSeconds(), 8.f);
		const float NameA = Q.Seen * Q.Free * (1.f - FMath::SmoothStep(35.f, 50.f, M)) * Clear;
		if (bFree && NameA > 0.2f) Taken.Add(Plate);
		// La marca se corre al centro cuando no hay nombre.
		const float Full = Q.Seen * Q.Free * (1.f - FMath::SmoothStep(35.f, 50.f, M)), X = FMath::Lerp(static_cast<float>(P.X), Left + Side * 0.5f, FMath::SmoothStep(0.f, 1.f, Full));
		Icon(*C, Load(TEXT("/Game/_main/ui/match/hud_icon_nameplate_chevron")), X, Y, Side, Col(104, 190, 250, MarkA));
		if (NameA > 0.01f) H.DrawUIText(Name, X + Side * 0.5f + 4.f * S, Y, 10.5f, Col(128, 200, 250, NameA), S);
	}
}

// ---------------- Comienzo ----------------
void FMW19MatchHUD::Countdown() const
{
	using namespace MW19MatchUI;
	const float Left = G->GetTimeLeft();
	if (Left <= 0.f || BoardAlpha > 0.5f) return;		// la tabla de posiciones va en el mismo lugar
	const int32 N = FMath::CeilToInt(Left);
	const float Age = N - Left, Punch = 1.f - FMath::Clamp(Age / 0.15f, 0.f, 1.f), Y = 356.f;
	Ribbon(*C, PX(640.f), 238.f * S, 640.f * S, 236.f * S, FLinearColor(0.f, 0.f, 0.f, 0.5f));
	Text(TEXT("LA PARTIDA COMIENZA EN"), 960.f, 262.f, 15.f, Light(0.95f), 0.5f, TEXT("Light"), 1.06f);
	Icon(*C, Load(TEXT("/Game/_main/ui/match/hud_countdown_outer_circle")), CX, Y * S, (128.f + 26.f * Punch) * S, Gold(0.9f));
	H.DrawUIText(FString::FromInt(N), CX, Y * S, 46.f * (1.f + 0.25f * Punch), Light(), S, TEXT("Bold"), 0.5f, 0.5f, 1.08f);
	if (G->IsTeamMode() && Me && Me->Team < 2) Text(G->TeamName(Me->Team), 960.f, 452.f, 11.5f, Mine(0.95f), 0.5f, TEXT("Medium"), 1.1f);
}

bool FMW19MatchHUD::IsBannerUp(const AMW19GameState& Game) { return Game.Phase == EMW19Phase::Playing && Game.GetPhaseTime() < MW19MatchUI::BannerLife; }

void FMW19MatchHUD::Banner() const
{
	using namespace MW19MatchUI;
	const float T = G->GetPhaseTime();
	if (T > BannerLife) return;
	const float A = (1.f - BoardAlpha) * FMath::Clamp(T / 0.12f, 0.f, 1.f) * (1.f - FMath::Clamp((T - BannerLife + 0.35f) / 0.35f, 0.f, 1.f)), Pop = 1.f + 0.35f * FMath::Square(1.f - FMath::Clamp(T / 0.18f, 0.f, 1.f));
	Icon(*C, ModeBadge(G->Mode), CX, 244.f * S, 165.f * Pop * S, FLinearColor(1.f, 1.f, 1.f, A));
	Tile(*C, Load(TEXT("/Game/_main/ui/match/hud_splash_gamemode_backing")), PX(683.f), 340.f * S, 554.f * S, 112.f * S, FLinearColor(1.f, 1.f, 1.f, 0.94f * A));
	Text(G->GetModeName(), 960.f, 367.5f, G->IsTeamMode() ? 26.f : 24.f, Gold(A), 0.5f, TEXT("Medium"));
	if (T > 0.2f) Text(G->IsTeamMode() ? TEXT("Elimina al enemigo a toda costa.") : TEXT("Elimina a todos. No confíes en nadie."), 960.f, 423.f, 12.5f, Light(A), 0.5f, TEXT("Default"), 1.05f);
}

// ---------------- Fuera de zona ----------------
void FMW19MatchHUD::Bounds() const
{
	using namespace MW19MatchUI;
	const float Left = Body && Body->OutOfBoundsEnd > 0.f ? Body->OutOfBoundsEnd - static_cast<float>(G->GetServerWorldTimeSeconds()) : 0.f;
	if (Left <= 0.f || G->Phase != EMW19Phase::Playing) return;
	const float Beat = 1.f - FMath::Frac(FMath::CeilToFloat(Left) - Left);
	H.DrawFullscreen(TEXT("ui_player_pain_damage_overlay"), 0.55f + 0.3f * Beat);
	const float X = PX(700.f), W = 520.f * S;
	Fill(*C, X, 246.f * S, W, 104.f * S, FLinearColor(0.f, 0.f, 0.f, 0.62f));
	Dots(*C, X, 246.f * S, W, 104.f * S, S, 0.3f);
	for (const float Y : { 246.f, 340.f })
	{
		UTexture2D* T = Load(TEXT("/Game/_main/ui/match/hud_bkgd_warning"));
		if (!T || !T->GetResource()) continue;
		// Las rayas ocupan 56 de los 64 px de la textura; corren despacio.
		const float U = Now * 0.12f;
		FCanvasTileItem I(FVector2D(X, Y * S), T->GetResource(), FVector2D(W, 10.f * S), FVector2D(U, 0.12f), FVector2D(U + 8.1f, 0.88f), FLinearColor(1.f, 1.f, 1.f, 0.95f));
		I.BlendMode = SE_BLEND_Translucent;
		C->DrawItem(I);
	}
	Icon(*C, Load(TEXT("/Game/_main/ui/match/hud_icon_warning")), PX(736.f), 298.f * S, 46.f * S, Col(240, 92, 66, 0.55f + 0.45f * Beat));
	Text(TEXT("FUERA DE LA ZONA DE COMBATE"), 768.f, 286.f, 13.5f, Col(246, 118, 92));
	Text(TEXT("Vuelve antes de que se acabe el tiempo."), 768.f, 312.f, 10.5f, Light(0.9f));
	Text(FString::Printf(TEXT("%.1f"), Left).Replace(TEXT("."), TEXT(",")), 1200.f, 298.f, 26.f, Light(), 1.f, TEXT("Bold"));
}

// ---------------- Carga ----------------
void FMW19MatchHUD::DrawLoading(const AMW19HUD& HUD, UCanvas& Canvas, EMW19Mode Mode)
{
	struct FPainter : MW19Loading::IPainter
	{
		const AMW19HUD& H;
		UCanvas& C;
		FPainter(const AMW19HUD& InH, UCanvas& InC) : H(InH), C(InC) {}
		virtual void Image(UTexture2D* T, float X, float Y, float W, float HH, const FLinearColor& K) override { MW19UI::Tile(C, T ? T : MW19UI::White(), X, Y, W, HH, K); }
		virtual void Text(const FString& T, float X, float CenterY, float Cap, const FLinearColor& K, FName Face, float Wide) override { H.DrawUIText(T, X, CenterY, Cap, K, C.ClipY / 1080.f, Face, 0.f, 0.5f, Wide); }
	};
	FPainter P(HUD, Canvas);
	MW19Loading::Paint(P, MW19Loading::For(HUD.GetWorld()->GetMapName(), Mode), Canvas.ClipX, Canvas.ClipY);
}

// ---------------- Final ----------------
void FMW19MatchHUD::Ending() const
{
	using namespace MW19MatchUI;
	const float T = G->GetPhaseTime() + (G->Phase == EMW19Phase::Results ? 10.f : 0.f);
	const bool bTeams = G->IsTeamMode(), bDraw = bTeams && G->WinnerTeam == AMW19PlayerState::NoTeam, bWon = G->IsWinner(Me);
	const FString Title = bDraw ? TEXT("EMPATE") : bWon ? TEXT("VICTORIA") : TEXT("DERROTA");
	const FLinearColor K = bDraw ? Light() : bWon ? Col(120, 196, 246) : Col(232, 66, 56);
	if (G->Phase == EMW19Phase::Results)
	{
		Fill(*C, 0.f, 0.f, C->ClipX, C->ClipY, FLinearColor(0.f, 0.f, 0.f, 0.72f));
		Text(Title, 960.f, 84.f, 34.f, K, 0.5f, TEXT("Bold"), 1.06f);
		Board(1.f, true);
		return;
	}
	const float In = FMath::Clamp(T / 0.35f, 0.f, 1.f);
	Fill(*C, 0.f, 0.f, C->ClipX, C->ClipY, FLinearColor(0.f, 0.f, 0.f, 0.5f * In));
	Belly(*C, 0.f, 90.f * S, C->ClipX, 840.f * S, FLinearColor(0.f, 0.f, 0.f, 0.75f * In));
	// Destello al caer el título.
	const float Flash = 1.f - FMath::Clamp((T - 0.35f) / 0.5f, 0.f, 1.f);
	if (T > 0.35f && Flash > 0.f)
	{
		const int32 GW = FMath::RoundToInt(1100.f * S), GH = FMath::RoundToInt(130.f * S);
		Tile(*C, MW19UI::Glow(GW, GH, MW19UI::CellPx(S), 0.45f, false, 1.f, 1.f, false), FMath::RoundToFloat(CX - GW * 0.5f), FMath::RoundToFloat(598.f * S - GH * 0.5f), GW, GH, K.CopyWithNewOpacity(0.8f * Flash));
	}
	Icon(*C, Load(TEXT("/Game/_main/ui/match/victory_middle_square")), CX, 404.f * S, (468.f - 90.f * (1.f - In)) * S, FLinearColor(1.f, 1.f, 1.f, 0.55f * In));
	const float Punch = 1.f - FMath::Clamp((T - 0.12f) / 0.23f, 0.f, 1.f);
	UTexture2D* Emblem = bTeams ? Faction(Me && Me->Team < 2 ? Me->Team : 0, bWon || bDraw) : ModeBadge(G->Mode);
	Icon(*C, Emblem, CX, 404.f * S, (246.f + 120.f * Punch * Punch) * S, FLinearColor(1.f, 1.f, 1.f, In));
	if (T > 0.2f)
	{
		const float P2 = 1.f - FMath::Clamp((T - 0.2f) / 0.18f, 0.f, 1.f);
		H.DrawUIText(Title, CX, 598.f * S, 56.f * (1.f + 0.7f * P2 * P2), K.CopyWithNewOpacity(1.f - 0.6f * P2), S, TEXT("Bold"), 0.5f, 0.6f, 1.06f);
	}
	const float Late2 = FMath::Clamp((T - 0.6f) / 0.25f, 0.f, 1.f);
	const TCHAR* Why = G->EndReason == EMW19EndReason::Time ? TEXT("Se acabó el tiempo") : TEXT("Se alcanzó el límite de puntaje");
	Text(Why, 960.f, 662.f, 14.f, Light(0.92f * Late2), 0.5f, TEXT("Default"), 1.05f);
	if (bTeams)
	{
		int32 A = 0, B = 0;
		GetScores(A, B);
		const uint8 Mt = Me && Me->Team < 2 ? Me->Team : 0;
		const float Off = 60.f * FMath::Square(1.f - Late2);
		Text(FString::FromInt(A), 610.f - Off, 404.f, 62.f, Mine(Late2), 0.5f, TEXT("Bold"));
		Text(AMW19GameState::TeamName(Mt), 610.f - Off, 470.f, 13.f, Mine(Late2), 0.5f, TEXT("Medium"), 1.08f);
		Text(FString::FromInt(B), 1310.f + Off, 404.f, 62.f, Theirs(Late2), 0.5f, TEXT("Bold"));
		Text(AMW19GameState::TeamName(Mt ^ 1), 1310.f + Off, 470.f, 13.f, Theirs(Late2), 0.5f, TEXT("Medium"), 1.08f);
	}
	else if (Me)
	{
		const TArray<AMW19PlayerState*> Top = G->GetRanking();
		for (int32 i = 0; i < FMath::Min(Top.Num(), 3); ++i) Text(FString::Printf(TEXT("%d.º  %s  %d"), i + 1, *Top[i]->GetPlayerName(), Top[i]->Kills), 960.f, 704.f + i * 26.f, 13.f, NameColor(Top[i], Late2), 0.5f, TEXT("Default"), 1.05f);
		const int32 Rank = G->GetRank(Me);
		if (Rank > 3) Text(FString::Printf(TEXT("Terminaste %d.º"), Rank), 960.f, 792.f, 13.f, NameColor(Me, Late2), 0.5f);
	}
}

// ---------------- Tabla ----------------
void FMW19MatchHUD::DrawBoard()
{
	using namespace MW19MatchUI;
	const APlayerController* PC = H.GetOwningPlayerController();
	const bool bWant = CVarShowBoard.GetValueOnGameThread() != 0 || (PC && !H.IsMenuOpen() && MW19Keys::IsDown(*PC, EMW19Key::Scoreboard));
	BoardAlpha = FMath::FInterpConstantTo(BoardAlpha, bWant ? 1.f : 0.f, H.GetWorld()->GetDeltaSeconds(), 12.f);
	if (BoardAlpha > 0.01f) Board(BoardAlpha, false);
}

void FMW19MatchHUD::Board(float A, bool bFinal) const
{
	using namespace MW19MatchUI;
	const bool bTeams = G->IsTeamMode();
	TArray<AMW19PlayerState*> Rows[2];
	const uint8 Mt = Me && Me->Team < 2 ? Me->Team : 0;
	if (bTeams) { Rows[0] = G->GetRanking(Mt); Rows[1] = G->GetRanking(Mt ^ 1); }
	else Rows[0] = G->GetRanking();
	const int32 Total = Rows[0].Num() + Rows[1].Num();
	// Filas de 28 px, como la textura de MW19; más finas si no entran.
	const float RowH = FMath::Min(28.f, (bTeams ? 640.f : 690.f) / FMath::Max(Total, 1)), Head = 24.f, Gap = 14.f, Min = bTeams ? 196.f : 0.f;
	auto Tall = [&](int32 T) { return FMath::Max(Head + Rows[T].Num() * RowH, Min); };
	const float Height = 74.f + Tall(0) + (bTeams ? Gap + Tall(1) : 0.f);
	float Y = FMath::Max(540.f - Height * 0.5f, bFinal ? 128.f : 60.f);
	const float X = 400.f, W = 1120.f;
	if (!bFinal) Fill(*C, 0.f, 0.f, C->ClipX, C->ClipY, FLinearColor(0.f, 0.f, 0.f, 0.35f * A));
	// Encabezado: modo, mapa y límite; a la derecha, lo que falta.
	Fill(*C, PX(X), Y * S, W * S, 62.f * S, Col(16, 20, 24, 0.9f * A));
	Dots(*C, PX(X), Y * S, W * S, 62.f * S, S, 0.22f * A);
	Fill(*C, PX(X), (Y + 62.f) * S, W * S, 2.f * S, Gold(0.9f * A));
	Tile(*C, ModeBadge(G->Mode), PX(X + 12.f), (Y + 4.f) * S, 54.f * S, 54.f * S, FLinearColor(1.f, 1.f, 1.f, A));
	Text(G->GetModeName(), X + 80.f, Y + 22.f, 16.f, Light(A), 0.f, TEXT("Medium"), 1.05f);
	Text(MapTitle(*H.GetWorld()) + (G->ScoreLimit > 0 ? FString::Printf(TEXT("   ·   A %d BAJAS"), G->ScoreLimit) : FString()), X + 80.f, Y + 45.f, 9.5f, Gold(0.95f * A), 0.f, TEXT("Default"), 1.08f);
	if (bFinal) Text(FString::Printf(TEXT("SIGUIENTE PARTIDA EN %s"), *Clock(G->GetTimeLeft())), X + W - 18.f, Y + 31.f, 12.f, Light(A), 1.f, TEXT("Default"), 1.05f);
	else if (G->PhaseEnd > 0.f) Text(Clock(G->GetTimeLeft()), X + W - 18.f, Y + 31.f, 20.f, Light(A), 1.f, TEXT("Light"));
	Y += 74.f;
	for (int32 T = 0; T < (bTeams ? 2 : 1); ++T)
	{
		const FLinearColor Tint = T == 0 ? Mine() : Theirs();
		const float HH = Tall(T), Side = bTeams ? 168.f : 0.f;
		if (bTeams)
		{
			const uint8 Team = T == 0 ? Mt : Mt ^ 1;
			Fill(*C, PX(X), Y * S, Side * S, HH * S, Col(12, 14, 17, 0.88f * A));
			Tile(*C, MW19UI::Grad(false), PX(X), Y * S, Side * S, HH * S, Tint.CopyWithNewOpacity(0.26f * A));
			Dots(*C, PX(X), Y * S, Side * S, HH * S, S, 0.22f * A);
			Fill(*C, PX(X), Y * S, 3.f * S, HH * S, Tint.CopyWithNewOpacity(A));
			Icon(*C, Faction(Team, T == 0), PX(X + Side * 0.5f), (Y + HH * 0.5f - 34.f) * S, 104.f * S, FLinearColor(1.f, 1.f, 1.f, A));
			Text(AMW19GameState::TeamName(Team), X + Side * 0.5f, Y + HH * 0.5f + 32.f, 10.f, Tint.CopyWithNewOpacity(A), 0.5f, TEXT("Medium"), 1.08f);
			Text(FString::FromInt(G->TeamScore[Team]), X + Side * 0.5f, Y + HH * 0.5f + 66.f, 27.f, Light(A), 0.5f, TEXT("Bold"));
		}
		Fill(*C, PX(X + Side), Y * S, (W - Side) * S, HH * S, Col(12, 14, 17, 0.88f * A));
		Table(X + Side, Y, W - Side, Rows[T], RowH, Tint, A);
		Y += HH + Gap;
	}
}

float FMW19MatchHUD::Table(float X, float Y, float W, const TArray<AMW19PlayerState*>& Rows, float RowH, const FLinearColor& Tint, float A) const
{
	using namespace MW19MatchUI;
	const bool bTeams = G->IsTeamMode();
	const float R = X + W;
	struct FColumn { float At; const TCHAR* Name; };
	static const FColumn Cols[] = { { 470.f, TEXT("PUNTOS") }, { 368.f, TEXT("BAJAS") }, { 280.f, TEXT("MUERTES") }, { 196.f, TEXT("ASIST.") }, { 118.f, TEXT("B/M") }, { 42.f, TEXT("PING") } };
	Fill(*C, PX(X), Y * S, W * S, 24.f * S, Tint.CopyWithNewOpacity(0.2f * A));
	Text(TEXT("JUGADOR"), X + 62.f, Y + 12.5f, 7.6f, Light(0.75f * A), 0.f, TEXT("Default"), 1.12f);
	for (const FColumn& K : Cols) if (bTeams || K.At != 196.f) Text(K.Name, R - K.At, Y + 12.5f, 7.6f, Light(0.75f * A), 0.5f, TEXT("Default"), 1.12f);
	float Top = Y + 24.f;
	const float Cap = FMath::Min(10.5f, RowH * 0.4f);
	for (int32 i = 0; i < Rows.Num(); ++i, Top += RowH)
	{
		const AMW19PlayerState* P = Rows[i];
		const bool bMe = P == Me;
		const AMW19Character* B = Cast<AMW19Character>(P->GetPawn());
		const bool bDown = G->Phase == EMW19Phase::Playing && (!B || B->IsDead());
		if (i % 2 == 0) Fill(*C, PX(X), Top * S, W * S, RowH * S, FLinearColor(1.f, 1.f, 1.f, 0.045f * A));
		if (bMe)
		{
			// La propia: banda dorada y la flecha del borde.
			Fill(*C, PX(X), Top * S, W * S, RowH * S, Gold(0.2f * A));
			Tile(*C, Load(TEXT("/Game/_main/ui/match/hud_scoreboard_player_indicator")), PX(X), Top * S, 48.f * S, RowH * S, Gold(0.95f * A));
		}
		const float Mid = Top + RowH * 0.5f, V = bDown ? 0.5f : 1.f;
		const FLinearColor K = bMe ? Col(248, 222, 140, V * A) : Light(V * A);
		Text(FString::FromInt(i + 1), X + 19.f, Mid, Cap, bMe ? Col(20, 18, 12, A) : Light(0.6f * V * A), 0.5f, TEXT("Medium"));
		const float NW = Text(P->GetPlayerName(), X + 62.f, Mid, Cap * 1.06f, K, 0.f, bMe ? TEXT("Medium") : TEXT("Default"), 1.04f);
		if (bDown) Icon(*C, Load(TEXT("/Game/_main/ui/match/icon_skull_small")), PX(X + 62.f) + NW + 15.f * S, Mid * S, RowH * 0.66f * S, Light(0.55f * A));
		Text(FString::FromInt(P->GetPoints()), R - 470.f, Mid, Cap, K, 0.5f);
		Text(FString::FromInt(P->Kills), R - 368.f, Mid, Cap, K, 0.5f);
		Text(FString::FromInt(P->Deaths), R - 280.f, Mid, Cap, K, 0.5f);
		if (bTeams) Text(FString::FromInt(P->Assists), R - 196.f, Mid, Cap, K, 0.5f);
		Text(FString::Printf(TEXT("%.2f"), P->Kills / FMath::Max<float>(P->Deaths, 1.f)).Replace(TEXT("."), TEXT(",")), R - 118.f, Mid, Cap, K, 0.5f);
		if (P->IsABot()) Text(TEXT("BOT"), R - 42.f, Mid, Cap * 0.8f, Light(0.45f * A), 0.5f);
		else
		{
			const float Ms = P->GetPingInMilliseconds();
			const int32 Bars = Ms < 40.f ? 5 : Ms < 70.f ? 4 : Ms < 110.f ? 3 : Ms < 160.f ? 2 : 1;
			const float PH = RowH * 0.82f;
			Tile(*C, Load(*FString::Printf(TEXT("/Game/_main/ui/match/icon_scoreboard_ping_%d"), Bars)), PX(R - 42.f) - PH * S, (Mid - PH * 0.5f) * S, PH * 2.f * S, PH * S, Bars > 2 ? Col(120, 208, 128, A) : Col(232, 150, 70, A));
		}
	}
	// Marco de un píxel con los nudos en las puntas.
	const float Tall = FMath::Max(Top - Y, bTeams ? 196.f : 0.f), L = FMath::Max(1.f, S), N = 4.f * S;
	Frame(*C, PX(X), Y * S, W * S, Tall * S, L, FLinearColor(1.f, 1.f, 1.f, 0.14f * A));
	for (const float NX : { PX(X), PX(R) - N }) for (const float NY : { Y * S, (Y + Tall) * S - N }) Fill(*C, NX, NY, N, N, FLinearColor(1.f, 1.f, 1.f, 0.7f * A));
	return Tall;
}
