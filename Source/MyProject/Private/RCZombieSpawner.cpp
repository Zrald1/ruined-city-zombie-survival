// Ruined City -- horde spawner implementation.
#include "RCZombieSpawner.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "RCHordeMarker.h"
#include "RCZombieCharacter.h"
#include "RC.h"
#include "RCZombieAIController.h" // Sibling-owned (zombie-core); integrated by parent.
#include "TimerManager.h"

void URCZombieSpawner::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	HordeRows.Reset();
	Tracked.Reset();
	ReservePool.Reset();
	SpawnedPerHorde.Reset();
	HordeHomes.Reset();
	TotalSpawned = 0;
	TotalKilled = 0;
	bHasSpawned = false;
	LastBroadcastAlive = -1;
	LastBroadcastSpawned = -1;
	LastBroadcastKilled = -1;
	SpawnRng.GenerateNewSeed();
}

void URCZombieSpawner::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CullTimerHandle);
	}
	else
	{
		CullTimerHandle.Invalidate();
	}
	for (FRCTrackedZombie& Entry : Tracked)
	{
		if (ARCZombieCharacter* Live = Entry.Zombie.Get())
		{
			Live->OnDestroyed.RemoveDynamic(this, &URCZombieSpawner::HandleZombieDestroyed);
		}
	}
	Tracked.Reset();
	ReservePool.Reset();
	Super::Deinitialize();
}

void URCZombieSpawner::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Subsystems exist for editor worlds too; only game worlds get a horde.
	if (!InWorld.IsGameWorld() || bHasSpawned)
	{
		return;
	}
	bHasSpawned = true;

	LoadHordesFromDefaultCSV(); // Missing file: markers alone still populate.

	TArray<ARCHordeMarker*> Markers;
	CollectMarkers(Markers);
	ResolveHordeHomes(Markers);
	PrewarmPool(&InWorld);
	SpawnAllHordes(&InWorld);

	if (bCullEnabled && CullInterval > 0.0f)
	{
		InWorld.GetTimerManager().SetTimer(CullTimerHandle, this,
			&URCZombieSpawner::CullTick, CullInterval, true);
	}
	BroadcastCounts(true);

	UE_LOG(LogRC, Log, TEXT("URCZombieSpawner: spawned %d zombies in %d hordes (%d markers)."),
		TotalSpawned, HordeRows.Num(), Markers.Num());
}

URCZombieSpawner* URCZombieSpawner::Get(const UWorld* World)
{
	if (const UWorld* MutableWorld = const_cast<UWorld*>(World))
	{
		return MutableWorld->GetSubsystem<URCZombieSpawner>();
	}
	return nullptr;
}

FString URCZombieSpawner::GetDefaultHordesPath()
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("RuinedCity/Layout/Hordes.csv"));
}

int32 URCZombieSpawner::GetAliveCount() const
{
	return CountAlive();
}

TArray<ACharacter*> URCZombieSpawner::GetLiveZombies() const
{
	TArray<ACharacter*> Live;
	for (const FRCTrackedZombie& Entry : Tracked)
	{
		if (ARCZombieCharacter* Z = Entry.Zombie.Get())
		{
			if (!Entry.bDead)
			{
				Live.Add(Z);
			}
		}
	}
	return Live;
}

TArray<ACharacter*> URCZombieSpawner::GetZombiesForHorde(FName HordeId) const
{
	TArray<ACharacter*> Live;
	if (HordeId == NAME_None)
	{
		return Live;
	}
	for (const FRCTrackedZombie& Entry : Tracked)
	{
		if (Entry.HordeId != HordeId || Entry.bDead)
		{
			continue;
		}
		if (ARCZombieCharacter* Z = Entry.Zombie.Get())
		{
			Live.Add(Z);
		}
	}
	return Live;
}

int32 URCZombieSpawner::GetScaledCount(int32 BaseCount) const
{
	return FMath::Max(0, FMath::RoundToInt((float)BaseCount * DifficultyCountScale));
}

