// MW19MatchSpawns.cpp
// Dónde se aparece. Los mapas importados no traen apariciones ni mapa de navegación: los dos se arman al empezar la partida, y el lugar se
// elige con las reglas de MW19 (spawnfactor.gsc y spawnscoring.gsc; distancias en unidades de IW x 2,54). El peso de cada factor no está en
// los scripts: acá pesan todos igual.
#include "MW19Match.h"
#include "keeper.h"
#include "MW19Character.h"
#include "MW19Grenade.h"
#include "Components/BrushComponent.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
	constexpr float InchCm = 2.54f;
	/** Un enemigo más cerca que esto descarta el lugar; una granada viva o alguien que recién apareció, también. */
	constexpr float TooCloseCm = 500.f * InchCm, GrenadeCm = 350.f * InchCm, FreshSpawnTime = 0.5f;
	constexpr float AllyFar = 1800.f * InchCm, EnemyFar = 2700.f * InchCm, ClosestFar = 1800.f * InchCm, DeathFar = 900.f * InchCm, TeamSpawnFar = 3000.f * InchCm;
	/** Hasta dónde importa que un enemigo vea el lugar. */
	constexpr float SightCm = 9000.f;
	constexpr float EyeCm = 150.f;

	ARecastNavMesh* NavMeshOf(const UWorld* W)
	{
		const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
		return Nav ? Cast<ARecastNavMesh>(Nav->GetDefaultNavDataInstance()) : nullptr;
	}
	bool Blocked(const UWorld* W, const FVector& A, const FVector& B)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19Spawn), false);
		FCollisionObjectQueryParams O(ECC_WorldStatic);
		return W->LineTraceTestByObjectType(A, B, O, Q);
	}
	float Free(const UWorld* W, const FVector& From, float Yaw, float Max)
	{
		FHitResult H;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19Spawn), false);
		return W->LineTraceSingleByObjectType(H, From, From + FRotator(0.f, Yaw, 0.f).Vector() * Max, FCollisionObjectQueryParams(ECC_WorldStatic), Q) ? H.Distance : Max;
	}
}

// ---------------- Mapa de navegación ----------------
void AMW19GameMode::BeginNavigation()
{
	UWorld* W = GetWorld();
	FVector Center = FVector::ZeroVector, Extent(4000.f, 4000.f, 1500.f);
	// De la clase de C++: la del juego es un Blueprint hijo, con su propia copia de la configuración.
	if (const FMW19PlayArea* A = GetDefault<AMW19GameMode>()->PlayAreas.FindByPredicate([this](const FMW19PlayArea& P) { return P.Map.Equals(MapShortName, ESearchCase::IgnoreCase); }))
	{
		Center = A->Center;
		Extent = A->Extent;
	}
	else if (TActorIterator<APlayerStart> It(W); It) Center = It->GetActorLocation();
	PlayBox = FBox::BuildAABB(Center, Extent);
	if (AMW19GameState* G = MatchState()) { G->AreaMin = PlayBox.Min; G->AreaMax = PlayBox.Max; }

	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
	if (!Nav) { UE_LOG(LogKeeper, Warning, TEXT("[MATCH] este mapa no tiene sistema de navegación: los bots no se van a mover")); return; }
	// Una caja de navegación sin pincel: el tamaño sale de su cuerpo simple.
	NavArea = W->SpawnActor<ANavMeshBoundsVolume>(ANavMeshBoundsVolume::StaticClass(), Center, FRotator::ZeroRotator);
	UBrushComponent* B = NavArea ? NavArea->GetBrushComponent() : nullptr;
	if (!B) return;
	UBodySetup* Body = NewObject<UBodySetup>(B);
	Body->AggGeom.BoxElems.Add(FKBoxElem(Extent.X * 2.f, Extent.Y * 2.f, Extent.Z * 2.f));
	B->BrushBodySetup = Body;
	B->UpdateBounds();
	Nav->OnNavigationBoundsUpdated(NavArea);
}