void URCZombieSpawner::SetDifficultyCountScale(float NewScale)
{
	const float Clamped = FMath::Clamp(NewScale, 0.0f, 4.0f);
	const bool bIncreased = Clamped > DifficultyCountScale;
	DifficultyCountScale = Clamped;
	if (!bIncreased || !bHasSpawned)
	{
		return;
	}
	// Top-up only: never shrink live hordes when difficulty drops.
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (const FRCHordeSpawnRow& Row : HordeRows)
	{
		const int32 Desired = GetScaledCount(Row.Count);
		const int32 Have = CountAliveForHorde(Row.HordeId);
		if (Desired > Have)
		{
			SpawnHordeInternal(World, Row, Desired - Have);
		}
	}
	BroadcastCounts(false);
}

void URCZombieSpawner::NotifyZombieKilled(AActor* DeadZombie)
{
	MarkDead(DeadZombie);
	BroadcastCounts(false);
}

int32 URCZombieSpawner::ReinforceHorde(FName HordeId, int32 ExtraCount)
{
	if (ExtraCount <= 0 || HordeId == NAME_None)
	{
		return 0;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	const FRCHordeSpawnRow* Row = HordeRows.FindByPredicate(
		[&](const FRCHordeSpawnRow& R) { return R.HordeId == HordeId; });
	if (!Row)
	{
		return 0;
	}
	const int32 Spawned = SpawnHordeInternal(World, *Row, ExtraCount);
	BroadcastCounts(false);
	return Spawned;
}

bool URCZombieSpawner::ReloadHordesCSV()
{
	return LoadHordesFromDefaultCSV();
}

void URCZombieSpawner::HandleZombieDestroyed(AActor* DestroyedActor)
{
	MarkDead(DestroyedActor);
	BroadcastCounts(false);
}

bool URCZombieSpawner::LoadHordesFromDefaultCSV()
{
	FString Error;
	TArray<FRCHordeSpawnRow> Parsed;
	if (LoadHordesFromCSV(GetDefaultHordesPath(), Error, Parsed))
	{
		HordeRows = MoveTemp(Parsed);
		return true;
	}
	// Packaged fallback: CSV shipped next to the exe (pak Content is read-only).
	const FString LoosePath = FPaths::Combine(FPaths::ProjectDir(), TEXT("RuinedCity/Layout/Hordes.csv"));
	if (LoadHordesFromCSV(LoosePath, Error, Parsed))
	{
		HordeRows = MoveTemp(Parsed);
		return true;
	}
	UE_LOG(LogRC, Warning, TEXT("URCZombieSpawner: no Hordes.csv found (%s); markers alone populate."), *Error);
	return false;
}

bool URCZombieSpawner::LoadHordesFromCSV(const FString& AbsolutePath, FString& OutError, TArray<FRCHordeSpawnRow>& OutRows)
{
	OutRows.Reset();
	FString Content;
	if (!FFileHelper::LoadFileToString(Content, *AbsolutePath))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *AbsolutePath);
		return false;
	}
	TArray<FString> Lines;
	Content.ParseIntoArrayLines(Lines);

	// Canonical header per Schema.md; used verbatim when a file has no header row.
	TArray<FString> Header = { TEXT("id"), TEXT("district"), TEXT("home_cx"),
		TEXT("home_cz"), TEXT("wander_r"), TEXT("count"), TEXT("notes") };
	bool bHeaderResolved = false;
	int32 Applied = 0;
	for (FString& RawLine : Lines)
	{
		const FString Line = RawLine.TrimStartAndEnd();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
		{
			continue;
		}
		TArray<FString> Cells;
		SplitCSVLine(Line, Cells);
		for (FString& Cell : Cells)
		{
			Cell = Cell.TrimStartAndEnd();
		}
		if (!bHeaderResolved)
		{
			bHeaderResolved = true;
			// Header row carries the schema names; anything else is data in
			// canonical column order (first line parsed below, not skipped).
			if (Line.ToLower().Contains(TEXT("home_cx")))
			{
				Header.Reset();
				for (const FString& Cell : Cells)
				{
					Header.Add(Cell.ToLower());
				}
				continue;
			}
		}
		FRCHordeSpawnRow Row;
		Row.HordeId = FName(*CellByName(Cells, Header, TEXT("id"), TEXT("")));
		Row.District = FName(*CellByName(Cells, Header, TEXT("district"), TEXT("")));
		Row.HomeCx = FCString::Atof(*CellByName(Cells, Header, TEXT("home_cx"), TEXT("0")));
		Row.HomeCz = FCString::Atof(*CellByName(Cells, Header, TEXT("home_cz"), TEXT("0")));
		Row.WanderRadius = FCString::Atof(*CellByName(Cells, Header, TEXT("wander_r"), TEXT("20")));
		Row.Count = FCString::Atoi(*CellByName(Cells, Header, TEXT("count"), TEXT("6")));
		Row.Notes = CellByName(Cells, Header, TEXT("notes"), TEXT(""));
		Row.WanderRadius = FMath::Max(1.0f, Row.WanderRadius);
		Row.Count = FMath::Max(0, Row.Count);
		if (Row.HordeId == NAME_None)
		{
			UE_LOG(LogRC, Warning, TEXT("URCZombieSpawner: skipping horde row without id in %s."), *AbsolutePath);
			continue;
		}
		OutRows.Add(Row);
		++Applied;
	}
	OutError.Empty();
	UE_LOG(LogRC, Log, TEXT("URCZombieSpawner: applied %d horde rows from %s."), Applied, *AbsolutePath);
	return true;
}

void URCZombieSpawner::SplitCSVLine(const FString& Line, TArray<FString>& OutCells)
{
	// Minimal RFC-4180: commas inside double quotes do not split; "" = literal quote.
	OutCells.Reset();
	FString Current;
	bool bInQuotes = false;
	for (int32 i = 0; i < Line.Len(); ++i)
	{
		const TCHAR Ch = Line[i];
		if (Ch == TEXT('"'))
		{
			if (bInQuotes && i + 1 < Line.Len() && Line[i + 1] == TEXT('"'))
			{
				Current.AppendChar(TEXT('"'));
				++i;
			}
			else
			{
				bInQuotes = !bInQuotes;
			}
		}
		else if (Ch == TEXT(',') && !bInQuotes)
		{
			OutCells.Add(Current);
			Current.Empty();
		}
		else
		{
			Current.AppendChar(Ch);
		}
	}
	OutCells.Add(Current);
}

FString URCZombieSpawner::CellByName(const TArray<FString>& Cells, const TArray<FString>& Header, const FString& Name, const FString& Default)
{
	const int32 Index = Header.IndexOfByKey(Name);
	if (Index != INDEX_NONE && Cells.IsValidIndex(Index) && !Cells[Index].IsEmpty())
	{
		return Cells[Index];
	}
	return Default;
}

void URCZombieSpawner::CollectMarkers(TArray<ARCHordeMarker*>& OutMarkers) const
{
	OutMarkers.Reset();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<ARCHordeMarker> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			OutMarkers.Add(*It);
		}
	}
}