bool AMW19GameMode::IsNavigationReady() const
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ARecastNavMesh* Mesh = NavMeshOf(GetWorld());
	return !Nav || (Mesh && Mesh->GetNavMeshTilesCount() > 0 && !Nav->HasDirtyAreasQueued() && !Nav->IsNavigationBuildInProgress());
}

// ---------------- Lugares ----------------
void AMW19GameMode::BuildSpawnPoints()
{
	const double T0 = FPlatformTime::Seconds();
	UWorld* W = GetWorld();
	RoamPoints.Reset();
	SpawnPoints.Reset();
	StartSpots[0].Reset();
	StartSpots[1].Reset();
	bReady = true;
	const float HalfHeight = DefaultPawnClass && DefaultPawnClass->IsChildOf<ACharacter>() ? GetDefault<ACharacter>(DefaultPawnClass)->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	TArray<FVector> Starts;
	for (TActorIterator<APlayerStart> It(W); It; ++It) if (PlayBox.IsInside(It->GetActorLocation())) Starts.Add(It->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));

	ARecastNavMesh* Mesh = NavMeshOf(W);
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
	if (Mesh && Nav)
	{
		// Lo que quedó unido entre sí: techos, balcones y huecos sin salida no cuentan. Vale la parte más grande de la malla.
		TArray<FVector> Seeds = Starts;
		for (int32 i = 0; i < 24; ++i) Seeds.Add(FVector(FMath::FRandRange(PlayBox.Min.X, PlayBox.Max.X), FMath::FRandRange(PlayBox.Min.Y, PlayBox.Max.Y), PlayBox.GetCenter().Z));
		TSet<NavNodeRef> Main;
		for (const FVector& S : Seeds)
		{
			FNavLocation L;
			if (!Mesh->ProjectPoint(S, L, FVector(300.f, 300.f, PlayBox.GetExtent().Z)) || Main.Contains(L.NodeRef)) continue;
			// Vecino por vecino: las búsquedas del motor cortan a los 4096 polígonos.
			TSet<NavNodeRef> Part{ L.NodeRef };
			TArray<NavNodeRef> Open{ L.NodeRef }, Next;
			while (Open.Num())
			{
				Next.Reset();
				Mesh->GetPolyNeighbors(Open.Pop(EAllowShrinking::No), Next);
				for (const NavNodeRef N : Next)
				{
					bool bHad = false;
					Part.Add(N, &bHad);
					if (!bHad) Open.Add(N);
				}
			}
			if (Part.Num() > Main.Num()) Main = MoveTemp(Part);
		}
		constexpr float Step = 250.f;
		for (float X = PlayBox.Min.X + Step * 0.5f; X < PlayBox.Max.X; X += Step)
		{
			for (float Y = PlayBox.Min.Y + Step * 0.5f; Y < PlayBox.Max.Y; Y += Step)
			{
				TArray<FNavLocation> Hits;
				Mesh->ProjectPointMulti(FVector(X, Y, PlayBox.GetCenter().Z), Hits, FVector(40.f, 40.f, 50.f), PlayBox.Min.Z, PlayBox.Max.Z);
				for (const FNavLocation& H : Hits) if (Main.Contains(H.NodeRef)) RoamPoints.Add(H.Location);
			}
		}
		Nav->AddNavigationBuildLock(ENavigationBuildLock::Custom);	// un arma que cae no vuelve a armar la malla en medio de la partida
	}

	// De los caminables, los que tienen lugar para un cuerpo parado y no son un rincón; separados entre sí.
	struct FCand { FVector Feet; float Yaw; };
	TArray<FCand> Cands;
	const FVector Mid = PlayBox.GetCenter();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MW19Spawn), false);
	auto Consider = [&](const FVector& Feet)
	{
		if (W->OverlapBlockingTestByChannel(Feet + FVector(0.f, 0.f, HalfHeight + 6.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(48.f, HalfHeight), Q)) return;
		const FVector Eye = Feet + FVector(0.f, 0.f, EyeCm);
		const float ToMid = static_cast<float>((Mid - Feet).Rotation().Yaw);
		float Sum = 0.f, Best = -1.f, BestYaw = ToMid;
		for (int32 i = 0; i < 12; ++i)
		{
			const float Yaw = i * 30.f, D = Free(W, Eye, Yaw, 3000.f);
			Sum += D;
			const float Score = D * (0.65f + 0.35f * FMath::Cos(FMath::DegreesToRadians(Yaw - ToMid)));
			if (Score > Best) { Best = Score; BestYaw = Yaw; }
		}
		if (Sum / 12.f > 220.f) Cands.Add({ Feet, BestYaw });
	};
	FRandomStream Rand(19);
	TArray<int32> Order;
	for (int32 i = 0; i < RoamPoints.Num(); ++i) Order.Add(i);
	for (int32 i = Order.Num() - 1; i > 0; --i) Order.Swap(i, Rand.RandRange(0, i));
	for (const FVector& S : Starts) Consider(S);
	const int32 MaxTries = 900;
	for (int32 i = 0; i < FMath::Min(Order.Num(), MaxTries); ++i) Consider(RoamPoints[Order[i]]);
	for (const float Gap : { 1400.f, 1000.f, 700.f, 450.f })
	{
		for (const FCand& C : Cands)
		{
			if (SpawnPoints.Num() >= 48) break;
			if (SpawnPoints.ContainsByPredicate([&C, Gap](const FMW19SpawnPoint& P) { return FVector::DistSquared(P.Feet, C.Feet) < Gap * Gap; })) continue;
			FMW19SpawnPoint& P = SpawnPoints.AddDefaulted_GetRef();
			P.Feet = C.Feet;
			P.Yaw = C.Yaw;
		}
		if (SpawnPoints.Num() >= 24) break;
	}
	if (SpawnPoints.Num() == 0)
	{
		for (TActorIterator<APlayerStart> It(W); It; ++It)
		{
			FMW19SpawnPoint& P = SpawnPoints.AddDefaulted_GetRef();
			P.Feet = It->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
			P.Yaw = It->GetActorRotation().Yaw;
		}
	}
	if (SpawnPoints.Num() == 0) return;

	// Puestos de salida: las dos puntas del eje más largo de lo caminable.
	FVector2D C2(0.f), Axis(1.f, 0.f);
	for (const FMW19SpawnPoint& P : SpawnPoints) C2 += FVector2D(P.Feet);
	C2 /= SpawnPoints.Num();
	double XX = 0.0, XY = 0.0, YY = 0.0;
	for (const FMW19SpawnPoint& P : SpawnPoints) { const FVector2D D = FVector2D(P.Feet) - C2; XX += D.X * D.X; XY += D.X * D.Y; YY += D.Y * D.Y; }
	const double Ang = 0.5 * FMath::Atan2(2.0 * XY, XX - YY);
	Axis = FVector2D(FMath::Cos(Ang), FMath::Sin(Ang));
	auto Along = [&](const FVector& V) { return FVector2D::DotProduct(FVector2D(V) - C2, Axis); };
	int32 Ends[2] = { 0, 0 };
	for (int32 i = 1; i < SpawnPoints.Num(); ++i)
	{
		if (Along(SpawnPoints[i].Feet) < Along(SpawnPoints[Ends[0]].Feet)) Ends[0] = i;
		if (Along(SpawnPoints[i].Feet) > Along(SpawnPoints[Ends[1]].Feet)) Ends[1] = i;
	}
	for (int32 s = 0; s < 2; ++s)
	{
		const FVector Anchor = SpawnPoints[Ends[s]].Feet, Other = SpawnPoints[Ends[1 - s]].Feet;
		TArray<FVector> Near = RoamPoints.FilterByPredicate([&Anchor](const FVector& P) { return FVector::Dist2D(P, Anchor) < 1600.f && FMath::Abs(P.Z - Anchor.Z) < 200.f; });
		Near.Add(Anchor);
		Near.Sort([&Anchor](const FVector& A, const FVector& B) { return FVector::DistSquared(A, Anchor) < FVector::DistSquared(B, Anchor); });
		for (const FVector& P : Near)
		{
			if (StartSpots[s].Num() >= 12) break;
			if (StartSpots[s].ContainsByPredicate([&P](const FTransform& T) { return FVector::Dist2D(T.GetLocation(), P) < 170.f; })) continue;
			if (W->OverlapBlockingTestByChannel(P + FVector(0.f, 0.f, HalfHeight + 6.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfHeight), Q)) continue;
			// Mirando para donde arranca el camino hacia el otro lado.
			FVector Look = Other;
			if (Nav && Mesh)
			{
				FPathFindingQuery PQ(this, *Mesh, P, Other);
				const FPathFindingResult R = Nav->FindPathSync(PQ);
				if (R.IsSuccessful() && R.Path.IsValid()) for (const FNavPathPoint& N : R.Path->GetPathPoints()) { Look = N.Location; if (FVector::Dist2D(Look, P) > 500.f) break; }
			}
			StartSpots[s].Add(FTransform(FRotator(0.f, (Look - P).Rotation().Yaw, 0.f), P));
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[MATCH] apariciones en %.0f ms: %d candidatos, salidas a %.0f m una de otra (%d y %d puestos)"), (FPlatformTime::Seconds() - T0) * 1000.0, Cands.Num(),
		FVector::Dist(SpawnPoints[Ends[0]].Feet, SpawnPoints[Ends[1]].Feet) / 100.f, StartSpots[0].Num(), StartSpots[1].Num());
}

void AMW19GameMode::TickSpawnSight()
{
	// Un lugar por cuadro contra todos los vivos: con 48 lugares, cada uno se mira de nuevo antes de un segundo.
	if (SpawnPoints.Num() == 0) return;
	FMW19SpawnPoint& P = SpawnPoints[SightCursor++ % SpawnPoints.Num()];
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bTeams = Mode == EMW19Mode::TeamDeathmatch;
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		const AMW19PlayerState* S = It->IsDead() ? nullptr : It->GetPlayerState<AMW19PlayerState>();
		if (!S) continue;
		double& Seen = P.Seen[bTeams && S->Team == 1 ? 1 : 0];
		if (Seen == Now || FVector::DistSquared(It->GetActorLocation(), P.Feet) > SightCm * SightCm) continue;
		if (!Blocked(GetWorld(), It->GetPawnViewLocation(), P.Feet + FVector(0.f, 0.f, EyeCm))) Seen = Now;
	}
}