void URCZombieSpawner::ResolveHordeHomes(const TArray<ARCHordeMarker*>& Markers)
{
	HordeHomes.Reset();
	TSet<ARCHordeMarker*> Used;
	Used.Reserve(Markers.Num());

	// Pass 1: CSV rows. HordeId match = designer-tuned marker wins on Count and
	// WanderRadius; proximity match = generator-placed marker refines the position
	// while the row keeps its numbers; no marker = converted home coords.
	for (FRCHordeSpawnRow& Row : HordeRows)
	{
		ARCHordeMarker* IdMatch = nullptr;
		for (ARCHordeMarker* M : Markers)
		{
			if (!Used.Contains(M) && M->HordeId == Row.HordeId && Row.HordeId != NAME_None)
			{
				IdMatch = M;
				break;
			}
		}
		if (IdMatch)
		{
			Used.Add(IdMatch);
			Row.Count = FMath::Max(0, IdMatch->Count);
			Row.WanderRadius = FMath::Max(1.0f, IdMatch->WanderRadius);
			HordeHomes.Add(Row.HordeId, IdMatch->GetEffectiveHomeLocation());
			continue;
		}
		const FVector RowHome = Row.GetHomeUE();
		ARCHordeMarker* Best = nullptr;
		float BestDistSq = FMath::Square(FMath::Max(Row.WanderRadius * 100.0f, 500.0f));
		for (ARCHordeMarker* M : Markers)
		{
			if (Used.Contains(M))
			{
				continue;
			}
			const float DistSq = FVector::DistSquared(M->GetActorLocation(), RowHome);
			if (DistSq <= BestDistSq)
			{
				BestDistSq = DistSq;
				Best = M;
			}
		}
		if (Best)
		{
			Used.Add(Best);
			HordeHomes.Add(Row.HordeId, Best->GetEffectiveHomeLocation());
		}
		else
		{
			HordeHomes.Add(Row.HordeId, RowHome);
		}
	}

	// Pass 2: unmatched markers become marker-only hordes (designer-driven, and the
	// CSV-missing fallback so the level still has zombies without Hordes.csv).
	int32 MarkerIndex = 0;
	for (ARCHordeMarker* M : Markers)
	{
		if (Used.Contains(M))
		{
			continue;
		}
		FName Id = (M->HordeId != NAME_None) ? M->HordeId
			: FName(*FString::Printf(TEXT("MARKER_%d"), MarkerIndex++));
		while (HordeHomes.Contains(Id))
		{
			Id = FName(*FString::Printf(TEXT("%s_DUP%d"), *Id.ToString(), MarkerIndex++));
		}
		FRCHordeSpawnRow Row;
		Row.HordeId = Id;
		Row.District = M->District;
		Row.HomeCx = M->HomeCx;
		Row.HomeCz = M->HomeCz;
		Row.WanderRadius = FMath::Max(1.0f, M->WanderRadius);
		Row.Count = FMath::Max(0, M->Count);
		Row.Notes = M->Notes;
		HordeHomes.Add(Id, M->GetEffectiveHomeLocation());
		HordeRows.Add(Row);
	}
}

void URCZombieSpawner::PrewarmPool(UWorld* World)
{
	ReservePool.Reset();
	if (!World || PrewarmPoolSize <= 0)
	{
		return;
	}
	UClass* Class = ResolveZombieClass();
	if (!Class)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector VoidLoc(0.0f, 0.0f, -100000.0f);
	for (int32 i = 0; i < PrewarmPoolSize; ++i)
	{
		ARCZombieCharacter* Pre = Cast<ARCZombieCharacter>(
			World->SpawnActor<ACharacter>(Class, VoidLoc, FRotator::ZeroRotator, Params));
		if (!Pre)
		{
			continue;
		}
		Pre->SetActorHiddenInGame(true);
		Pre->SetActorEnableCollision(false);
		Pre->SetActorTickEnabled(false);
		if (AController* C = Pre->GetController())
		{
			C->SetActorTickEnabled(false);
		}
		ReservePool.Add(Pre);
	}
	UE_LOG(LogRC, Log, TEXT("URCZombieSpawner: prewarmed %d pooled zombies."), ReservePool.Num());
}

void URCZombieSpawner::SpawnAllHordes(UWorld* World)
{
	if (!World)
	{
		return;
	}
	for (const FRCHordeSpawnRow& Row : HordeRows)
	{
		SpawnHordeInternal(World, Row, GetScaledCount(Row.Count));
	}
}

int32 URCZombieSpawner::SpawnHordeInternal(UWorld* World, const FRCHordeSpawnRow& Row, int32 DesiredCount)
{
	if (!World || DesiredCount <= 0)
	{
		return 0;
	}
	const FVector HomeUE = HordeHomes.FindRef(Row.HordeId);
	const FVector SafeHome = HordeHomes.Contains(Row.HordeId) ? HomeUE : Row.GetHomeUE();
	int32 Spawned = 0;
	for (int32 i = 0; i < DesiredCount; ++i)
	{
		if (SpawnOneZombie(World, Row, SafeHome))
		{
			++Spawned;
		}
	}
	SpawnedPerHorde.FindOrAdd(Row.HordeId) += Spawned;
	return Spawned;
}

EZombieKind URCZombieSpawner::KindForSpawnIndex(int32 SpawnIndex)
{
	switch (((SpawnIndex % 4) + 4) % 4)
	{
	case 0: return EZombieKind::Runner;
	case 2: return EZombieKind::Brute;
	case 3: return EZombieKind::Wolf;
	case 1:
	default: return EZombieKind::Walker;
	}
}

ARCZombieCharacter* URCZombieSpawner::SpawnOneZombie(UWorld* World, const FRCHordeSpawnRow& Row, const FVector& HomeUE)
{
	// The kind is picked BEFORE placement so the spawn validation uses that
	// kind's own capsule (wolf and humanoid capsules differ in height).
	const EZombieKind Kind = KindForSpawnIndex(TotalSpawned);
	FVector SpawnLoc = HomeUE;
	if (!FindClearSpawnLocation(World, Row, HomeUE, Kind, SpawnLoc))
	{
		// No validated point anywhere near the horde: skip rather than spawn
		// a zombie inside wall geometry. The helper already logged the skip.
		return nullptr;
	}
	const float Yaw = SpawnRng.FRand() * 360.0f;

	ARCZombieCharacter* NewZombie = AcquireFromPool(SpawnLoc, Yaw);
	if (!NewZombie)
	{
		UClass* Class = ResolveZombieClass();
		if (!Class)
		{
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		NewZombie = Cast<ARCZombieCharacter>(World->SpawnActor<ACharacter>(
			Class, SpawnLoc, FRotator(0.0f, Yaw, 0.0f), Params));
	}
	if (!NewZombie)
	{
		UE_LOG(LogRC, Warning, TEXT("URCZombieSpawner: failed to spawn zombie for horde %s."),
			*Row.HordeId.ToString());
		return nullptr;
	}
	// Return-to-post/wander anchor: the horde home, never the scatter point
	// (also repairs pooled re-acquires whose home was the void point).
	if (ARCZombieAIController* ZombieAI = Cast<ARCZombieAIController>(NewZombie->GetController()))
	{
		ZombieAI->SetHomeLocation(HomeUE);
	}
	NewZombie->SetKind(Kind);
	NewZombie->Tags.AddUnique(Row.HordeId);
	NewZombie->OnDestroyed.AddUniqueDynamic(this, &URCZombieSpawner::HandleZombieDestroyed);

	FRCTrackedZombie Entry;
	Entry.Zombie = NewZombie;
	Entry.HordeId = Row.HordeId;
	Tracked.Add(Entry);
	++TotalSpawned;
	return NewZombie;
}

ARCZombieCharacter* URCZombieSpawner::AcquireFromPool(const FVector& SpawnLoc, float YawDeg)
{
	while (ReservePool.Num() > 0)
	{
		TWeakObjectPtr<ARCZombieCharacter> Weak = ReservePool.Pop();
		ARCZombieCharacter* Pooled = Weak.Get();
		if (!Pooled)
		{
			continue; // Stale entry (level churn); keep draining.
		}
		// Pooled re-acquire is a deliberate teleport out of the void point, but
		// it is only allowed to land on a location the shared validator already
		// approved (or a swept placement that resolves the same way).
		FVector SafeLoc = SpawnLoc;
		ARCZombieCharacter::ValidateSpawnLocation(GetWorld(), SpawnLoc, Pooled->ZombieKind,
			SafeLoc, FString());
		Pooled->SetActorLocation(SafeLoc, false, nullptr, ETeleportType::TeleportPhysics);
		Pooled->SetActorRotation(FRotator(0.0f, YawDeg, 0.0f));
		Pooled->SetActorHiddenInGame(false);
		Pooled->SetActorEnableCollision(true);
		Pooled->SetActorTickEnabled(true);
		if (AController* C = Pooled->GetController())
		{
			C->SetActorTickEnabled(true);
		}
		return Pooled;
	}
	return nullptr;
}

bool URCZombieSpawner::IsSpawnLocationClear(UWorld* World, const FVector& LocationUE, EZombieKind Kind) const
{
	// Body-only overlap test against world-static geometry, using the kind's own
	// capsule. The full spawn gate (nav projection + overlap + nudge ring) lives
	// in ARCZombieCharacter::ValidateSpawnLocation; this stays as the cheap
	// body-clear probe for callers that already have a validated point.
	if (!World)
	{
		return false;
	}
	float RadiusCm = 34.0f;
	float HalfHeightCm = 88.0f;
	ARCZombieCharacter::GetKindCapsuleSize(Kind, RadiusCm, HalfHeightCm);
	FCollisionQueryParams Params(FName(TEXT("RCZombieSpawnProbe")), false);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(RadiusCm, HalfHeightCm);
	return !World->OverlapBlockingTestByChannel(LocationUE, FQuat::Identity,
		ECollisionChannel::ECC_WorldStatic, Capsule, Params);
}

bool URCZombieSpawner::FindClearSpawnLocation(UWorld* World, const FRCHordeSpawnRow& Row,
	const FVector& HomeUE, EZombieKind Kind, FVector& OutLocation)
{
	if (!World)
	{
		return false;
	}
	// Scatter attempts: ground-snapped, then run through the shared validator
	// (nav projection with the sane-delta rule + WorldStatic capsule overlap,
	// plus its own nearby-candidate ring). Home is the last resort.
	const float RadiusCm = FMath::Max(100.0f, Row.WanderRadius * 100.0f);
	for (int32 Attempt = 0; Attempt < 18; ++Attempt)
	{
		FVector Scattered;
		if (Attempt < 12)
		{
			Scattered = ARCHordeMarker::ScatterAround(HomeUE, RadiusCm, SpawnRng);
		}
		else
		{
			const float Angle = SpawnRng.FRand() * 2.0f * (float)PI;
			const float RingRadius = 150.0f + 150.0f * (float)(Attempt - 12);
			Scattered = HomeUE + FVector(FMath::Cos(Angle) * RingRadius, FMath::Sin(Angle) * RingRadius, 0.0f);
		}
		const FVector Grounded = SnapToGround(World, Scattered, false);
		FVector Validated;
		if (ARCZombieCharacter::ValidateSpawnLocation(World, Grounded, Kind, Validated, FString()))
		{
			OutLocation = Validated;
			return true;
		}
	}
	const FVector HomeGrounded = SnapToGround(World, HomeUE, false);
	FVector Validated;
	const FString Key = FString::Printf(TEXT("horde:%s"), *Row.HordeId.ToString());
	if (ARCZombieCharacter::ValidateSpawnLocation(World, HomeGrounded, Kind, Validated, Key))
	{
		OutLocation = Validated;
		return true;
	}
	// No safe point near this horde at all: skip the spawn (already logged once).
	return false;
}

FVector URCZombieSpawner::SnapToGround(UWorld* World, const FVector& ApproxUE, bool bProjectToNavigation) const
{
	if (!World)
	{
		return ApproxUE;
	}
	const FVector Start = ApproxUE + FVector(0.0f, 0.0f, GroundTraceUpCm);
	const FVector End = ApproxUE - FVector(0.0f, 0.0f, GroundTraceDownCm);
	FCollisionQueryParams Params;
	FHitResult Hit;
	FVector Ground = ApproxUE;
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECollisionChannel::ECC_WorldStatic, Params))
	{
		Ground = Hit.Location;
	}
	// Nav projection is NOT done here: ProjectPointToNavigation returns the
	// closest navmesh point even for far-off input, so the spawn path runs it
	// through ARCZombieCharacter::ValidateSpawnLocation instead, which rejects
	// the raw point when the projection jumped a long way (off-nav / inside
	// geometry). Kept as a parameter for Blueprint/external callers.
	if (bProjectToNavigation)
	{
		if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
		{
			FNavLocation Projected;
			const FVector Extent(NavProjectExtentCm, NavProjectExtentCm, NavProjectExtentCm);
			if (NavSys->ProjectPointToNavigation(Ground + FVector(0.0f, 0.0f, 50.0f), Projected, Extent))
			{
				Ground = Projected.Location;
			}
		}
	}
	return Ground + FVector(0.0f, 0.0f, SpawnLiftCm);
}