float AMW19GameMode::ScoreSpawn(const FMW19SpawnPoint& P, const AMW19PlayerState* Who, TConstArrayView<FVector> Danger, int32& OutBucket) const
{
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bTeams = Mode == EMW19Mode::TeamDeathmatch;
	OutBucket = 2;
	float Closest = 1e9f, EnemySum = 0.f, AllySum = 0.f;
	int32 Enemies = 0, Allies = 0;
	FVector AllyAt = FVector::ZeroVector, EnemyAt = FVector::ZeroVector;
	for (FMW19Characters It(GetWorld()); It; ++It)
	{
		const AMW19PlayerState* S = It->IsDead() ? nullptr : It->GetPlayerState<AMW19PlayerState>();
		if (!S || S == Who) continue;
		const float D = FVector::Dist(It->GetActorLocation(), P.Feet);
		if (AMW19GameState::AreEnemies(S, Who))
		{
			++Enemies;
			Closest = FMath::Min(Closest, D);
			EnemySum += FMath::Min(FMath::Square(D / EnemyFar), 1.f);
			EnemyAt += It->GetActorLocation();
		}
		else
		{
			++Allies;
			AllySum += 1.f - FMath::Min(FMath::Square(D / AllyFar), 1.f);
			AllyAt += It->GetActorLocation();
		}
	}
	auto Near = [&P](const FVector& V, float Far) { return V.IsZero() ? 100.f : 100.f * FMath::Min(static_cast<float>(FVector::Dist(V, P.Feet)) / Far, 1.f); };
	const int32 Foe = bTeams && Who->Team == 0 ? 1 : 0;
	if (Now - P.Seen[Foe] < 1.2) OutBucket = 0;
	if (P.LastTeam != AMW19PlayerState::NoTeam && P.LastTeam != Who->Team && Now - P.LastUsed < FreshSpawnTime) OutBucket = 0;
	if (Now - P.LastUsed < 1.0) OutBucket = 0;	// recién salió alguien: no uno arriba del otro
	for (const FVector& D : Danger) if (FVector::Dist(D, P.Feet) < GrenadeCm) OutBucket = 0;
	if (bTeams && Allies > 0 && Enemies > 0)
	{
		// Del lado propio de la línea del medio entre los dos equipos.
		AllyAt /= Allies;
		EnemyAt /= Enemies;
		const FVector M = (AllyAt + EnemyAt) * 0.5f;
		if (FVector::Dist2D(AllyAt, EnemyAt) > 1500.f && FVector::DotProduct(P.Feet - M, AllyAt - M) < 0.f) OutBucket = 0;
	}
	if (OutBucket == 2 && Closest < TooCloseCm) OutBucket = 1;

	float S = 0.f;
	if (bTeams && Allies) S += 100.f * AllySum / Allies;
	if (Enemies) S += (Closest < TooCloseCm ? 0.f : 100.f * EnemySum / Enemies) + 100.f * FMath::Min(Closest / ClosestFar, 1.f);
	S += 100.f * FMath::Clamp(static_cast<float>((Now - P.LastUsed) / 4.0), 0.f, 1.f);
	S += Near(Who->LastDeath, DeathFar) + Near(Who->LastKillerAt, DeathFar);
	S += P.LastUser == Who ? 0.f : 100.f;
	S += FMath::FRandRange(0.f, 99.f);
	if (bTeams)
	{
		// Cerca de donde apareció el último compañero: los equipos no se mezclan.
		const FMW19SpawnPoint* Last = nullptr;
		for (const FMW19SpawnPoint& O : SpawnPoints) if (O.LastTeam == Who->Team && (!Last || O.LastUsed > Last->LastUsed)) Last = &O;
		if (Last) S += 100.f * (1.f - FMath::Min(static_cast<float>(FVector::Dist(Last->Feet, P.Feet)) / TeamSpawnFar, 1.f));
	}
	return S;
}

bool AMW19GameMode::ChooseSpawn(AController* C, FTransform& Out)
{
	AMW19PlayerState* Who = C ? C->GetPlayerState<AMW19PlayerState>() : nullptr;
	const AMW19GameState* G = MatchState();
	if (!Who || !G || SpawnPoints.Num() == 0) return false;
	const float HalfHeight = GetDefault<ACharacter>(DefaultPawnClass)->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Up(0.f, 0.f, HalfHeight + 3.f);
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 Side = Who->Team == 1 ? 1 : 0;
	if (G->Phase == EMW19Phase::Prematch && Mode == EMW19Mode::TeamDeathmatch && StartSpots[Side].Num())
	{
		const FTransform& T = StartSpots[Side][NextStart[Side]++ % StartSpots[Side].Num()];
		Out = FTransform(T.GetRotation(), T.GetLocation() + Up);
		Who->LastSpawn = T.GetLocation();
		return true;
	}
	struct FPick { int32 Index, Bucket; float Score; };
	TArray<FPick> Picks;
	TArray<FVector> Danger;
	for (TActorIterator<AMW19Grenade> It(GetWorld()); It; ++It) if (It->IsDanger()) Danger.Add(It->GetSimLocation());
	for (int32 i = 0; i < SpawnPoints.Num(); ++i)
	{
		FPick K{ i, 0, 0.f };
		K.Score = ScoreSpawn(SpawnPoints[i], Who, Danger, K.Bucket);
		Picks.Add(K);
	}
	Picks.Sort([](const FPick& A, const FPick& B) { return A.Bucket != B.Bucket ? A.Bucket > B.Bucket : A.Score > B.Score; });
	// Los mejores se miran de nuevo ahora: desde la última pasada alguien pudo haber doblado la esquina.
	int32 Best = 0;
	for (int32 n = 0; n < FMath::Min(Picks.Num(), 6); ++n)
	{
		const FVector Eye = SpawnPoints[Picks[n].Index].Feet + FVector(0.f, 0.f, EyeCm);
		bool bSeen = false;
		for (FMW19Characters It(GetWorld()); It && !bSeen; ++It)
		{
			if (It->IsDead() || !AMW19GameState::AreEnemies(It->GetPlayerState(), Who) || FVector::Dist(It->GetActorLocation(), Eye) > SightCm) continue;
			bSeen = !Blocked(GetWorld(), It->GetPawnViewLocation(), Eye);
		}
		if (!bSeen) { Best = n; break; }
	}
	FMW19SpawnPoint& P = SpawnPoints[Picks[Best].Index];
	P.LastUsed = Now;
	P.LastTeam = Who->Team;
	P.LastUser = Who;
	Who->LastSpawn = P.Feet;
	Out = FTransform(FRotator(0.f, P.Yaw, 0.f), P.Feet + Up);
	UE_LOG(LogKeeper, Verbose, TEXT("[MATCH] %s aparece en el lugar %d (grupo %d, %.0f puntos)"), *Who->GetPlayerName(), Picks[Best].Index, Picks[Best].Bucket, Picks[Best].Score);
	return true;
}