UClass* URCZombieSpawner::ResolveZombieClass() const
{
	if (UClass* Configured = ZombieClass.Get())
	{
		if (Configured->IsChildOf(ARCZombieCharacter::StaticClass()))
		{
			return Configured;
		}
		UE_LOG(LogRC, Warning, TEXT("URCZombieSpawner: ZombieClass %s is not an ARCZombieCharacter; using ARCZombieCharacter."),
			*Configured->GetName());
	}
	return ARCZombieCharacter::StaticClass();
}

void URCZombieSpawner::CullTick()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Reconcile first: invalid entries died without a report (e.g. a Destroy path
	// that skipped NotifyZombieKilled); count them once, then drop them.
	for (int32 i = Tracked.Num() - 1; i >= 0; --i)
	{
		if (!Tracked[i].Zombie.IsValid())
		{
			if (!Tracked[i].bDead)
			{
				Tracked[i].bDead = true;
				++TotalKilled;
			}
			Tracked.RemoveAt(i);
		}
		else if (!Tracked[i].bDead)
		{
			if (ARCZombieCharacter* Z = Tracked[i].Zombie.Get())
			{
				// Persisted corpses stay valid: poll IsDead so counts stay exact.
				if (Z->IsDead())
				{
					Tracked[i].bDead = true;
					++TotalKilled;
				}
			}
		}
	}
	if (bCullEnabled)
	{
		const AActor* Focus = UGameplayStatics::GetPlayerPawn(World, 0);
		if (Focus)
		{
			const FVector FocusLoc = Focus->GetActorLocation();
			for (FRCTrackedZombie& Entry : Tracked)
			{
				ARCZombieCharacter* Z = Entry.Zombie.Get();
				if (!Z || Entry.bDead)
				{
					continue;
				}
				const float Dist = FVector::Dist(Z->GetActorLocation(), FocusLoc);
				if (!Entry.bCulled && Dist > CullDistanceCm)
				{
					SetCulled(Entry, true);
				}
				else if (Entry.bCulled && Dist < CullDistanceCm - CullHysteresisCm)
				{
					SetCulled(Entry, false);
				}
			}
		}
	}
	BroadcastCounts(false);
}

void URCZombieSpawner::SetCulled(FRCTrackedZombie& Entry, bool bCulled)
{
	if (ARCZombieCharacter* Z = Entry.Zombie.Get())
	{
		Z->SetActorHiddenInGame(bCulled);
		Z->SetActorEnableCollision(!bCulled);
		Z->SetActorTickEnabled(!bCulled);
		// Culled zombies must not keep receiving move orders from their brain.
		if (AController* C = Z->GetController())
		{
			C->SetActorTickEnabled(!bCulled);
		}
	}
	Entry.bCulled = bCulled;
}

void URCZombieSpawner::MarkDead(AActor* DeadZombie)
{
	if (!DeadZombie)
	{
		return;
	}
	for (FRCTrackedZombie& Entry : Tracked)
	{
		if (Entry.Zombie.Get() == DeadZombie && !Entry.bDead)
		{
			Entry.bDead = true;
			++TotalKilled;
			break;
		}
	}
}

int32 URCZombieSpawner::CountAlive() const
{
	int32 Alive = 0;
	for (const FRCTrackedZombie& Entry : Tracked)
	{
		if (!Entry.bDead && Entry.Zombie.IsValid())
		{
			++Alive;
		}
	}
	return Alive;
}

int32 URCZombieSpawner::CountAliveForHorde(FName HordeId) const
{
	int32 Alive = 0;
	for (const FRCTrackedZombie& Entry : Tracked)
	{
		if (Entry.HordeId == HordeId && !Entry.bDead && Entry.Zombie.IsValid())
		{
			++Alive;
		}
	}
	return Alive;
}

void URCZombieSpawner::BroadcastCounts(bool bForce)
{
	const int32 Alive = CountAlive();
	if (bForce || Alive != LastBroadcastAlive
		|| TotalSpawned != LastBroadcastSpawned || TotalKilled != LastBroadcastKilled)
	{
		LastBroadcastAlive = Alive;
		LastBroadcastSpawned = TotalSpawned;
		LastBroadcastKilled = TotalKilled;
		OnZombieCountsChanged.Broadcast(Alive, TotalSpawned, TotalKilled);
	}
}