void AMW19GameMode::DrawSpawnDebug(float Seconds) const
{
	const UWorld* W = GetWorld();
	DrawDebugBox(W, PlayBox.GetCenter(), PlayBox.GetExtent(), FColor::White, false, Seconds, 0, 6.f);
	for (const FVector& P : RoamPoints) DrawDebugPoint(W, P + FVector(0.f, 0.f, 10.f), 5.f, FColor(60, 160, 60), false, Seconds);
	for (const FMW19SpawnPoint& P : SpawnPoints)
	{
		DrawDebugCapsule(W, P.Feet + FVector(0.f, 0.f, 88.f), 88.f, 34.f, FQuat::Identity, FColor::Yellow, false, Seconds, 0, 2.f);
		DrawDebugDirectionalArrow(W, P.Feet + FVector(0.f, 0.f, 120.f), P.Feet + FVector(0.f, 0.f, 120.f) + FRotator(0.f, P.Yaw, 0.f).Vector() * 120.f, 40.f, FColor::Yellow, false, Seconds, 0, 3.f);
	}
	for (int32 s = 0; s < 2; ++s)
		for (const FTransform& T : StartSpots[s]) DrawDebugCapsule(W, T.GetLocation() + FVector(0.f, 0.f, 88.f), 88.f, 34.f, FQuat::Identity, s ? FColor::Red : FColor::Cyan, false, Seconds, 0, 3.f);
}

static FAutoConsoleCommandWithWorldAndArgs GSpawnDebugCommand(TEXT("cg_spawnDebug"), TEXT("Prueba (servidor, en partida): dibuja la zona, lo caminable y las apariciones: cg_spawnDebug [segundos]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (const AMW19GameMode* G = AMW19GameMode::Get(W)) G->DrawSpawnDebug(Args.Num() ? FCString::Atof(*Args[0]) : 20.f);
	}));
